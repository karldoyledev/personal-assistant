# S2 — Audio I/O module (real record / play)

## Goal
Replace the S1 push-to-talk *stubs* with the **real audio I/O** built in L5/L6:
ES8311 codec + I2S bring-up at boot, **16 kHz mono WAV recording into PSRAM**
while BOOT is held, and **real streaming playback** of the recording as the
SPEAK reply (an echo placeholder until S6 delivers TTS). Pure, host-testable
audio logic is extracted into new modules (`wav`, `audio_level`). **No network
yet — that is S3.**

## Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3 audio I/O (S2)"]
        BTN["BOOT button"] --> PTT["push-to-talk poll (L3)"]
        PTT --> ST["state machine (L4)"]
        ST --> LED["WS2812 (L4)"]
        ST --> UI["LVGL UI (L8/L9)"]
        MIC["mic (I2S DIN6)"] --> I2S["ES8311 + I2S 16k mono"]
        I2S --> REC["record stream -> PSRAM WAV (wav.h)"]
        REC --> ST
        ST --> PLAY["playback stream (audio_level / wav parse)"]
        PLAY --> I2S
        I2S --> SPK["speaker (DOUT8)"]
        UI --> SCR["clock + batt + state + transcript"]
        ST -->|"stubs (S3/S6)"| FUT["send / TTS reply"]
    end
```

## Sequence diagram (primary flow — push-to-talk with real audio)

```mermaid
sequenceDiagram
    participant U as User
    participant B as Board
    U->>B: hold BOOT
    B->>B: IDLE -> LISTEN (LED blue)
    B->>B: stream mic 16k mono into growable PSRAM buffer
    U->>B: release BOOT
    B->>B: finalize WAV (44-B header + PCM) in PSRAM
    B->>B: LISTEN -> THINK (LED amber)
    Note over B: 1.5 s stub timer (simulated API send)
    B->>B: THINK -> SPEAK (LED red) - stream WAV to I2S
    B-->>U: audible echo of the recording
    B->>B: SPEAK -> IDLE (LED green)
```

## Interface map / state machine

### State machine

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> LISTEN : BOOT press / record cmd
    LISTEN --> THINK : BOOT release / auto-stop
    THINK --> SPEAK : 1.5 s stub timer
    SPEAK --> IDLE : playback done
    THINK --> IDLE : BOOT press (cancel)
    SPEAK --> IDLE : BOOT press (cancel)
```

### Interface map

| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Mic → codec | I2S DIN 6, 16 kHz mono 16-bit | ES8311 ADC, +24 dB gain (L6) |
| Speaker | I2S DOUT 8, amp GPIO1 LOW | ES8311 DAC, volume 90 |
| Codec I2C | SDA 16, SCL 15 @ 400 kHz, addr 0x18 | legacy IDF driver (L5 fix) |
| I2S | MCK 4, BCK 5, WS 7, STD master | `I2SClass` (ESP_I2S) |
| Record buffer | PSRAM, growable 16 KB → 480 KB cap | ~15 s @ 16k mono (cap raised 5 → 15 s 2026-11-23); WAV via `wav.h` |
| WAV header | canonical 44 B PCM | built by `wavBuildHeader`, parsed by `wavParse` |
| Level meter | `audio_level.h` `LevelAccum` | `vu` command + future face amplitude |
| Console | USB CDC COM4/COM5 @ 921600 | `record play vu audio info help` |

## Design decisions
- **Real record during LISTEN, not `recordWAV(secs)`** — the MVP input model is
  *hold BOOT*, so recording length is variable. Raw 16-bit mono samples are
  streamed (`I2SClass::readBytes`) into a growable **PSRAM** buffer; on release
  the pure `wavBuildHeader` wraps them into a canonical WAV. (L6's
  `recordWAV(secs)` stays a reference; it cannot be stopped early.)
- **Streaming playback, not blocking `playWAV`** — `playWAV` blocks the loop
  task for the whole clip, freezing LVGL/button/serial. S2 pumps `write()` in
  2 KB chunks from the loop so the clock, battery ticker, BOOT cancel and the
  console keep working during SPEAK.
- **SPEAK = echo of the user's recording** until S6 — proves the whole
  mic → PSRAM → speaker chain with real audio; the S6 TTS reply simply replaces
  `g_wav` content. The `wavParse` module is already written for that (it walks
  chunks, so TTS WAVs with LIST/JUNK chunks parse too).
- **Pure modules follow dev rule §1.6** — `wav` (header build/parse) and
  `audio_level` (peak/RMS/avg metering) are Arduino-free and host-tested; the
  I2S/codec glue stays in `src/main.cpp`. `audio_level` doubles as the source
  for the Phase 2 face mouth amplitude.
- **`record` serial command = 3 s auto push-to-talk** — reuses the exact
  LISTEN/THINK/SPEAK path (no second code path).
- **WAV kept after playback** (freed on next record / cancel) so `play` can
  replay the last take; memory stays bounded in PSRAM.

## Build evidence
- `pio run` → **SUCCESS** (espressif32 8.0.0 · Arduino core 3.3.12).
- RAM **48.9%** (160,104 / 327,680 B) · Flash **22.7%** (759,184 / 3,342,336 B).
- Host unit tests: `pio test -e native` → **36/36 PASS** (7 suites — new
  `wav` (6 tests) + `audio_level` (7 tests), extended `cli`). The wav suite
  caught two test-fixture bugs (never a parser bug); the parser's data-size
  clamp and chunk-walking (JUNK-before-data) are covered.
- `firmware.bin` produced.
- On-hardware verification **done 2026-11-23** (download-mode flash on COM4 →
  power-cycle → console back on COM5; captured via `tools/serial_capture.py`).
  Note: at verification time `MAX_RECORD_SEC` was 5; it was **raised to 15 s**
  the same day (user choice) and is **live on the board** in the current S3
  build (`src/main.cpp:77`) — a 5.168 s BOOT hold recorded **167,980 B** with
  no cutoff, impossible under the old 5 s cap (which stopped at 160,044 B).
  The recorded evidence below was captured at the 5 s cap:
  - `info` → boot banner **`S2 audio I/O | boot OK`** with
    `Audio : ES8311 @ 0x18 + I2S 16000 Hz mono 16-bit (mic GPIO6, spk GPIO8) OK`;
    Free heap 186,904 B, Free PSRAM 8,246,448 B.
  - `vu` → `17152 samples, peak 40, rms 8, avg 6` (ambient) — the mic RX flows
    at ~16 kHz; a later reading showed `peak 122` with room background noise.
  - BOOT held past 5 s → **max-length cap fired**:
    `record done - 160044 bytes` (exactly 160,000 PCM + 44-B header) →
    `THINK (max length)`.
  - `play` of an earlier 4.22 s take: `THINK -> SPEAK (playback start)` → a
    `[BEAT] alive` logged **mid-playback** (loop stayed responsive) →
    `IDLE (playback done)` after ~4.15 s.
  - A `vu` sent during a session correctly returned `busy - not metering`.
  - State machine end-to-end on serial: `PTT press -> LISTEN -> record done ->
    THINK -> SPEAK -> IDLE`.

## Issues & fixes
| Issue | Fix |
|---|---|
| `pio test -e native` could not find `gcc`/`g++` | prepend the WinLibs MinGW `bin` to `PATH` before running (S1 toolchain) |
| New host suites initially errored | Unity failure exit is reported by pio as `ERRORED` + `CTRL_BREAK_EVENT`; fixed the two test fixtures: `test_mixed_level` expected `3535.53` outside the 0.001 tolerance, and the JUNK-fixture buffer (64 B) was smaller than the declared 51200-B data chunk so the clamp shrank `dataSize` to 8 |
| `readBytes()`/`write()` block up to ~64 ms per 2 KB pump | intended — the I2S DMA paces record/play at real time; the loop still services LVGL, the button and serial between pumps |
| `I2SClass::available()` always reports a fixed chunk size | not used; the pumps read/write a fixed chunk per loop iteration instead |

## Acceptance
- [x] Builds clean (`pio run`, RAM 48.9% / Flash 22.7%)
- [x] ES8311 + I2S init at boot (16 kHz mono, +24 dB mic gain, vol 90)
- [x] Pure `wav` + `audio_level` modules with Unity suites — `pio test -e native` **36/36 PASS**
- [x] Push-to-talk records **real** mic audio into PSRAM while BOOT is held
- [x] Release finalizes a canonical WAV and the SPEAK phase plays it back (echo) — hardware-verified 2026-11-23 (exact byte counts and playback timing on serial)
- [x] Serial: `record` (3 s echo), `play`, `vu`, `audio` + existing commands
- [x] Non-blocking pumps keep the clock/battery UI and BOOT cancel alive during record/play
- [x] Devlog follows the Track B template (Mermaid diagrams)

## Next
- **S3 — Network module**: WiFi + TLS HTTP(S) client replaces the THINK stub
  (upload the recorded WAV for STT, fetch TTS audio). See
  [`README.md`](README.md) stage index.

