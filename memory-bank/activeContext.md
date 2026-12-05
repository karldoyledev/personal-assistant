# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-05, END OF SESSION — handoff)
- **Avatar (face) element = BUILT (v1.15.0 build 47, NOT flashed).** Pure `face` module
  + procedural LVGL widget: blink / breathe / talk-mouth / LISTEN ears / THINK ring /
  per-tier accent (follows `g_jobModel ?: g_modelName`, fades). **264/264** native + sanitizer;
  `pio run` SUCCESS. **Hardware-verify pending** (flash + exercise with the
  `idle/listen/think/speak` force-state serial commands, then a real reply's mouth + `model` accent).
- **Voice A/B = CONCLUSION (prior):** Azure neural `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.15.0 (b47, not flashed):** Avatar (face) element — `src/face.{h,cpp}` (pure) +
  LVGL widget + `audio_io::audioPlayAmpPct()`; chat panel narrowed to the left half.
- **v1.14.1 (b46, flashed):** anomaly-retry cadence bound `ms >= chars*550` (CHANGELOG 2026-12-05).
- **v1.14.0 (b45):** runtime knobs `ttshint <d>` + `volume <0-100>` (NVS `dh`/`vl`).
- **v1.13.0 (b44):** Orpheus `"[fast] "` cadence hint prepended in the TTS hop (never the transcript).
- **v1.12.0 (b43, not flashed):** content-anomaly retry — broken 2xx WAV re-POSTed once (`wavAnomalous`).
- **Tooling (2026-12-05):** `tools/azure_tts_proxy.py` (:8001) · `tools/gcp_tts_proxy.py` (:8002) ·
  `tools/groq_tts_proxy.py` (:8003, 2× pitch-preserving A/B → Groq parked) — STATUS tools table.
- **Earlier:** v1.11.2 (wavstats + stats tripwire) · v1.11.1 (silence trim + DMA drain) · v1.11.0 (C3
  failover policy) · v1.10.4 (Models element done) · v1.10.3 (LVGL buf → PSRAM) — CHANGELOG for all.

## Immediate next steps (handoff payload)
0. **Avatar hw-verify:** flash v1.15.0 b47, then `idle/listen/think/speak` serial force-states to
   see each face reaction, a real AI reply's talk-mouth, and `model <name>` / spoken-tier accent. Polish = S7.
1. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
2. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
3. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.