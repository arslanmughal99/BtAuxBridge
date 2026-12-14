# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

An ESP32 **Bluetooth Classic A2DP sink** that is soldered inside a car's factory
media player, turning an old stereo into a Bluetooth receiver. A phone pairs and
streams audio; the ESP32 decodes SBC and pushes PCM to a **PCM5102A DAC**, whose
analog output feeds the media player's input. Built with **PlatformIO + ESP-IDF
4.4.2**, no Arduino.

## Commands

```sh
pio run                # build
pio run -t upload      # build + flash (set upload_port in platformio.ini)
pio device monitor     # serial console
```

There is no test suite, linter, or CI. "Correct" is verified by flashing and
listening.

## Build environment — read before building

These are the non-obvious things that break the build:

- **The project path must have no spaces.** ESP-IDF aborts with "Detected a
  whitespace character in project paths". Do not rename the folder to something
  with spaces.
- **The IDF component manager is disabled via an env var set in SCons**, not
  CMake. `scripts/disable_component_manager.py` sets
  `os.environ["IDF_COMPONENT_MANAGER"]="0"` and is wired as
  `extra_scripts = pre:...` in `platformio.ini`. Do not "fix" this by moving it
  into `CMakeLists.txt` — the CMake configure is a subprocess that inherits the
  SCons env, and the CMake-based approaches do not reach `project.cmake` in
  time. This project has zero managed (remote) components.
- **PlatformIO Core is the standalone install at `~/.platformio/penv/bin/pio`**
  (pip-managed, on PATH via `~/.zshrc`), not Homebrew. The brew-managed core was
  removed because its venv could not `pip install` ESP-IDF's Python deps.
- `board = esp32dev` (generic ESP32 / WROOM-32), 4 MB flash, single large app
  partition (~1.5 MB app, no OTA). PSRAM is intentionally left off.
- The audio output backend is chosen **at compile time** in `platformio.ini`
  `build_flags`: external I2S PCM5102A is the default; defining
  `AUDIO_OUT_INTERNAL_DAC=1` switches to the ESP32's internal 8-bit DAC
  (bench-testing only).

## Architecture

Data flow, end to end:

```
A2DP data callback → ring buffer → audio task → audio_out driver → I2S → DAC
```

- `src/main.c` — entry point. Does a one-time **software reset** (the BT radio
  can power up dead on a cold start; the warm boot's `ESP_RST_SW` reset reason is
  treated as the real start), then NVS init, then `bt_sink_init()`.
- `components/bt_sink/` — the whole Bluetooth Classic stack (Bluedroid) as an
  A2DP sink: pairing (SSP + fixed PIN `1234`), discoverability, auto-reconnect
  to the last-paired device (BDA stored in NVS), and the "kick" button that
  disconnects the current phone. Decoded PCM is fed into a ring buffer consumed
  by the audio task. Device name is the `DEVICE_NAME` macro in `bt_sink.c`
  (`"My WagonR"`).
- `components/audio_out/` — a small backend abstraction (`init` / `set_rate` /
  `write` / `stop`). `audio_out_get()` returns the compile-time-selected driver;
  all calls happen on the audio task, never a BT callback, so blocking writes
  are fine.
- `components/board_pins/` — the pin map: I2S BCK=26, WS=25, DOUT=22; internal
  DAC CH1=25, CH2=26; kick button GPIO4 (active low, internal pull-up).

## Non-obvious gotchas

- **A2DP event order is `CONNECTING → AUDIO_CFG → CONNECTED`.** The I2S driver
  must be installed on `CONNECTING` (the `AUDIO_CFG` event only calls
  `set_rate`, and it arrives before `CONNECTED`).
- **PCM5102A expects Philips I2S** (`I2S_COMM_FORMAT_STAND_I2S`), not
  left-justified (`STAND_MSB`). The internal-DAC backend is the one that uses
  `STAND_MSB`.
- **IDF 4.4 has no `i2s_std` driver** (that's IDF 5+); both audio backends use
  the legacy `driver/i2s.h` API.
- In IDF 4.4 the A2DP **source** role and the AVRCP controller are bundled and
  cannot be disabled separately; BLE, SPP, HFP, and HID are disabled in
  `sdkconfig.defaults`. Don't try to trim the BT config further than that.
- Some source comments and `sdkconfig.defaults` still say "WROVER" / "WROVER-IB";
  the actual hardware is a **WROOM devkit** (`esp32dev` target, no PSRAM). Treat
  those comments as stale.
