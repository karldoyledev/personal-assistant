# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> Canonical sources: [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) · [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full decision/action history, newest first). Keep this a lean pointer; do not duplicate the 49 KB changelog.

## Current snapshot (2026-11-29)
- **Tests:** `pio test -e native` → **179/179 PASS** (17 host suites); sanitizer gate `native_san` → **179/179 under clang (ASan+UBSan)**.
- **Build:** `pio run` → **SUCCESS v1.5.4 build 18** (RAM ~58.6%, Flash ~41.8%).

## What works (verified on hardware)
- **Phase 1 (archived):** S0–S6 built, **S1–S6 hardware-verified** (audio I/O, network module, state machine, UI shell, AI backend); S7 unbuilt. L1–L9 labs done.
- **Phase 2:**
  - **Models (routing) — BUILT** (host-tested 132/132): tier registry (echo/atlas/oracle), `model`/`ask` commands, `ai_client` failover. **HW-verify still pending.**
  - **Hardening — A1–A3 + B1 + B2 shipped** (v1.5.3/v1.5.4): two memory fixes, host-tested de-chunker, ASan/UBSan gate.

## What's left
- **Models hw-verify**: end-to-end Groq + OpenRouter HARD (fill `src/secrets.h` first).
- **Hardening C1/C2**: wire built `ai_client` failover + `name_extractor` into firmware. **A5** leak tripwire, **B5** live regression gate.
- **Avatar (face)**: PLANNED — approach decided (procedural LVGL).
- **Voice**: per-tier TTS voices; amplitude for face.
- **Local AI tier**: NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port number drifts (COM4↔COM5) and only one owner at a time.