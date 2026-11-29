# Lesson code (Track A)

One subfolder per lab. Each `main.cpp` is the standalone sketch for that lab —
the same code that was built/flashed when the lab was done.

| Lab | Code | Lesson note |
|---|---|---|
| L1 — Serial & debugging | [`L1_serial/main.cpp`](L1_serial/main.cpp) | [`../L1_serial.md`](../L1_serial.md) |
| L2 — Display fundamentals | [`L2_display/main.cpp`](L2_display/main.cpp) | [`../L2_display.md`](../L2_display.md) |
| L3 — Buttons | [`L3_buttons/main.cpp`](L3_buttons/main.cpp) | [`../L3_buttons.md`](../L3_buttons.md) |
| L4 — RGB LED | [`L4_rgb_led/main.cpp`](L4_rgb_led/main.cpp) | [`../L4_rgb_led.md`](../L4_rgb_led.md) |
| L5 — Audio out | [`L5_audio_out/main.cpp`](L5_audio_out/main.cpp) | [`../L5_audio_out.md`](../L5_audio_out.md) |
| L6 — Audio in | [`L6_audio_in/main.cpp`](L6_audio_in/main.cpp) | [`../L6_audio_in.md`](../L6_audio_in.md) |
| L7 — Networking | [`L7_networking/main.cpp`](L7_networking/main.cpp) | [`../L7_networking.md`](../L7_networking.md) |
| L8 — LVGL GUI | [`L8_lvgl/main.cpp`](L8_lvgl/main.cpp) | [`../L8_lvgl.md`](../L8_lvgl.md) |
| L9 — Battery gauge | [`L9_battery/main.cpp`](L9_battery/main.cpp) | [`../L9_battery.md`](../L9_battery.md) |

## How it relates to `src/main.cpp`

`src/main.cpp` is the **currently-flashed firmware** (the active lab). Right now it
is a copy of [`L9_battery/main.cpp`](L9_battery/main.cpp). When a lab is finished
and we move on:

1. copy `src/main.cpp` → `docs/lessons/code/Lx_<topic>/main.cpp` (snapshot of the lab),
2. write the lesson note in `docs/lessons/` pointing at that file,
3. `src/main.cpp` then becomes the next lab's scratchpad.

To flash a past lab again, copy its `main.cpp` over `src/main.cpp` and
`pio run -t upload` (remember the download-mode dance once the CDC console
firmware is running — see the L1 note).

