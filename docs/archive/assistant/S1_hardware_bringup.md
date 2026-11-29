# S1 — Hardware bring-up (assistant skeleton)

## Goal
Assemble the L2/L3/L4/L5/L8/L9 building blocks into the **assistant firmware
skeleton** in `src/main.cpp`: all hardware boots, the idle UI shows an uptime
clock + day + battery gauge + state line + transcript placeholder, the L4
state machine (IDLE/LISTEN/THINK/SPEAK) drives the WS2812 colour and the
status line, and BOOT works as the push-to-talk stub. **No network yet — that
is S3.**

## Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3 skeleton (S1)"]
        BTN["BOOT button"] --> PTT["push-to-talk poll (L3)"]
        PTT --> ST["state machine (L4)"]
        ST --> LED["WS2812 (L4)"]
        ST --> UI["LVGL UI (L8/L9)"]
        BAT["battery ADC (L9)"] --> UI
        UI --> SCR["clock + day + batt + state + transcript"]
        ST -->|"stubs (S2/S3/S6)"| FUT["record / send / play"]
    end
```

## Sequence diagram (primary flow — push-to-talk stub)

```mermaid
sequenceDiagram
    participant U as User
    participant B as Board
    U->>B: hold BOOT
    B->>B: IDLE -> LISTEN (LED blue)
    B->>B: record stub: "hold BOOT to talk"
    U->>B: release BOOT
    B->>B: LISTEN -> THINK (LED amber)
    Note over B: 1.5 s stub timer (simulated API send)
    B->>B: THINK -> SPEAK (LED red, stub reply text)
    Note over B: 2.5 s stub timer (simulated playback)
    B->>B: SPEAK -> IDLE (LED green)
```

## Interface map / state machine

### State machine

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> LISTEN : BOOT press
    LISTEN --> THINK : BOOT release
    THINK --> SPEAK : 1.5 s stub timer
    SPEAK --> IDLE : 2.5 s stub timer
    THINK --> IDLE : BOOT press (cancel)
    SPEAK --> IDLE : BOOT press (cancel)
```

### Interface map

| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| BOOT button | GPIO0, INPUT_PULLUP, press = LOW | poll + 30 ms debounce (L3) |
| WS2812 | GPIO42, 1 LED, GRB, RMT ch0 | state colours (L4) |
| Battery ADC | GPIO9, Vbatt/2 → ADC-mV ×2 | linear 3.0–4.2 V → % (L9) |
| TFT | ILI9341, 320×240, rotation 1 | LVGL flush driver (L8/L9) |
| Clock | uptime HH:MM:SS + day | NTP arrives with S3/WiFi |
| Transcript | last 3 lines, ring buffer | becomes the S4 chat area |

## Design decisions
- **Modular + host-tested** (dev rule §1.6) — reusable logic lives in pure,
  Arduino-free modules under `src/` (`battery`, `state_machine`, `transcript`,
  `button`, `cli`); `src/main.cpp` is a thin glue layer (hardware init +
  wiring). Each module has a Unity suite under `test/<module>/`, run with
  `pio test -e native`.
- **BOOT = push-to-talk**, not an LVGL indev — the S1 screen has no focusable
  widgets and hold/release semantics are the MVP input model. The L8 BOOT
  indev returns in S4 for transcript scrolling.
- **Uptime clock** until S3 adds WiFi + NTP (the FNK0104A has no RTC).
- **L4 LED colour map reused verbatim** (IDLE green, LISTEN blue, THINK amber,
  SPEAK red).
- **`LV_FONT_MONTSERRAT_48` enabled** in `lib/lvgl/lv_conf.h` for the big
  clock digits (was 0; the font `.c` files' `#ifndef` fallback does not
  trigger because `lv_conf.h` defines the macro to 0).
- **Stub timers** (THINK 1.5 s, SPEAK 2.5 s) simulate the future API
  round-trip; S2 replaces the record stub, S3 the send stub, S6 the real API.

## Build evidence
- `pio run` → **SUCCESS** (espressif32 8.0.0 · Arduino core 3.3.12).
- RAM **48.0%** (157,272 / 327,680 B) · Flash **21.2%** (710,132 / 3,342,336 B).
- Host unit tests: `pio test -e native` → **23/23 PASS** (5 suites:
  battery, state_machine, transcript, button, cli). The button suite caught
  and fixed a debounce timing bug in `src/button.cpp`.
- `firmware.bin` **717,520 B** produced.
- On-hardware verification **done 2026-11-23** (download-mode flash → upload
  OK; power-cycle revived the USB console; serial captured via
  `tools/serial_capture.py`):
  - full PTT cycle logged: `[LED] state = LISTEN (PTT press)` →
    `THINK (PTT release)` → `SPEAK (stub reply ready)` → `IDLE (stub playback
    done)` with the 1.5 s / 2.5 s stub timings and `[TXT]` transcript lines.
  - `info` → boot banner OK (Free heap 202,264 B · Free PSRAM 8,385,972 B).
  - `batt` → `ADC 2395 | V = 4.120 V (x2) | battery 93 %` (matches the known
    battery from L9).
  - `state` → `IDLE`.

## Issues & fixes
- **`pio` not on PATH** in this shell → used the full path
  `C:\Users\karle\.platformio\penv\Scripts\pio.exe`.
- **PowerShell `2>&1` exit-code artifact** (build succeeded but wrapper
  reported 1) → re-ran without the redirect; `$LASTEXITCODE` = 0.
- **`lv_font_montserrat_48` would not link** (lv_conf.h set it to 0) →
  audited `lv_conf.h` font block and enabled `LV_FONT_MONTSERRAT_48 1`.

## Acceptance
- [x] Builds clean (`pio run`, RAM 48.0% / Flash 21.2%)
- [x] Boots to a live uptime-clock + battery screen *(device running; visuals on the TFT)*
- [x] Battery %/V sane (4.120 V / 93 % via serial)
- [x] BOOT hold/release cycles IDLE→LISTEN→THINK→SPEAK→IDLE with correct LED colours *(serial-logged)*
- [x] Serial logs each state transition (`[LED]` / `[TXT]`)
- [x] Devlog follows the Track B template (Mermaid diagrams)

## Next
- **S2 — Audio I/O module**: replace the record/play stubs with real I2S
  WAV record (L6) and playback (L5). See [`README.md`](README.md) stage index.

