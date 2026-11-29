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
> Provider/business decisions live in [`ROADMAP-voice.md`](ROADMAP-voice.md).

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
- Reply cap: `AI_JSON_CAP = 32 KB` (small JSON `{"text":"…"}`).
- Provider variants: Azure (`audio/wav` raw, header `Ocp-Apim-Subscription-Key`), GCP (base64 in
  JSON) — see `ai_pipe.cpp` STT dispatch. Default/Groq = OpenAI multipart.

### 4.2 LLM — `POST <base>/chat/completions`, application/json

- Body: `{"model":…,"messages":[{"role":"system",…},{"role":"user","content":…}],…}` via
  `apiBuildChat()`. Key sent as `Authorization: Bearer <key>`.
- Reply cap: `AI_JSON_CAP = 32 KB` (Content-Length JSON).
- Reply parsed with `apiJsonString(…,"content",…)`.

### 4.3 TTS — `POST <base>/audio/speech`, application/json

- Body: `{"model":…,"voice":…,"input":"…","response_format":"wav"}` via `apiBuildTts()`. Key =
  `Authorization: Bearer <key>`.
- Reply cap: **512 KB** — the WAV can be ~96–135 KB.
- **The reply arrives CHUNKED (Groq/OpenAI).** This is the hop that needs section 3.2.
- **WAV quirks (`wavParse`, `src/wav.cpp`):**
  - Groq's Orpheus stamps **`0xFFFFFFFF` ("unknown length")** on the RIFF and/or `data` chunk
    sizes. `wavParse` clamps these to the bytes actually present (never lets `pos` wrap).
  - Orpheus may also use **`WAVE_FORMAT_EXTENSIBLE` (0xFFFE)** with a PCM SubFormat — accepted.
  - The WAV is validated (`wavParse` must yield `dataSize > 0`) before it's swapped into the
    audio path; on failure the worker logs the WAV header as hex for self-diagnosis.

---

## 5. Reply caps summary

| Hop | Cap | Encoding | Size in practice |
|---|---|---|---|
| STT | `AI_JSON_CAP` 32 KB | Content-Length JSON | ~70–120 B |
| LLM | `AI_JSON_CAP` 32 KB | Content-Length JSON | ~0.8 KB |
| TTS | 512 KB | **chunked** WAV | ~96–135 KB |

All reply buffers are PSRAM-backed (`heap_caps_malloc(MALLOC_CAP_SPIRAM)` with internal-malloc
fallback); `readReply` never reads past `cap`.

---

## 6. Failure modes & diagnostics

| Symptom | Meaning | Check |
|---|---|---|
| `tls: ended` printed, then NOTHING (no `STT …`, no BEATs), later PANIC-log | worker froze in/after the STT hop | the PSRAM-heap overrun → see §4.1 / FOUNDATION dev rule §1.6 |
| `[AI] heap integrity before body free: CORRUPT` | heap already scribbled before the STT body free | find the writer that stepped out of bounds |
| `[AI] AI error (code 200) - no reply` + `WAV parse failed … hdr: 2d 34 65 …` | TTS reply is chunked and was truncated (or `wavParse` rejected) | verify chunked de-chunk (§3.2); check the hex header (`"2d4e\r\n"` = chunked, not a WAV) |
| `prev boot CRASHED in AI job (hop STT/LLM/TTS)` on next boot | RTC crash sentinel remembering the last in-flight hop | read `[BOOT]` lines right after power-on |
| `>=400: server rejected …` | provider/HTTP status | read the logged server error body snippet |
| `[NET] netJobStart: … not started` | job refused (wifi/armed/malloc) | see `NETWORK-WORKER-DEBUG-NOTES` |

**Diagnostics are deliberately instrumented** so the board explains itself:
- per-hop markers `[AI] STT transport returned / STT body freed / STT ok / LLM ok / speech ok`,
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

---

## 8. Verification evidence (v1.5.2 build 15, live)

`record` and hold-BOOT push-to-talk both completed end-to-end with audio playback:
- `record`: `STT ok (+1163 ms) → LLM ok (+825 ms) → speech ok: 119110 B wav (3.72 s) → SPEAK → playback done → IDLE`.
- hold-BOOT: `U: What is the capital of Paris?` → `A: (atlas) Paris is the capital city of France.` → **playback done → IDLE**.
- BEATs continuous (no freeze); worker stack high-water **24 792 B (of 32 768)**; `heap integrity before body free: OK`.
- Host suite: `pio test -e native` → **160/160 PASS**.