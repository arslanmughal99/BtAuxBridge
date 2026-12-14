#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_system.h"
#include "esp_err.h"
#include "nvs_flash.h"

#include "bt_sink.h"

// Delay before the one-time warm reset, to let the car's supply settle.
#define BOOT_DELAY_MS 500

void app_main(void)
{
    // The BT radio can power up dead on a cold start. Do one software reset so
    // it re-powers cleanly on the warm boot (whose reset reason is ESP_RST_SW).
    if (esp_reset_reason() != ESP_RST_SW) {
        vTaskDelay(pdMS_TO_TICKS(BOOT_DELAY_MS));
        esp_restart();
    }

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(bt_sink_init());
}
