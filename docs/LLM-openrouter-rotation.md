# LLM rotation on OpenRouter — free models + cheap paid backup (2026-11-28)

Live catalog analysis so the lab's **Auto** chat strategy can ride the free tiers and fall back to a
cheap paid model with real reasoning power. Config lives in
`tools/tts_blazor/TtsPersonaLab/Data/ai-chain.json`.

## Why OpenRouter-only for LLM

OpenRouter is the single key that exposes **both** many rotating `:free` models **and** cheap paid
reasoning models (DeepSeek, Qwen, Gemma…). Groq/Gemini stay the STT side and are reliability/free
options for LLM too, but per the pipeline decision we keep **LLM on OpenRouter**: one key, live
catalog, no per-vendor signups.

## Current `:free` text models (live, 2026-11-28)

Pulled from `GET https://openrouter.ai/api/v1/models`, filtered to text-capable, real `:free` models
(routers/aggregators like `openrouter/auto`, `nvidia/switchyard`, `typesafe/jev-router`,
`~unbiased/pareto-latest`, and Lyria audio/music models are excluded — they aren't free-tier chat).

| Model | Context | Notes |
|---|---|---|
| `nvidia/nemotron-3-ultra-550b-a55b:free` | 1M | biggest free tier; strong generalist (verified 200 2026-11-28) |
| `nvidia/nemotron-3-nano-omni-30b-a3b-reasoning:free` | 256k | 30B MoE, omni + reasoning |
| `nvidia/nemotron-3.5-lightning:free` | 1M | fast tier |
| `nvidia/nemotron-3.5-super-vl:free` | 1M | vision-language + text |
| `google/gemma-4-31b-it:free` | 262k | 31B open model |
| `google/gemma-4-26b-a4b-it:free` | 262k | 26B MoE |
| `baidu/ernie-5.5-flash-preview:free` | 1M | Ernie flash preview |
| `particle-ai/particle-1:free` | 1M | 1M ctx |
| `liquid/lfm-3-1.7b:free` | 262k | tiny/fast |
| `recursive/flint-v1.0:free` | 262k | small/fast |

> Free rosters shift weekly — the lab re-fetches the catalog hourly, and the **Auto** strategy always
> resolves its rotation from the **live** list (config list is only the offline snapshot).

## Cheap paid backup with decent analysis power

`deepseek/deepseek-v4-flash` — DeepSeek V4 Flash, **1M context, $0.09 in / $0.18 out per 1M tokens
(~$0.27/M combined)**. Flash-class DeepSeek is the cheapest "reasoning-ish" analysis model on the
router; a typical 2-sentence device reply costs far below a tenth of a cent.

Alternates if you want more headroom:

| Model | $/1M (in/out) | Context | Why |
|---|---|---|---|
| `qwen/qwen3.7-flash` | 0.03/0.13 | 1M | cheapest flash-class alternative |
| `openai/gpt-oss-120b` | ~0.30 | 131k | re-hosted OSS 120B, known good |
| `deepseek/deepseek-chat` (V3) | 0.26/1.03 | 164k | classic, more expensive output |
| `inclusionai/ling-3.1-flash` | ~0.30 | 1M | cheap 1M flash |

## The rotation strategy (what "Auto" does)

1. Resolve the **live** OpenRouter free list (text-only, routers excluded).
2. Rotation cursor: each Auto call starts at the **next** free model (spreads load, avoids hammering one).
3. On any error/quota for a free model, **advance** to the next free model.
4. After all free models fail, try the **paid backup** (`deepseek/deepseek-v4-flash`).
5. The response reports the **actual model that answered** (`model` field + UI status line).

## STT / TTS chains

Failover order `groq → azure → gcp` (both sides). The lab's Auto options try each in order; the first
provider that answers (transcript / audio) wins, and the UI shows which one did.

| Step | Chain (default) | Notes |
|---|---|---|
| STT | groq (Whisper) → azure → gcp | Groq free primary; Azure/GCP backups |
| TTS | groq (Orpheus) → azure → gcp | Groq free primary; Azure/GCP backups |

## Editing

- `tools/tts_blazor/TtsPersonaLab/Data/ai-chain.json` — chains + paid backup + free snapshot.
- ENDPOINT `GET /api/ai-config` returns the config plus the live-resolved free list (what the UI shows).
- Firmware note: the same per-step model/voice serial commands (`apichat`/`chatmodel`/`voice`) can
  encode this tier on the board; the lab is the source of truth for the values that "Auto" resolves.