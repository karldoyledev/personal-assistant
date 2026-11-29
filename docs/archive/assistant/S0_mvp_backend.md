# S0 — MVP & backend (decision point)

## Goal
Decide what the assistant MVP does, pick the AI backend, and answer every
roadmap §6 open question so Track B stages (S1→S7) have fixed targets.
S0 is a definition stage — it ships **decisions + this devlog**, no firmware.

## Architecture diagram (target MVP)

```mermaid
flowchart LR
    BTN["BOOT button"] --> CTRL["Control"]
    CTRL --> REC["Record WAV"]
    MIC["Mic"] --> I2S_IN["I2S in"]
    I2S_IN --> REC
    REC --> NET["HTTP/TLS client"]
    NET <--> API["Cloud AI API (STT / LLM / TTS)"]
    NET --> PLAY["Play WAV"]
    PLAY --> I2S_OUT["I2S out"]
    I2S_OUT --> SPK["Speaker"]
    LED["WS2812"] --> ST["State machine"]
    BAT["Battery ADC"] --> UI["LVGL UI"]
    UI --> TFT["TFT screen"]
```

## Sequence diagram (primary flow — push-to-talk voice chat)

```mermaid
sequenceDiagram
    participant U as User
    participant B as Board
    participant A as Cloud AI API
    U->>B: hold BOOT (start listen)
    B->>B: record mono WAV into PSRAM
    U->>B: release BOOT (stop listen)
    B->>A: HTTP POST audio → STT
    A-->>B: question text
    B->>B: render question on TFT
    B->>A: LLM completion
    A-->>B: reply text
    B->>B: render reply on TFT
    B->>A: TTS → reply audio
    A-->>B: reply audio
    B->>B: play audio (state = SPEAK)
    B-->>U: spoken reply
```

## Interface map / state machine

### State machine (MVP — implemented in S5)

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> LISTEN : BOOT press
    LISTEN --> THINK : BOOT release
    THINK --> SPEAK : reply audio ready
    SPEAK --> IDLE : playback done
    IDLE --> IDLE : clock / battery tick
```

### Interface map

| Signal / bus / state | Value / pin / format | Notes |
|---|---|---|
| Mic → board | I2S in, 16 kHz mono, 16-bit | L6 pattern |
| Board → speaker | I2S out, 44.1 kHz stereo, 16-bit | L5 pattern |
| Record buffer | WAV in PSRAM (≈3–5 s) | 16k mono ≈ 32–80 KB/s |
| Cloud AI | HTTPS POST/GET, OpenAI-compatible | STT + chat + TTS endpoints |
| UI | LVGL: clock + status + transcript | L8 pattern; no touch → BOOT indev |
| LED | WS2812, state colour | L4 pattern |
| Power | USB only | battery ADC stays a display feature |

## Design decisions

| Roadmap §6 question | Decision | Why |
|---|---|---|
| 1. Backend transport | **record-send-play**; streaming = future task | reuses proven L5/L6/L7 blocks; fastest to a working assistant |
| 1b. Where pipeline runs | **Cloud API** (OpenAI-compatible) | zero server code, works anywhere; needs API key + internet |
| 2. Features | voice chat + clock + on-screen transcript | transcript doubles as a debug window (L8 UI) |
| 3. Deployment | USB power only | no power gating / low-power work in MVP |
| 4. Serial on USB | ✅ done in L1 | CDC console working |

Deferred (explicit, post-MVP): streaming transport (WebSocket/Opus/VAD),
wake word (MVP uses hold-BOOT), battery-aware power management.

## Build evidence
- S0 is a definition stage — no firmware to build/upload.
- Baseline confirmed: L1–L9 lesson firmware all built & approved; board runs the
  L9 battery-gauge firmware; `pio run -t upload --upload-port <COMx>` and
  `python tools/serial_capture.py --send info` verified working.

## Issues & fixes
- **Streaming deferred** — architecture keeps the AI API behind a transport
  interface so S3/S5 can swap HTTP batch → WebSocket stream later.
- **Wake word deferred** — MVP is push-to-talk (hold BOOT), no always-on mic.
- **No touch on FNK0104A** — transcript scrolling uses LVGL focus + BOOT-tap
  indev pattern from L8.

## Acceptance
- [x] All §6 open questions answered and recorded (backend, features, deployment, serial)
- [x] MVP scope fixed: push-to-talk voice chat + clock + on-screen transcript
- [x] Streaming / wake word / battery-power explicitly deferred with rationale
- [x] Devlog follows Track B template (Mermaid architecture + sequence diagrams)
- [x] Roadmap updated (§6 marked resolved, §8 log entry, status table)

## Next
- **S1 — Hardware bring-up**: assemble display (done), button, LED, battery into
  the assistant firmware skeleton (initialise all hardware, idle UI with clock,
  state-machine stubs). See [`README.md`](README.md) stage index.
