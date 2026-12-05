# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-12-05)
- **Tests:** `pio test -e native` → **251/251 PASS** (21 host suites); sanitizer gate `native_san` → **251/251 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.14.1 build 46** (RAM ~55.6%, Flash ~42.2%). Board runs
  **v1.14.0 build 45** (flashed + live `ttshint`/`voice` A/B 2026-12-05). v1.13.0 build 44 + v1.11.x
  were the earlier flashes; build 46 not flashed yet.
- **Voice naturalness A/B (by ear):** fast=robotic · none=slow/stretched · cheerful=better-flow-but-
  robotic · hannah=really slow. The "really slow" hannah case was a REAL bug (v1.12.0 anomaly retry
  misfiring on natural 46-54% quiet, doubling the hop to 9.5 s) — **fixed in v1.14.1 build 46** by
  adding a per-char cadence bound to the pause-packed rule. Digital path stays proven clean (correct
  pace, no clipping). Remaining levers: `volume` (not A/B'd yet) + more voices.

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