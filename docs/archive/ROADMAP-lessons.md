# ROADMAP-lessons — Track A: learning labs

> **ARCHIVED (2026-11-28)** — Phase-1 record, not the active plan. Active roadmap: [`ROADMAP-phase2.md`](../ROADMAP-phase2.md).
> **Purpose — learn each building block in a safe, tiny lab.** This is the roadmap for **Track A**:
> the learning labs (L1–L10) that teach one thing at a time (serial, display, buttons, RGB, audio,
> networking, LVGL, battery). Labs **never touch assistant code** — they build the knowledge the
> assistant build (`ROADMAP-MVP.md`) reuses. When a lab passes its acceptance criteria **and** its
> lesson note is written, it is done.
>
> Current state → [`STATUS.md`](../STATUS.md) · history → [`CHANGELOG.md`](../CHANGELOG.md) · shared
> project rules/hardware/tooling → [`FOUNDATION.md`](../FOUNDATION.md) · the assistant build →
> [`ROADMAP-MVP.md`](ROADMAP-MVP.md).

---

## ✅ Status

- **Core labs L1–L9 done & approved.** **L10 (SD / BLE) is optional** — not started.

---

## Tutorial relevance (from Tutorial_No_Touch)

The labs map to the Freenove tutorial chapters:

| Priority | Chapters |
|---|---|
| Essential | 1 Serial · 3/4 Button · 7.1+7.2 Audio (out+in) · 9 WiFi · 10 TFT · 11/12 LVGL |
| Useful | 2 RGB · 5 Battery · 10.2 JPEG/DMA |
| Optional | 6 SD · 8 BLE |
| Skip | Tutorial_With_Touch (touch not present on FNK0104A) |

---

## Track A — learning labs

| Lab | Topic | Tutorial | Objective | Acceptance | Status |
|---|---|---|---|---|---|
| L1 | Serial & debugging | Ch.1 | print/log patterns, serial in PlatformIO | serial monitor logs; lesson note written | ✅ done & approved ([L1_serial.md](lessons/L1_serial.md)) |
| L2 | Display fundamentals | Ch.10.1 | init, rotation, fills, shapes, text, fonts | colour flash + text/shapes/fonts/rotation demos on TFT | ✅ done & approved ([L2_display.md](lessons/L2_display.md)) |
| L3 | Buttons | Ch.3/4 | press/hold + interrupt handling | key debounced (poll + interrupt paths); CLICK/HOLD working; interrupts verified | ✅ done & approved ([L3_buttons.md](lessons/L3_buttons.md)) |
| L4 | RGB LED | Ch.2 | WS2812 control | colour states mapped to meanings | ✅ done & approved ([L4_rgb_led.md](lessons/L4_rgb_led.md)) |
| L5 | Audio out | Ch.7.1 | ES8311+I2S+Speaker; play sound | MP3/WAV/tone from speaker | ✅ done & approved ([L5_audio_out.md](lessons/L5_audio_out.md)) |
| L6 | Audio in | Ch.7.2 | mic record → play (echo) | 5s WAV record/playback | ✅ done & approved ([L6_audio_in.md](lessons/L6_audio_in.md)) |
| L7 | Networking | Ch.9 | WiFi connect + HTTP | join Wi-Fi, one HTTP request | ✅ done & approved ([L7_networking.md](lessons/L7_networking.md)) |
| L8 | LVGL GUI | Ch.11/12 | screens, labels, timers, input | interactive UI on TFT | ✅ done & approved ([L8_lvgl.md](lessons/L8_lvgl.md)) |
| L9 | Battery gauge | Ch.5 | read voltage → show % | % on screen, sane readings | ✅ done & approved ([L9_battery.md](lessons/L9_battery.md)) |
| L10 | (optional) SD / BLE | Ch.6/8 | storage / phone link | files written or BLE connected | ⬜ |

**Decision point marker:** after L7 (networking) we stop and answer the open questions in
[`ROADMAP-MVP.md`](ROADMAP-MVP.md) (resolved 2026-11-23) before starting Track B stages.

**Track A core labs: L1–L9 complete.** L10 (SD / BLE) is optional — after it (or now), head to
**Track B** → [`ROADMAP-MVP.md`](ROADMAP-MVP.md).

---

## Notes & template

- Learning journals are **code-first** (no big diagrams). Template: [`lessons/README.md`](lessons/README.md).
- Code snapshots live in `docs/lessons/code/Lx_<topic>/main.cpp`.