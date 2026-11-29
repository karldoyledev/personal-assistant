# L4 — RGB LED (WS2812 status indicator)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.2 (`Sketch_02.1_LedPixel`) · Files: `code/L4_rgb_led/main.cpp`

## Question
- How do I drive the onboard WS2812 LED (pin, library, GRB order)?
- How do I map LED colours to *meanings* (assistant state indicator)?

## Details
- **Built:** assistant-style state machine → LED colour: **IDLE=green, LISTEN=blue, THINK=amber, SPEAK=red, OFF=off**. States are set over serial (`idle/listen/think/speak/off`), auto-cycled (`cycle`, 1 s), or advanced with the **BOOT button** (L3 integration). TFT shows the current state + colour swatch.
- **Key API:** `Freenove_ESP32_WS2812(n, pin, ch, TYPE_GRB)` → `begin()`, `setBrightness(n)`, `setLedColorData(i, r, g, b)`, `show()`. RMT peripheral drives the LED.
- **Pins:** GPIO42 (1 x WS2812, GRB, RMT channel 0).
- **Verified:** all five state→colour transitions logged over serial and confirmed visually on the LED; BOOT button advances states; cycle mode walks the sequence.
- **Gotchas:** the `TYPE_GRB` flag makes the library handle byte order — you still pass plain RGB; keep brightness modest (20) — the WS2812 is bright.

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| WS2812 data | GPIO42, 1 LED, `TYPE_GRB`, RMT channel 0 | `Freenove_WS2812_Lib_for_ESP32` |
| State colours | IDLE green · LISTEN blue · THINK amber · SPEAK red · OFF black | mapping in `stateRGB` |
| Button | GPIO0 (BOOT, INPUT_PULLUP, press=LOW) | advances state (from L3) |
| TFT | rotation 1; state label + colour swatch | from L2 |
| Console | USB CDC COM4/COM5 @ 921600 | `idle listen think speak off cycle stop info home help` |

## Steps taken
1. Vendored `Freenove_WS2812_Lib_for_ESP32` into `lib/` (from `Freenove_ESP32_S3_Display-main/Libraries/FNK0104AB/`).
2. Wrote `src/main.cpp`: state enum + colour table, `setState()` (LED + TFT + log), BOOT-button advance, `cycle` timer, serial console.
3. Built (`pio run`, SUCCESS: RAM 24.4 %, Flash 12.1 % — RMT driver adds ~24 KB), uploaded (download-mode dance), power-cycled.
4. Drove each state over serial and captured logs; user visually confirmed every colour.
5. Snapshot: `src/main.cpp` → `docs/lessons/code/L4_rgb_led/main.cpp`.

## Findings & evidence

**State transitions (captured via `serial_capture.py --send <state>`):**
```
[51185 ms] [LED] state = IDLE (cmd)
[53356 ms] [LED] state = LISTEN (cmd)
[55523 ms] [LED] state = THINK (cmd)
[57675 ms] [LED] state = SPEAK (cmd)
[59826 ms] [LED] state = OFF (cmd)

[68099 ms] [CMD-IN] cycle
[68099 ms] [TRACE] cycle ON
[69099 ms] [LED] state = IDLE (button/cycle)     ← auto-advance 1 s
```

**Boot banner / `info`:**
```
ESP32-Display | L4 RGB LED lab | boot OK
Free heap  : 304752 bytes
LED        : WS2812 x1 on GPIO42 (TYPE_GRB, RMT ch0)
```

Observations:
- One `setLedColorData(i, r, g, b)` + `show()` = one LED update; colours matched the mapping on hardware (user confirmed).
- The BOOT button press → state advance worked without extra wiring — reuses the L3 debounced poll.
- `TYPE_GRB` means the library slots the green byte first — we still call it with `(r, g, b)`.

## Issues & fixes
| Issue | Fix |
|---|---|
| Re-flash while CDC firmware runs ("No serial data received") | Download mode: hold BOOT + tap RESET + release BOOT |
| Console silent after download-mode flash | Power-cycle the board |
| `drawStatus` used before it was defined → compile error | Forward-declared `void drawStatus();` |
| RAM jumped to 24.4 % after adding the WS2812 lib | Expected — RMT driver; still ~75 % free |
| VS Code `pio device monitor` holds COM5 → "Access is denied" | Stop the monitor processes before scripted capture |

## Code
- `code/L4_rgb_led/main.cpp` — the lab sketch (state→colour machine, button advance, cycle, TFT status).
- Vendored lib: `lib/Freenove_WS2812_Lib_for_ESP32` (Freenove v2.0.1).

## Acceptance
- [x] WS2812 driven on GPIO42 via Freenove lib (begin/brightness/setLedColorData/show)
- [x] Colours mapped to meanings: IDLE green · LISTEN blue · THINK amber · SPEAK red · OFF
- [x] All five states verified visually on the LED + logged over serial
- [x] BOOT button advances the state (L3 integration reused)
- [x] Cycle mode auto-walks the sequence
- [x] TFT shows state + colour
- [x] Lesson note complete