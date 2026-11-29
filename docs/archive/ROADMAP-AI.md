# ROADMAP-AI — the STT → LLM → TTS pipeline (unified)

> **ARCHIVED (2026-11-28)** — superseded by the Phase-2 element split: voice pipeline + Persona Lab →
> `../ROADMAP-voice.md` · model routing → `../ROADMAP-models.md`. Kept for the record.
> **Purpose — one roadmap for the whole AI voice pipeline.** Speech→text (**STT**), answer (**LLM**)
> and speech (**TTS**) are treated here as **one 3-step flow**, not three isolated features. This file is
> the single home for how the pipeline works, which providers/models serve each step, and how to explore
> & test it — via the **Persona Lab** browser tool and the LAN `echo_server`. The deep TTS research
> (provider matrix, failover, sample rates) is folded into **Section 3** below. The pipeline runs on the
> board's S6 stage (see [`ROADMAP-MVP.md`](../ROADMAP-MVP.md)) but is studied here independently of the
> board build.
>
> **Related docs:** [`STATUS.md`](../STATUS.md) (where we are) · [`CHANGELOG.md`](../CHANGELOG.md) (history)
> · [`ROADMAP-MVP.md`](../ROADMAP-MVP.md) (board integration) · [`ROADMAP-face.md`](../ROADMAP-face.md) (post-MVP avatar) · [`FOUNDATION.md`](../FOUNDATION.md) (rules/hardware/tooling)
> · `SECRETS.md` (keys — **never** put keys here).
>
> **App source:** `tools/tts_blazor/` (the Persona Lab).

---

## The 3-step flow

```mermaid
flowchart LR
    MIC["Mic (16 kHz)"] --> STT["STT — speech → text"]
    STT --> LLM["LLM — text → answer"]
    LLM --> TTS["TTS — text → speech"]
    TTS --> SPK["Speaker (16 kHz I2S)"]
```

- One provider can cover all three steps (**Groq** = current default), or each step can point at a
  different provider/model — see **§4 Model routing** below for the named-tier registry.
- **Where you can exercise it:**

  | Surface | Runs | Handles |
  |---|---|---|
  | **Firmware (S6)** | ESP32 board | full record→STT→LLM→TTS→speak (hold BOOT, speak) |
  | **`tools/echo_server.py`** | your PC + board over LAN | mimics all three endpoints keyless for board testing |
  | **Persona Lab** (`tools/tts_blazor/`) | browser (PC) | provider/model/voice **exploration + A/B** (TTS/STT/LLM today) |
  | **Raw `curl`** | terminal | per-step API verification (all three verified 2026-11-28) |

---

## Best-fit matrix — providers × STT / LLM / TTS (built-out providers)

| Step | **Groq** (primary) | **Azure F0** | **GCP** | Free fallback if Groq is down |
|---|---|---|---|---|
| **STT** (speech→text) | ✅ Whisper, native 16 kHz | ✅ Speech-to-Text (verify F0 quota) | ✅ Speech-to-Text (small free allowance) | Azure F0 → GCP |
| **LLM** (text→answer) | ✅ `gpt-oss-20b` | ❌ paid (Azure OpenAI) | ❌ paid (Vertex) | **GAP** → add Gemini API / OpenRouter `:free` |
| **TTS** (text→speech) | ✅ `orpheus`, native 16 kHz | ✅ neural ~0.5M chars/mo | ✅ ~1M chars/mo | Azure F0 → GCP |

**Read this as:**
- **Default run = whole pipeline on Groq** (one free key, all steps, native 16 kHz → zero resample).
- **TTS has the most redundancy** — Groq → Azure F0 → GCP (matches the failover chain in §Section 3).
- **STT** — Groq primary; **Azure F0 then GCP** back it up.
- **LLM is the gap** — among these three, **only Groq answers**; Azure/GCP LLM are paid. The best cheap fix is a **4th provider** for LLM: **Gemini API** (`gemini-3.1-flash-lite`, free) or **OpenRouter** (`:free`).
- ⚠️ Verify the **Azure F0 / GCP STT free quotas** before relying on them as STT backups — the Persona Lab wires Azure/GCP for STT and TTS (Azure verified 2026-11-28).

---

## Section 1 — STT (speech → text)

- **API:** OpenAI-compatible `POST <base>/audio/transcriptions` — multipart: `file` (16 kHz mono WAV) + `model`.
- **Models:** `whisper-large-v3-turbo` (Groq default) · `whisper-large-v3`.
- **Providers:** **Groq** (primary, free, verified 200) · **Azure F0** / **GCP** (STT backups — see the best-fit matrix above; verify free quota) · Gemini can accept audio input natively (needs an adapter).
- **Current:** default is Groq on the board; verified via `curl` and through the S6 firmware.
- **Test:** board PTT → transcribe; `tools/echo_server.py` returns `{"text": …}` keyless; or `curl` the endpoint.
- **Gotchas:** needs **real speech** (a pure tone transcribes as `"."`).
- **Persona Lab:** wired for STT in the lab app (Groq Whisper + Azure + GCP) **and an LLM chat A/B pane** (Groq / Gemini / OpenRouter with a live model catalog) — the TTS-only caveat above is outdated.

## Section 2 — LLM (text → answer)

- **API:** OpenAI-compatible `POST <base>/chat/completions` — JSON `{model, messages:[{role,content}]}`.
- **Models:** `openai/gpt-oss-20b` (Groq default) · `openai/gpt-oss-120b` · `gemini-3.1-flash-lite` (free tier) · OpenRouter `:free` models.
- **Providers:** **Groq** · **Gemini** (via `apichat`) · **OpenRouter** (per-step base).
- **Current:** Groq default; `chat <text>` tests this step alone on the board.
- **Rotation config (2026-11-28):** the Persona Lab's **Auto** strategy uses `tools/tts_blazor/TtsPersonaLab/Data/ai-chain.json` — **LLM = OpenRouter free-model rotation → cheap paid backup `deepseek/deepseek-v4-flash`; STT/TTS = groq → azure → gcp**. Live analysis + the current `:free` roster: [`docs/LLM-openrouter-rotation.md`](../LLM-openrouter-rotation.md).
- **Gotchas:** Gemini `gemini-3.8-flash` can `503` on overload → use `gemini-3.1-flash-lite`; a cleared key (after reflash) causes `400`.
- **Persona Lab:** an LLM chat A/B is a natural next extension (see below).

---

## Section 3 — TTS (text → speech)

> Deep provider research, the ranking matrix, failover design and the Persona Lab app are folded in
> below. (Previously this was tracked as a standalone TTS file; it is now unified under the full
> STT → LLM → TTS flow.)


### 1. Current decisions (the TL;DR / outcomes)

| # | Decision | Details |
|---|---|---|
| 1 | **Primary TTS = Groq** | `canopylabs/orpheus-v1-english`, voice `troy`. Free, **native 16 kHz** mono WAV = the board's I2S rate → **zero firmware change**; already the firmware default (`src/main.cpp`). |
| 2 | **Failover chain (priority)** | **Active (built out):** `[groq → azure F0 → gcp]`. **Full vision:** `[groq → (pi-local, *future* → [`ROADMAP-pi-local.md`](../ROADMAP-pi-local.md)) → azure F0 → edge-tts → gcp → aws → gemini (reserve) → openrouter (paid-gated)]` |
| 3 | **`allowPaid = false`** | **Q1 answered (2026-11-28):** *free is best + use many times*. Gemini is demoted to **reserve/emergency only** because its 10‑requests/day cap fails the "use it a lot" test. |
| 4 | **Interactive console built** | The **TTS Persona Lab** — a C# / Blazor `tools/tts_blazor/` app that proxies all TTS calls **server-side** (keys never reach the browser), wires **5 providers** (Groq, Gemini, OpenRouter, Azure, Google Cloud TTS), A/B-comparisons, 16 kHz board-preview resample, and an automated self-test (`verify_tts_flow.ps1`). |
| 5 | **Naming gotcha** | "**Groq**" (our free provider) ≠ "**Grok**"/xAI (`x-ai/grok-voice-tts-1.0`, paid via OpenRouter). |

---

### 2. The matrix of options (provider-ranking matrix)

Weighted 0–10 per criterion → 0–100. Weights reflect *this board*: native 16 kHz I2S,
free-first, keys stay server-side. Verified/live-tested 2026-11-28.

| Criterion | Weight | Why |
|---|---|---|
| **Free / cost** | 25 | "free is best" (2026-11-28) — paid tiers are opt-in/gated |
| **Volume (allowance)** | 25 | "use many times" — quota caps (Gemini 10/day) hurt badly |
| **Board fit** (native 16 kHz) | 20 | Groq = zero change; 24 kHz tiers need resample |
| **Setup friction** (card / extra key / Pi / SSML) | 10 | Azure needs card + region; Pi needs setup |
| **Voice quality / expressiveness** | 10 | Persona realism |
| **Reliability** (documented API, no breakage) | 10 | edge-tts is undocumented → fragile |

| Tier | Free (25) | Volume (25) | Board (20) | Setup (10) | Qual (10) | Reliab (10) | **Score** |
|---|---|---|---|---|---|---|---|
| **Groq** | 10 | 9 | 10 | 10 | 7 | 9 | **94** |
| **Raspberry Pi local** (Piper/Kokoro) | 10 | 10 | 9 | 6 | 6 | 9 | **89** |
| **Azure F0** | 8 | 9 | 8 | 4 | 10 | 9 | **82** |
| **edge-tts** | 10 | 10 | 6 | 8 | 7 | 3 | **80** |
| **GCP TTS** | 8 | 8 | 6 | 4 | 9 | 9 | **74** |
| **AWS Polly** | 8 | 7 | 6 | 5 | 7 | 9 | **71** |
| **Gemini TTS** | 10 | 3 | 6 | 9 | 8 | 8 | **70** |
| **OpenRouter** | 4 | 7 | 6 | 8 | 8 | 7 | **63** |

**Resulting priority order (full vision failover chain):** Groq → Raspberry Pi local → Azure F0 →
edge-tts → GCP → AWS → Gemini → OpenRouter.

> ⚠️ **Active priority today (2026-11-28): Groq → Azure F0 → GCP** — these are wired in the Persona Lab.
> Raspberry Pi local is **not set up yet** → tracked separately:
> [`ROADMAP-pi-local.md`](../ROADMAP-pi-local.md) (self-hosted TTS **+ STT** on a Pi over LAN).

> Gemini drops hard because its 10/day cap *fails the "use many times" test* despite being free —
> it's a reserve/emergency voice only (2026-11-28 user steer).

Matrix notes (live-verified 2026-11-28):

- **OpenRouter** exposes **39 speech models**, but `/audio/speech/models` carries **no pricing/free
  flag and no `:free` variants** → treated as **per-use paid / opt-in**. Key (live): **$50/mo budget**
  (spent ~$0.003 after TTS tests, remaining $49.997, resets monthly) + **1000 free-model-requests/day**
  (LLM-centric, *not* TTS). Ranks mid-table as a *breadth* tier, not a free tier.
- **Gemini** free TTS = **10 requests/day** → strong *reserve voice*, weak *workhorse*; output is
  24 kHz → needs resample for the board.
- **Azure F0** ≈ 0.5 M chars/mo, best voices, needs billing card + region + SSML.
- **Piper / Kokoro** (self-host) = unlimited + offline (ESP32-S3 port exists) → the long-term ceiling.
- **Raspberry Pi local** (planning 2026-11-28): a Pi runs Piper/Kokoro at 16 kHz → serves the ESP32
  over LAN as a free, unlimited, offline tier; ranks **#2** once deployed. **Not set up yet** — tracked
  in [`ROADMAP-pi-local.md`](../ROADMAP-pi-local.md).

**Open calibration questions** (answers update the weights/scores): *1)* must the pipeline stay 100 %
free, or is paying acceptable? *2)* single-persona voice consistency vs multi-voice variety? *3)* is
offline/on-device a real goal vs cloud-only? *4)* realistic talk volume (≤10/day vs >100/day)?
*5)* if latency/16 kHz-native conflicts with voice quality, which wins?
---

### 3. Investigated providers (API shapes, sample rates, free tiers)

### 3.1 Verified working ("HAVE")

| # | Provider | Model(s) | Endpoint shape | Sample rate | Free tier | Status |
|---|---|---|---|---|---|---|
| 1 | **Groq** | `canopylabs/orpheus-v1-english` | OpenAI-compat `POST /audio/speech` | **16 kHz** mono ✅ | 10 RPM / 100 RPD / 1.2K TPM | ✅ verified 200 (2026-11-28) |
| 2 | **Google Gemini** (same key) | `gemini-3.8-flash-tts`, `-lite-tts`, `gemini-3.1-flash-tts-preview`, `gemini-2.5-flash-preview-tts`, `gemini-2.5-pro-preview-tts` | native REST `:generateContent` + base64 | **24 kHz** mono (fixed) | free tier | ✅ verified 200 (2026-11-28) |
| 3 | **Google Cloud TTS** | `en-US-Neural2-F/C/J/A`, `en-GB-Neural2-B`, `en-AU-Neural2-B`, `en-US-Standard-C` | `POST /v1/text:synthesize` (`LINEAR16`) | **16 kHz** mono (board-ready) | free ~1M chars/mo (Neural2) | wired in the Persona Lab |
| 4 | **Azure** | neural voices (`en-US-EmmaNeural` etc.) | `POST /cognitiveservices/v1` (SSML) | **16 kHz** mono (`riff-16khz-16bit-mono-pcm`) | F0 ~0.5M chars/mo | wired in the Persona Lab |
| 5 | **Wit.ai** | — | — | — | — | ❌ **no TTS exists** (STT + NLU only) |

### 3.2 To TRY / build out next (ranked)

| Priority | Provider | Endpoint | Why / fit | Cost | Caveat |
|---|---|---|---|---|---|
| 1 | **OpenRouter TTS** | OpenAI-compat `POST /api/v1/audio/speech` | **One key, 39 models** from many vendors; exactly the ROADMAP-2 multi-provider registry shape; firmware per-step `apitts`/`ttsmodel`/`voice` already supports it | $1 new-account credit; then per-model pricing | Needs an OpenRouter key; voices/params vary per model; some models return higher sample rates |
| 2 | **Kokoro-82m** (open weights) | self-host gateway | Great quality ~82M params; MIT; offline-capable on LAN | free | MP3/24k default → need 16k or resample in gateway |
| 3 | **edge-tts** | local gateway, no key | Truly free, Microsoft neural voices (roadmap §4 fallback) | free | Undocumented endpoint can break; MP3 → gateway must decode |
| 4 | **ElevenLabs** direct | REST `/v1/text-to-speech/{voice}` | Best perceived quality | free tier ≈ 10k credits/mo, no card | Separate API shape (adapter); some formats paid |
| 5 | **Piper** (local) | self-host gateway | Completely offline fallback | free | Needs a gateway box; less expressive |

OpenRouter speech catalog highlights (live `GET https://openrouter.ai/api/v1/audio/speech/models`, 39 models):
`google/gemini-3.8-flash-tts` · `google/gemini-2.5-flash-tts` · `qwen/qwen3-tts-1.7b` ·
`hexgrad/kokoro-82m` · `canopylabs/orpheus-3b-0.1-ft` · `x-ai/grok-voice-tts-1.0` ·
`elevenlabs/eleven-v4` · `elevenlabs/eleven-v4-turbo` · `deepgram/aura-2` ·
`microsoft/mai-voice-2` · `fish-audio/s2.1-pro` · `bytedance-seed/seed-tts-3-0` · etc.

---

### 4. Access & keys on this machine

> Keys themselves live in git-ignored `SECRETS.md` — only *presence/status* is shown here.

| Provider | Key | Notes |
|---|---|---|
| `groq` | ✅ | primary — native 16 kHz (no resample) |
| `gemini` | ✅ | backup — 10 req/day, 24 kHz → resample |
| `openrouter` | ✅ (added 2026-11-28) | per-use *paid* → opt-in only |
| `azure` | ✅ (added 2026-11-28) | F0 ≈ 0.5M chars/mo; Billing card + region + SSML |
| `gcp` | ✅ (added 2026-11-28) | Google Cloud TTS, free ~1M chars/mo (Neural2) |
| `raspberry-pi-local` | ⏳ not set up | self-host Piper/Kokoro (TTS) + whisper (STT) on a Pi → unlimited + offline; serve ESP32 at 16 kHz over LAN — see [`ROADMAP-pi-local.md`](../ROADMAP-pi-local.md) |
---

### 5. Failover loop design (`provider: "auto"`)

**Loop = priority + eligibility, not blind round-robin:**

- **Active chain (2026-11-28, built out):** `[groq → azure → gcp]` with **`allowPaid=false`**.
  Pi-local slots in **above azure once deployed** (ranks #2) — see [`ROADMAP-pi-local.md`](../ROADMAP-pi-local.md).
- **Full vision:** `[groq → (pi-local, future) → azure F0 → edge-tts → gcp → aws → gemini → openrouter(paid-gated)]`.
- Before each try skip: **no key** · **in cooldown** (cached 429/backoff window) ·
  **misconfigured** (401/403 bad key) · **paid when `allowPaid=false`**.
- Failure classes: **retryable** (429/5xx/timeout → cooldown + exp. backoff, try next) ·
  **misconfig** (skip) · **text-error** (400/413 → abort, *no* fallback — next provider would fail identically).
- Bounded: chain ≤ 4, overall wall-clock ≤ 60 s (keeps the board THINK animation finite).
- Reports `X-TTS-Failover: groq→gemini` (chain traversed) + `X-TTS-Provider` (who answered); full
  failure returns a per-provider aggregate + a `retryAfter` hint / suggested next action.
- Mode: **priority** by default; optional **round-robin** to spread usage across free quotas.
- **Q1 answered 2026-11-28:** *free is best + use many times* → `allowPaid=false`; scores reweighted (see §2).

---

### 6. The TTS Persona Lab app — the outcome: APIs & tests built out

The interactive console we actually **built** to explore/tune TTS: **`tools/tts_blazor/`**
(`TtsPersonaLab/`), a .NET 10 / ASP.NET Core app. It replaced the retired Python console
(`tools/tts_server/`) and the retired `.ps1` CLI testers (`tools/tts/*.ps1`), which have been
**removed**.

### 6.1 Why Blazor without Blazor interactivity

The UI is a **single static page** (`wwwroot/index.html`, vanilla JS) that calls plain JSON/audio
APIs. The .NET 10 interactive/static-assets layer repeatedly failed on this machine (500s, empty
`blazor.web.js`), so we kept the same server-side-proxy architecture as the Python console — no
SignalR circuit to silently die. The page detects a dead server via a heartbeat and shows an offline
banner.

### 6.2 Run / stop it

```powershell
# from tools/tts_blazor/ — publishes (Release) into ./publish then serves http://localhost:5178
run_tts_lab.cmd
# stop
powershell -ExecutionPolicy Bypass -File .\stop_tts_lab.ps1
# or run directly / on a custom port
cd tools/tts_blazor/TtsPersonaLab
dotnet run --urls http://127.0.0.1:5199
```

Publishing is required (not plain `dotnet run`): the dev static-assets host throws on
`wwwroot\_framework\blazor.web.js`.

### 6.3 Endpoints (the API surface)

| Endpoint | Purpose | Notes |
|---|---|---|
| `GET /` | the UI | statically served `wwwroot/index.html` |
| `GET /api/status` | keys present + provider catalogs + OpenRouter live catalog | `keys.{groq,gemini,openrouter,azure,gcp}` |
| `GET /api/providers` | provider directory & matrix from `Data/providers.json` | single source of truth for the ranking card |
| `GET /api/openrouter-usage` | live free-req/day + $ budget from OpenRouter `/key` | cached ~1 min |
| `POST /api/tts` | synthesize | body `{provider,text,voice,model,format,sampleRate,speed?,resample?,resampleRate?}` → audio + `X-TTS-*` headers |
| `GET /api/audio/{id}` | playback stream (with Range/206 support) | in-memory cache |
| `POST /api/browser-log` | browser error capture | appended to `%LOCALAPPDATA%\TtsPersonaLab\browser-errors.log` |
| `GET /api/health` | live heartbeat for the offline banner | |

`POST /api/tts` response headers: `X-TTS-Id`, `X-TTS-Provider`, `X-TTS-Model`, `X-TTS-Voice`,
`X-TTS-Format`, `X-TTS-Native-Rate`, `X-TTS-Out-Rate`, `X-TTS-Ms`.

### 6.4 Providers wired + per-provider knobs (in the page)

| Provider | Adjustable | Board output | Notes |
|---|---|---|---|
| **Groq** | voice (autumn/diana/hannah/austin/daniel/troy), model (EN/AR), sample_rate (16k/24k), response_format (wav/mp3), vocal directions in text | **16 kHz** native | directions = real "personality" control: `[cheerful] [whispers] [laughs] [sighs] [angry] [sad] [yells] [excited] [slow] [fast]` |
| **Gemini** | voice (Kore/Puck/Charon/Fenrir/Aoede/Leda/Orus/Zephyr), model | **24 kHz** fixed → use Resample-to-16k | free tier = **10 req/day** |
| **OpenRouter** | model (live catalog), per-model voice list, response format, speed slider, sample rate | per model | one key → many vendors |
| **Azure** | voice (neural names) | **16 kHz** fixed (`riff-16khz-16bit-mono-pcm`) | F0 ~0.5M chars/mo |
| **Google Cloud TTS** | voice (Neural2/Standard) | **16 kHz** fixed (`LINEAR16`) | free ~1M chars/mo |

The page's **"Resample to 16 kHz"** checkbox does a linear-interpolation downsample server-side so
you hear exactly what the ESP32 16 kHz I2S will play (Groq is already native 16 kHz).

### 6.5 Tests

- **`verify_tts_flow.ps1`** (or double-click `verify_tts_flow.cmd`) — the **button-flow self-test**.
  It simulates clicking **🔊 Synthesize & play**: serves the page, checks it has the button
  (`synthBtn`), reads `/api/status`, POSTs the exact JSON `collectConfig()` builds to `/api/tts`, then
  proves the returned file is non-empty, structurally valid (RIFF/WAV), decodable by the Python `wave`
  module, at the expected sample rate, and content that is **speech, not static** (peak/RMS + zero-crossing
  heuristics). Starts the server itself if it's down. Results → console +
  `%LOCALAPPDATA%\TtsPersonaLab\verify.log`; **exit code 0 = playable**.
- **Live monitoring**: `requests.log` (every request) + `browser-errors.log` (front-end exceptions) +
  `server-stdout.log` / `server-stderr.log`, all in `%LOCALAPPDATA%\TtsPersonaLab\`.

### 6.6 Known issue fixed (2026-11-28)

Selecting **Google TTS (gcp)** and clicking Synthesize returned audio (HTTP 200) but the page then
threw `Cannot read properties of undefined (reading 'replace')` in `synth()`: the gcp (and azure)
panels have **no `model` element**, so `cfg.model` was `undefined` and `.replace()` on it crashed
after a successful render. Fixed in `wwwroot/index.html` by defaulting `model`/`voice` to `''`.

### 6.7 Source layout

| File | Purpose |
|---|---|
| `Program.cs` | minimal API app (`/api/status`, `/api/tts`, `/api/audio/{id}`, `/api/health`, `/api/browser-log`, request log) + static file serving |
| `Services/TtsProxy.cs` | provider calls (Groq/Gemini/OpenRouter/Azure/GCP), WAV parse, 24k→16k linear resampler, catalogs, openrouter usage |
| `Services/TtsKeyStore.cs` | key loading (env → `keys.json` → `SECRETS.md`) |
| `Services/AudioCache.cs` | in-memory audio id store for playback/shelf |
| `Models/TtsModels.cs` | request/result/catalog DTOs |
| `wwwroot/index.html` | the entire UI — static HTML + vanilla JS |
| `Data/providers.json` | the provider-ranking matrix data (single source of truth for the directory card) |
---

### 7. Firmware mapping / defaults

- Compile-time defaults (baked in, currently Groq): `src/main.cpp` → `AI_API_BASE`,
  `AI_API_KEY`, `AI_TTS_MODEL` (`canopylabs/orpheus-v1-english`), `AI_TTS_VOICE` (`troy`).
- Runtime overrides (persisted to NVS): `apitts` / `key` / `ttsmodel` / `voice`. Use `key ` (empty)
  to clear.

---

### 8. Appendix — verified API details

### Gemini TTS — native REST only (verified 2026-11-28)

The OpenAI-compatible base (`https://generativelanguage.googleapis.com/v1beta/openai/audio/speech`)
returns **404** — Gemini TTS is only exposed through `generateContent`:

```jsonc
// body.json
{
  "contents": [{ "parts": [{ "text": "Hello from the ESP32 assistant." }] }],
  "generationConfig": {
    "responseModalities": ["AUDIO"],
    "speechConfig": { "voiceConfig": { "prebuiltVoiceConfig": { "voiceName": "Kore" } } }
  }
}
```

```powershell
curl.exe -X POST "https://generativelanguage.googleapis.com/v1beta/models/gemini-3.8-flash-tts:generateContent?key=$GEMINI_KEY" `
  -H "Content-Type: application/json" --data-binary "@body.json" -o tts.json
# -> candidates[0].content.parts[].inlineData = { mimeType: "audio/wav", data: "<base64>" }
```

- Decode `data` (base64) → mono **24 kHz** WAV (fixed rate — no 16 kHz option on this API).
- Models available on that key: `gemini-3.8-flash-tts` (verified), `gemini-3.8-flash-lite-tts`,
  `gemini-3.1-flash-tts-preview`, `gemini-2.5-flash-preview-tts`, `gemini-2.5-pro-preview-tts`.
- Prebuilt voices: `Kore` (verified), plus `Puck`, `Charon`, `Fenrir`, `Aoede`, `Zephyr`, etc.
- **Gemini free-tier TTS quota = 10 requests/day** per model — hit 429 after a day of testing; resets
  ~daily. Fine as a backup, not for voice-shopping.

### Groq TTS (verified 2026-11-28)

```bash
curl -X POST https://api.groq.com/openai/v1/audio/speech \
  -H "Content-Type: application/json" -H "Authorization: Bearer $GROQ_KEY" \
  -d '{"model":"canopylabs/orpheus-v1-english","input":"Hello.","voice":"troy","response_format":"wav","sample_rate":16000}' \
  -o reply.wav
```

Returns `audio/wav`. **`sample_rate: 16000` matters** — Groq defaults to 24 kHz, which the board's
16 kHz I2S would play 1.5× fast. Groq also exposes `canopylabs/orpheus-arabic-saudi` (Arabic voices)
on the same key.

### Azure TTS (SSML, wired)

```http
POST https://{region}.tts.speech.microsoft.com/cognitiveservices/v1
Ocp-Apim-Subscription-Key: {key}
X-Microsoft-OutputFormat: riff-16khz-16bit-mono-pcm      # 16 kHz board-ready
Content-Type: application/ssml+xml
```
Body is SSML `<speak><voice name="en-US-EmmaNeural">…</voice></speak>`.

### Google Cloud TTS (wired)

```http
POST https://texttospeech.googleapis.com/v1/text:synthesize?key={key}
Content-Type: application/json
{"input":{"text":"…"},"voice":{"languageCode":"en-US","name":"en-US-Neural2-F"},
 "audioConfig":{"audioEncoding":"LINEAR16","sampleRateHertz":16000}}
```
Returns `{"audioContent":"<base64>"}` — decode to a 16 kHz mono PCM WAV (board-ready).
---

## Section 4 — Voice (per-tier voices & voice-as-primary)

The audio path (record → STT → LLM → TTS → play) **is** the pipeline in Sections 1–3 and is already the
Phase-1 MVP. "Voice" as a *post-MVP* item is two things:

- **Per-tier voices** — each model tier (low/med/hard) can map to its **own TTS voice**, so a "hard"
  answer sounds different from a quick "low" one. This is a **TTS/provider** concern → it's part of
  **§5 Model routing** (each `ModelEntry` carries its own `tts` model/voice).
- **Voice-as-primary interaction** — e.g. wake word, barge-in, continuous dialog. **Deferred**;
  push-to-talk (hold BOOT) remains the MVP interaction.
- **Amplitude for the face** — expose mic/playback **amplitude** while speaking so the avatar moves its
  mouth in sync → feeds [`ROADMAP-face.md`](../ROADMAP-face.md).

---

## Section 5 — Model routing (named low / medium / hard tiers)

### 5.1 Concept
A small **name → model** table. The user refers to a model by name; the registry resolves it to a
provider + model id. **Unknown or empty name → default LOW.**

```cpp
// src/model_registry.h  (pure, Arduino-free, host-testable)
enum class Tier { LOW, MEDIUM, HARD };
enum class Provider { GROQ, OPENROUTER, GEMINI };  // GEMINI = future adapter slot

struct ModelEntry {
  const char* name;    // "echo" | "atlas" | "oracle"
  Tier        tier;
  Provider    provider;
  const char* llm;     // OpenAI-compatible model id, e.g. "qwen/qwen3.8-27b"
  const char* stt;     // e.g. "whisper-large-v3-turbo"
  const char* tts;     // e.g. "canopylabs/orpheus-v1-english"
};

ModelEntry modelByName(const char* name);   // unknown/empty -> default LOW entry
```

### 5.2 Default registry (free-tier)
| Name | Tier | Provider | LLM model | STT | TTS |
|---|---|---|---|---|---|
| `echo` *(default when unnamed)* | **LOW** | Groq | `qwen/qwen3.8-27b` | `whisper-large-v3-turbo` | `canopylabs/orpheus-v1-english` |
| `atlas` | MEDIUM | Groq | `openai/gpt-oss-120b` | `whisper-large-v3-turbo` | `canopylabs/orpheus-v1-english` |
| `oracle` | HARD | OpenRouter | `deepseek/deepseek-r1` | `whisper-large-v3-turbo` | `canopylabs/orpheus-v1-english` |

### 5.3 How the user picks a name
1. **Spoken prefix (primary):** after STT, a `name_extractor` checks the leading word — `"atlas, how do I..."` → `atlas` + prompt `"how do I..."`. No match → LOW.
2. **Serial CLI (secondary):** extend `cli.h` — `model` (show default), `model <name>` (switch default), `ask <name> <prompt>` (one-shot).
3. **Transparency:** the transcript shows which model answered — `reply (atlas): ...`.

### 5.4 Secrets
API keys live in a **git-ignored `src/secrets.h`**, loaded into the registry at boot. Never in the registry table or committed code.

### 5.5 New modules (dev rule §1.6) & host tests
All pure (no Arduino/hardware deps) → compile + unit-test on the host (`pio test -e native`, Unity).

| Module | Purpose | Host test suite |
|---|---|---|
| `src/model_registry.h/.cpp` | Name → provider+model table; default LOW; case-insensitive lookup | `test/model_registry/` |
| `src/name_extractor.h/.cpp` | Leading-word alias parsing from STT text (`"atlas, …"` → atlas; else LOW) | `test/name_extractor/` |
| `src/ai_client.h/.cpp` | Per-provider request builder (OpenAI-compatible `/chat/completions`, `/audio/transcriptions`, `/audio/speech`); Gemini adapter slot; no TLS inside | `test/ai_client/` |

### 5.6 Stage mapping (into Phase 1 stages)
| Phase 1 stage | Addition |
|---|---|
| S3 Network | `ai_client` skeleton; TLS; per-provider base URLs + auth headers |
| S5 State machine | accent colour per tier; model name into the transcript line |
| S6 AI backend | **model_registry + name_extractor + ai_client** live calls to Groq/OpenRouter |
| S7 Polish | per-provider errors (429 / timeout), key rotation |

### 5.7 Acceptance
- [ ] `model_registry`: unknown/empty name → LOW default (host test green).
- [ ] `name_extractor`: `"atlas, …"` → atlas; `"what is …"` → LOW (host test green).
- [ ] End-to-end voice call on Groq (record → STT → LLM → TTS → play) and on OpenRouter (HARD tier).
- [ ] Transcript shows the model name (`reply (atlas): …`).
- [ ] Keys are in git-ignored `src/secrets.h` (never committed).
- [ ] New suites pass `pio test -e native`; device build `pio run` SUCCESS.

### 5.8 Risks & deferred
| Item | Risk / why deferred |
|---|---|
| Gemini adapter | Native REST, not OpenAI-shaped → deferred adapter slot; do not block. Gemini TTS (24 kHz) is a *reserve* voice (see §3 TTS / §8 appendix) |
| edge-tts fallback | Undocumented Microsoft endpoint, can break; only via a tiny gateway if ever needed |
| Free-tier rate limits | Can throttle (429) — THINK animation covers latency; S7 adds per-provider error handling |