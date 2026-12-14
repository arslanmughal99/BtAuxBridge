#include "freertos/FreeRTOS.h"

#include "driver/i2s.h"

#include "audio_out.h"
#include "board_pins.h"

#define I2S_PORT 0

static esp_err_t ext_dac_init(uint32_t sample_rate)
{
    i2s_config_t cfg = {
        .mode = I2S_MODE_MASTER | I2S_MODE_TX,
        .sample_rate = sample_rate,
        .bits_per_sample = 16,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .dma_buf_count = 6,
        .dma_buf_len = 60,
        .intr_alloc_flags = 0,
        .tx_desc_auto_clear = true,
    };
    ESP_ERROR_CHECK(i2s_driver_install(I2S_PORT, &cfg, 0, NULL));

    i2s_pin_config_t pins = {
        .bck_io_num = I2S_BCK_PIN,
        .ws_io_num = I2S_WS_PIN,
        .data_out_num = I2S_DATA_OUT_PIN,
        .data_in_num = I2S_PIN_NO_CHANGE,
    };
    ESP_ERROR_CHECK(i2s_set_pin(I2S_PORT, &pins));
    return ESP_OK;
}

static esp_err_t ext_dac_set_rate(uint32_t sample_rate)
{
    ESP_ERROR_CHECK(i2s_set_clk(I2S_PORT, sample_rate, 16, 2));
    return ESP_OK;
}

static esp_err_t ext_dac_write(const uint8_t *data, size_t len, size_t *written)
{
    ESP_ERROR_CHECK(i2s_write(I2S_PORT, data, len, written, portMAX_DELAY));
    return ESP_OK;
}

static void ext_dac_stop(void)
{
    i2s_driver_uninstall(I2S_PORT);
}

const audio_out_driver_t audio_out_i2s = {
    .init = ext_dac_init,
    .set_rate = ext_dac_set_rate,
    .write = ext_dac_write,
    .stop = ext_dac_stop,
};
