# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, END OF SESSION — handoff)
- **Avatar = dot | retro | ring | anki | tamagotchi | bmo | aibo (v1.19.0
  build 52, NOT flashed).** User loves the RETRO skin ("the retro with blue
  eyes", "simple", "like Anki") and asked for 2 more retro styles; when
  offered choices they picked **ALL FOUR**: `anki` (Cozmo-look dark faceplate
  + ASYMMETRIC glowing blue eyes small-left/big-right = the docs/face.png
  motif, redrawn), `tamagotchi` (egg shell + antenna + LCD screen eyes),
  `bmo` (boxy console pal + antenna + screen eyes), `aibo` (robot pup head +
  floppy ears + big blue eyes). All OUR OWN pixel art (7 frames each, 20x20,
  minimal cool-blue palettes) on ONE shared 160x160 PSRAM `SpriteSkin` canvas
  (refactor: generic painter, repaint keyed `skin<<8|frame`). Registry 3->7,
  count 7, old NVS values unchanged. **Default face is now RETRO.** 274/274
  native + sanitizer (incl. new art-shape canary in test_face); `pio run`
  SUCCESS v1.19.0 b52 (RAM 56.5%, Flash 41.9%). **Hardware-verify pending**
  (flash + A/B the seven skins → user keeps winner).
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.19.0 (b52, not flashed):** Avatar — 4 new RETRO-family skins `anki` /
  `tamagotchi` / `bmo` / `aibo` (own pixel art, one shared sprite canvas);
  registry 3→7; **default face = retro**.
- **v1.18.0 (b51, superseded):** `glow` removed → **`retro`** (blocky blue-eye
  sprite face); `dot`/`ring` unchanged.
- **v1.17.0 (b50, superseded):** first DOT family (dot/glow/ring); chibi/emoji removed.
- **v1.16.0 (b49, superseded):** full-screen face + skin selector.
- **v1.15.0 (b47, superseded):** first procedural avatar.
- **v1.14.1 (b46, flashed):** anomaly-retry cadence bound (CHANGELOG 2026-12-05).
- **Earlier:** v1.14.0 (b45) `ttshint`+`volume` · tooling (azure/gcp/groq proxies) — CHANGELOG for all.

## Immediate next steps (handoff payload)
0. **Avatar hw-verify (b52):** flash (user's call — one COM owner), then
   `face dot|retro|ring|anki|tamagotchi|bmo|aibo` (or BOOT tap) +
   `idle/listen/think/speak` force-states + a real reply's mouth +
   `model <name>` tier accent; the user picks the winner (`face <skin>`
   persists). Polish = S7. New skins autoshow on first boot (default retro).
1. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
2. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
3. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): user will pick a winner after flashing b52; the four new skins'
  sprite art can be re-tuned live.