# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **UPDATES MOST FREQUENTLY** (every session). Canonical source of truth: [`docs/STATUS.md`](../docs/STATUS.md) — keep this file a pointer; do not duplicate it.

## Current focus (as of 2026-11-29)
- **Active roadmap = Phase 2 (elements).** Cross-cutting **hardening track** in progress.
- **Models (routing) element = BUILT** (host-tested, 132/132) — **next: hardware-verify** end-to-end on Groq + OpenRouter.
- **Hardening (A/B) = shipped:** A1–A3 + B1 + **B2 ASan/UBSan gate** (179/179 under clang).

## Recent changes
- **v1.5.4 (build 18):** host-tested chunked de-chunker (`src/dechunk`) + broader heap-integrity gates (A3/B1); ASan/UBSan gate live (B2).
- **v1.5.3:** two latent memory-safety fixes (apiJsonEscape NUL, audioCapturePump memcpy).
- **v1.5.1 → v1.5.2:** network-worker task (persistent 48 KB stack), real STT→LLM→TTS, chunked-WAV fix, RTC crash sentinel.
- Model routing (v1.5.0): `model`/`ask` commands, tier registry (echo/atlas/oracle), `ai_client` failover, `name_extractor`.

## Immediate next steps
1. **HW-verify Models:** flash latest build, fill `src/secrets.h` from `SECRETS.md`, run `model`/`model atlas`/`ask`, end-to-end Groq + OpenRouter HARD.
2. **C1/C2 (hardening):** wire built `ai_client` failover + `name_extractor` into firmware.
3. **A5/B5 (hardening):** leak tripwire + live regression gate.
4. **Avatar (face):** build pure `face` module + LVGL widget.
5. **Voice:** per-tier TTS voices; expose mic/playback amplitude for the face.

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.