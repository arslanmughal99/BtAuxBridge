#pragma once

// The ESP32-WROVER module uses GPIO6-11 for its SPI flash/PSRAM bus and
// GPIO16/17 for PSRAM chip-select. Everything else is free for the application.

// External I2S DAC (PCM5102A), legacy I2S standard driver.
#define I2S_BCK_PIN       26
#define I2S_WS_PIN        25
#define I2S_DATA_OUT_PIN  22

// Internal 8-bit DAC channels, fixed by hardware (used by the DAC backend).
#define DAC_CH1_PIN       25
#define DAC_CH2_PIN       26

// "Kick current device" button: active low, wired to GND, internal pull-up.
#define KICK_BTN_PIN      4
