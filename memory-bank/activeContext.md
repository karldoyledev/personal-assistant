# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-05, END OF SESSION — handoff)
- **Voice naturalness A/B = CONCLUSION:** Azure neural `emma` and GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant (troy/hannah, all `ttshint`) is robotic/slow. Root cause = the **source voice render**
  (slow cadence + low consonant frication; ZCR 11–13% vs 18–21%), NOT the board chain — full table/numbers →
  `docs/ROADMAP-voice.md` §3.3. **Handoff asks:** (1) GCP TTS — DONE (`tools/gcp_tts_proxy.py`, :8002,
  "sounds great"); (2) Groq-vs-Azure review — DONE (§3.3); (3) native-Azure firmware default — **PAUSED**.
- **Board TTS restored to Azure `emma`** (`apitts http://192.168.1.8:8001/v1`, `voice emma`, `ttshint none`,
  NVS). STT+LLM stay Groq. **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.
- **Last firmware release:** v1.14.1 (build 46, FLASHED 2026-12-05) — TTS anomaly-retry misfire fix
  (`wavAnomalous` now requires `ms >= chars*550`; pausy voices like hannah's legit 46–54% quiet no longer
  re-POST / double every hop). **251/251 native + sanitizer.**

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.14.1 (b46, flashed):** anomaly-retry cadence bound `ms >= chars*550` (CHANGELOG 2026-12-05).
- **v1.14.0 (b45):** runtime knobs `ttshint <d>` + `volume <0-100>` (NVS `dh`/`vl`).
- **v1.13.0 (b44):** Orpheus `"[fast] "` cadence hint prepended in the TTS hop (never the transcript).
- **v1.12.0 (b43, not flashed):** content-anomaly retry — broken 2xx WAV re-POSTed once (`wavAnomalous`).
- **Tooling (2026-12-05):** `tools/azure_tts_proxy.py` (:8001) · `tools/gcp_tts_proxy.py` (:8002) ·
  `tools/groq_tts_proxy.py` (:8003, 2× pitch-preserving A/B → Groq parked) — STATUS tools table.
- **Earlier:** v1.11.2 (wavstats + stats tripwire) · v1.11.1 (silence trim + DMA drain) · v1.11.0 (C3
  failover policy) · v1.10.4 (Models element done) · v1.10.3 (LVGL buf → PSRAM) — CHANGELOG for all.

## Immediate next steps (handoff payload)
0. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
1. **Avatar (face):** build pure `face` module + LVGL widget.
2. **Voice:** per-tier TTS voices; expose mic/playback amplitude for the face.
3. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.