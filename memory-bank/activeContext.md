# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, END OF SESSION — handoff)
- **Avatar = dot | retro | ring (v1.18.0 build 51, NOT flashed).** User rejected
  the v1.17 `glow` skin: *"looks terrible and nothing like Anki ... using LVGL
  primitives instead of animated sprites ... many colours rather than just the
  cool blue eyes like EVE ... you had something like this previously in a
  simple blocky retro style."* → `glow` (layered LVGL circles) REPLACED by
  **`retro`**: a **blocky pixel face with two BIG cool-blue "EVE" eyes**, drawn
  as **animated sprite frames** (`src/face_retro_art.h`, 7 frames) on a
  160x160 PSRAM canvas (the v1.16 CHIBI pipeline the user liked). Minimal
  blue-only palette; `dot` + `ring` unchanged. **272/272** native + sanitizer;
  `pio run` SUCCESS **v1.18.0 b51** (RAM 55.8%, Flash 41.7%).
  **Hardware-verify pending** (flash + A/B the three skins → user keeps winner).
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.18.0 (b51, not flashed):** Avatar — `glow` removed → **`retro`** added
  (blocky blue-eye sprite face, animated frames on a PSRAM canvas); skin
  registry `FACE_SKIN_GLOW`→`FACE_SKIN_RETRO`; `dot`/`ring` unchanged.
- **v1.17.0 (b50, superseded):** first DOT family (dot/glow/ring); chibi/emoji removed.
- **v1.16.0 (b49, superseded):** full-screen face + skin selector.
- **v1.15.0 (b47, superseded):** first procedural avatar.
- **v1.14.1 (b46, flashed):** anomaly-retry cadence bound (CHANGELOG 2026-12-05).
- **Earlier:** v1.14.0 (b45) `ttshint`+`volume` · tooling (azure/gcp/groq proxies) — CHANGELOG for all.

## Immediate next steps (handoff payload)
0. **Avatar hw-verify (b51):** flash (user's call — one COM owner), then `face dot|retro|ring`
   (or BOOT tap) + `idle/listen/think/speak` force-states + a real reply's mouth +
   `model <name>` tier accent; the user picks the winner (`face <skin>` persists). Polish = S7.
1. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
2. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
3. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): user will pick dot/retro/ring after flashing b51; retro's sprite art can be re-tuned live.