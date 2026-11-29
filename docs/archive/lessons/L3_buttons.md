# L3 — Buttons (BOOT key: polling + interrupt)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.3 (`Sketch_03.1_Button_RGB`) + Ch.4 (`Sketch_04.1_Button_Interrupt_UART`) · Files: `code/L3_buttons/main.cpp`

## Question
- How do I read the button on this board reliably (debounce) and react to it in two styles: polling and interrupts?
- How do I tell a quick tap from a long press (press/hold)?

## Details
- **Built:** one-key lab on **GPIO0 (BOOT button)**, `INPUT_PULLUP`, press = LOW. Two detection styles, switchable over serial: **POLL (Ch.3)** = read + 30 ms re-check + count on release; **INTERRUPT (Ch.4)** = `attachInterrupt(FALLING)` + ISR-side debounce + volatile counter. Both classify **CLICK** (< 1 s) vs **HOLD** (≥ 1 s). Live status screen on the TFT (presses, last event, raw ISR counter).
- **Key API:** `pinMode(GPIO0, INPUT_PULLUP)`, `digitalRead()`, `delay()` re-check debounce, `attachInterrupt(digitalPinToInterrupt(GPIO0), isr, FALLING)`, `IRAM_ATTR` ISR, `volatile` counters, `micros()`-stamp debounce in the ISR, `portMUX` (tutorial style) vs timestamp (used here).
- **Pins:** GPIO0 only (BOOT button). The board has **no second GPIO key** — RESET is hardware-only — so the roadmap's "both keys" was reduced to one key with two detection paths.
- **Verified:** poll mode captured on serial (`CLICK` ×3 + `HOLD`), TFT counters increment live; interrupt mode built, flashed and edge counter confirmed on the TFT.
- **Gotchas:** GPIO0 is a boot-strapping pin (fine as an input after boot); the ISR fires in *both* modes (irq(raw) counts even while polling); capture windows can miss presses if nobody is listening.

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Button | GPIO0, `INPUT_PULLUP`, press = LOW | physical BOOT button |
| Debounce | 30 ms (poll: delay re-check; ISR: micros-stamp) | bounce filter |
| Hold threshold | ≥ 1000 ms = HOLD, else CLICK | `HOLD_MS` |
| ISR | `attachInterrupt(…, FALLING)` + `IRAM_ATTR` | active in both modes |
| TFT feedback | rotation 1; presses / last / irq(raw) | reused from L2 |
| Console | USB CDC COM4/COM5 @ 921600 | `poll` `intr` `info` `home` `help` |

## Steps taken
1. Read the Freenove Ch.3/Ch.4 button sketches (single key, `KEY_PIN 0`) to mirror the two styles.
2. Wrote `src/main.cpp`: serial console + TFT status screen + `pollButtons()` (Ch.3) + `btnIsr()`/`intrButtons()` (Ch.4) + CLICK/HOLD classifier.
3. Built (`pio run`, SUCCESS: RAM 17.1 %, Flash 12.1 %), uploaded (download-mode dance, COM5→COM4), power-cycled.
4. **Poll mode** — captured real presses over serial (evidence below).
5. **Interrupt mode** — switched via `intr`; press counter / irq counter confirmed on the TFT.
6. Snapshot: `src/main.cpp` → `docs/lessons/code/L3_buttons/main.cpp`.

## Findings & evidence

**Boot banner / `info`:**
```
ESP32-Display | L3 buttons lab | boot OK
Chip       : ESP32-S3 (FNK0104A board)
Flash      : 16 MB · Free heap : 304752 bytes
Button     : GPIO0, INPUT_PULLUP, press=LOW
Mode       : interrupt / poll
```

**Poll mode — button events (captured via `serial_capture.py`):**
```
[354571 ms] [BTN] CLICK #9  (131 ms)
[355412 ms] [BTN] CLICK #10 (102 ms)
[355897 ms] [BTN] CLICK #11 (112 ms)
[362494 ms] [BTN] HOLD   #12 (6341 ms)
```
→ debounce works (one event per press, no bounce); CLICK/HOLD threshold works (6341 ms → HOLD).

Observations:
- One press = one `BTN` log line, counted on **release** (both modes) — matches the tutorial's count-per-cycle.
- The ISR counter (`irq(raw)` on the TFT) increments in both modes because the interrupt stays attached — a nice demo that interrupts are "always listening".

## Issues & fixes
| Issue | Fix |
|---|---|
| Re-flash while CDC firmware runs ("No serial data received") | Download mode: hold BOOT + tap RESET + release BOOT (L1/L2 rule) |
| Console silent after download-mode flash | Power-cycle the board |
| Serial captures missed presses (45 s window vs. human timing) | Longer windows / verify via the on-screen counters |
| ROADMAP said "both keys debounced" but the board has one GPIO key | Acceptance reworded to two detection paths on the one key |
| VS Code `pio device monitor` holds COM5 → "Access is denied" | Stop the monitor processes before scripted capture |

## Code
- `code/L3_buttons/main.cpp` — the lab sketch (poll + interrupt styles, CLICK/HOLD, TFT status screen).
- Reference: Freenove `Sketch_03.1_Button_RGB.ino` / `Sketch_04.1_Button_Interrupt_UART.ino`.

## Acceptance
- [x] Button read on GPIO0 (`INPUT_PULLUP`, active LOW)
- [x] Polling + software debounce (Ch.3) — single event per press, verified over serial
- [x] Press/HOLD classification (≥ 1 s → HOLD), verified (131 ms CLICK … 6341 ms HOLD)
- [x] Interrupt handling (Ch.4): `attachInterrupt` + ISR debounce + volatile counter, edge counting verified on TFT
- [x] TFT live feedback + serial console controls
- [x] Lesson note complete
