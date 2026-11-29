# L1 — Serial & debugging

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.1 · Files: `code/L1_serial/main.cpp`, `platformio.ini`, `tools/serial_capture.py` · **updated 2026-11-24:** IDE serial workflow standard = PlatformIO serial monitor (dev rule §1.6)

## Question
- How do I get the ESP32-S3 to talk to my PC, both **out** (logs) and **in** (commands)?
- Why did `Serial.print` produce **zero bytes** when we first tried it on COM4?

## Details
- **Built:** USB-CDC console over the ESP32-S3's USB-Serial/JTAG — boot banner, 5 s heartbeat, and a line parser (`info` → boot payload, anything else → echo).
- **Key config:** `build_flags = -DARDUINO_USB_CDC_ON_BOOT=1` routes `Serial` to the USB port (COM4/COM5) instead of UART0 (GPIO43/44).
- **Pattern:** `Serial.begin(921600)` + `available()/read()` line accumulator; timestamped `logLine(tag, msg)`.
- **IDE standard:** the **PlatformIO serial monitor** (see "IDE serial workflow" below); `tools/serial_capture.py` is only a scripted/automated fallback.
- **Verified:** two-way round-trip (`hello git assistant` echoed back) and the on-demand `info` boot payload captured on the PC.
- **Gotchas:** re-flashing while the CDC firmware runs needs manual download mode (hold BOOT + tap RESET + release BOOT), and a power-cycle after flashing to revive the console.

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| USB console | COM4 / COM5 (ESP32-S3 USB-Serial/JTAG, VID `303A` PID `1001`, MI_00) | port number drifts after resets |
| Baud | `921600` (`monitor_speed`, `Serial.begin(921600)`) | USB CDC is baud-tolerant |
| Config | `build_flags = -DARDUINO_USB_CDC_ON_BOOT=1` + `build_unflags …=0` | routes `Serial` to USB-Serial/JTAG instead of GPIO43/44 UART0 |
| Command format | newline-terminated ASCII; `info` → boot payload; anything else → echo | first mini "command parser" (reused later in the assistant) |
| GPIO used | none (USB only) | |

## Steps taken
1. Added USB console config (`CDC on boot`) to `platformio.ini` (see Interface map).
2. Wrote the L1 sketch (boot banner, timestamped `logLine()`, 5 s heartbeat, echo + `info` parser) — kept at `code/L1_serial/main.cpp`.
3. Built (`pio run`) → flash → verified with `tools/serial_capture.py` (a reusable pyserial helper, added to the project).

## IDE serial workflow (standard)

Since 2026-11-24 the **PlatformIO serial monitor is the standard tool for all
serial communication in the IDE** (dev rule §1.6). `tools/serial_capture.py`
remains only a *scripted/automated* fallback for captures that need no
interactive terminal.

| Step | How |
|---|---|
| Open the monitor | VS Code: PlatformIO status-bar serial-monitor (🔌) button, or `PlatformIO: Serial Monitor` command. CLI: `pio device monitor` (or `pio device monitor -p COMx`) |
| Port & baud | auto-detected; `monitor_speed = 921600` already set in `platformio.ini` (USB CDC is baud-tolerant anyway) |
| Send a command | type in the monitor box and press Enter, e.g. `info` → re-prints the boot payload; anything else → echo |
| Close | closing the tab (or `Ctrl+]` in the terminal) releases the port |

Rule of thumb: the COM port has **one owner at a time** — running the monitor
and `serial_capture.py` together fails with "Access is denied". When a test
script needs the port, close the monitor first (the L2/L3 issue logs show this).

## Findings & evidence

**Live round-trip** (captured via `tools/serial_capture.py --send alpha`):
```
[ 25000 ms] [BEAT] alive
[ 27667 ms] [ECHO-IN] hello git assistant
> You wrote (echo): hello git assistant
[ 30000 ms] [BEAT] alive
```

**`info` command** (captured):
```
[ 28635 ms] [ECHO-IN] info
==============================
ESP32-Display | L1 serial lab | boot OK
Chip      : ESP32-S3 (FNK0104A board)
CPU clock : 240 MHz
Flash     : 16 MB
Free heap : 307336 bytes
Boot time : 28.635 s
==============================
```

Observations:
- Both directions work over one USB-C cable (programming + console on the same port).
- `ESP.getFlashChipSize()` reports **16 MB** while the board profile says 8 MB — follow-up verification later (does not affect flashing today).
- The boot banner only prints at boot/reset (missed in our first captures) → the `info` command re-prints it on demand.

## Issues & fixes
| Issue | Fix |
|---|---|
| `Serial.print` → 0 bytes on USB (board routes Serial to GPIO43/44 UART0 by default) | `-DARDUINO_USB_CDC_ON_BOOT=1` in `platformio.ini` |
| **Can't re-flash while CDC-console firmware is running** — esptool: "No serial data received" | Enter **download mode** manually: hold `BOOT`, tap `RESET`, release `BOOT`, then upload |
| After flashing from download mode, console went silent | **Power-cycle** (unplug/replug USB) — USB-Serial/JTAG re-initializes |
| COM port renumbers (COM4 ↔ COM5) across resets | Automate port detection with VID `0x303A` (done in `tools/serial_capture.py`); check `pio device list` |
| A `RESET` tap did not visibly reboot (millis kept counting) | Prefer **power-cycle** to force a clean reboot during labs |

## Code
- `code/L1_serial/main.cpp` — the lab sketch (banner, beats, echo, `info`).
- `tools/serial_capture.py` — scripted/automated console capture (`python tools/serial_capture.py --read 3 --send info`); for interactive work use the PlatformIO serial monitor (see "IDE serial workflow").

## Acceptance
- [x] Boot log captured on PC (via `info` command; banner confirmed at boot)
- [x] Typed line echoed back (round-trip verified twice)
- [x] `tools/serial_capture.py` reusable helper documented
- [x] Lesson note complete