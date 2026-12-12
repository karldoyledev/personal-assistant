# FOUNDATION — project-wide context & working rules

> **Purpose.** The shared, project-wide foundation that both work tracks depend on: who/what this
> project is, the two-track working rule, the documentation & diagram standard, the development rules,
> the hardware map, and the tooling reference. The focused roadmaps reference this file instead of
> duplicating it: **Phase 2 (active)** → [`ROADMAP-phase2.md`](ROADMAP-phase2.md) and the element roadmaps
> ([`ROADMAP-face.md`](ROADMAP-face.md) · [`ROADMAP-voice.md`](ROADMAP-voice.md) · [`ROADMAP-models.md`](ROADMAP-models.md) · [`ROADMAP-pi-local.md`](ROADMAP-pi-local.md)); **Phase 1 archived** → [`archive/`](archive/README.md). Current state → [`STATUS.md`](STATUS.md) · history →
> [`CHANGELOG.md`](CHANGELOG.md).

---

## Project identity

- **Project:** `ESP32-Display` (PlatformIO + espressif32 + Arduino) — a voice assistant.
- **Board:** Freenove ESP32-S3 WROOM N8R8 → display module **FNK0104A** (2.8" ILI9341, **no touch**).
- **Decision (2026-11):** **Path A — build the assistant ourselves on Arduino/PlatformIO.**
- Xiaozhi-esp32 (ESP-IDF firmware, `Tutorial_Xiaozhi`) is kept as a *reference architecture* only.

---

## Work tracks

| Track | What it is | Where the notes live |
|---|---|---|
| **Phase 2 — elements (active)** | avatar · voice · models (routing) · local AI tier | element roadmaps → [`ROADMAP-phase2.md`](ROADMAP-phase2.md) |
| **Phase 1 — labs + MVP (archived)** | learning labs (Track A) + the assistant build S0–S7 (Track B) | [`docs/archive/`](archive/README.md) |

Rule: an element is "done" when its acceptance criteria pass AND its roadmap/status are updated.

---

## Documentation & diagrams — standard

**Lessons (Track A)** are **code-first journals** — a short **Details** summary, interface map, steps taken, findings/evidence, code, issues & fixes, acceptance. No architecture/sequence diagrams. Template: `docs/lessons/README.md`; code snapshots live in `docs/lessons/code/`.

**Assistant devlogs (Track B)** ship with a note that **must** include:

| Part | What | Format |
|---|---|---|
| **Architecture diagram** | Boxes showing the components/system built and how they connect | Mermaid `flowchart` |
| **Sequence diagram** | The primary runtime flow (who calls whom, ordering, data passed) | Mermaid `sequenceDiagram` |
| **Interface map** | Pins / buses / ports / data formats used (or a state diagram when it's a state machine) | table or Mermaid `stateDiagram` |
| **Evidence** | build result, upload result, captured serial/log output, observed hardware behaviour | code blocks / bullet notes |
| **Issues & fixes** | what went wrong and how it was resolved | list |
| **Acceptance** | check ✓ on the criteria from this roadmap | checklist |

Diagram rules:
- **All diagrams are Mermaid** — no ASCII-only boxes. A devlog is complete when every diagram is a ` ```mermaid ` fence.
- Renders on GitHub and most Markdown viewers; in VS Code use the *Markdown Preview Mermaid Support* extension.
- Keep node labels short and **quote labels** that contain `(`, `)`, `/`, or `&`; put details in the text.
- **Reference example:** `docs/assistant/README.md` (Track B template with diagrams).

---

## Development rules

1. **Modular + independently testable** — large/common logic goes into small,
   single-purpose modules under `src/` (`.h` + `.cpp`) that are free of
   Arduino/hardware dependencies so they compile and unit-test on a host PC.
   `src/main.cpp` stays a thin glue layer (hardware init + wiring). Unit tests
   live in `test/` — one subfolder per module — and run with
   `pio test -e native` (Unity).
2. **Lessons stay code-first single-file** (Track A `docs/lessons/code/`); the
   modular rule applies to Track B assistant code.
3. **Serial: the PlatformIO serial monitor is the standard in the IDE** — open
   it with the VS Code serial-monitor button or `pio device monitor` (baud from
   `monitor_speed`, currently `921600`). `tools/serial_capture.py` is only a
   **scripted/automated** fallback (no interactive terminal). Both open the same
   COM port, which has **one owner at a time** — never run them together
   (the monitor fails with "Access is denied" / "resource busy").
4. **Firmware versioning — every build is uniquely tagged.** 

   Each accepted build carries a **version** made of two parts:
   - a **semantic** `MAJOR.MINOR.PATCH` in [`src/version.h`](../src/version.h)
     (the single source of truth — hand-edited), plus
   - a monotonic **build number** that `tools/version_gate.py` auto-increments
     on **every** build (`build_number.txt`; git-ignored).

   The tool stitches them into a generated [`src/version_build.h`](../src/version_build.h)
   (git-ignored) that the firmware compiles in, so the board **always knows its
   own exact version** — it is printed on the boot banner, the `info` / `version`
   serial commands, and shown in the TFT title (`ESP32 assistant vX.Y.Z b<N>`).

   After any build the just-built identity is written to **`build_info/last_build.txt`**
   (and appended to `build_info/build_history.txt`). **An AI/agent that produces a new
   bin MUST read `build_info/last_build.txt` and tell the user that exact version** — that
   is the authoritative answer to "what did you just build / flash." The boot-time print
   (or `version` on the board) is the authoritative answer to "what is actually on the
   board now."

   **Bump rules:** `PATCH` = bug fix / behaviour correction; `MINOR` = new feature or
   user-visible behaviour change; `MAJOR` = breaking change / new stage. **Never ship a
   build whose sources changed but whose version did not.** `tools/version_gate.py` runs a
   **versioning check** before each compile and prints a loud `BUMP REQUIRED` warning when
   it detects that — treat it as a reminder to bump `src/version.h` before flashing. The
   generated files (`build_number.txt`, `build_info/`, `src/version_build.h`) are git-ignored.

5. **Changelog & change notes — every firmware/behaviour change is logged, with its reason.**

   **No firmware change ships without a changelog entry.** The single chronological
   record is **`docs/CHANGELOG.md`** (newest first). The reason (the *why*) is mandatory —
   a log entry that only says *what* changed is not enough.

   When you change firmware (bug fix, feature, hardware, provisioning, behaviour, build
   config) **and** bump the version (dev rule §1.4), add one top-of-file entry that covers:

   | Field | What to record |
   |---|---|
   | **Symptom / context** | what the user asked for, or the bug/failure observed (quote the live evidence: serial lines, log snippets) |
   | **Root cause** | the *reason* — the mechanism, not just the fix ("why did it happen / why now") |
   | **Fix / change** | what changed and in which files; the semantic version + build it shipped in (e.g. `v1.5.2 (build 10`) |
   | **Verification** | how it was proven (host tests, `pio run`, flash, live repro) and how to reproduce / re-check |

   Checklist that makes it enforceable:
   - If you bumped `src/version.h`, you **must** also have a matching entry in `docs/CHANGELOG.md`.
   - After flashing, record the exact version from `build_info/last_build.txt` in the entry
     (dev rule §1.4) so "what is on the board" is never inferred.
   - Failure-mode and debugging investigations also get an entry (this rule is what surfaced
     the PSRAM-stack bug, 2026-11-29): capture the board's own `log` ring and `Reset:` reason
     into the entry so the next engineer does not re-derive them.
   - Long debugs may additionally live in a dedicated `docs/*DEBUG-NOTES-<date>.md` file that the
     changelog entry links to (see `docs/NETWORK-WORKER-DEBUG-NOTES-2026-11-29.md` for the pattern).

6. **Memory safety & buffer boundaries — catch off-by-one/heap writes before they ship.**

   **Every function that writes into a caller-supplied buffer must write ONLY inside the
   size it is given.** This caught a real, hard bug (2026-11-29): `apiBuildStt` snprintf'd its
   closing boundary part into the body, so the terminating NUL landed one byte past an
   exact-size PSRAM allocation → corrupted the next heap block's header → `free()` looped
   forever → whole-board freeze + PANIC. The unit tests passed because they only checked the
   bytes the function *should* produce, not that it stayed in bounds.

   Rules and gate to avoid this class of bug:
   - **Writers are exactly-bounded.** To emit a binary part, write exactly its byte count with
     `memcpy` (no terminator), exactly like `multipart.h`. If a part is text and you use
     `snprintf`, never let a terminator land past `size`; for the LAST part of a binary body it
     must not carry a trailing NUL at all. Document the required size in the header contract.
   - **Never rely on a caller allocating exact-size + hidden slack.** Allocating `n + 1` (or
     aligned padding) as an explicit **safety margin** is fine, but the writer must still be
     correct for an exact-size buffer.
   - **Host tests pad + canary.** Every pure buffer-writing API gets a test that allocates the
     nominal size **plus padding**, fills the padding with a sentinel pattern, calls the writer,
     and asserts the sentinel is untouched. This is what catches an off-by-one/metadata write
     that ordinary output checks miss. (Helper: `test/canary.h`; checklist of
     every writer and its test: `test/README`.)
   - **Run the host suite under a sanitizer** (`-fsanitize=address,undefined`). The deployable gate is
     **`tools\test_native_san.ps1` → `pio test -e native_san`** (llvm-mingw clang, ROADMAP-hardening B2):
     ASan + UBSan, both **fatal** (`-fno-sanitize-recover=undefined`); `-fno-sanitize=enum` is the one
     disabled check because the firmware deliberately defensive-tests invalid enum values. The plain
     `pio test -e native` (host g++) stays the fast default. Either gate failing = a real finding.
- **⚠️ MANDATORY GATE — any change that touches memory MUST pass the sanitizer gate before it ships.**
     The hard-won lesson (v1.5.2/v1.5.3) is that buffer-boundary bugs pass ordinary unit tests. So as a
     before-shipping step, run **`tools\test_native_san.ps1`** (and the baseline `pio test -e native`)
     whenever a change touches **any** of:
     - allocation/free/realloc: `malloc`, `free`, `heap_caps_*`, `ps_malloc`, PSRAM, `new`/`delete`,
     - buffer sizing, offsets, capacity, or **ownership transfers** between modules (who frees what),
     - any write into a caller-supplied buffer: `memcpy`/`strcpy`/`snprintf`/`memmove`, string building,
     - **any parser/decoder that reads or writes buffers**: `dechunk` (chunked HTTP), `wav`, `api`
       JSON/multipart, `uri`, `multipart`, `transcript`, `logbuf`, `audio_io` capture/playback,
       `net_http` reply buffers.
     The verdict is binary: **clean under ASan+UBSan (currently 251/251 as of v1.14.1), or the change
     does not ship.** This is
     deliberately stricter than "when available" — the gate exists now, so it is used.
   - **On the device, assert heap integrity.** The worker turns on
     `heap_caps_check_integrity_all` at the STT body free (`AiPlat::heapIntegrity`); keep/add
     an integrity check after any large buffer alloc/free sequence so a silent heap scribble is
     surfaced instead of hanging. If you ever see `[AI] heap integrity before body free:
     CORRUPT`, treat the board as unsafe and find the writer that stepped out of bounds.
   - **Integrity gates at every large buffer hand-off (since v1.5.4, ROADMAP-hardening A3):** the audio
     module also runs `heap_caps_check_integrity_all(true)` after the TTS WAV swap, after playback stop,
     and at capture start — logged `[AUDIO] heap integrity after <…>: OK/CORRUPT`, alongside the worker's
     `[AI] heap integrity before body free`. A silent scribble is surfaced where the buffer changes
     hands, not at the next free().
   - **Exact-size heap > metadata safety:** remember that a `heap_caps_malloc(n)` block is
     exactly `n` bytes; the byte at `[n]` belongs to the heap, not you.

---

## Hardware map (FNK0104A, 2.8" no-touch)

Source: Freenove tutorial sketches (FNK0104AB branch) & schematics.

| Peripheral | Pin(s) | Tutorial ref | Notes |
|---|---|---|---|
| TFT ILI9341 | SCLK 12, MOSI 11, MISO 13, CS 10, DC 46, BL 45 | Ch.10 | HSPI 40MHz, backlight HIGH=on |
| RGB LED (WS2812) | **42** (1 LED, GRB) | Ch.2 / Ch.3 | `Freenove_WS2812_Lib_for_ESP32` |
| Button | **0** (INPUT_PULLUP; press = LOW) | Ch.3 / Ch.4 | physical BOOT button |
| Battery ADC | **9** (`analogReadMilliVolts*2`) | Ch.5 | needs battery adapter cable |
| Audio I2S | MCK 4, BCK 5, DIN 6 (mic), DOUT 8 (spk), WS 7 | Ch.7 | 16-bit; mic 16k mono, out 44.1k stereo |
| Audio codec ES8311 | I2C SDA 16, SCL 15 (400kHz) | Ch.7 | also amp-enable GPIO1 (`AP_ENABLE`) |
| SD card | SCK 38, CMD 40, D0 39, D1 41, D2 48, D3 47 | Ch.6 | SDMMC 4-bit |
| USB | COM port via ESP32-S3 USB-Serial/JTAG | — | flashing + (optionally CDC serial) |

---

## Tooling reference

> Commands / config used across the project. See also [`STATUS.md`](STATUS.md) (tools table)
> and [`ROADMAP-voice.md`](ROADMAP-voice.md) (TTS Persona Lab).

- Build: `pio run -d ESP32-Display`
- Upload: `pio run -t upload --upload-port <COMx> -d ESP32-Display` — find the current port with `pio device list`
  (the COM number drifts: COM4 ↔ COM5 in practice; omit `--upload-port` to let PlatformIO auto-detect).
- Serial console in the IDE: **PlatformIO serial monitor** (standard, dev rule §1.6) — VS Code status-bar
  serial-monitor button, or `pio device monitor` (uses `monitor_speed = 921600`). Type `info` / any line to
  exercise the parser. `info` also prints `Min heap` / `Min PSRAM`, the lowest free memory since boot
  (they only fall, and reset on reboot).
- Scripted console capture (automation only): `python tools/serial_capture.py --send info`
  — auto-detects the board by Espressif USB VID `0x303A`; also `--port COMx --read <secs> --send <line>`.
  **Do not run while the serial monitor is open** — the COM port has one owner.
- S6 AI config (via the monitor): `api <url>` sets the OpenAI-compatible base;
  `apistt`/`apichat`/`apitts <url>` override a single step (empty = use `api`);
  `key <k>` sets/clears the Bearer key; `chatmodel`/`sttmodel`/`ttsmodel`/`voice`
  override model names; `chat <text>` tests just the LLM step. Voice feel:
  `ttshint <d>` picks the Orpheus delivery direction (`fast`/`cheerful`/`excited`/
  `whispers`/`slow`/`none`, NVS) and `volume <0-100>` sets the live codec output
  gain (NVS) — the two knobs for A/B'ing "sounds natural" on hardware by ear.
  Provider presets:
  **Groq** (`api https://api.groq.com/openai/v1`, `sttmodel whisper-large-v3-turbo`,
  `chatmodel openai/gpt-oss-20b`, `ttsmodel canopylabs/orpheus-v1-english`,
  `voice troy`) covers STT+LLM+TTS; **Gemini** free = `apichat
  https://generativelanguage.googleapis.com/v1beta/openai/` + `chatmodel
  gemini-3.1-flash-lite`; **OpenRouter** = `apichat https://openrouter.ai/api/v1`
  + a `:free` chat model. LAN pipeline server:
  `python tools/echo_server.py` (serves STT/LLM/TTS paths).
- **Flashing while the console-CDC firmware is running** → enter **download mode** first:
  hold `BOOT` + tap `RESET` + release `BOOT`, then upload. After such a flash, **power-cycle** (unplug/replug)
  to revive the USB console. Full details: `docs/archive/lessons/L1_serial.md` → "Issues & fixes".
- Serial on USB is enabled by `build_flags = -DARDUINO_USB_CDC_ON_BOOT=1` in `platformio.ini`.
- Libraries vendored in `lib/`: `TFT_eSPI` (Freenove fork, default FNK0104AB) + `TFT_eSPI_Setups`
- Add later (from `Freenove_ESP32_S3_Display-main/Libraries/FNK0104AB/`): `Freenove_WS2812_Lib_for_ESP32` ✅ (L4), `lvgl` ✅ (L8, vendored into `lib/lvgl` v8.4.0, pruned + custom `lv_conf.h`), `ESP32-audioI2S` ✅ (L5/L6), `TJpg_Decoder`
- Live leak + regression gate (hardening A5 + B5): `python tools/live_gate.py` — full voice cycles on the
  board, fails on a leak, freeze, reboot, heap corruption or rejected WAV. Close the serial monitor first.
- Host unit tests (dev rule §1.6): `pio test -e native` — Unity, one suite per
  module under `test/<module>/`. Needs a host C++ compiler (e.g. WinLibs
  MinGW-w64 or LLVM) on `PATH`.
- Sanitizer gate (dev rule §1.6 / ROADMAP-hardening B2): `tools\test_native_san.ps1`
  — builds+runs the whole suite under **ASan + UBSan** via `[env:native_san]`
  (clang from llvm-mingw at `C:\Users\karle\.san-toolchain\...`; `tools/san_env.py`
  swaps the compiler, runtime DLLs go on PATH via the runner).