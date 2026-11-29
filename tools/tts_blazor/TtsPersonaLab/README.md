# TTS Persona Lab — Blazor / C# edition

The TTS Persona Lab test console, written in **C# + Blazor Server** for .NET 10. It runs a real
ASP.NET Core app that proxies all TTS calls server-side — your API keys never reach the browser.
It replaced the earlier Python console (`tools/tts_server/`) and `.ps1` CLI testers, which have been
**removed** (see [`docs/ROADMAP-voice.md`](../../../docs/ROADMAP-voice.md) §6 for the full context).

## Run it

```powershell
cd tools/tts_blazor/TtsPersonaLab
dotnet run                    # then open http://localhost:5178
# or: dotnet run --urls http://127.0.0.1:5199
```

**Config page:** http://localhost:5178/config.html — shows the AI pipeline chains (LLM free-rotation →
paid backup, STT/TTS failover), the live OpenRouter free list, per-provider LLM catalogs, keys and the
raw `/api/ai-config` JSON. Also linked from the lab header ("⚙ AI pipeline config").

**Start / stop shortcuts** (from `tools/tts_blazor/`):
- start: double-click `run_tts_lab.cmd` — it *publishes* (Release) into `tools/tts_blazor/publish\`
  then runs it on http://localhost:5178. Publishing is required (not `dotnet run`): the .NET 10
  static-assets dev host throws FileNotFoundException on `wwwroot\_framework\blazor.web.js` (a
  virtual asset only materialized by publish) → every framework/scoped asset returns 500.
- stop: `powershell -ExecutionPolicy Bypass -File .\stop_tts_lab.ps1`  (or double-click `stop_tts_lab.cmd`)

## What is adjustable per provider (also shown in the page)

| Provider | Adjustable | Notes |
|---|---|---|
| **Groq** `canopylabs/orpheus-v1-english` | voice (autumn/diana/hannah/austin/daniel/troy), model (EN/AR), sample_rate (16k/24k), response_format (wav/mp3), vocal **directions** in the text: `[cheerful] [whispers] [laughs] [sighs] [angry] [sad] [yells] [excited] [slow] [fast]` | Free: 10 RPM / 100 RPD. 16 kHz = the board's I2S rate. |
| **Gemini** (`gemini-3.8-flash-tts`…) | voice (Kore/Puck/Charon/Fenrir/Aoede/Leda/Orus/Zephyr), model | **Fixed 24 kHz mono WAV** — use the page's *Resample to 16 kHz* to hear the board's preview. ⚠️ **Free-tier TTS quota is 10 requests/day** (verified 2026-11-28, resets ~daily). |
| **OpenRouter** (39 speech models) | model (live catalog), per-model voice list, response format, speed slider (where supported), sample rate | Needs an OpenRouter key (`keys.json` or `OPENROUTER_API_KEY`). One key → many vendors. |

## Keys (server-side, in this order)
1. env vars `GROQ_API_KEY` / `GEMINI_API_KEY` / `OPENROUTER_API_KEY`
2. `keys.json` next to the app (see `keys.json.example`)
3. parsed from `<project>/SECRETS.md` (walked up from the app folder — works out of the box)

## Endpoints (same contract as the old Python server)
- `GET  /` — the static UI
- `GET  /api/status` — keys + provider catalogs + OpenRouter live catalog
- `GET  /api/providers` — full provider directory **plus per-step rankings** (`ranking.stt/llm/tts`)
- `POST /api/tts` — `{"provider","text","voice","model","format","sampleRate","speed","resample","resampleRate"}`
  → audio bytes + `X-TTS-*` metadata headers
- `POST /api/stt` — `{"provider","language","audioB64","model"}` → `{"text","provider","model","ms","message"}` (Groq Whisper, Azure Speech-to-Text or GCP Speech-to-Text; `message` is set when the provider heard nothing, e.g. "no speech detected")
- `POST /api/chat` — `{"provider","message","model","system","temperature","maxTokens"}` → `{"reply","provider","model","ms","tokens"}` (LLM: Groq, Gemini via its OpenAI bridge, or OpenRouter)
- `GET  /api/llm-models` — per-provider chat model catalogs (Groq/Gemini static; OpenRouter live free + cheap list) with defaults
- `GET  /api/ai-config` — AI pipeline rotation/failover config + live-resolved OpenRouter free list (see [`docs/LLM-openrouter-rotation.md`](../../../docs/LLM-openrouter-rotation.md))
- `GET  /api/audio/{id}` — playback stream for audio players

## Layout
| File | Purpose |
|---|---|
| `Program.cs` | minimal API app (`/api/status`, `/api/providers`, `/api/tts`, `/api/stt`, `/api/chat`, `/api/llm-models`, `/api/ai-config`, `/api/audio/{id}`, `/api/health`, `/api/browser-log`) + static file serving |
| `Services/TtsProxy.cs` | provider calls (Groq/Gemini/OpenRouter/Azure/GCP), WAV parse, 24k→16k resampler, catalogs, **per-step rankings**, **STT** (Groq Whisper + Azure + GCP Speech-to-Text), **LLM chat** (Groq / Gemini / OpenRouter + live model catalog), **Auto rotation/failover** (LLM: OpenRouter free → paid backup; STT/TTS: `data/ai-chain.json` chains) |
| `Services/TtsKeyStore.cs` | key loading (env → keys.json → SECRETS.md) |
| `Services/AudioCache.cs` | in-memory audio id store for playback/shelf |
| `Models/TtsModels.cs` | request/result/catalog DTOs |
| `wwwroot/index.html` | the **entire UI** — plain static HTML + vanilla JS (no Blazor interactivity) |

> **Why no Blazor interactivity:** on this machine the .NET 10 interactive/static-assets layer
> repeatedly failed (500s, empty `blazor.web.js`, SRI/integrity blocks). The UI is a single
> static page that calls the plain JSON/audio APIs above — the same architecture as the
> original Python console, so there is no SignalR circuit that can silently die. Keep the
> `run_tts_lab.cmd` window open while using it; the page detects a dead server via a heartbeat
> and shows an offline banner.

## Notes
- The Blazor app is the **primary interactive console** — use it to pick your TTS persona.
- The earlier `tools/tts_server/` (Python) and `tools/tts/*.ps1` testers have been **removed**;
  this app is the single supported console. All TTS findings + outcomes live in
  [`docs/ROADMAP-voice.md`](../../../docs/ROADMAP-voice.md).
