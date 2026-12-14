#include <stdlib.h>

#include "freertos/FreeRTOS.h"

#include "driver/i2s.h"

#include "audio_out.h"

#define I2S_PORT 0

static esp_err_t int_dac_init(uint32_t sample_rate)
{
    i2s_config_t cfg = {
        .mode = I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_DAC_BUILT_IN,
        .sample_rate = sample_rate,
        .bits_per_sample = 16,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_MSB,
        .dma_buf_count = 6,
        .dma_buf_len = 60,
        .intr_alloc_flags = 0,
        .tx_desc_auto_clear = true,
    };
    ESP_ERROR_CHECK(i2s_driver_install(I2S_PORT, &cfg, 0, NULL));
    ESP_ERROR_CHECK(i2s_set_dac_mode(I2S_DAC_CHANNEL_BOTH_EN));
    ESP_ERROR_CHECK(i2s_set_pin(I2S_PORT, NULL));
    return ESP_OK;
}

static esp_err_t int_dac_set_rate(uint32_t sample_rate)
{
    ESP_ERROR_CHECK(i2s_set_clk(I2S_PORT, sample_rate, 16, 2));
    return ESP_OK;
}

static esp_err_t int_dac_write(const uint8_t *data, size_t len, size_t *written)
{
    // The 8-bit DAC reads the high byte of each 16-bit I2S word, so convert
    // signed 16-bit samples to unsigned 8-bit and place them in the high byte.
    uint16_t *buf = malloc(len);
    if (!buf) {
        return ESP_ERR_NO_MEM;
    }

    size_t n = len / 2;
    for (size_t i = 0; i < n; i++) {
        int16_t s = (int16_t)(data[2 * i] | (data[2 * i + 1] << 8));
        buf[i] = (uint16_t)((uint8_t)((s >> 8) + 0x80)) << 8;
    }

    esp_err_t err = i2s_write(I2S_PORT, buf, n * 2, written, portMAX_DELAY);
    free(buf);
    return err;
}

static void int_dac_stop(void)
{
    i2s_driver_uninstall(I2S_PORT);
}

const audio_out_driver_t audio_out_dac = {
    .init = int_dac_init,
    .set_rate = int_dac_set_rate,
    .write = int_dac_write,
    .stop = int_dac_stop,
};
