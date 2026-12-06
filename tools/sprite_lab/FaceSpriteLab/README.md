# Face Sprite Studio — the EYES face art lab (Blazor-style minimal API + static page)

A local web studio (mirroring [`tools/tts_blazor`](../tts_blazor)) for iterating on the
**EYES face art** of `src/face_sprite.cpp`. It runs the **exact same renderer + pose table as the
firmware** (ported 1:1 to C#), so you can:

- **Render every mood live** — IDLE calm / LISTEN wide / THINK squint / SPEAK (voice amplitude
  drives eyes + mouth exactly like `faceMoodCommon`) / ERROR droop, plus a smooth **blink loop**.
- **A/B artistic directions** — the six presets rebuild v1.24 flat disc, v1.25 glossy (rejected),
  v1.26 flat (current) and new mixes, and every knob (flat-vs-gradient, pupil, glint, colours,
  roundness, eye separation…) is adjustable, so the next direction can be decided *before* any
  firmware change.
- **Compare with the reference photo** — the git-ignored `docs/face*.png` are served locally and
  blended over a snapshot of your art at adjustable opacity.
- **Export** — paste-ready **C++ constants** for `src/face_sprite.cpp` / `src/main.cpp`, the art
  JSON, PNG downloads (single frame / 6-mood contact sheet), and a **decision log** (localStorage)
  that keeps every considered direction searchable & reversible.

## Run it

```powershell
cd tools/sprite_lab
.\run_sprite_lab.cmd       # publishes Release + serves http://localhost:5180
```
Keep the window open; stop with `stop_sprite_lab.cmd` (or
`powershell -ExecutionPolicy Bypass -File .\stop_sprite_lab.ps1`).

> Like tts_blazor, the UI is **one static page** (`wwwroot/index.html`, plain HTML + vanilla JS)
> calling JSON APIs — no Blazor interactivity/SignalR circuit (that layer has failed on this
> machine repeatedly). The page shows an offline banner if the server dies.

## Endpoints

| Route | Purpose |
|---|---|
| `GET  /api/presets` | the A/B artistic directions (name + art JSON) |
| `POST /api/render` | `{art, mood, openPct?, amp?}` → one frame (`{w,h,rgba-base64,openPct}`); `amp` (0..100 voice amplitude) drives TALK eyes + mouth like the firmware |
| `POST /api/contact` | all six moods as one 720×352 sheet |
| `POST /api/blink` | one ~1 s blink loop as discrete frames + open %s |
| `POST /api/export` | `{art, name}` → C++ constants block + art JSON |
| `GET  /api/reference` | list / serve `docs/*.png` (git-ignored proprietary refs; name-only lookup, no traversal) |
| `GET  /api/health` | heartbeat for the offline banner |

Requests log to `%LOCALAPPDATA%\FaceSpriteLab\requests.log`.

## Layout
| File | Purpose |
|---|---|
| `Program.cs` | minimal API server + the endpoints above |
| `Art/ArtParams.cs` | the studio **art model** (all knobs) + `ArtColor` |
| `Art/ArtPose.cs` | the `poseFor` geometry table + **presets** |
| `Art/FaceRenderer.cs` | RGBA renderer — faithful port of `drawEye()` (v1.25 glossy + v1.26 flat paths) + contact sheet + blink |
| `Art/Export.cs` | generates the paste-ready C++ constants |
| `wwwroot/index.html` | the entire UI (Studio / Compare / Contact sheet / Export tabs) |

## Workflow that generated this (speaks to *how to move forward with artistic elements*)

1. The user's look went v1.24 flat discs → v1.25 glossy (pupil/glint, "too polished") → v1.26
   flat glow discs (`docs/face.png` reference, kept) — three firmware rebuilds to find a taste.
2. This lab makes that loop **zero-firmware**: tune → compare with the reference → save a decision
   → export the C++ block only once you're sure.
3. When a direction is picked: **Export** tab → copy the block → apply the constants in
   `src/face_sprite.cpp` drawEye + `src/main.cpp` (kMouthCol / EYE_IRIS_R / centres) → bump the
   firmware version → flash.
