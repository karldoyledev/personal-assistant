# ROADMAP-MVP — Track B: the Minimum Viable Assistant

> **ARCHIVED (2026-11-28)** — Phase-1 record, not the active plan. Active roadmap: [`ROADMAP-phase2.md`](../ROADMAP-phase2.md).
> **Purpose — build the Minimum Viable Assistant on the board.** This is the roadmap for **Track B**:
> the assistant build in stages **S0–S7**, reusing what Track A taught ([`ROADMAP-lessons.md`](ROADMAP-lessons.md)).
> Each stage ships a devlog (`docs/assistant/`) with a Mermaid architecture/sequence diagram. Goal: a
> working voice assistant — push-to-talk → STT → LLM → TTS → speak. Post-MVP work splits: the
> avatar → [`ROADMAP-face.md`](../ROADMAP-face.md) · voice → [`ROADMAP-voice.md`](../ROADMAP-voice.md) · model routing → [`ROADMAP-models.md`](../ROADMAP-models.md).
>
> Current state → [`STATUS.md`](../STATUS.md) · history → [`CHANGELOG.md`](../CHANGELOG.md) · shared
> project rules/hardware/tooling → [`FOUNDATION.md`](../FOUNDATION.md).

---

## ✅ Status

| State | Detail |
|---|---|
| Where we are | **S0–S6 built** (S1–S4 hardware-verified; **S5/S6 implemented, on-hardware verify pending**) |
| Next | **Verify S5/S6 on hardware**, then **S7 Polish** (errors on-screen, wake via button/hold, boot anim, persist `api`/`key`). |

---

## Architecture (target)

```mermaid
flowchart LR
    MIC["Mic"] --> I2S["I2S bus"]
    I2S --> REC["Record"]
    REC --> NET["WiFi"]
    NET <--> SRV["Server (ASR / LLM / TTS)"]
    SRV --> PLAY["Play"]
    PLAY --> I2S
    I2S --> SPK["Speaker"]
    BTN["Buttons"] --> CTRL["Control"]
    CTRL --> REC
    RGB["RGB LED"] --> ID["State indicator"]
    BAT["Battery"] --> PG["Power gauge"]
    UI["LVGL UI"] --> TFT["TFT screen"]
```

---

## Track B — stages (S0–S7)

| Stage | What | Depends on | Status |
|---|---|---|---|
| S0 | Define MVP + backend choice | L1–L7 done | ✅ done 2026-11-23 ([S0_mvp_backend.md](assistant/S0_mvp_backend.md)) |
| S1 | Hardware bring-up (display, button, LED, battery) | L2–L4, L9 | ✅ done & hardware-verified 2026-11-23 ([S1_hardware_bringup.md](assistant/S1_hardware_bringup.md)) |
| S2 | Audio I/O module (record/play) | L5, L6 | ✅ done & hardware-verified 2026-11-23 ([S2_audio_io.md](assistant/S2_audio_io.md)) |
| S3 | Network module (WiFi, TLS HTTP client) | L7 | ✅ done & hardware-verified 2026-11-23 ([S3_network.md](assistant/S3_network.md)) |
| S4 | UI shell (LVGL: status, chat area) | L8 | ✅ done & hardware-verified 2026-11-23 ([S4_ui_shell.md](assistant/S4_ui_shell.md)) |
| S5 | Assistant state machine (idle/listen/think/speak) | S1–S4 | ✅ implemented 2026-11-24 ([S5_state_machine.md](assistant/S5_state_machine.md)) — 84/84 host tests; on-hardware verify via monitor |
| S6 | AI backend integration (local or cloud) | S3, S5, open Q's | ✅ implemented 2026-11-24 ([S6_ai_backend.md](assistant/S6_ai_backend.md)) — STT→LLM→TTS, 98/98 host tests; on-hardware verify via monitor |
| S7 | Polish (errors, wake via button/hold, battery, boot anim) | all | ⬜ |

---

## S0 decisions (open questions, resolved 2026-11-23 → see [S0](assistant/S0_mvp_backend.md))

1. **AI backend**: **record-send-play for the MVP** (streaming deferred, transport kept swappable). Pipeline: **Cloud API** (OpenAI-compatible STT→LLM→TTS). ~~local server~~, ~~XiaoZhi protocol~~ (reference only).
2. **Features**: voice chat + clock + on-screen transcript. Wake word → **no** (push-to-talk via BOOT hold); deferred post-MVP.
3. **Deployment**: **USB power only**; battery ADC stays a display feature (no power gating in MVP).
4. **Serial on USB**: ✅ **Done in L1** — `build_flags -DARDUINO_USB_CDC_ON_BOOT=1` (see [L1](lessons/L1_serial.md)). Trade-off: re-flashing needs manual **download mode** (hold BOOT + tap RESET + release BOOT), then power-cycle.

### AI provider presets (runtime config — see [FOUNDATION.md](../FOUNDATION.md) §Tooling)
**Groq** covers STT+LLM+TTS on one key; **Gemini** / **OpenRouter** cover LLM-only via `apichat`. Voice decisions → [`ROADMAP-voice.md`](../ROADMAP-voice.md) · model routing → [`ROADMAP-models.md`](../ROADMAP-models.md).

---

## Notes & records

- Each stage is documented as a devlog in `docs/assistant/` (template: [`assistant/README.md`](assistant/README.md)).
- "The echo" seen in early stages was a **temporary placeholder / offline fallback**, not the goal — S6 replaces it with the real STT→LLM→TTS pipeline.