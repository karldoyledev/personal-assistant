# Tech Context — stack, setup, constraints

> **Purpose:** tech stack, setup, dependencies, constraints. Rarely changes.
> Canonical detail: [`docs/FOUNDATION.md`](../docs/FOUNDATION.md) ("Hardware map", "Tooling reference").

## Stack
- **PlatformIO** + `espressif32` platform + **Arduino** framework (C++).
- **Host unit tests:** Unity, one suite per module → `pio test -e native` (g++). Sanitizer env `native_san` (llvm-mingw clang, ASan+UBSan).

## Key setup / config
- `build_flags = -DARDUINO_USB_CDC_ON_BOOT=1` (Serial over USB).
- Versioning wired as PlatformIO pre/post scripts: `tools/version_gate.py` (auto-increment build number) + `tools/pio_after_upload.py` (auto smoke test after upload).

## Hardware (FNK0104A, 2.8" no-touch)
| Peripheral | Pin(s) |
|---|---|
| TFT ILI9341 | SCLK 12, MOSI 11, MISO 13, CS 10, DC 46, BL 45 |
| RGB LED (WS2812) | 42 |
| Button (BOOT) | 0 (INPUT_PULLUP, press=LOW) |
| Battery ADC | 9 |
| Audio I2S (ES8311) | MCK 4, BCK 5, DIN 6, DOUT 8, WS 7; I2C SDA 16 / SCL 15 |

## Dependencies & tools
- Vendored libs in `lib/`: **LVGL v8.4.0** (pruned, custom `lv_conf.h`), **TFT_eSPI** (Freenove fork), **Freenove_WS2812_Lib**, **ESP32-audioI2S**.
- Cloud: OpenAI-compatible STT/LLM/TTS — **Groq** (STT+LLM+TTS free) primary; **Gemini**/**OpenRouter** options. Keys in git-ignored `src/secrets.h`.
- Tooling: `tools/echo_server.py` (LAN pipeline server), `tools/serial_relay.py` (shared console), `smoke_test.ps1`/`flash_smoke.ps1` (live test), `test_native_san.ps1` (gate).

## Constraints
- **320 KB SRAM, 8 MB PSRAM** — big reply/WAV buffers in PSRAM; worker stack in internal DRAM.
- Very limited free heap (~103 KB boot) → persistent worker task instead of per-job stacks.
- No touch screen → BOOT button driven UI; USB-only power (battery display-only).