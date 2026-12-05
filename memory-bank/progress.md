# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-12-05)
- **Tests:** `pio test -e native` → **247/247 PASS** (21 host suites); sanitizer gate `native_san` → **247/247 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.13.0 build 44** (RAM ~55.6%, Flash ~42.2%). Board was verified on
  **v1.10.4 build 37** — Models element FULLY hw-verified (Groq + OpenRouter HARD live `200`s).
  **v1.11.0 build 38 (smoke-20261205-155744.log) + v1.11.2 build 42 (smoke-20261205-173416.log)
  flashed 2026-12-05; v1.12.0 build 43 + v1.13.0 build 44 built + host-tested, not yet flashed/hw-run.**
- **TTS "slow + distorted" — RE-INVESTIGATED (v1.13.0):** the earlier "provider render" conclusion was
  confirmed with a LIVE A/B AND shown to be fixable: the plain request is deterministic (two draws
  byte-identical — 169 030 B / 5 279 ms for "2 plus 2 equals 4.", voice `troy`), and the documented
  `[fast]` direction cuts it to 3 119 ms (−41%) with a clean shape. **Fix:** `TTS_SPEED_HINT "[fast] "`
  prepended to the Orpheus-gated spoken text in the TTS hop (never the transcript). The 2.045×-length
  pause-packed draws (10.1 s / 52.7% quiet) are the separate non-determinism the **v1.12.0 anomaly
  retry catches — but neither build 43 nor 44 is flashed yet** (board still runs v1.11.2).
  247/247 native + sanitizer; build 44 not flashed.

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