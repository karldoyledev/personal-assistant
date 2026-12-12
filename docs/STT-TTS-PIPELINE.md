# STT → LLM → TTS pipeline — architecture & wire-format reference

> **Why this file exists.** The assistant's "ask it something" flow is three HTTPS hops
> (STT → LLM → TTS) against an OpenAI-compatible provider (Groq primary). This is the
> canonical architecture + wire-format reference for those hops — the *understanding* we
> earned by debugging two hard production bugs (a PSRAM heap overrun and HTTP chunked
> transfer-encoding truncation) in 2026-11-29. If you touch `readReply`, the multipart STT
> body, `apiBuildStt`, or `wavParse`, read the **Transport fundamentals** and **Failure
> modes & diagnostics** sections first.
>
> **Deal with history:** [`CHANGELOG.md`](CHANGELOG.md) (what/when/why, v1.5.2). The older
> S6 design narrative is archived in [`archive/assistant/S6_ai_backend.md`](archive/assistant/S6_ai_backend.md).
> Provider/business decisions live in [`ROADMAP-voice.md`](archive/ROADMAP-voice.md).

---

## 1. Where it lives in the code

| Layer | Files | Testability |
|---|---|---|
| Pipeline orchestration (per-hop timings, provider dispatch, parse) | `src/ai_pipe.{h,cpp}` | **host-tested** (`test/test_ai_pipe`) — Arduino-free, transport injected via `AiHttp`/`AiPlat` |
| Request builders + JSON reader (STT multipart, chat/TTS JSON) | `src/api.{h,cpp}` | **host-tested** (`test/test_api`) |
| WAV parse / build | `src/wav.{h,cpp}` | **host-tested** (`test/test_wav`) |
| HTTP(S) transport + body reader (`readReply`, chunked de-chunk) | `src/net_http.{h,cpp}` | platform glue (ESP32 only) |
| Device platform hooks (clock/alloc/entropy/heap-integrity) | `src/ai_transport.cpp` | ESP32 only |
| Model-tier routing (echo/atlas/oracle → provider base+model+key) | `src/model_registry.{h,cpp}` | **host-tested** |
| Leading spoken-name parsing ("atlas, …" → tier + prompt) | `src/name_extractor.{h,cpp}` | **host-tested** (`test/test_name_extractor`) + wired into `ai_pipe.cpp` (C2, v1.10.0) |

`main.cpp` is the glue: the persistent worker snapshots the live config into an
`AiPipeCfg`, calls `aiPipeRun`, then claims the TTS WAV and plays it (`pollThinkNetResult`).

## 2. Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3"]
        MACH["state_machine (S5)"] -->|"THINK-NET"| GLUE["main.cpp glue"]
        GLUE -->|"NJ_PIPELINE job"| WORK["netWorker (core 1, persistent, 32 KB internal-RAM stack)"]
        WORK -->|"POST multipart(file+model)"| STT["/audio/transcriptions"]
        STT -->|"text"| WORK
        WORK -->|"POST chat JSON"| LLM["/chat/completions"]
        LLM -->|"content"| WORK
        WORK -->|"POST tts JSON"| TTS["/audio/speech"]
        TTS -->|"audio/wav (chunked!)"| WORK
        WORK -->|"tts WAV + U:/A: text"| GLUE
        GLUE -->|"wavParse + play + transcript"| OUT["I2S speaker + chat panel"]
    end
    subgraph Transport["readReply (net_http.cpp)"]
        CL["Content-Length body<br/>exact-length read"]
        CK["Chunked-TE body<br/>de-chunk to 0-length terminator"]
    end
    WORK --> Transport
```

```mermaid
sequenceDiagram
    participant U as User
    participant M as Machine (S5)
    participant W as Worker (main.cpp)
    participant A as AI server (Groq)
    U->>M: hold BOOT, speak, release -> THINK-NET
    M-->>W: start pipeline job (NJ_PIPELINE)
    W->>A: POST /audio/transcriptions (multipart WAV)
    A-->>W: {"text":"..."}  (Content-Length, small JSON, cap 32 KB)
    W->>A: POST /chat/completions (JSON)
    A-->>W: {"choices":[..{"content":"..."}]} (cap 32 KB)
    W->>A: POST /audio/speech (JSON)
    A-->>W: audio/wav  (CHUNKED transfer-encoding, cap 512 KB)
    W-->>M: result ok + tts WAV + U:/A: text
    M-->>U: SPEAK (playback) + U: ... / A: ...
```

---

## 3. Transport fundamentals (READ THIS BEFORE TOUCHING readReply)

The body reader `readReply` (`src/net_http.cpp`) must handle **two different response
encodings**, and mixing them up is exactly what broke TTS.

### 3.1 Content-Length bodies (STT + LLM JSON, LAN echo server)

- The server sends a `Content-Length:` header; `HTTPClient::getSize()` returns that number.
- `readReply` reads **exactly** that many bytes (fast bulk read), then stops.
- Clean, self-terminating; no timing heuristic needed.

### 3.2 Chunked transfer-encoding (Groq/OpenAI TTS audio)

- **Chunked-TE has NO `Content-Length`**; `HTTPClient::getSize()` returns −1. The body is a
  sequence of chunks: `<hex-size>[;<extension>]\r\n<data>\r\n … 0\r\n\r\n` (ends with a
  **0-length chunk** + trailer CRLF).
- `readReply` must **de-chunk**: read each hex size line, copy that many data bytes, skip the
  trailing CRLF, repeat, and stop at the `0` size chunk.
- **Why the old code was wrong (the 2026-11-29 TTS bug):** it treated any unknown-length body
  as "250 ms of silence after the last byte = body done." Chunked streams are sent in bursts,
  so a >250 ms inter-chunk gap made it **truncate the WAV mid-body and keep the raw chunk
  header** (live evidence — the reply began with the hex line `2d 34 65 0d 0a` = `"2d4e\r\n"`).
  The clean WAV never arrived, `wavParse` rejected the fragment, and the assistant reported
  `AI error (code 200) - no reply`.
- **Correct ending rule:** for chunked, the body ends at the `0`-length chunk — **not** at a
  timing heuristic. `readReply` still keeps a hard idle-cap (bounded wait) so a dead/half-open
  stream can't stall, but it never decides "done" from silence for chunked bodies.
- **Where the framing lives:** the parse is the pure **`src/dechunk.{h,cpp}`** module (ROADMAP-hardening
  item B1) — Arduino-free, host-tested by `test/test_dechunk` (18 tests). `readReply` (net_http.cpp)
  bulk-reads the socket into a staging buffer and feeds the decoder; the decoder reports
  `DE_OK` (0-chunk), `DE_OUT_FULL` (cap hit), `DE_MALFORMED` (bad hex / missing CRLF / >8-digit size),
  and never writes past the caller's cap.

### 3.3 Rule of thumb

> A keep-alive TLS connection stays `http.connected() == true` *after* the body, so **you
> cannot use the socket state to detect the end of a body**. Use `Content-Length` when present;
> otherwise assume **chunked** and de-chunk to the `0` terminator. Never infer body-end from a
> fixed silence window.

---

## 4. Per-hop wire formats

### 4.1 STT — `POST <base>/audio/transcriptions`, multipart/form-data

- Parts: `file` (the recorded WAV, `audio/wav`, filename `speech.wav`) + `model`.
- Built by `apiSttLayout()` + `apiBuildStt()` (`src/api.cpp`); layout math is host-tested.
- **`totalLen` is always computed** (head + wav + mid + model + tail); the HTTP body is exactly
  `totalLen` bytes.
- **Boundary discipline (heap-corruption lesson):** `apiBuildStt` must write **only inside**
  `[0, totalLen)`. It writes the closing boundary **binary-exact** (`memcpy` of exactly `tailLen`,
  no trailing NUL). The STT body is still allocated `totalLen + 1` in `ai_pipe.cpp` as an explicit
  safety margin so no writer can ever touch the next heap block. A 1-byte trailing NUL past
  `totalLen` corrupts the next PSRAM block's header → `free()` loops forever → whole-board freeze
  + `PANIC: prev boot CRASHED in AI job (hop STT)`.
- Reply cap: `AI_JSON_CAP` (derived: `AI_REPLY_LEN*2 + 4096` = 20 KB for an 8 KB reply;
  PSRAM-backed) — sized so it never truncates a reply that fits `AI_REPLY_LEN`.
- Provider variants: Azure (`audio/wav` raw, header `Ocp-Apim-Subscription-Key`), GCP (base64 in
  JSON) — see `ai_pipe.cpp` STT dispatch. Default/Groq = OpenAI multipart.

### 4.2 LLM — `POST <base>/chat/completions`, application/json

- Body: `{"model":…,"messages":[{"role":"system",…},{"role":"user","content":…}],…}` via
  `apiBuildChat()`. Key sent as `Authorization: Bearer <key>`.
- Reply cap: `AI_JSON_CAP` (derived `= AI_REPLY_LEN*2 + 4096` = 20 KB; PSRAM-backed; never
  truncates a reply that fits `AI_REPLY_LEN`).
- Reply parsed with `apiJsonStringSoft(…,"content",…)` into `g_jobReplyText[AI_REPLY_LEN = 8192]`.
  A value longer than the buffer is **clipped** (NUL-terminated, logged `LLM reply clipped to N
  chars`) and the pipeline continues — a long answer is NEVER a `-933` failure; it fails only on a
  genuinely malformed/unterminated reply body.

### 4.3 TTS — `POST <base>/audio/speech`, application/json

- Body: `{"model":…,"voice":…,"input":"…","response_format":"wav"}` via `apiBuildTts()` (built
  **incrementally on PSRAM** — no fixed 1 KB escape buffer). Key = `Authorization: Bearer <key>`.
- Input: only the first `AI_TTS_CHARS = 600` chars of the reply are sent to speech. **Cadence hint
  (v1.13.0):** for Orpheus the TTS hop prepends the provider's documented `[fast]` vocal direction to
  the *spoken* text only (`TTS_SPEED_HINT` in `ai_pipe.cpp`, gated on the Orpheus model id) — measured
  41% shorter renders (5.28 s → 3.12 s for "2 plus 2 equals 4.", 2026-12-05); it is never in the
  written reply/transcript and counts against `AI_TTS_CHARS`. Voice is the
  exception to the text chain: the TTS *output* WAV cap is a SECONDS budget — **2 MB ≈ 64 s** of
  16 kHz mono (~43 s if a provider ignores the 16 kHz request and returns 24 kHz). A longer
  spoken clip would be cut at download and play truncated. The written reply stays full
  (`AI_REPLY_LEN`) for the transcript.
- Reply cap: **`AI_TTS_WAV_CAP = 2 MB`** (PSRAM; ~64 s of audio; see §5.1 for the safe ceiling).
- **The reply arrives CHUNKED (Groq/OpenAI).** This is the hop that needs section 3.2.
- **WAV quirks (`wavParse`, `src/wav.cpp`):**
  - Groq's Orpheus stamps **`0xFFFFFFFF` ("unknown length")** on the RIFF and/or `data` chunk
    sizes. `wavParse` clamps these to the bytes actually present (never lets `pos` wrap).
  - Orpheus may also use **`WAVE_FORMAT_EXTENSIBLE` (0xFFFE)** with a PCM SubFormat — accepted.
  - A **`LIST`/`INFO` chunk often precedes `data`** (FFmpeg `Lavf` encoder tag) — `wavParse`
    skips non-fmt/non-data chunks, so the real `dataOffset` is past it (78 on the live capture).
  - **Padding trim (v1.11.1):** Orpheus pads every reply with ~0.69 s leading + ~0.48 s
    trailing near-silence (26% dead air — the "sounds slow" feel). `audioSetWav` (audio_io.cpp)
    runs `src/silence.{h,cpp}` after the rate normalize and moves the parsed data window past
    it zero-copy; the log line `[AUDIO] TTS WAV trimmed <N> ms lead / <M> ms trail silence`
    reports the cut.
  - The WAV is validated (`wavParse` must yield `dataSize > 0`) before it's swapped into the
    audio path; on failure the worker logs the WAV header as hex for self-diagnosis.

---

## 5. Reply caps summary

| Hop | Cap | Encoding | Size in practice |
|---|---|---|---|
| STT | `AI_JSON_CAP` = 2×`AI_REPLY_LEN`+4 KB (20 KB) | Content-Length JSON | ~70–120 B |
| LLM | `AI_JSON_CAP` = 20 KB | Content-Length JSON | ~0.8 KB (long replies clip at `AI_REPLY_LEN` 8 KB) |
| TTS | `AI_TTS_WAV_CAP` 2 MB | **chunked** WAV | ~96–135 KB (≈3–4 s typical; up to 64 s) |

All reply buffers are PSRAM-backed (`heap_caps_malloc(MALLOC_CAP_SPIRAM)` with internal-malloc
fallback); `readReply` never reads past `cap`.

### 5.1 Buffer sizing guide — the two kinds of size, in plain language

> Everything below the "written reply" line is tuned in **one file: `src/ai_buffers.h`**.
> Edit a number → rebuild → flash → type `buffers` at the serial console to see the result.
> Impossible combinations are refused at **compile time** (static_assert), so you can't break it.

- **TEXT is linked by escaping.** The LLM reply body is the reply text written out again as
  JSON, and escaping can DOUBLE it (`\n`, `\"`, …). So the body cap is *derived* from the
  written-reply cap: `AI_JSON_CAP = AI_REPLY_LEN × 2 + 4096`. Want a 16 KB written reply?
  Raise `AI_REPLY_LEN` and the body follows automatically.
- **VOICE is a clock, not a ruler.** The board plays 16 kHz mono ≈ **32 KB per second**, so the
  **2 MB** TTS-WAV cap is ~**64 s** of audio regardless of how many characters you send. A spoken
  clip longer than that is cut at download and plays truncated. So the *spoken* input
  (`AI_TTS_CHARS`) is deliberately ~600 chars, while the *written* reply can be a full page.

| Knob (in `src/ai_buffers.h`) | What it is | Change it to… | Cost / caveat |
|---|---|---|---|
| `AI_TEXT_LEN` 112 chars | your spoken question's transcript | fix a clipped "U:" line | internal RAM (tiny) |
| `AI_REPLY_LEN` **8192** chars | the full WRITTEN answer (master knob) | longer/shorter written replies | internal RAM (~1.5 % per 8 KB) |
| `AI_JSON_CAP` (derived) 20 KB | the raw LLM JSON body | only if your provider adds framing | derived — don't hand-tune |
| `AI_TTS_CHARS` **600** chars | how much is spoken out loud | raise it only with the WAV cap | speaking is capped at ~64 s |
| `AI_TTS_WAV_CAP` **2 MB** | the downloaded TTS audio (a seconds budget) | 3 MB = ~96 s safe max, 4 MB = risky | PSRAM, cheap on 8 MB |

**Workflow for "I want longer spoken answers":** raise `AI_TTS_WAV_CAP` (e.g. to `3UL * 1024UL *
1024UL` ≈ 96 s) first, then raise `AI_TTS_CHARS` to match (~900 chars ≈ 60 s). The compile checks
keep you honest, and peak PSRAM stays under ~5.6 MB of 8 MB.

### 5.2 Testing the buffer limits — what proves each boundary

Buffer limits are tested at **three levels**: compile time (the `static_assert`s in
`ai_buffers.h` run on every build), host unit tests (fast, run in CI on every `pio test -e
native` / sanitizer gate), and the live smoke test (on real hardware with a real provider).

| Limit | Host test (`test_ai_pipe` / `test_api`) | Expected result |
|---|---|---|
| STT transcript > `AI_TEXT_LEN` (112) | `test_stt_transcript_overflow_rejected` | **-921** — strict on purpose: the user's own question is never silently cut |
| LLM reply > `AI_REPLY_LEN` (8192) | `test_llm_long_reply_survives_pipeline` | **200** with reply clipped to 8191 + TTS body capped at `AI_TTS_CHARS` |
| LLM reply == `AI_REPLY_LEN-1` (exact fit) | `test_llm_reply_exact_fill` | **200**, complete, NO "clipped" log |
| LLM body truncated by the transport cap | `test_llm_body_truncated_fails_with_sentinel` | **-933** — a damaged body is never masked as a length clip |
| TTS reply at min-playable boundary | `test_tts_min_playable_boundary` | `44+16` B → **-943**; `44+17` B → **200** |
| TTS WAV fills `AI_TTS_WAV_CAP` (2 MB) | `test_tts_wav_at_max_cap_accepted` | **200**, `wavLen == AI_TTS_WAV_CAP` (ASan proves no overrun) |
| RTC hop sentinel | asserted in the overflow/truncation/exact tests | `STT` / `LLM` / `TTS` — whoever was in flight when it died |
| JSON escape buffer + body builder | `test_api`: long `apiBuildTts` w/ canary, exact-fit soft parse | stays in bounds; canary past `cap` untouched |

**Live (hardware) spots to prod:** the auto-smoke now runs `buffers` and fails on any `-933`/
`-941`/`LLM failed` in the log. Manually: `chat <a long prompt>` (watch for `LLM reply clipped`
/ `speak text clipped` — informational) then `info` before/after to sanity-check `Free PSRAM`,
and `log` to read the ring when you weren't watching.

---

## 6. Failure modes & diagnostics

| Symptom | Meaning | Check |
|---|---|---|
| `tls: ended` printed, then NOTHING (no `STT …`, no BEATs), later PANIC-log | worker froze in/after the STT hop | the PSRAM-heap overrun → see §4.1 / FOUNDATION dev rule §1.6 |
| `[AI] heap integrity before body free: CORRUPT` | heap already scribbled before the STT body free | find the writer that stepped out of bounds |
| `[AI] AI error (code 200) - no reply` + `WAV parse failed … hdr: 2d 34 65 …` | TTS reply is chunked and was truncated (or `wavParse` rejected) | verify chunked de-chunk (§3.2); check the hex header (`"2d4e\r\n"` = chunked, not a WAV) |
| `prev boot CRASHED in AI job (hop STT/LLM/TTS)` on next boot | RTC crash sentinel remembering the last in-flight hop | read `[BOOT]` lines right after power-on |
| `>=400: server rejected …` | provider/HTTP status | read the logged server error body snippet |
| `[AI] failover: STT groq failed (retryable) - cooldown, trying next` | primary STT provider was 429/5xx/transport-refused (incl. the Groq `HTTP -1` WAF/free-quota refusal) | **informational + the fix:** the STT chain moved to the next eligible adapter (azure → gcp); the session continues. Cooldown = 10 s per provider (C1, v1.9.0) |
| `[AI] failover: LLM groq retryable (transport) - no free fallback provider` | the tier's LLM provider refused and no free fallback carries that model id | **C3 DONE (v1.11.0):** the policy is DECIDED - a retryable LLM result cools the provider down (10 s, session-scoped) and fails cleanly with the raw code + class; the retry is the next question. The OpenRouter `:free` rotation / paid backup stay Persona-Lab scope |
| `[AI] AI unreachable (code -1, transport) - all providers failed` | EVERY eligible provider refused (e.g. `HTTP -1`); this is the only place a transport failure can abort a session now | WAN + `ping` fine → provider-side block; wait out the cooldown · WAN down → reconnect |
| `[AI] STT failed: no eligible provider (keys / cooldown / paid)` | no chain member is eligible (no keys / in cooldown / gated by `allowPaid=false`) | insert a key (`key <k>`) or wait; a paid-only chain needs `AI_ALLOW_PAID` = 1 |
| `[NET] netJobStart: … not started` | job refused (wifi/armed/malloc) | see `NETWORK-WORKER-DEBUG-NOTES` |
| `[AI] tier: spoke "atlas" -> atlas [MEDIUM / groq]` | the STT transcript led with a registered tier name — THIS question was routed to that tier (C2, v1.10.0); one-shot, persisted config untouched | **informational + the fix:** the transcript's `A: (atlas) …` label shows the tier that actually answered; a transcript that is only a tier name stays on the default |
| `LLM reply clipped to N chars (cap …)` / `speak text clipped to N chars (reply …)` | **informational** — a long answer was truncated at the written or spoken boundary | nothing to fix; the reply is delivered clipped, not dropped |

### 6.1 Mid-pipeline failover policy (C3) - decided + implemented 2026-12-05, v1.11.0

One action per `aiClassify` bucket, applied on every hop by `src/ai_pipe.cpp` (the
classification itself is pure + host-tested in `src/ai_client.cpp`). The THINK budget
caps the whole thing.

| `aiClassify` bucket | Example codes | Action at the hop | Cooldown window |
|---|---|---|---|
| `AI_RES_OK` | 200/201/204 (any 2xx/3xx) | proceed to the next hop | **clear** the provider's window (a success = recovered) |
| `AI_RES_RETRYABLE` | 429, 500/502/503 (5xx) | **failover** - try the next eligible candidate (STT: `groq -> azure -> gcp`); chain exhausted -> raw code + class, session fails cleanly | **set** (`now + 10 s`, `AI_*_BACKOFF_MS`) |
| `AI_RES_TRANSPORT` | HTTP <= 0 (incl. Groq `HTTP -1` connection-refused on a healthy WAN, Models §5.9 #1) | **failover** - same as RETRYABLE; only after EVERY provider fails does `AI unreachable (code -1, transport) - all providers failed` surface | **set** (10 s) |
| `AI_RES_MISCONFIG` | 401 / 403 (and other 4xx) | **abort on first failure** - bad/missing key, the next provider fails identically; surface "check key" | none |
| `AI_RES_TEXT_ERROR` | 400 / 413 | **abort on first failure** - the body would fail everywhere | none |

**Decisions that make this concrete (the ROADMAP-hardening C3 answers):**

1. **Per-hop retry = FAILOVER to the next candidate - never a blind same-provider retry.**
   A 429/5xx/`-1` means that provider refused a moment ago; an immediate repeat hits the same
   wall and burns the THINK budget with no new information (§5.9 rows 1/3). Each candidate is
   tried at most ONCE per hop. When a hop's chain is exhausted (the LLM/TTS hops carry a single
   candidate today - the tier's provider), the hop fails CLEANLY with the raw code + class, and
   **the retry is the user's next question**: it re-enters the chain the moment the 10 s
   backoff ends.
2. **Cooldown reset timing.** Windows are SESSION-scoped (`main.cpp` owns
   `g_sttCds/g_llmCds/g_ttsCds`, handed into `AiPipeCfg`), so they survive between jobs - PTT
   and the `chat` command share them: a provider that 429'd/refused on the last question is
   genuinely skipped by the next one within the backoff. They are reset
   (`aiClearCooldown` / `aiClearSttCooldown`) the instant a hop SUCCEEDS - a recovered provider
   never waits out a stale window.
3. **`THINK_TIMEOUT_MS` 40 s budget guard.** The pipeline enforces the same wall-clock deadline
   the state machine does (main passes `THINK_TIMEOUT_MS` as `cfg.budgetMs`): before every hop
   attempt / failover step, elapsed >= budget aborts with **-929** (`AI_BUDGET_EXCEEDED`,
   logged `failover: budget guard - deadline reached in <HOP> hop - aborting`). A failover chain
   can never blow past the machine-level THINK ceiling, and a dead-line pipeline stops starting
   new work (no wasted PSRAM reservations) instead of reporting "AI timeout" at 40 s.
4. **Deferred by design:** the OpenRouter `:free` LLM rotation + the paid backup
   (`Data/ai-chain.json`) is Persona-Lab/Voice scope, not yet a firmware candidate list - the
   LLM/TTS hops keep the tier's single provider. When a chain exists there, the loops above
   already implement this policy for it.

**Diagnostics are deliberately instrumented** so the board explains itself:
- per-hop markers `[AI] STT transport returned / STT body freed / STT ok / LLM ok / speech ok`,
- **C1 failover markers** `[AI] failover: STT <adapter> failed (<class>) - cooldown, trying next` — proves which chain member answered and which were skipped/cooled down,
- `tls: ended` (after `http.end()`) pinning transport teardown,
- `heap integrity before body free` **and** `[AUDIO] heap integrity after TTS wav swap / playback stop /
  capture start` (ROADMAP-hardening A3) — integrity gates at every large PSRAM buffer hand-off,
- a hex dump of a rejected WAV header.

---

## 7. Key invariants (the hard-won rules)

1. **Never write past a caller's buffer size**; binary parts are byte-exact (no NUL terminator).
   → FOUNDATION dev rule §1.6 (canary/ASan/heap-integrity gates).
2. **Body end is decided by `Content-Length` or the chunked `0` terminator — never by silence.**
3. **The worker stack is internal DRAM, reserved once at top of `setup()`** (32 KB,
   `NET_JOB_STACK`); a task on a PSRAM stack is unsupported and untested territory.
4. **PSRAM heap metadata is one wrong byte away from a dead system** — exact-size allocs +
   `heap_caps_check_integrity_all` around big buffer ops.
5. **A retryable provider failure is a FAILOVER trigger, never an immediate `AI error`** (C1, v1.9.0;
   **C3 policy, v1.11.0**):
   `429/5xx/transport` (incl. `HTTP -1` connection refused on a healthy WAN — the 2026-11-29 Groq case)
   are classified by `aiClassify` and the STT chain tries `groq → azure → gcp` (each cooled down 10 s
   after a failure) before a session can abort. The retry mechanism is the **candidate chain** (each
   candidate tried once per hop — a blind same-provider retry is deliberately NOT used); cooldown
   windows are session-scoped and **cleared when a hop succeeds**. `401/403` (bad key → "check key")
   and `400/413` (the body would fail everywhere) do NOT fail over. The pipeline enforces
   `THINK_TIMEOUT_MS` itself (−929 budget guard). `allowPaid=false` gates PAID models at the model
   level — the oracle `:free` rotation stays eligible (`aiProviderPaid` × `aiModelFree`).

6. **A leading tier name in the STT transcript routes THIS question to that tier** (C2, v1.10.0):
   `name_extractor` strips the name and the LLM/TTS hops follow the tier's own model/voice/base —
   one-shot, the persisted default/per-step config is untouched; anonymous keeps the armed default.
   The transcript labels the real tier that answered (`A: (atlas) …`).

---

## 8. Verification evidence (v1.5.2 build 15, live)

`record` and hold-BOOT push-to-talk both completed end-to-end with audio playback:
- `record`: `STT ok (+1163 ms) → LLM ok (+825 ms) → speech ok: 119110 B wav (3.72 s) → SPEAK → playback done → IDLE`.
- hold-BOOT: `U: What is the capital of Paris?` → `A: (atlas) Paris is the capital city of France.` → **playback done → IDLE**.
- BEATs continuous (no freeze); worker stack high-water **24 792 B (of 32 768)**; `heap integrity before body free: OK`.
- Host suite: `pio test -e native` → **160/160 PASS**.