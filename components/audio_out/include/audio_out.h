#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

// Audio output backend. Every function is called from the audio task, never
// from a Bluetooth callback, so a blocking write is acceptable here.
typedef struct {
    esp_err_t (*init)(uint32_t sample_rate);
    esp_err_t (*set_rate)(uint32_t sample_rate);
    esp_err_t (*write)(const uint8_t *data, size_t len, size_t *written);
    void (*stop)(void);
} audio_out_driver_t;

// Returns the backend selected at compile time: external I2S (default) or the
// internal DAC when AUDIO_OUT_INTERNAL_DAC is defined.
const audio_out_driver_t *audio_out_get(void);
