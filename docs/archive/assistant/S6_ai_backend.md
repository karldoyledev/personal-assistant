# S6 — AI backend integration (OpenAI-compatible STT → LLM → TTS)

## Goal
Wire in the real cloud AI backend. S5's THINK currently does one raw "POST WAV,
play whatever comes back" upload; S6 replaces that with a true OpenAI-compatible
**STT → LLM → TTS** pipeline, renders the question/reply as `U:`/`A:` chat
lines, and — like S3/S5 — falls back to the local echo whenever the backend is
unreachable, unconfigured, or errors. The **S5 state machine is unchanged and
still fully drives the session**; S6 only swaps what THINK does with the network.

## Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3 (S6)"]
        MACH["state_machine (S5)"] -->|"THINK-NET"| GLUE["main.cpp glue"]
        GLUE -->|"NJ_PIPELINE job"| WORK["async worker (core 0)"]
        WORK -->|"POST multipart(file)"| STT["/audio/transcriptions"]
        STT -->|"text"| WORK
        WORK -->|"POST chat JSON"| LLM["/chat/completions"]
        LLM -->|"content"| WORK
        WORK -->|"POST tts JSON"| TTS["/audio/speech"]
        TTS -->|"audio/wav"| WORK
        WORK -->|"tts WAV + U:/A: text"| GLUE
        GLUE -->|"play + transcript"| OUT["I2S speaker + chat panel"]
    end
    subgraph Pure["src/api.cpp (host-tested)"]
        B["builders: STT multipart, chat/tts JSON"]
        P["parser: apiJsonString text/content"]
    end
    WORK --> B
    WORK --> P
```

## Sequence diagram (primary flow — push-to-talk through the AI)

```mermaid
sequenceDiagram
    participant U as User
    participant M as Machine (S5)
    participant W as Worker (main.cpp)
    participant A as AI server
    U->>M: hold BOOT, speak, release -> THINK-NET
    M-->>W: start pipeline job (NJ_PIPELINE)
    W->>A: POST /audio/transcriptions (multipart WAV)
    A-->>W: {"text":"what is the capital of france?"}
    W->>A: POST /chat/completions (JSON)
    A-->>W: {"choices":[{"message":{"content":"Paris."}}]}
    W->>A: POST /audio/speech (JSON)
    A-->>W: audio/wav
    W-->>M: result ok + tts WAV + U:/A: text
    M-->>U: SPEAK (playback) + U: ... / A: ...
```

## Interface map

| Item | Value / format | Notes |
|---|---|---|
| Endpoint base | `api <url>` e.g. `http://192.168.1.14:8000` / `https://api.openai.com/v1` | runtime config; bare host → `http://` |
| API key | `key <k>` (empty clears) | optional; `Authorization: Bearer` when set |
| STT | `POST <base>/audio/transcriptions`, multipart(file + model) | model `whisper-1` |
| LLM | `POST <base>/chat/completions`, JSON | model `gpt-4o-mini`, temperature 0.7 |
| TTS | `POST <base>/audio/speech`, JSON (`response_format: wav`) | model `tts-1`, voice `alloy` |
| Job | `NJ_PIPELINE` on the async worker | one job at a time (S3 pattern) |
| Transcript | `U: <text>` (cyan) and `A: <text>` (green) | `chat.h` classifies the tags |
| Fallback | offline / no endpoint / any error → S5 stub echo | machine unchanged |

New serial: `api <url>` (pipeline base), `apistt`/`apichat`/`apitts <url>`
(per-step bases, empty = use `api`), `key <k>`, `chatmodel`/`sttmodel`/`ttsmodel`
/`voice` overrides, and `chat <text>` (test just the LLM step).

### Provider presets (all OpenAI-compatible, one key each unless noted)

| Provider | Commands | Covers |
|---|---|---|
| **Groq** (fast, cheap) | `key <groq>` · `api https://api.groq.com/openai/v1` · `sttmodel whisper-large-v3-turbo` · `chatmodel openai/gpt-oss-20b` · `ttsmodel canopylabs/orpheus-v1-english` · `voice troy` | **STT + LLM + TTS** (full voice loop, one base) |
| **Gemini** (free tier) | `key <gemini>` · `apichat https://generativelanguage.googleapis.com/v1beta/openai/` · `chatmodel gemini-3.1-flash-lite` | LLM only (no STT/TTS endpoints) |
| **OpenRouter** (free models) | `key <openrouter>` · `apichat https://openrouter.ai/api/v1` · `chatmodel nvidia/nemotron-3-ultra-550b-a55b:free` | LLM only |

## Design decisions
- **Keep the S5 machine single-job contract.** The machine still sees *one*
  async job per THINK and awaits a single result; the worker internally runs the
  three-call pipeline and returns (tts WAV, ok). This is the lowest-risk way to
  add AI — the whole S5 automaton, its phases, deadlines and tests are untouched
  and still verifiable on hardware.
- **Pure `api` module for bytes + parsing** (dev rule §1.6): the STT multipart
  layout, chat/TTS JSON bodies and the tiny `"key": "value"` reader live in
  `src/api.h/.cpp` and are host-tested; the HTTP transport stays in glue. This
  keeps all wire-format decisions testable without a network.
- **No echo / no beep — a warning flashes on screen instead** (S0 change): when
  there is no endpoint (`api` unset), the board is offline, the HTTP call fails,
  or the reply is unparsable, the board flashes a red banner with the reason on
  the TFT (blinks ~1.5 s, stays ~4 s, auto-hides) and returns to IDLE. The old
  S3/S5 fallback that played the user's own recording back was removed so the
  user is never confused by hearing their own voice.
- **`U:`/`A:` are rendered at THINK-complete.** Both lines appear together just
  before playback rather than streaming the question mid-THINK — a deliberate MVP
  simplification (intermediate-result streaming is a Phase-2 task).
- **Config is persisted in NVS** (`api`/`key`/per-step bases/models/voice/post URL
  are saved on every change and restored at boot). Previously RAM-only, so any
  power-cycle or reflash silently dropped the board back to the echo fallback
  until the user re-typed the config — now set once and it stays (erase NVS or
  send the command again to change it).
- **Keyless LAN testing without a cloud key** — `tools/echo_server.py` now serves
  the three endpoints with canned-but-valid responses, so the pipeline can be
  exercised end-to-end on the LAN (and the whole flow verified in the monitor).

## Build evidence
- `pio test -e native` → **98/98 PASS** (new `api` suite = 14 tests; `cli` grew
  for `api`/`key`; all prior suites green).
- `pio run` → **SUCCESS.** RAM **56.6%** (185,572 B) · Flash **41.1%** (1,374,975 B)
  — +~0.5 KB RAM / +~5 KB Flash over S5 for the AI module + JSON parsing.
- `tools/echo_server.py` smoke-tested over HTTP (non-interactive): `/ping` → 200
  `pong`; `POST /v1/chat/completions` → JSON with `content` (parses clean);
  `POST /v1/audio/speech` → `audio/wav`, `RIFF` header; `POST
  /v1/audio/transcriptions` → extracted the `file` part and returned `{"text":…}`.

## On-hardware verification (PlatformIO serial monitor, dev rule §1.6)
1. Start the LAN echo server: `python tools/echo_server.py` (note the base URL
   it prints, e.g. `http://192.168.1.14:8000`).
2. Flash + power-cycle; open the serial monitor.
3. `api http://192.168.1.14:8000` → `[AI] http://192.168.1.14:8000`, then `net`
   → `AI base` listed. (`key` optional for the LAN server.)
4. `info` → boot banner **`S6 AI pipeline | boot OK`**.
5. **Hold BOOT ≥ 600 ms, speak, release** → `LISTEN (PTT hold)` → `record done`
   → `THINK (PTT release)` → the server log shows STT→LLM→TTS → `AI TTS WAV …
   -> SPEAK` → chat shows **`U: What is the capital of France?`** and
   **`A: The capital of France is Paris.`** (green) → a 1.5 s tone plays →
   `playback done` → `IDLE`.
6. Cancel mid-THINK/SPEAK (press again) → `IDLE (PTT cancel)`.
7. Offline / `api` unset → red warning flashes on the TFT (e.g. `AI offline - no
   network`) and the machine returns to IDLE — no audio is played.
8. A real cloud provider: `api https://api.openai.com/v1` + `key sk-…`, then
   repeat step 5 (STT/LLM/TTS against OpenAI).

## Issues & fixes
| Issue | Fix |
|---|---|
| `api.cpp` `snprintf` undeclared on device build | include `<cstdio>` (host test passed only because its `.cpp` already pulled it in) |
| `HTTPClient::sendRequest` body param is non-`const` in core 3.3.x | `const_cast<uint8_t*>` at the call site (matches the existing S3 POST) |
| `apiEndpointUrl` doubled the separator `...//audio/...` when base ended and path began with `/` | collapse the duplicate `/` in `apiEndpointUrl` (+ regression test) |
| `apiJsonString` trimmed only trailing whitespace, stuck leading spaces | also left-trim the extracted value; test asserts `"Hello world."` |
| Slow 3-call cloud pipeline could exceed the old 10 s THINK deadline | raise `THINK_TIMEOUT_MS` 10000 → 30000 |
| `chat` returned `400` with no obvious cause | the RAM-only `key` was cleared by a reflash → Gemini: `400 "Missing or invalid Authorization header."` (verified: no-auth/wrong-key both return 400) | re-enter `key` + `apichat` after every flash; `chat` now logs the server's error body so 400/401/404 are self-explanatory |
| Gemini `gemini-3.8-flash` / `gemini-flash-latest` → `503 high demand` (transient free-tier overload) | 503 verified from the PC with the correct key | use `gemini-3.1-flash-lite` (returns 200); retry on 503 |
| Board `chat` failed at exactly ~8 s on thinking models | the 8 s `HTTP_TIMEOUT_MS` was shorter than Gemini's answer time | `HTTP_TIMEOUT_MS` 8000 → 30000 (+ `readReply` idle cap 8 s → 30 s) |

## Acceptance
- [ ] Pure `api` module (STT multipart, chat/TTS JSON, JSON reader, endpoint join, escaping) + 14 host tests — `pio test -e native` **98/98 PASS**
- [ ] PTT/record run the STT→LLM→TTS pipeline when `api` is set and online
- [ ] `U:`/`A:` transcript lines rendered (chat tint) before playback
- [ ] Fallbacks intact: offline/no-endpoint → S5 stub echo; pipeline error → echo
- [ ] `api`/`key` commands + help/`net` output
- [ ] `tools/echo_server.py` serves the three endpoints (verified over HTTP)
- [ ] Device build clean (RAM 56.6% / Flash 41.1%)
- [ ] On-hardware verify via monitor (checklist above)
- [ ] Devlog follows Track B template (Mermaid)

## Next
- **S7 — Polish**: errors surfaced on-screen, wake via button/hold, battery on the
  header already lives, boot animation, and optionally persist `api`/`key`.
  See [`README.md`](README.md) stage index.

> Note: S5 on-hardware verification is still pending (you plan to flash & run S5
> later). Because S6 is on top of the same source, flashing the S6 build also
> contains the full S5 state machine — the two can be verified together, or S5
> first via the older build.