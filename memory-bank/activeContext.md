# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **UPDATES MOST FREQUENTLY** (every session). Canonical source of truth: [`docs/STATUS.md`](../docs/STATUS.md) — keep this file a pointer; do not duplicate it.

## Current focus (as of 2026-12-05)
- **Active roadmap = Phase 2 (elements).** Cross-cutting **hardening track** in progress.
- **TTS "slow + distorted" — RE-INVESTIGATED with live data (v1.13.0, build 44).**
  Root cause chain (all verified this session): **digital chain correct** (WAV 16 kHz mono, clean,
  correct pace, no clipping — 0.00% near-full-scale; codec clock ratio + mono-left slot verified);
  **the "slow" is Groq Orpheus's DEFAULT CADENCE, deterministic**: the exact firmware request
  ("2 plus 2 equals 4.", voice `troy`) returns **169 030 B / 5 279 ms** (two draws byte-identical;
  matches the v1.11.2 PC analysis of 5279.8 ms exactly) — a human takes ~1.5–2 s to say that.
  The documented `[fast]` vocal direction cuts it to **3 119 ms (−41%)** live. Fixed: the TTS hop
  now prepends `TTS_SPEED_HINT "[fast] "` to the SPOKEN text only (Orpheus-gated, counts toward
  `AI_TTS_CHARS`, never in the transcript). The 2.045×-length "pause-packed" draws (10.1 s / 52.7%
  quiet) are the separate non-determinism that the **v1.12.0 anomaly retry already catches — but
  builds 43/44 are NOT flashed** (board still runs v1.11.2, which also predates the anomaly retry).
  "Distorted" is NOT digital clipping; it's the breathy `troy` texture + likely analog-chain
  overdrive at codec volume 90 (flagged, not changed). **247/247 native + sanitizer; `pio run`
  SUCCESS v1.13.0 build 44. Not flashed.**
- **Models (routing) element = ✅ DONE — BUILT + FULLY HW-VERIFIED** (v1.10.4 build 37, all §5.7 boxes
  checked). Live on the board: `model`/`model echo|atlas|oracle`/`ask`, OpenRouter key armed, C1 STT
  failover chain proven, and **end-to-end calls return `HTTP 200` on Groq LOW/MEDIUM and OpenRouter
  HARD** (real replies: "2 + 2 equals 4", "Paris is the capital of France.", "3 + 3 equals 6"; a voice
  STT→LLM session also completed). Two live-found firmware bugs fixed: **v1.10.3** LVGL framebuffer →
  PSRAM (TLS was failing `MBEDTLS_ERR_SSL_ALLOC_FAILED` — free-internal-heap shortfall, §5.9 #7) and
  **v1.10.4** model-name buffers 32→64 (the `:free` model was truncated → OpenRouter 400).
- **Hardening (A/B/C) = ⚡ Track C COMPLETE.** A1–A3 + B1 + B2 (218 at the time, 222 now, 246 now)
  shipped; **C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0) all shipped** — the hardening track's
  functional wiring is DONE. Next hardening: A5/B5 (leak tripwire + live gate), then B3.

## Recent changes
- **v1.13.0 (build 44):** TTS "still slow + distorted" — re-investigated with a LIVE provider A/B
  (see "Current focus"): the plain request is byte-identical/5.28 s (deterministic slow), the `[fast]`
  direction is 3.12 s. New `TTS_SPEED_HINT "[fast] "` prepended to the ORPHEUS-gated spoken text in
  the ai_pipe TTS hop (never the transcript; counts toward `AI_TTS_CHARS`); +1 host test
  (`test_tts_body_carries_speed_hint_but_reply_is_clean`). **247/247 native + sanitizer; `pio run`
  SUCCESS v1.13.0 build 44. Not flashed.** Volume 90 untouched (L6 mic-echo tuning) — flagged.
- **v1.12.0 (build 43):** TTS content-anomaly retry — `wavAnomalous()` (wavstats.h: <40 ms PCM,
  >=90% silent >=250 ms, or >45% dead air >=2 s) wired into the ai_pipe TTS hop: a broken 2xx WAV
  (the 2×-length Orpheus draw) is re-POSTed once (same body, budget-guarded) before playback;
  2nd draw always plays. Every hop logs `[AI] TTS stats:` (ms, peak, quiet%). **246/246 native +
  sanitizer; `pio run` SUCCESS v1.12.0 build 43. Not flashed.**
- **v1.11.2 (build 42):** definitive PC↔board TTS A/B (see "Current focus" above) + new pure
  `src/wavstats.{h,cpp}` (peak/near-full/quiet/ms, one-pass) wired into `audioSetWav` → every AI
  reply logs `[AUDIO] TTS stats: <ms> ms, peak <x.x> dBFS, <p>% near-full, <q>% quiet` + WARNINGs for
  clipping (≥5% near full scale), mostly-dead-air (>60% quiet), absurdly-short (<50 ms) replies.
  **238/238 native + sanitizer; `pio run` SUCCESS v1.11.2 build 42. Not flashed** (relay owns the COM port).
- **v1.11.1 (build 41):** "TTS sounds very slow" — reviewed + fixed. A **live** Groq Orpheus call
  with the firmware's exact body returned PCM mono **16 kHz** (sample-rate correct — the v1.5.6/7
  normalizer is not the issue), but the reply was **26% dead air** (~0.69 s leading + ~0.48 s
  trailing near-silence). New pure module **`src/silence.{h,cpp}`** (windowed trim, threshold 120)
  wired into `audioSetWav` **zero-copy** (`[AUDIO] TTS WAV trimmed …`), plus playback pacing
  diagnostics (`playback done: N ms audio in M ms wall (K short I2S writes)`) and an `audioPlayStop`
  DMA-ring drain guard so a cancelled clip is never freed while the I2S DMA still reads it. `test/test_silence` (8)
  + `test_wav` real-Groq-shape test; fixed the two C3 clang warnings (`ep.key[0]`) that broke
  `test_native_san.ps1` under PS 7.3+. **231/231 native + sanitizer**; `pio run` SUCCESS.
- **v1.11.0 (build 38):** C3 — mid-pipeline failover policy DECIDED + IMPLEMENTED (policy table in
  STT-TTS-PIPELINE §6.1): retryable/transport = failover to the next candidate (no blind same-provider
  retry); 401/403 + 400/413 = abort on first failure; OK = proceed + clear the provider's cooldown.
  **THINK budget guard INSIDE the pipeline** (`cfg.budgetMs` = `THINK_TIMEOUT_MS` 40 s) → -929
  (`AI_BUDGET_EXCEEDED`); cooldowns are **session-scoped** (`g_sttCds/g_llmCds/g_ttsCds` in main,
  passed via `AiPipeCfg`) and **cleared on success** (`aiClearCooldown` + new `aiClearSttCooldown`).
  `pio test -e native` + `tools\test_native_san.ps1` → **222/222 PASS** (test_ai_pipe 30/30 incl. +4
  C3 tests; test_ai_client +clear-window cases).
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
0. **A5/B5 (hardening):** leak tripwire + live regression gate together (one smoke-test run). (A6/A7/A8 as
   effort allows — A6's "allocate readReply by body size" and A7's allocator consolidation are adjacent
   to the v1.10.3 PSRAM work and would trim PSRAM churn. Then **B3** canary audit.)
1. **Avatar (face):** build pure `face` module + LVGL widget.
2. **Voice:** per-tier TTS voices; expose mic/playback amplitude for the face.
3. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (documented as the C3
  deferral — a candidate list would drop straight into the existing per-hop policy loops).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.