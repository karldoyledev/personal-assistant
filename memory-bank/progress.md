# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-11-29)
- **Tests:** `pio test -e native` → **218/218 PASS** (19 host suites); sanitizer gate `native_san` → **218/218 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.10.4 build 37** (RAM ~55.6%, Flash ~42.0%). **Board verified on
  v1.10.4 build 37** — Models element FULLY hw-verified (Groq + OpenRouter HARD live `200`s).

## What works (verified on hardware)
- **Phase 1 (archived):** S0–S6 built, **S1–S6 hardware-verified** (audio I/O, network module, state machine, UI shell, AI backend); S7 unbuilt. L1–L9 labs done.
- **Phase 2:**
  - **Models (routing) — ✅ DONE + HW-VERIFIED** (host-tested 132/132; v1.10.4 build 37):
    `model`/`ask` commands, tier switching, OpenRouter key armed, C1 STT failover chain, and
    **end-to-end live calls all `HTTP 200`** on Groq LOW/MEDIUM + OpenRouter HARD (both §5.9 #7
    "TLS block" and the oracle `:free`-model truncation were firmware bugs, fixed v1.10.3/v1.10.4).
  - **Hardening — A1–A3 + B1 + B2 shipped** (v1.5.3/v1.5.4): two memory fixes, host-tested de-chunker, ASan/UBSan gate. **Track C: C1 failover (v1.9.0) + C2 spoken-name routing (v1.10.0) shipped; C1 chain hw-exercised in the v1.10.1 hw-verify.**

## What's left
- **Models (routing) — ✅ DONE + HW-VERIFIED** (v1.10.4 build 37; §5.7 complete). The §5.9 #7 TLS
  blocker was a board heap-headroom problem (`MBEDTLS_ERR_SSL_ALLOC_FAILED`), fixed by moving the LVGL
  framebuffer to PSRAM (v1.10.3); the oracle HARD-tier 400 was a `g_chatModel` truncation (v1.10.4).
- **Hardening C3**: mid-pipeline failover policy (per-hop retry/abort within the THINK budget). **A5** leak tripwire, **B5** live regression gate, **B3** canary audit.
- **Avatar (face)**: PLANNED — approach decided (procedural LVGL).
- **Voice**: per-tier TTS voices; amplitude for face.
- **Local AI tier**: NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port number drifts (COM4↔COM5) and only one owner at a time.