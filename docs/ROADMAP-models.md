# ROADMAP-models — named model routing (low / medium / hard tiers)

> **Purpose — the Models (routing) element of Phase 2.** A small **name → model** table: the user refers
> to a model by name, and the registry resolves it to a provider + model id (STT/LLM/TTS per entry).
> Unknown or empty name → default **LOW**. The voice pipeline ([`ROADMAP-voice.md`](ROADMAP-voice.md))
> calls this to pick providers/models per question.
>
> **Status (2026-11-29): BUILT — host-tested (14 suites / 132 tests), device build SUCCESS
> (RAM 56.9 %, Flash 41.4 %).** `model` / `ask` serial commands wired; per-tier keys in git-ignored
> `src/secrets.h`. Remaining acceptance = on-hardware verify + end-to-end calls (Groq + OpenRouter
> HARD tier) once flashed. [**Models (routing)**]
>
> **Related docs:** [`STATUS.md`](STATUS.md) (where we are) · [`ROADMAP-phase2.md`](ROADMAP-phase2.md) (element index) · [`CHANGELOG.md`](CHANGELOG.md) (history)
> · [`ROADMAP-voice.md`](ROADMAP-voice.md) (the pipeline it feeds) · [`ROADMAP-face.md`](ROADMAP-face.md) (per-tier accent for the avatar) · [`FOUNDATION.md`](FOUNDATION.md) (dev rule §1.6 / tooling)
> · `SECRETS.md` (keys — **never** put keys here).

---

## The registry — model routing (named low / medium / hard tiers)

### 5.1 Concept
A small **name → model** table. The user refers to a model by name; the registry resolves it to a
provider + model ids. **Unknown or empty name → default (the `echo` / LOW entry).** The registry only
carries the *primary* provider + model/voice ids for each tier; per-step **backup/rotation chains**
(STT/TTS `groq→azure→gcp`, HARD-LLM `:free` rotation) live in `Data/ai-chain.json` — one chain config,
not a copy here. The request **wire formats** (multipart/JSON/parsing) already ship in the S6 `src/api`
module; this module never rebuilds them.

```cpp
// src/model_registry.h  (pure, Arduino-free, host-testable)
// TIER_ prefix avoids the Arduino framework's LOW/HIGH macros (this header
// must build for BOTH pio test -e native and the device build).
enum class Tier { TIER_LOW, TIER_MEDIUM, TIER_HARD };
enum class Provider { GROQ, OPENROUTER, GEMINI };  // GEMINI = future adapter slot

struct ModelEntry {
  const char* name;    // "echo" | "atlas" | "oracle"
  Tier        tier;
  Provider    provider;    // primary provider for this tier
  const char* llm;     // OpenAI-compatible LLM model id on that provider
  const char* stt;     // primary STT model id (backups: ai-chain.json)
  const char* tts;     // primary TTS model id (backups: ai-chain.json)
  const char* voice;   // TTS voice for this tier (e.g. "troy")
};

// unknown/empty name -> the default (echo / LOW) entry
ModelEntry modelByName(const char* name);
bool modelIsKnown(const char* name);          // name_extractor membership test
const char* tierName(Tier t);
const char* providerName(Provider p);
const char* providerBaseUrl(Provider p);      // OpenAI-compatible base (public)
const char* providerApiKey(Provider p);       // from git-ignored src/secrets.h
```

### 5.2 Default registry (free-tier) — the single source of truth for tiers

The values below are the **verified 2026-11-28** set — Groq primary (free, one key), **Azure / GCP as the
STT + TTS backups**, HARD LLM = OpenRouter `:free` rotation with a cheap paid backup. Everything else in
the repo points here for "what does a spoken name run?":

| Artifact | Role (canonical) |
|---|---|
| **This table (§5.2)** | **The tier map** — name → tier → primary provider + model ids + voice |
| `Data/providers.json` | Provider × step **matrix data** (renders the Persona Lab ranking card; prose in ROADMAP-voice is its documentation rendering) |
| `Data/ai-chain.json` | **Auto** failover/rotation **chains** — STT/TTS `groq→azure→gcp`, LLM `:free` → `deepseek/deepseek-v4-flash` |
| `docs/LLM-openrouter-rotation.md` | Analysis for the OpenRouter HARD tier |
| Firmware `src/api` + per-step NVS config | Runtime surface that *applies* a selected tier |

| Name | Tier | Provider | LLM model | STT (primary → backups) | TTS (primary → backups) |
|---|---|---|---|---|---|
| `echo` *(default when unnamed)* | **LOW** | Groq | `openai/gpt-oss-20b` | `whisper-large-v3-turbo` → azure → gcp | `canopylabs/orpheus-v1-english` (`troy`) → azure → gcp |
| `atlas` | MEDIUM | Groq | `openai/gpt-oss-120b` | `whisper-large-v3-turbo` → azure → gcp | `canopylabs/orpheus-v1-english` (`troy`) → azure → gcp |
| `oracle` | HARD | OpenRouter | `:free` rotation → `deepseek/deepseek-v4-flash` | `whisper-large-v3-turbo` → azure → gcp | `canopylabs/orpheus-v1-english` (`troy`) → azure → gcp |

> The backup chains (`azure` / `gcp` for STT+TTS) must mirror `Data/ai-chain.json` exactly — **update the
> file, not this table**, if the chain changes.
> The frozen Phase-1 board default (`src/main.cpp`) still bakes `openai/gpt-oss-120b` (the `atlas` LLM);
> once the registry is wired, the anonymous default follows this table (`echo` / LOW).

### 5.3 How the user picks a name
1. **Spoken prefix (primary):** after STT, a `name_extractor` checks the leading word — `"atlas, how do I..."` → `atlas` + prompt `"how do I..."`. No match → LOW.
2. **Serial CLI (secondary):** add `model` (show default), `model <name>` (switch default), `ask <name> <prompt>` (one-shot) to the existing `cli` module — selecting a tier **writes the same per-step NVS fields** (`api`/`apichat`/`key`/`chatmodel`/`voice`) the S6 firmware already persists, so there is one config surface, not two.
3. **Transparency:** the transcript shows which model answered — `reply (atlas): ...`.

### 5.4 Secrets
API keys live in a **git-ignored `src/secrets.h`**, loaded into the registry at boot. Never in the registry table or committed code.

### 5.5 New modules (dev rule §1.6) & host tests
All pure (no Arduino/hardware deps) → compile + unit-test on the host (`pio test -e native`, Unity).
**Reuse first:** the request builders + parsers already exist in `src/api.h/.cpp` (built in S6, 14 host
tests — devlog archived at [`archive/assistant/S6_ai_backend.md`](archive/assistant/S6_ai_backend.md)).
`ai_client` layers multi-provider logic **on top** of those builders; it must not duplicate them.

| Module | Purpose | Host test suite |
|---|---|---|
| `src/model_registry.h/.cpp` | Name → tier → provider + model ids + voice (§5.2 table); case-insensitive lookup; unknown/empty → `echo` (LOW) | `test/model_registry/` |
| `src/name_extractor.h/.cpp` | Leading-word alias parsing from STT text (`"atlas, …"` → atlas; else LOW) | `test/name_extractor/` |
| `src/ai_client.h/.cpp` | **Multi-provider adapter over the existing `src/api` builders**: resolves a tier's base URL + key, runs the three calls, and classifies responses (200 vs 429/401/5xx); Gemini adapter slot reserved. Does **not** rebuild wire formats/parsing | `test/ai_client/` |

### 5.6 Where it plugs in (the archived Phase-1 stages)

> The Phase-1 stages are archived (→ [`archive/ROADMAP-MVP.md`](archive/ROADMAP-MVP.md)); the table below
> records where these pieces were mapped to land. **Note:** the `api` wire-format/builder half already
> shipped in S6 (`src/api`, 14 host tests); what remains for Phase 2 is the tier table + name→tier
> resolution + the multi-provider adapter.
| Phase 1 stage | Addition |
|---|---|
| S3 Network | `ai_client` skeleton; TLS; per-provider base URLs + auth headers |
| S5 State machine | accent colour per tier; model name into the transcript line |
| S6 AI backend | **model_registry + name_extractor + ai_client** live calls to Groq/OpenRouter |
| S7 Polish | per-provider errors (429 / timeout), key rotation |

### 5.7 Acceptance
- [x] `model_registry`: unknown/empty name → LOW default (host test green).
- [x] `name_extractor`: `"atlas, …"` → atlas; `"what is …"` → LOW (host test green).
- [x] `ai_client` reuses `src/api` builders — no duplicated wire format (its suite proves it).
- [x] §5.2 table and `Data/ai-chain.json` chains stay in sync (STT/TTS `groq→azure→gcp`);
      the registry carries row primaries only — chain changes still update the file.
- [ ] End-to-end voice call on Groq (record → STT → LLM → TTS → play) and on OpenRouter (HARD tier) —
      **pending on-hardware verification** (needs flash + keys in `src/secrets.h`).
- [x] Transcript shows the model name (`A: (atlas) …`) when a tier is selected.
- [x] Keys are in git-ignored `src/secrets.h` (never committed).
- [x] New suites pass `pio test -e native` (**132/132, 14 suites**); device build `pio run` **SUCCESS**
      (RAM 56.9 %, Flash 41.4 %).

### 5.8 Risks & deferred
| Item | Risk / why deferred |
|---|---|
| Gemini adapter | Native REST, not OpenAI-shaped → deferred adapter slot; do not block. Gemini TTS (24 kHz) is a *reserve* voice (see §3 TTS / §8 appendix) |
| edge-tts fallback | Undocumented Microsoft endpoint, can break; only via a tiny gateway if ever needed |
| Free-tier rate limits | Can throttle (429) — the THINK animation covers latency; the voice pipeline adds per-provider error handling |

### 5.9 Provider failure examples observed (Groq) — the "look into this" list

Real provider failures hit on this board (all 2026-11-29 unless noted). Each row shows the **exact
grep-able log signature**, what it means, and what the Models/failover work must do about it. Rows
1–3 are **open** (need `ai_client` wiring — ROADMAP-hardening Track C); rows 4–6 are **fixed
historicals**, kept here as regression guards.

| # | When / how seen | Log signature (grep for this) | Meaning | Desired behaviour |
|---|---|---|---|---|
| 1 | **Live smoke 19:31** (v1.8.1): `chat` to Groq refused while `ping` (example.com) returned HTTP 200; the SAME call returned HTTP 200 at 16:12 → **fixed by C1 (v1.9.0)** | `[NET] HTTP -1 after +26 ms` + `tls: end - 0 B read` + `[AI] chat failed (code -1)` | **`HTTP -1` = connection refused at TCP/TLS** (`HTTPC_ERROR_CONNECTION_REFUSED`) — provider blocking / WAF / free-quota escalation. WAN is fine (ping OK). No HTTP status ever arrives, so the `>=400:` body-snippet path never fires | **DONE v1.9.0 (C1):** `aiClassify(-1)` → `AI_RES_TRANSPORT` → retryable → STT fails over `groq → azure → gcp`, cooldown on each refusal, session completes; `chat`/THINK log the `transport` class, not a bare `AI error`. Preflight now probes `NET_PING_URL` so per-provider refusal is NOT mistaken for dead WAN |
| 2 | 2026-11-25 `net_http` comment (fixed) | `>=400: server rejected request (HTTP 403)` | Groq's Cloudflare WAF rejects non-browser user agents | browser-like UA ships in `net_http` (already); **guard it** in the C1 wiring tests so it can't regress |
| 3 | host mock only today (no live repro yet) | `[AI] LLM failed: code 429` / `>=400:` | free-tier **429 rate limit** (10 RPM / **100 RPD** — see `AI_API_NOTES.md`) | `AI_RES_RETRYABLE` → failover + `AiCooldowns`; never a hard `AI error` |
| 4 | v1.5.2 (fixed) | `AI error (code 200) - no reply` + `WAV parse failed … hdr: 2d 34 65` | TTS reply was **chunked** and truncated; later Groq WAVs carried `0xFFFFFFFF` sizes / `WAVE_FORMAT_EXTENSIBLE` | fixed via `dechunk` + `wavParse`; already regression-tested (`test_dechunk`, `test_wav`) |
| 5 | v1.5.0 smoke (fixed) | LVGL `lv_draw_sw_letter` floods on the `A:` line | Groq replies contain **U+202F** (narrow no-break space) missing from Montserrat_14 | `sanitizeAscii()` ships (transcript stays ASCII for any provider); keep as a fixture note |
| 6 | v1.5.x (fixed) | `401` / `400 Missing or invalid Authorization header` | missing/expired **Bearer** key (or auth header not sent to a non-Groq base) | `Bearer ` prefix + per-step keys ship; classify `401/403` as `AI_RES_MISCONFIG` — **do NOT retry**, surface "check key" |

**Takeaway for the failover work (C1/C3):** the transport-refusal case (row 1 = `HTTP -1`) is the
one the wiring must actually prove — a healthy WAN with a refusing provider must skip that provider,
cool it down, try the next chain member, and complete the session within the THINK budget. Rows 2–6
are already-fixed historicals to guard against.
