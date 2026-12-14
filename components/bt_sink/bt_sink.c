#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/ringbuf.h"
#include "freertos/timers.h"

#include "esp_log.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_bt_device.h"
#include "esp_gap_bt_api.h"
#include "esp_a2dp_api.h"
#include "esp_avrc_api.h"
#include "nvs.h"
#include "driver/gpio.h"

#include "bt_sink.h"
#include "audio_out.h"
#include "board_pins.h"

#define TAG "bt_sink"
#define DEVICE_NAME "My WagonR"
#define NVS_NAMESPACE "bt_sink"
#define NVS_KEY_BDA "last_bda"
#define RING_BUF_SIZE (8 * 1024)
#define RECONNECT_DELAY_MS 1000
#define KICK_BTN_DEBOUNCE_MS 50

#define WORK_SIG 0x01
#define EVT_STACK_UP 0x00

typedef void (*work_cb_t)(uint16_t event, void *param);

typedef struct {
    uint16_t sig;
    uint16_t event;
    work_cb_t cb;
    void *param;
} app_msg_t;

static QueueHandle_t s_queue;
static TaskHandle_t s_audio_task;
static TimerHandle_t s_reconnect_timer;
static RingbufHandle_t s_ringbuf;
static const audio_out_driver_t *s_audio;
static esp_bd_addr_t s_last_bda;
static bool s_have_last_bda;

static void handle_stack_up(uint16_t event, void *param);
static void handle_a2d_event(uint16_t event, void *param);

static bool send_msg(work_cb_t cb, uint16_t event, void *param, size_t len)
{
    app_msg_t msg = { .sig = WORK_SIG, .event = event, .cb = cb, .param = NULL };

    if (len) {
        msg.param = malloc(len);
        if (!msg.param) {
            return false;
        }
        memcpy(msg.param, param, len);
    }

    if (xQueueSend(s_queue, &msg, pdMS_TO_TICKS(10)) != pdTRUE) {
        free(msg.param);
        return false;
    }
    return true;
}

static void app_task(void *arg)
{
    app_msg_t msg;

    for (;;) {
        if (xQueueReceive(s_queue, &msg, portMAX_DELAY) == pdTRUE) {
            if (msg.sig == WORK_SIG && msg.cb) {
                msg.cb(msg.event, msg.param);
            }
            free(msg.param);
        }
    }
}

static void audio_task(void *arg)
{
    for (;;) {
        size_t len = 0;
        uint8_t *data = xRingbufferReceive(s_ringbuf, &len, portMAX_DELAY);
        if (data && len) {
            size_t written = 0;
            s_audio->write(data, len, &written);
            vRingbufferReturnItem(s_ringbuf, data);
        }
    }
}

static void start_audio(void)
{
    s_ringbuf = xRingbufferCreate(RING_BUF_SIZE, RINGBUF_TYPE_BYTEBUF);
    if (!s_ringbuf) {
        return;
    }

    xTaskCreate(audio_task, "audio", 2048, NULL, configMAX_PRIORITIES - 3, &s_audio_task);
}

static void stop_audio(void)
{
    if (s_audio_task) {
        vTaskDelete(s_audio_task);
        s_audio_task = NULL;
    }
    if (s_ringbuf) {
        vRingbufferDelete(s_ringbuf);
        s_ringbuf = NULL;
    }
    s_audio->stop();
}

static uint32_t sbc_sample_rate(uint8_t oct0)
{
    if (oct0 & (1 << 6)) {
        return 32000;
    }
    if (oct0 & (1 << 5)) {
        return 44100;
    }
    if (oct0 & (1 << 4)) {
        return 48000;
    }
    return 16000;
}

static void save_last_bda(const uint8_t *bda)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, NVS_KEY_BDA, bda, ESP_BD_ADDR_LEN);
        nvs_commit(h);
        nvs_close(h);
    }
}

static void load_last_bda(void)
{
    nvs_handle_t h;
    size_t len = sizeof(s_last_bda);

    s_have_last_bda = false;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        s_have_last_bda = (nvs_get_blob(h, NVS_KEY_BDA, s_last_bda, &len) == ESP_OK);
        nvs_close(h);
    }
}

static void clear_saved_bda(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, NVS_KEY_BDA);
        nvs_commit(h);
        nvs_close(h);
    }
}

static void kick_current_device(void)
{
    if (!s_have_last_bda) {
        return;
    }

    esp_a2d_sink_disconnect(s_last_bda);
    esp_bt_gap_remove_bond_device(s_last_bda);

    s_have_last_bda = false;
    clear_saved_bda();
}

static void kick_btn_task(void *arg)
{
    int press = 0;
    bool fired = false;

    for (;;) {
        if (gpio_get_level(KICK_BTN_PIN) == 0) {
            press++;
        } else {
            press = 0;
            fired = false;
        }

        if (press >= (KICK_BTN_DEBOUNCE_MS / 10) && !fired) {
            fired = true;
            kick_current_device();
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void reconnect_timer_cb(TimerHandle_t timer)
{
    if (s_have_last_bda && esp_a2d_sink_connect(s_last_bda) != ESP_OK) {
        ESP_LOGW(TAG, "reconnect attempt failed");
    }
}

static void gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_BT_GAP_AUTH_CMPL_EVT:
        if (param->auth_cmpl.stat != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGE(TAG, "authentication failed: %d", param->auth_cmpl.stat);
        }
        break;
#if CONFIG_BT_SSP_ENABLED
    case ESP_BT_GAP_CFM_REQ_EVT:
        if (esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, true) != ESP_OK) {
            ESP_LOGE(TAG, "ssp confirm reply failed");
        }
        break;
#endif
    default:
        break;
    }
}

static void avrc_tg_cb(esp_avrc_tg_cb_event_t event, esp_avrc_tg_cb_param_t *param)
{
    (void)event;
    (void)param;
}

static void handle_a2d_event(uint16_t event, void *param)
{
    esp_a2d_cb_param_t *a2d = (esp_a2d_cb_param_t *)param;

    switch (event) {
    case ESP_A2D_CONNECTION_STATE_EVT:
        if (a2d->conn_stat.state == ESP_A2D_CONNECTION_STATE_CONNECTING) {
            // Install the I2S driver as soon as the link starts: the audio
            // config event (which only calls set_rate) arrives before CONNECTED.
            s_audio->init(44100);
        } else if (a2d->conn_stat.state == ESP_A2D_CONNECTION_STATE_CONNECTED) {
            memcpy(s_last_bda, a2d->conn_stat.remote_bda, ESP_BD_ADDR_LEN);
            s_have_last_bda = true;
            save_last_bda(s_last_bda);
            esp_bt_gap_set_scan_mode(ESP_BT_NON_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
            start_audio();
        } else if (a2d->conn_stat.state == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
            stop_audio();
            esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
        }
        break;
    case ESP_A2D_AUDIO_CFG_EVT:
        if (a2d->audio_cfg.mcc.type == ESP_A2D_MCT_SBC) {
            s_audio->set_rate(sbc_sample_rate(a2d->audio_cfg.mcc.cie.sbc[0]));
        }
        break;
    default:
        break;
    }
}

static void a2d_cb(esp_a2d_cb_event_t event, esp_a2d_cb_param_t *param)
{
    switch (event) {
    case ESP_A2D_CONNECTION_STATE_EVT:
    case ESP_A2D_AUDIO_STATE_EVT:
    case ESP_A2D_AUDIO_CFG_EVT:
    case ESP_A2D_PROF_STATE_EVT:
        send_msg(handle_a2d_event, event, param, sizeof(esp_a2d_cb_param_t));
        break;
    default:
        break;
    }
}

static void a2d_data_cb(const uint8_t *data, uint32_t len)
{
    if (s_ringbuf) {
        xRingbufferSend(s_ringbuf, data, len, portMAX_DELAY);
    }
}

static void handle_stack_up(uint16_t event, void *param)
{
    ESP_ERROR_CHECK(esp_bt_dev_set_device_name(DEVICE_NAME));
    ESP_ERROR_CHECK(esp_bt_gap_register_callback(gap_cb));

    ESP_ERROR_CHECK(esp_avrc_tg_init());
    ESP_ERROR_CHECK(esp_avrc_tg_register_callback(avrc_tg_cb));

    ESP_ERROR_CHECK(esp_a2d_sink_init());
    ESP_ERROR_CHECK(esp_a2d_register_callback(a2d_cb));
    ESP_ERROR_CHECK(esp_a2d_sink_register_data_callback(a2d_data_cb));

    load_last_bda();
    ESP_ERROR_CHECK(esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE));

    // One reconnect attempt at startup only. On later disconnects we stay
    // discoverable and let the phone reconnect on its own (no retry loop).
    if (s_have_last_bda) {
        xTimerStart(s_reconnect_timer, 0);
    }
}

esp_err_t bt_sink_init(void)
{
    s_audio = audio_out_get();

    s_queue = xQueueCreate(10, sizeof(app_msg_t));
    if (!s_queue) {
        return ESP_ERR_NO_MEM;
    }
    xTaskCreate(app_task, "bt_app", 3072, NULL, 10, NULL);
    s_reconnect_timer = xTimerCreate("reconn", pdMS_TO_TICKS(RECONNECT_DELAY_MS),
                                     pdFALSE, NULL, reconnect_timer_cb);

    gpio_config_t io = {
        .pin_bit_mask = 1ULL << KICK_BTN_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    xTaskCreate(kick_btn_task, "kick_btn", 2048, NULL, 5, NULL);

    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_BLE));

    esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());

#if CONFIG_BT_SSP_ENABLED
    esp_bt_sp_param_t param_type = ESP_BT_SP_IOCAP_MODE;
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_IO;
    ESP_ERROR_CHECK(esp_bt_gap_set_security_param(param_type, &iocap, sizeof(uint8_t)));
#endif

    esp_bt_pin_type_t pin_type = ESP_BT_PIN_TYPE_FIXED;
    esp_bt_pin_code_t pin_code = { '1', '2', '3', '4' };
    ESP_ERROR_CHECK(esp_bt_gap_set_pin(pin_type, 4, pin_code));

    send_msg(handle_stack_up, EVT_STACK_UP, NULL, 0);
    return ESP_OK;
}
