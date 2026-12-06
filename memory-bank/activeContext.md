# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, UPDATED — v1.29.0 expressive eyebrows shipped)

**v1.29.0 (b72):** feat — expressive eyebrows + elongated eyes + semi-circle smile, blush off by default.
- `src/face_sprite.{h,cpp}`: new `FACE_ANGRY` mood + per-mood eyebrow configs in `poseFor()`; `drawEye()` paints an eyebrow above each eye driven by `browLift`/`browSlant`/`browCurve`/`browThick`/`browEnable` (inner brows slant down for angry). `FaceSprite::Design` + `Settings` gained brow fields. Calm squash `102→120` (elongated oval like `docs/face.png`).
- `src/face.h`: added `FACE_ANGRY` to `FaceMood`. `src/main.cpp`: `applyPresetSettings()` applies brow design; `faceMoodCommon()` renders `FACE_ANGRY` as a frown arc (no blush).
- `src/face_preset.{h,cpp}`: `Settings` gained brow fields + JSON round-trip; `kDefaultSettings` ships `blushOpa=0` (no blush), calm mouth `46×24`, happy mouth `70×35` (semi-circles).
- `tools/sprite_lab/`: Studio gained Brow height/slant/thickness/curve/enable knobs + Angry mood; default preset blush-off; Export tab emits a paste-ready `FacePreset::kDefaultSettings` patch so the baked-in flashed default can be set from the studio.
- `src/version.h`: bumped `1.28.0 → 1.29.0` (MINOR). `docs/CHANGELOG.md` + `docs/STATUS.md` updated.
Firmware `pio run` SUCCESS v1.29.0 build 72 (RAM 55.8%, Flash 42.2%). `pio test -e native` 299/299; sanitizer gate `native_san` 299/299.

-- Previous focus below --
  **v1.28.0 (b71):** feat — face preset JSON save/load with multiple named types + `facepreset` serial command.
  New pure module `src/face_preset.{h,cpp}` with `Settings` struct, hand-rolled JSON (de)serialization,
  round-trip validation, built-in defaults. Face timings + sprite design + mouth/blush geometry now runtime-
  overridable. NVS namespace "face" stores presets as JSON. `facepreset <list|load|save|current|delete|apply>`.
  Tests added: `test/test_face_preset/` (10 tests: defaults, round-trip, malformed JSON, missing fields, overflow).
  Firmware builds successfully (RAM 55.8%, Flash 42.2%).

-- Previous focus below --
  expression lets stop the loop of talking to you, I cant see and we flash and
  loop again because its wrong. I want you to come up with examples and then
  to use the studio to validate before it makes over to the studio
  application." → **Face Sprite Studio is now the decision screen**; firmware
  flashes once at the end. The studio was upgraded to the v1.27 Kawaii face
  (9 moods incl. HAPPY "^^" arch + blush + per-mood mouths + expression knobs
  `soft`/blush/arch/smile + example presets "soft glow"/"cheeky blush"/"robot
  minimal"), pixel-verified, and seeded with the current look. Firmware got a
  REAL pre-flash layering fix (v1.27.1, build 65): the opaque eyes canvas was
  created AFTER the mouth/blush/orbit widgets and would have hidden them —
  the canvas is now created first (base layer).
- **Avatar = ONE skin: EYES, now KAWAII + 8 EXPRESSIVE MOODS (v1.27.1,
  not flashed).** User ask was "Better_cuter_view_with_expressions"; they
  picked **"Make it cuter with kawaii touches and add the other moods to
  it too."** The flat glow-disc robot look they chose (v1.26.0, no
  pupil/gradient/glint) is KEPT, and layered on top:
  - **3 NEW moods** (pure `face.{h,cpp}`): **HAPPY** ("^^" closed-arch eyes
    drawn by the pure `FaceSprite` painter via new `Params.eyeStyle=1` +
    a big smile + blush, held `kHappyHoldMs`=3.5 s after a reply — glue
    sets `g_faceHappyUntil` at both EF_PLAYBACK_DONE spots), **SURPRISED**
    (first `kSurpriseMs`=600 ms of LISTEN: extra-wide discs squash 128 +
    round "o" mouth), **SLEEPY** (IDLE after `kSleepyIdleMs`=60 s: heavy
    lids, openPct<=32). `sad` still wins over all.
  - **KAWAII touches** (main.cpp glue): soft pink **blush cheeks**
    (`kBlushCol` 255,138,160 @ opa110) on CALM/HAPPY/SURPRISED/ALERT,
    pulsing with breath; the mouth morphs per mood — idle small **smile
    arc**, delighted big smile, "o", thin line (SLEEPY), bar (ALERT/THINK/
    TALK), and the SAD mouth is now a **true frown** `bg_angles(180,360)`
    (LVGL sweeps clockwise, 0°=3 o'clock/90°=bottom; the old "frown"
    (25,155) was actually a belly arc; smile = (0,180)).
  - Discs got a softer AA rim (`soft` 0.24) = gentle glow edge.
  History: v1.24 flat (frozen) → v1.25 glossy (too polished) → v1.26 flat +
  animated (keep) → v1.27.0 kawaii + expressive.
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.27.1 (b65, not flashed):** fix — the EYES avatar **layering bug** (the
  opaque eyes canvas was created after the mouth/blush/orbit widgets and was
  going to hide them; canvas is now the base layer, created first). Found
  pre-flash. Pure modules untouched (288/288 native + san still green).
- **tools (2026-12-06): Face Sprite Studio upgraded to the v1.27 Kawaii face**
  — 9 moods (HAPPY "^^" arch, SURPRISED, SLEEPY), blush + per-mood mouths
  (smile/"o"/bar/frown), expression knobs (glow/rim softness, blush
  colour/opa/size, smile scale, arch peak/thickness), example presets
  (soft glow / cheeky blush / robot minimal), 3x3 contact sheet, export now
  emits the v1.27 constants. dotnet build clean + JSON APIs pixel-verified.
  **This studio is now the decision screen — no more flash-and-loop.**
- **v1.27.0 (b64, not flashed):** Avatar — **kawaii + 8 expressive moods**:
  HAPPY "^^" arch eyes + smile + blush ~3.5 s after a reply, SURPRISED
  extra-wide + round "o" at LISTEN start, SLEEPY heavy lids after 60 s idle,
  blush cheeks, per-mood mouth (idle smile arc / "o" / true frown on SAD),
  softer AA glow rim; `face_sprite` `eyeStyle`, `face` constants, tests
  **288/288 native + san**, `gen_face_eyes.py` preview updated.
- **Tooling (2026-12-06, no code):** Windows Defender exclusion added for the repo root (~kills the AV-stall theory; AV = Defender, not Bitdefender) + `core.untrackedCache=true`; no firmware change, no version bump.
- **tools (2026-12-06):** NEW **Face Sprite Studio** — `tools/sprite_lab/`
  (mirrors `tools/tts_blazor`): .NET 10 minimal-API + one static page; C# port
  of `poseFor()`/`drawEye()` renders every mood + blink; 6 A/B presets
  (v1.24/v1.25/v1.26…), toggles for flat vs gradient/pupil/glint/colours,
  compare over `docs/face*.png`, **export C++ constants**; run
  `tools/sprite_lab/run_sprite_lab.cmd` → http://localhost:5180.
- **v1.26.0 (not flashed):** Avatar — **EYES back to the ROBOT-ASSISTANT
  look**: flat solid-cyan glow discs via `src/face_sprite.{h,cpp}` (radial
  gradient + pupil + glint REMOVED; eyelid + squash + breathing kept) + the
  mouth bar recoloured to the same flat cyan; `tools/gen_face_eyes.py` +
  `test_render_flat_discs_no_pupil` updated; full native 281/281 + san gate.
  Supersedes the glossy v1.25.0 eyes.
- **v1.25.0 (b61, superseded):** Avatar — EYES rebuilt as glossy sprite-level
  eyes (radial-gradient iris + defined pupil + specular glint + eyelid) +
  animated neutral-white mouth (green mouth + the blue lv_arc knob "mouth-dot"
  removed). User then rejected this as "too polished".
- **v1.23.0 (b58, superseded):** Avatar — **discreet build-version tag**
  (small grey label, face top-left, `fwVersionShort()`).
- **v1.22.0 (b57, superseded):** Avatar — **pruned to ONE face: EYES**
  (removed `dot` + `tamagotchi` + their art; the user wants only the default
  blue eyes).
- **v1.21.0 (b56, superseded):** Avatar — **pruned to THREE faces**
  `dot`/`tamagotchi`/`eyes` (removed retro/ring/anki/bmo/aibo + their art);
  default = eyes.
- **v1.20.0 (b55, superseded):** new **`eyes`** skin (full-Anki: two big blue
  eyes, custom `eyesFrameFor` behaviour; 10 frames, generated art).
- **v1.19.0 (b52, superseded):** 4 new RETRO-family skins `anki`/`tamagotchi`/
  `bmo`/`aibo` on one shared sprite canvas.
- **Earlier:** v1.18 (`retro`) · v1.17 (DOT family) · v1.16 (full-screen face) · v1.15 (procedural avatar).

## Immediate next steps (handoff payload)
0. **DESIGN FIRST, FLASH ONCE (studio is the decision screen).** Ask the user
   to open `tools/sprite_lab/run_sprite_lab.cmd` → http://localhost:5180 and
   review the contact sheet under "v1.27 Kawaii (current)" (now blush-off) +
   the **new Expression knobs: Brow height / Brow slant (angry) / Brow
   thickness / Brow curve + Eyebrows on/off**, plus the "^^" arch peak/thick.
   They answer in normal words ("make the brows angry", "no blush"), we change
   the shared numbers (studio presets AND the firmware constants — 1:1), they
   re-look in the browser. ONLY when they say "that's the one" do we flash.
1. **HANDOFF — flash + hardware-verify v1.29.0 (build 72)** after the studio
   look is locked: idle (FLAT cyan discs, soft rim, **no blush**, neutral
   brows, elongated oval eyes + small semi-circle smile), `listen` (SURPRISED
   "o" + wide eyes + high brows), `think` (squint), `speak` (voice mouth), a
   REAL reply ending ~3.5 s of "^^" + smile (+blush only if re-enabled),
   ~60 s quiet IDLE = dozing eyes, AI error = droop + true frown + **angry
   brows available via the ANGRY mood / preset**. To change the baked-in
   flashed default: Studio **Export** tab → paste the `kDefaultSettings`
   patch into `src/face_preset.cpp` → bump version → `pio run` → flash.
   Or switch looks at runtime without rebuilding: `facepreset save <name>` /
   `facepreset current <name>` / `facepreset apply <name>` (NVS).
2. **User taste note:** the reference `docs/face.png` = flat glowing circles
   + a small cyan bar mouth, NO pupils/glint — animation + expressions MUST
   stay. Tune in the STUDIO first (knobs), then port: `er/eg/eb` + `soft` +
   arch peak/thick in `src/face_sprite.cpp`, `kMouthCol`/`kBlushCol`/blush
   opa+size/smile scale in `main.cpp`, timings
   `Face::kHappyHoldMs/kSurpriseMs/kSleepyIdleMs` in `src/face.h`.
3. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
4. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
5. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): hardware-verify the single EYES skin; optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes.