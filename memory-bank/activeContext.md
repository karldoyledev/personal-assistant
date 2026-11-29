# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **UPDATES MOST FREQUENTLY** (every session). Canonical source of truth: [`docs/STATUS.md`](../docs/STATUS.md) — keep this file a pointer; do not duplicate it.

## Current focus (as of 2026-11-29)
- **Active roadmap = Phase 2 (elements).** Cross-cutting **hardening track** in progress.
- **Models (routing) element = ✅ DONE — BUILT + FULLY HW-VERIFIED** (v1.10.4 build 37, all §5.7 boxes
  checked). Live on the board: `model`/`model echo|atlas|oracle`/`ask`, OpenRouter key armed, C1 STT
  failover chain proven, and **end-to-end calls return `HTTP 200` on Groq LOW/MEDIUM and OpenRouter
  HARD** (real replies: "2 + 2 equals 4", "Paris is the capital of France.", "3 + 3 equals 6"; a voice
  STT→LLM session also completed). Two live-found firmware bugs fixed: **v1.10.3** LVGL framebuffer →
  PSRAM (TLS was failing `MBEDTLS_ERR_SSL_ALLOC_FAILED` — free-internal-heap shortfall, §5.9 #7) and
  **v1.10.4** model-name buffers 32→64 (the `:free` model was truncated → OpenRouter 400).
- **Hardening (A/B) = shipped:** A1–A3 + B1 + **B2 ASan/UBSan gate** (218/218 under clang).
- **Hardening Track C = SHIPPED + hw-exercised.** C3 (mid-pipeline failover policy) is next.

## Recent changes
- **v1.10.4 (build 37):** `g_stt/g_chat/g_ttsModel[32→64]` — found live fixing the oracle HARD tier:
  the `:free` model name `nvidia/nemotron-3-ultra-550b-a55b:free` (39 B) was being truncated by
  `g_chatModel[32]` → `...-a5` → OpenRouter 400. After the fix: `ask oracle What is 3+3? → HTTP 200`
  → "3 + 3 equals 6". **Models element §5.7 fully complete.**
- **v1.10.3 (build 36):** LVGL draw buffer `buf[TFT_W*40]` (25 KB static internal RAM) → PSRAM via
  `allocLvDrawBuf()` (PSRAM→internal→64-px fallback). Free internal heap ~51 KB → ~77 KB; **TLS now
  works** — Groq LOW/MEDIUM `HTTP 200`, live voice STT→LLM `HTTP 200`. Root fix for §5.9 #7.
- **v1.10.2 (build 35):** mbedTLS-error diagnostic `logTlsFailure()` in net_http.cpp — proved the
  HTTPS block was `MBEDTLS_ERR_SSL_ALLOC_FAILED` (-32512), a board heap-headroom problem, NOT ciphers/network.
- **v1.10.0 (build 33):** C2 — `name_extractor` wired into `ai_pipe.cpp` (per-question spoken tier routing before the LLM hop, one-shot; `tierUsed` out → `g_jobModel` → transcript label); +3 host tests; 218/218 native + sanitizer.
- **v1.9.0:** C1 failover wiring; **v1.8.1:** buffer-limit test suite (B4) + exact-fit fix.
- **v1.5.4 (build 18):** host-tested chunked de-chunker (`src/dechunk`) + broader heap-integrity gates (A3/B1); ASan/UBSan gate live (B2).
- **v1.5.3:** two latent memory-safety fixes (apiJsonEscape NUL, audioCapturePump memcpy).

## Immediate next steps
0. **C3 (hardening, next roadmap item):** mid-pipeline failover policy within the THINK budget
   (per-hop retry vs abort-on-first-failure, cooldown reset timing, `THINK_TIMEOUT_MS` 40 s guard) —
   document in STT-TTS-PIPELINE §6/§7, applying Models §5.9 lessons (429/5xx/transport = retry/failover;
   401/403 = misconfig, no retry; 400/413 = abort).
1. **A5/B5 (hardening):** leak tripwire + live regression gate; then **B3** canary audit. (A6/A7/A8 as
   effort allows — A6's "allocate readReply by body size" and A7's allocator consolidation are adjacent
   to the v1.10.3 PSRAM work and would trim PSRAM churn.)
2. **Avatar (face):** build pure `face` module + LVGL widget.
3. **Voice:** per-tier TTS voices; expose mic/playback amplitude for the face.
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.