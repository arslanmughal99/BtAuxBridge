# BtAuxBridge

Give your old car's stereo Bluetooth — no built-in Bluetooth, no AUX cable.

BtAuxBridge is a tiny **ESP32 + PCM5102A** board soldered directly inside the
car's factory media player, turning it into a Bluetooth receiver. Pair your
phone, press play, and music plays through the car's own speakers and controls.

---

## Why build this?

Lots of older cars have a media player with **no Bluetooth**. You're stuck with
a cable, or an FM transmitter that sounds bad — and plug-in "Bluetooth adapter"
boxes never sound great either.

This project fixes that by hiding the whole thing inside the factory media
player: two cheap components and a bit of soldering, and the car has Bluetooth
as if it came from the factory.

## How it works

```
Phone ──Bluetooth (A2DP)──▶ ESP32 ──I2S──▶ PCM5102A DAC ──▶ media player input
```

1. Your phone pairs with the ESP32 over **Bluetooth Classic (A2DP)** — the
   same protocol wireless headphones use.
2. The ESP32 decodes the streamed audio into raw PCM.
3. A **PCM5102A DAC** chip turns that digital data into an analog line-level
   signal.
4. That signal is soldered to the media player's audio input, so it plays
   through the car's own amplifier and speakers.

## Components

Only two main parts, plus a button:

| # | Component | What it does |
|---|-----------|--------------|
| 1 | **ESP32 devkit (ESP32-WROOM-32)** | The brain. Receives Bluetooth audio and decodes it. |
| 2 | **PCM5102A DAC module** | Converts the decoded digital audio into the analog signal the car's amplifier needs. |
| 3 | **Kick button** (red) | Mounted on the media player panel, to the right of the hazard-light button. Press it to disconnect the current phone so a new one can pair. |

Power is taken straight from the media player board — no separate supply
needed: the ESP32 devkit runs from an **8 V point**, and the PCM5102A module
runs from **5 V and 3.3 V points** on the same board.

## Wiring

| PCM5102A pin | ESP32 GPIO |
|--------------|-----------|
| **BCK** (bit clock) | 26 |
| **LRCK / WS** (word select) | 25 |
| **DIN** (data in) | 22 |
| **VIN** | 5 V (and 3.3 V) from the media player board * |
| **GND** | GND |

| Button | ESP32 GPIO |
|--------|-----------|
| One side | 4 |
| Other side | GND |

\* The module's `SCK` pin can be left unconnected — the PCM5102A generates its
own master clock.

## Photos

![ESP32 + PCM5102A soldered inside the media player](assets/img.jpg)

![Back side of the board](assets/img2.jpg)

![The red kick button on the media player panel](assets/img3.jpg)

![Everything reassembled](assets/img4.jpg)

## Demo

[![Watch the demo](https://img.youtube.com/vi/1VMefrk0MFA/hqdefault.jpg)](https://youtube.com/shorts/1VMefrk0MFA)

## Build & flash

Built with **PlatformIO** and the official **ESP-IDF** framework (no Arduino).

```sh
pio run                # build
pio run -t upload      # flash (set upload_port in platformio.ini first)
pio device monitor     # serial console
```

## How to use

1. Turn on the car — the board powers up with it.
2. On your phone, find **"My WagonR"** under Bluetooth and pair (PIN `1234`).
3. Play music — it streams through the car speakers.
4. The board auto-reconnects to the last paired phone. To switch phones, press
   the red button (right of the hazard-light button) to drop the current
   connection.

> The device name lives in [components/bt_sink/bt_sink.c](components/bt_sink/bt_sink.c)
> (`DEVICE_NAME`) if you want to rename it.

## Notes

- Uses Bluetooth **Classic A2DP**, not BLE — BLE has no high-quality audio
  streaming.
- Auto-negotiates sample rate (16 / 32 / 44.1 / 48 kHz) and outputs 16-bit
  stereo PCM.
- Audio is decoded in software (SBC), so the firmware is built with `-O2`.
