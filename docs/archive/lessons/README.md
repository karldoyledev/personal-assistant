# Learning journal (Track A)

One note per lab — a **code-first journal** (no architecture/sequence diagrams; those are for
Track B assistant devlogs, see [`../assistant/README.md`](../assistant/README.md)). Template:

```markdown
# Lx — <topic>

## Question
What are we trying to learn?

## Details
Short bullets about the lesson — no big diagrams:
- **Built:** what we made / the mini-system for this lab
- **Key API / config:** the main functions or settings used
- **Verified:** what we proved on hardware (with evidence in Findings)
- **Gotchas:** the traps we hit

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
|  |  |  |

## Steps taken
- what we did (commands, code, wiring)

## Findings
- what actually happened / what we now understand
- include captured serial output / build evidence here

## Code
- link to the sketch/source used (or inline snippet) — code lives in `code/Lx_<topic>/main.cpp`

## Issues & fixes
-  |

## Acceptance
- [ ] acceptance criterion 1
- [ ] acceptance criterion 2
- [ ] lesson note complete
```

Current status of lab notes:

> **Code layout:** each lab's sketch lives in `docs/lessons/code/Lx_<topic>/main.cpp` (see [`code/README.md`](code/README.md)); `src/main.cpp` is the currently-flashed firmware.

- L1 Serial — ✅ done & approved ([L1_serial.md](L1_serial.md)) · code: [`code/L1_serial/main.cpp`](code/L1_serial/main.cpp)
- L2 Display — ✅ done & approved ([L2_display.md](L2_display.md)) · code: [`code/L2_display/main.cpp`](code/L2_display/main.cpp)
- L3 Buttons — ✅ done & approved ([L3_buttons.md](L3_buttons.md)) · code: [`code/L3_buttons/main.cpp`](code/L3_buttons/main.cpp)
- L4 RGB LED — ✅ done & approved ([L4_rgb_led.md](L4_rgb_led.md)) · code: [`code/L4_rgb_led/main.cpp`](code/L4_rgb_led/main.cpp)
- L5 Audio out — ✅ done & approved ([L5_audio_out.md](L5_audio_out.md)) · code: [`code/L5_audio_out/main.cpp`](code/L5_audio_out/main.cpp)
- L6 Audio in — ✅ done & approved ([L6_audio_in.md](L6_audio_in.md)) · code: [`code/L6_audio_in/main.cpp`](code/L6_audio_in/main.cpp)
- L7 Networking — ✅ done & approved ([L7_networking.md](L7_networking.md)) · code: [`code/L7_networking/main.cpp`](code/L7_networking/main.cpp)
- L8 LVGL — ✅ done & approved ([L8_lvgl.md](L8_lvgl.md)) · code: [`code/L8_lvgl/main.cpp`](code/L8_lvgl/main.cpp)
- L9 Battery — ✅ done & approved ([L9_battery.md](L9_battery.md)) · code: [`code/L9_battery/main.cpp`](code/L9_battery/main.cpp)
- L10 SD / BLE (optional) — ⬜ not started