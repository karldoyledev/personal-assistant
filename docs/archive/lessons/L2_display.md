# L2 — Display fundamentals (ILI9341 TFT)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.10.1 · Files: `code/L2_display/main.cpp`, `lib/TFT_eSPI` (Freenove fork), `lib/TFT_eSPI_Setups/FNK0104AB_2.8_240x320_ILI9341.h`

## Question
- How do I initialise and drive the 2.8" ILI9341 TFT over SPI (pins, backlight, rotation)?
- What can TFT_eSPI draw — fills, shapes, text, fonts — and how do I switch fonts and orientation?
- How do I trigger/lab each feature repeatably from the PC?

## Details
- **Built:** TFT_eSPI driving the 2.8" ILI9341 (240x320) over HSPI @ 40 MHz — demos for fills, shapes, text, fonts and rotation, each triggerable from the serial console.
- **Key API:** `tft.init()` (also turns on backlight GPIO45), `setRotation(0..3)`, `fillScreen` / `fillRect` / `drawRect`, `fillRoundRect`, `fillCircle` / `drawCircle`, `fillTriangle` / `drawTriangle`, `drawLine` / `drawPixel`, `drawString(text,x,y,font)`, `setTextFont`, `setTextDatum`, `setFreeFont`.
- **Pins:** SCLK 12 · MOSI 11 · MISO 13 · CS 10 · DC 46 · RST -1 (board reset) · BL 45 (HIGH = on).
- **Verified:** every demo ran on hardware with serial-log evidence; user visually confirmed colours, shapes, text/fonts and rotations 0–3.
- **Gotchas:** fonts 7/8 contain digits/`:-.` only (clock-style); `setRotation()` swaps logical W/H (240x320 ⇄ 320x240).

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| TFT SPI (HSPI) | SCLK 12, MOSI 11, MISO 13 | hardware SPI; `USE_HSPI_PORT` in setup |
| TFT control | CS 10, DC 46, RST -1 | RST tied to board reset |
| Backlight | GPIO45, HIGH = on | handled by `tft.init()` |
| SPI clock | 40 MHz | `SPI_FREQUENCY 40000000` |
| Panel | ILI9341 240x320; BGR colour order; `TFT_INVERSION_ON` | `ILI9341_2_DRIVER` |
| Rotation | 0–3 → 240x320 / 320x240 | `setRotation()`; demos use rotation 1 |
| Fonts | built-in 1/2/4 (+6/7/8) and FreeFonts via `LOAD_GFXFF` | font 6/7/8 are digits/`:-.` only |
| Console | USB CDC COM4/COM5 @ 921600 | commands: `info flash shapes text fonts rotate home auto help` |

## Steps taken
1. Re-used the L1 USB-CDC console + line parser; added `TFT_eSPI tft` (final sketch at `code/L2_display/main.cpp`).
2. Wrote one demo per L2 topic: `demoFlash` (fills), `demoShapes` (rect/roundRect/circle/triangle/line/pixel), `demoText` (fonts 1/2/4 + `MC_DATUM`), `demoFonts` (FreeSans 9/18pt + font7 7-seg 48px + font8 75px digits), `demoRotate` (rotations 0–3 with size labels + corner marker), `demoHome` (idle screen). `demoAuto` chains them.
3. Build: `pio run` — SUCCESS (RAM 16.9 %, Flash 12.5 %).
4. Upload: needed the L1 **download-mode dance** (hold BOOT + tap RESET + release BOOT); port drifted COM5 → COM4 → COM5 across resets.
5. After flashing from download mode the console was silent → **power-cycle** revived it.
6. Triggered every demo from the PC with `tools/serial_capture.py --send <cmd>` and captured the logs below.
7. **Visual check on hardware:** user confirmed colour flash, shapes, text/fonts and rotations 0–3 all render correctly.

## Findings & evidence

**Boot banner / `info`** (captured):
```
[142995 ms] [CMD-IN] info
==============================
ESP32-Display | L2 display lab | boot OK
Chip       : ESP32-S3 (FNK0104A board)
CPU clock  : 240 MHz
Flash      : 16 MB
Free heap  : 306164 bytes
TFT size   : 320 x 240 @ rotation 1
Boot time  : 142.996 s
==============================
```

**Per-demo logs** (captured via `serial_capture.py --send <cmd>`):
```
[179789 ms] [CMD-IN] flash
[179789 ms] [DEMO] flash: red -> green -> blue -> black -> white
[181954 ms] [DEMO] flash done                     (5 × 400 ms ✓)

[67958 ms]  [CMD-IN] shapes
[67959 ms]  [DEMO] shapes: rects / roundrects / circles / triangles / lines / pixels
[68007 ms]  [DEMO] shapes done

[205622 ms] [CMD-IN] text
[205622 ms] [DEMO] text: fonts 1/2/4 + centre datum
[205662 ms] [DEMO] text done

[53355 ms]  [CMD-IN] fonts
[53355 ms]  [DEMO] fonts: FreeSans 9/18pt, 7-seg 48px, digits 75px
[56449 ms]  [DEMO] fonts done                     (two pages × 1.5 s ✓)

[214309 ms] [CMD-IN] rotate
[214309 ms] [DEMO] rotate: rotations 0..3
[219250 ms] [DEMO] rotate done                    (4 × 1.2 s ✓)
```

**`auto`** (full chain) — every step logged: `flash → shapes → text → fonts → home`, complete in ~5.4 s.

Observations:
- `tft.init()` alone turns on the backlight (GPIO45 HIGH) — no manual `digitalWrite` needed.
- `setRotation()` swaps logical width/height (240x320 ⇄ 320x240) as expected.
- FreeFonts link cleanly under `LOAD_GFXFF` (referenced as `extern const GFXfont …` inside `demoFonts`).
- Fonts 7/8 only contain digits + `:-.` — they are for clock/number-style output, not words.

## Issues & fixes
| Issue | Fix |
|---|---|
| **Can't re-flash while CDC-console firmware runs** ("No serial data received") | Enter download mode manually: hold `BOOT` + tap `RESET` + release `BOOT`, then upload (from L1) |
| After download-mode flash the console was silent | **Power-cycle** (unplug/replug USB) |
| `src/main copy.cpp` (stale L1 backup) in `src/` → duplicate symbol link errors; VS Code re-saved the open buffer for it even after it was moved out | PlatformIO compiles all `src/*.cpp`. The L1 code was renamed into `code/L1_serial/main.cpp` and lesson code now lives in `docs/lessons/code/` (`code/README.md`), so `src/` holds only the active firmware |
| `TFT_eSPI::getDriver()` missing in vendored lib (v2.5.43) | Dropped the call; log `width x height @ rotation` instead |
| VS Code `pio device monitor` holds COM5 → `serial_capture.py` gets "Access is denied" | Close the monitor tab (or stop the `device monitor` python process) before scripted capture |

## Code
- `code/L2_display/main.cpp` — the lab sketch (boot showcase + serial-command demos: `flash`, `shapes`, `text`, `fonts`, `rotate`, `home`, `auto`). `src/main.cpp` is the live copy currently flashed.
- `lib/TFT_eSPI` + `lib/TFT_eSPI_Setups/FNK0104AB_2.8_240x320_ILI9341.h` — Freenove fork + board pin/driver setup (BGR, inversion on, HSPI 40 MHz, BL=45).
- `tools/serial_capture.py` — used to trigger demos and capture logs.

## Acceptance
- [x] TFT initialises, backlight on, colour flash re-verified (red→green→blue→black→white)
- [x] Rotation cycles 0–3 with correct 240x320 / 320x240 dimensions
- [x] Fills + shapes demo (rect, roundRect, circle, triangle, line, pixel) verified on screen
- [x] Text demo (fonts 1/2/4 + centred datum) verified on screen
- [x] Fonts demo (FreeSans 9/18pt + 7-seg 48px + 75px digits) verified on screen
- [x] Every demo triggerable from PC over serial, logs captured as evidence
- [x] User visual confirmation: all demos correct
- [x] Lesson note complete

