# L8 — LVGL GUI (screens, labels, timers, input)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.11 (`Sketch_11.1_LVGL`) + Ch.12 (`Sketch_12.1_LVGL_Arduino`) · Files: `code/L8_lvgl/main.cpp`, `lib/lvgl` (vendored LVGL **v8.4.0** with custom `lv_conf.h`)

## Question
- How do I get LVGL v8 drawing onto the ILI9341 through TFT_eSPI, and then build the four fundamentals — **screens, labels, timers and input** — into a tiny interactive UI?
- This board has **no touch**, so how do physical input via LVGL when none of the tutorial's touch drivers apply?

## Details
- **Built:** an LVGL v8.4.0 port (Tutorial Ch.11/12 `my_disp_flush` pattern) on the FNK0104A 2.8" ILI9341 at **320×240 landscape (rotation 1), 16bpp, 320×40 partial draw buffer**. A two-screen UI: **HOME** (title/subtitle labels, 1 s `lv_timer` "runtime: N s" counter, a `NEXT PAGE ->` button) and **ABOUT** (LVGL version label, `HOME` button). The **BOOT button (GPIO0, L3)** is registered as an LVGL `LV_INDEV_TYPE_BUTTON` indev — pressing it "taps" the focused button and switches screens; the WS2812 (L4) mirrors the active screen (green HOME / blue ABOUT).
- **Key API:** `lv_init`, `lv_disp_draw_buf_init`, `lv_disp_drv_init/register` (`hor_res/ver_res/flush_cb`), `my_disp_flush` via `tft.setAddrWindow + pushColors`, `lv_indev_drv_init/register` (`type = LV_INDEV_TYPE_BUTTON`, `read_cb`), `lv_indev_set_button_points`, `lv_group_create/add_obj/focus_obj`, `lv_scr_load`, `lv_label_create/set_text`, `lv_btn_create`, `lv_timer_create`, `lv_obj_set_style_*`.
- **Verified:** build RAM 47.7 % / flash 19.3 % (645 KB); boot info reports LVGL v8.4.0 16bpp 320×240; the 1 s timer counter logged 61 s → 74 s across a 13 s wall gap (accurate); every BOOT press logged `BOOT pressed → BOOT released → button clicked ... switching to ABOUT/HOME` and **the user confirmed the screen switched and the LED went blue (ABOUT)/green (HOME)**.
- **Gotchas:** (1) Freenove's `lv_conf_template.h` ships with line 15 **`#if 0`** — the whole config is disabled until you flip it to 1. (2) LVGL has an *automatic* include trap: because a leftover `src/lv_conf.h` exists, `__has_include("lv_conf.h")` in `lv_conf_internal.h` defines `LV_CONF_INCLUDE_SIMPLE` and silently uses **that** file instead of the real one at the library root → delete the leftover. (3) A BUTTON indev doesn't "press the focused object": `indev_button_proc` treats each `btn_points[]` entry as a **screen coordinate** it taps (pointer-search style) — point it at the focused button's centre (`focusForIndev()`). (4) `lv_timer_create` needs 3 args (`period`, `user_data`). (5) `lv_conf_internal` needs `LV_TICK_CUSTOM 1` with the template's `millis()` expression for automatic ticks (no manual `lv_tick_inc`).

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Display | ILI9341, 320×240 @ rotation 1, 16bpp | TFT_eSPI `setAddrWindow`+`pushColors` |
| LVGL draw buffer | 320×40 px (25.6 KB static) | partial flush, `LV_COLOR_16_SWAP 0` |
| Input | BOOT button GPIO0, `LV_INDEV_TYPE_BUTTON` | point = focused button centre |
| Group/focus | one `lv_group` (default) | BOOT "clicks" the focused widget |
| Timer | `lv_timer_create(…, 1000, NULL)` + `LV_TICK_CUSTOM` | runtime counter label |
| WS2812 | GPIO42, green=HOME / blue=ABOUT | screen mirror (L4 reuse) |
| Console | USB CDC COM4/COM5 @ 921600 | `home about tick info help` |

## Steps taken
1. Vendored `lib/lvgl` from `Freenove_ESP32_S3_Display-main/Libraries/FNK0104AB/lvgl_v8.4.0.zip`; pruned `examples/`, `demos/`, `docs/`, `tests/`, `env_support/` and the **pre-copied `src/examples` + `src/demos`** (asset arrays/guarded code we don't need).
2. Made `lv_conf.h` from the template: flipped `#if 0` → `#if 1` (content was disabled!), `LV_USE_LOG 1`, `LV_TICK_CUSTOM 1` (auto tick via `millis()`), Montserrat 20/28, deleted the stray `src/lv_conf.h` that hijacks the include.
3. Wrote `src/main.cpp`: display-driver glue, one-group focus model, two screens, 1 s timer, button indev.
4. Built → first round of fixes (font not declared = the conf include trap; `lv_timer_create` arity) → flashed.
5. Screen/render verified, serial `about`/`home` switches verified, BUT the physical BOOT did nothing → read `lv_indev.c`: BUTTON indev taps `btn_points[]` **coordinates** → added `focusForIndev()` (point = focused button centre) + GPIO-edge logging.
6. Re-flashed: BOOT now switches screens, LED blue/green user-confirmed; full press→click→switch sequences captured on serial.
7. Snapshot: `src/main.cpp` → `docs/lessons/code/L8_lvgl/main.cpp`.

## Findings & evidence

**Boot / GL info** (`info`):
```
ESP32-Display | L8 LVGL GUI lab | boot OK
Free heap  : 203856 bytes
LVGL       : v8.4.0, 16bpp, 320x240, draw buf 320x40
Input      : BOOT button (GPIO0) as LV_INDEV_TYPE_BUTTON
```

**lv_timer is accurate** (two reads ~13 s apart):
```
[ 62789 ms] [CMD-IN] tick     →  runtime: 61 s
[ 76016 ms] [CMD-IN] tick     →  runtime: 74 s   (13 s wall gap = +13 s)
```

**BOOT button → LVGL click → screen switch** (captured while the user pressed):
```
[  9849 ms] [LV-IN] BOOT pressed (GPIO0)
[ 10039 ms] [LV-IN] BOOT released
[ 10039 ms] [LV] button clicked: HOME -> switching back
[ 10514 ms] [LV-IN] BOOT pressed (GPIO0)
[ 10684 ms] [LV-IN] BOOT released
[ 10685 ms] [LV] button clicked: NEXT PAGE -> switching to ABOUT
[ 10857 ms] [LV-IN] BOOT pressed (GPIO0)
[ 10985 ms] [LV-IN] BOOT released
[ 10986 ms] [LV] button clicked: HOME -> switching back
... (9 press/click cycles, all correct)
```

**user-confirmed:** screen visibly switched HOME→ABOUT→HOME and the WS2812 went green (HOME) / blue (ABOUT).

Observations:
- With `LV_TICK_CUSTOM 1` + `LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())`, timers tick with zero extra code.
- LVGL works fine on the FNK0104A *without* any touch driver — a button indev replaces the touchpad read callback.

## Issues & fixes
| Issue | Fix |
|---|---|
| **`lv_font_montserrat_28` "not declared" (and 20 missing after cleanup)** | Root cause double: Freenove's template has `#if 0` (whole config disabled) **and** a leftover `src/lv_conf.h` wins the include via `__has_include`/`LV_CONF_INCLUDE_SIMPLE`. → `#if 1` + delete `src/lv_conf.h` |
| **`lv_timer_create` compile error** | v8 signature needs 3 args: `lv_timer_create(cb, period, user_data)` → pass `NULL` |
| **BOOT press did nothing** (screen stayed HOME, LED green) | BUTTON indev taps `btn_points[]` coordinates, not group focus — initial point `{0,0}` hit empty background. `focusForIndev()` moves the point to the focused button's centre on every screen switch |
| **Silent flash / console after download-mode flash** | Standard L1 routine: power-cycle + COM re-detect |
| **Big/edge foreign dirs (examples/demos/docs/tests/env_support)** | Pruned from the vendored copy; also removed the pre-copied `src/examples` + `src/demos` |

## Code
- `code/L8_lvgl/main.cpp` — the lab sketch (two LVGL screens, 1 s timer, BOOT-button indev).
- `lib/lvgl` — vendored LVGL v8.4.0 (pruned) + our `lv_conf.h`.
- Reuses `lib/TFT_eSPI` (L2), the BOOT button (L3) and `lib/Freenove_WS2812_Lib_for_ESP32` (L4).

## Acceptance
- [x] LVGL screen renders on the ILI9341 (320×240 16bpp via TFT_eSPI flush) — UI visible
- [x] Screens: HOME ⇄ ABOUT switchable (serial `about`/`home` + BOOT button)
- [x] Labels: title, subtitle, hint, version labels drawn
- [x] Timers: 1 s `lv_timer` counter verified (61 s → 74 s over a 13 s gap)
- [x] Input: BOOT button as `LV_INDEV_TYPE_BUTTON` clicks the focused widget — 9/9 press→click→switch cycles captured + user-confirmed
- [x] Lesson note complete