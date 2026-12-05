# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-05, END OF SESSION)
- **Tests:** `pio test -e native` → **251/251 PASS** (21 host suites); sanitizer gate `native_san` → **251/251** (clang ASan+UBSan).
- **Build:** `pio run` → **SUCCESS v1.14.1 build 46** (RAM ~55.6%, Flash ~42.2%), **FLASHED 2026-12-05** + live-tested.
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).
- **Handoff asks:** (1) GCP TTS — **DONE** (`tools/gcp_tts_proxy.py`, live-verified, "sounds great");
  (2) Groq-vs-Azure review — **DONE** (§3.3); (3) native-Azure firmware default — **PAUSED** (pending user;
  needs `net_http` 2-header path + pure `apiBuildAzureTts` + hop branch + registry default + tests).

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary audit; A4/A6/A7/A8 as effort allows.
- **Avatar (face):** PLANNED — approach decided (procedural LVGL).
- **Voice:** per-tier TTS voices; mic/playback amplitude for the face.
- **Local AI tier:** NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port drifts (COM4↔COM5) and only one owner at a time.