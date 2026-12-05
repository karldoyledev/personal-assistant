# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-12-05, END OF SESSION)
- **Tests:** `pio test -e native` → **251/251 PASS** (21 host suites); sanitizer gate `native_san` → **251/251 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.14.1 build 46** (RAM ~55.6%, Flash ~42.2%), **FLASHED 2026-12-05** and live-tested (relay confirms `v1.14.1 build 46`).
- **Voice A/B CONCLUSION (user verdicts, by ear):** Groq Orpheus `troy` (fast/none/cheerful) and
  `hannah` all = robotic/slow/unnatural. **Azure neural `emma` (via `tools/azure_tts_proxy.py`) =
  NATURAL** (only "tinny" = the speaker). **GCP `en-US-Neural2-F` (via `tools/gcp_tts_proxy.py`) =
  NATURAL** (user: "sounds great"). **Groq 2× pitch-preserving proxy = "better but still not
  natural" → Groq PARKED on the roadmap** (residual = render character, not cadence). **Voice
  priority user steer (2026-12-05): Azure → GCP → Groq** (Groq root-caused §3.3). Digital chain
  stays proven clean (pace exact, no clipping, anomaly misfires fixed in v1.14.1). **The "not
  natural like the PC" was the voice SOURCE.
- **Board TTS restored to Azure `emma`** (`apitts http://192.168.1.8:8001/v1`, `voice emma`,
  `ttshint none`, NVS). STT/LLM stay Groq. **No TTS changes wanted for now** — native Azure default
  (handoff #3) paused until a future session.
- **HANDOFF (user's asks):** (1) test **GCP TTS** as another voice option — **DONE: `tools/gcp_tts_proxy.py` built + live-verified** (OpenAI-shaped → GCP `text:synthesize` → 16 kHz board-ready WAV; aliases; key from env/secrets.h/SECRETS.md; ALL TESTS PASSED — GCP empirically returns a WAV container already, not raw PCM); live on the board 2026-12-05 (`apitts http://192.168.1.8:8002/v1` + `voice en-US-Neural2-F`), user verdict: "sounds great". (2) **Groq-vs-Azure naturalness review — DONE (ROADMAP-voice §3.3):** Groq renders slower + low-frication (ZCR 11-13%) + thin/high-centroid → the "robotic" is the source voice, board chain exonerated; (3) if Groq stays bad, **make Azure the firmware default** (native SSML adapter so the board needs no PC: `net_http` 2-header path + pure `apiBuildAzureTts` + hop branch + registry default + tests) — pending the user's by-ear Groq re-test (board currently Groq `troy [fast]`).

## What works (verified on hardware)
- **Phase 1 (archived):** S0–S6 built, **S1–S6 hardware-verified** (audio I/O, network module, state machine, UI shell, AI backend); S7 unbuilt. L1–L9 labs done.
- **Phase 2:**
  - **Models (routing) — ✅ DONE + HW-VERIFIED** (host-tested 132/132; v1.10.4 build 37):
    `model`/`ask` commands, tier switching, OpenRouter key armed, C1 STT failover chain, and
    **end-to-end live calls all `HTTP 200`** on Groq LOW/MEDIUM + OpenRouter HARD (both §5.9 #7
    "TLS block" and the oracle `:free`-model truncation were firmware bugs, fixed v1.10.3/v1.10.4).
  - **Hardening — Track C COMPLETE:** A1–A3 + B1 + B2 shipped (v1.5.3/v1.5.4); **C1** failover wiring
    (v1.9.0, hw-exercised), **C2** spoken-name routing (v1.10.0), **C3** mid-pipeline failover policy
    (v1.11.0 — THINK budget guard −929 + session-scoped cooldowns cleared on success).

## What's left
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary
  audit; A4/A6/A7/A8 as effort allows.
- **Avatar (face)**: PLANNED — approach decided (procedural LVGL).
- **Voice**: per-tier TTS voices; amplitude for face.
- **Local AI tier**: NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port number drifts (COM4↔COM5) and only one owner at a time.