# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-12-05)
- **Tests:** `pio test -e native` → **250/250 PASS** (21 host suites); sanitizer gate `native_san` → **250/250 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.14.0 build 45** (RAM ~55.6%, Flash ~42.2%). Board was verified on
  **v1.10.4 build 37** — Models element FULLY hw-verified (Groq + OpenRouter HARD live `200`s).
  **v1.11.0 build 38 (smoke-20261205-155744.log) + v1.11.2 build 42 (smoke-20261205-173416.log)
  flashed 2026-12-05; v1.13.0 build 44 flashed 2026-12-05 (smoke-20261205-181400.log — `[fast]`
  cadence hint live, pacing verified); v1.14.0 build 45 built + host-tested, not yet flashed.**
- **Voice naturalness: digital path PROVEN + tunable now.** The v1.13.0 live turn logged
  `playback done: 2360 ms audio in 2291 ms wall` (DMA-ring tail, not a clock error), peak −1.8 dBFS,
  0% near-full — the SAME 16 kHz WAV the PC plays, so "not natural vs PC" = the analog chain
  (speaker/codec/gain) + delivery/voice choice. **v1.14.0 = `ttshint <d>` (runtime Orpheus
  direction, NVS) + `volume <0-100>` (live codec gain, NVS) for by-ear A/B.** The 2.045×-length
  "pause-packed" draws are covered by the v1.12.0 anomaly retry (build 43 unflashed until 45 lands).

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