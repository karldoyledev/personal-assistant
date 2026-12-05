# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-12-05)
- **Tests:** `pio test -e native` → **246/246 PASS** (21 host suites); sanitizer gate `native_san` → **246/246 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.12.0 build 43** (RAM ~55.7%, Flash ~42.1%). Board was verified on
  **v1.10.4 build 37** — Models element FULLY hw-verified (Groq + OpenRouter HARD live `200`s).
  **v1.11.0 build 38 (smoke-20261205-155744.log) + v1.11.2 build 42 (smoke-20261205-173416.log)
  flashed 2026-12-05; v1.12.0 build 43 built + host-tested, not yet flashed/hw-run.**
- **TTS "slow + distorted" — ROOT CAUSE FOUND (v1.12.0):** the 17:34 "much worse" turn was a
  Groq Orpheus **2.045×-length render** of the same text (board 345 670 B / 10.11 s / 52.7% quiet
  post-trim vs a PC repro of the same request minutes later at 169 030 B / 5.28 s / ~27% quiet).
  Provider-side non-determinism, not the board (v1.11.2 diff = one log line) and not a clock issue.
  **Fix: content-anomaly retry** — `wavAnomalous()` (wavstats.h, <40 ms / >=90% silent / >45%
  dead-air on >=2 s) in the ai_pipe TTS hop re-POSTs a broken draw ONCE (budget-guarded); the
  second draw is played even if still bad. 246/246 native + sanitizer; build 43 not flashed.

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