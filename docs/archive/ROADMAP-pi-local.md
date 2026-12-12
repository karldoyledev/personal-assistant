# ROADMAP-pi-local — self-hosted TTS & STT on a Raspberry Pi (local AI tier)

> **ARCHIVED 2026-12-12 — reference only, not a plan.** Anything still open below was dropped.
> Active plan → [`../ROADMAP.md`](../ROADMAP.md).

> **Purpose — a free, unlimited, offline fallback for the AI pipeline.** Run **both TTS and STT** on a
> Raspberry Pi on your LAN, served to the ESP32 over WiFi — no keys, no rate limits, no cloud, native
> 16 kHz. It is the "future" tier in the [`ROADMAP-voice`](ROADMAP-voice.md) failover chain (ranks #2), but it
> is **not set up yet** — this roadmap tracks it as its own deliverable.
>
> **Status:** ⏳ **NOT STARTED** — no Raspberry Pi available to build on yet. It is the **Local AI tier** element of **Phase 2** ([`ROADMAP-phase2.md`](ROADMAP-phase2.md)).
> **Current state:** [`STATUS.md`](../STATUS.md) · **History:** [`CHANGELOG.md`](../CHANGELOG.md) ·
> **Pipeline it plugs into:** [`ROADMAP-voice.md`](ROADMAP-voice.md) · **Board build (Phase 1, archived):** [`archive/ROADMAP-MVP.md`](ROADMAP-MVP.md) ·
> **Rules/hardware:** [`FOUNDATION.md`](../FOUNDATION.md).

---

## ✅ Status
- **NOT STARTED.** Waiting on a Raspberry Pi to build on. When deployed it slots **above Azure** in the
  TTS failover chain (Groq → **Pi local** → Azure → GCP → …).

## Scope
- **TTS** on the Pi → **Piper** (small/fast) and **Kokoro-82m** (better quality) at **16 kHz**.
- **STT** on the Pi → **faster-whisper** (distil-small) or **whisper.cpp**.
- A lightweight **gateway** on the Pi exposing **OpenAI-compatible** endpoints so the firmware's
  existing `apitts` / `apistt` per-step bases just point at it.

## Why it ranks #2
| Criterion | Benefit |
|---|---|
| Unlimited volume | no free-tier quota (beats Groq caps; beats Azure F0 ~0.5M chars/mo) |
| Offline | works with no internet / no keys |
| Native 16 kHz | matches the board I2S → no resample |
| Zero recurring cost | self-hosted |

## Model options (to evaluate)
| Step | Option | Notes |
|---|---|---|
| TTS | **Piper** | tiny, very fast, many voices; `<` few MB |
| TTS | **Kokoro-82m** | much better quality ~82M params, MIT, open |
| STT | **faster-whisper** (distil-small) | fast local STT on a Pi |
| STT | **whisper.cpp** | C++, low memory |

## Gateway shape
```mermaid
flowchart LR
    ESP["ESP32 (16 kHz WAV)"] -- WiFi --> PI["Pi gateway"]
    PI -- "TTS: POST /audio/speech" --> TTS["Piper / Kokoro → 16 kHz WAV"]
    PI -- "STT: POST /audio/transcriptions" --> STT["whisper → { text }"]
```
Bonus for later: the same Pi can serve **LLM** (llama.cpp / Ollama) via `/chat/completions` once
TTS+STT land → a fully **offline** assistant.

## Integration into ROADMAP-voice
- Firmware already supports per-step bases: `apitts http://<pi-ip>:<port>` + `apistt …` + `apichat …`.
- The TTS failover loop slots `pi-local` in **above Azure** once this roadmap is built out.

## Acceptance (TTS + STT on the Pi)
- [ ] Pi boots + runs the gateway as a service.
- [ ] `POST /audio/speech` returns a 16 kHz mono WAV (Piper and/or Kokoro).
- [ ] `POST /audio/transcriptions` returns text from a spoken WAV.
- [ ] ESP32 talks to the Pi over LAN (no internet, no keys).
- [ ] Documented in the `ROADMAP-voice` failover chain + `STATUS.md` (deployed).

## Risks / notes
| Item | Note |
|---|---|
| No hardware yet | blocked until a Raspberry Pi is available |
| Quality vs cloud | cloud (Groq) has richer voices; Pi is the robust/offline fallback |
| RAM | Kokoro-82m ~ 200+ MB → pick a Pi with enough RAM |