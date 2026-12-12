# CHANGELOG — decision & action log (chronological, newest first)

> **Purpose.** The single chronological record of decisions and milestones across the whole project —
> Phase 1 (lessons + assistant stages), Phase 2 planning, and research (TTS). This log was **split out
> of the plan files** so the roadmap ([`ROADMAP.md`](ROADMAP.md)) stay clean;
> Phase-1 (lessons + MVP) files are archived ([`docs/archive/`](archive/README.md)). Detailed narratives live in
> [`docs/assistant/`](archive/assistant/README.md) (Track B) and [`docs/lessons/`](archive/lessons/README.md) (Track A);
> this file is the one-line history. **Where we are now:** [`STATUS.md`](STATUS.md).



## 2026-12-12 - docs: old roadmaps archived, new empty roadmap

Docs only, no version bump.

Reason: the plan was spread over six roadmap files that were mostly finished work. The user asked to clear them out and start over.

Change: the six `ROADMAP-*.md` files moved to `docs/archive/`, because code comments still cite them for API details. `docs/ROADMAP.md` is the only plan now and holds open work only. Links updated; STATUS cut down to what is built.

Dropped, not carried over: hardening A4 (cross-core job flags), A6 (size reply buffers to the reply), A7 (one shared PSRAM allocator), per-tier voices, mic amplitude for the face, the Raspberry Pi tier, the optional SD/BLE lab and the unbuilt MVP polish stage.

## 2026-12-12 - fix: buffer-boundary defects found by the canary audit (v1.42.1)

Source change -> version PATCH **1.42.0 -> 1.42.1** (ROADMAP-hardening B3).

Reason: only a few of the pure functions that write into a caller's buffer had a canary test. B3 gives every one of them a test at the exact fit, one byte less and zero. Seven defects failed those tests. None is reachable with the values the firmware passes today, so no board symptom is explained by them.

Fixed:
- `apiBuildStt`: a multipart boundary of 56+ chars read past a 64-byte temp and put stack bytes in the request (ours is 22).
- `apiBuildGcpStt`: a language code too long for the 160-byte prefix read past it (ours is `en-US`). Now refused.
- `aiPipeRun` / `aiTtsRun`: a TTS hint longer than `AI_TTS_CHARS` made the reply copy run off its buffer (ours is at most 23 chars). Such a hint is now dropped.
- `extractName`, and `aiPipeRun`'s tier name: wrote a NUL even when told the buffer has 0 bytes.
- `apiJsonString` / `apiJsonStringSoft`: a body cut off mid-string left the output without a NUL.
- `wavBuildHeader`: signed overflow in the block-align field at extreme channel/bit values (found by UBSan).

Tests: new shared helper `test/canary.h`, 26 new tests; checklist in `test/README`. Native **352/352**, ASan+UBSan **352/352**, `pio run` SUCCESS (build 102). Flashed the same day, smoke test 16/16. The live gate was inconclusive twice, 10+ minutes apart: Groq refused text-to-speech with HTTP 429. No freeze, reboot or heap corruption, and free heap was unchanged after every cycle of the first run. It still needs one clean run.

Also found, not fixed here: the face-preset parser refuses a preset that has an unknown nested object or list containing a string (`{"extra":{"a":"b"}}`). It skips one character too many after the string.

## 2026-12-12 - tools: live leak + regression gate (ROADMAP-hardening A5 + B5)

Tooling only, no firmware change and no version bump.

Reason: nothing checked that the board gives its memory back after a voice cycle, and the v1.42.0 check left ~290 KB of PSRAM unexplained.

Change: new `tools/live_gate.py`. It runs a warm-up and 3 measured cycles (`record` -> STT -> LLM -> TTS -> playback, then a two-part `say`). It fails on a leak over 2 KB, a BEAT gap over 10 s, a reboot, heap corruption or a rejected WAV. A run cut short by a provider error is reported as inconclusive (exit 2), not as a pass. `--selftest` proves offline that each check fails when it should; `--analyze <log>` re-checks a saved log.

Result on v1.42.0 build 100: **PASS**. Heap unchanged at 73576 B after all four cycles; PSRAM -1556 B against the warm-up, almost all of it in one step, then flat.

The ~290 KB is not a leak: 271398 B was the last spoken WAV, kept for `play`, and 8192 B is the long-answer text buffer, allocated once. The rest (~10 KB) does not grow. Because the kept WAV differs in size per reply, the gate corrects free PSRAM for it.

Watch: internal heap fell to 17876 B at its lowest.

## 2026-12-12 - feat: lowest-ever free memory in `info` and the boot banner (v1.42.0)

Source change -> version MINOR **1.41.2 -> 1.42.0** (ROADMAP-hardening A8).

Reason: free heap/PSRAM were only shown as they are right now, so a slow leak or a brief dip during an AI question could only be found by comparing many logs.

Change:
- `printBootInfo()` (boot banner and `info`) prints `Min heap` and `Min PSRAM`: the lowest free amount since boot, from `ESP.getMinFreeHeap()` / `ESP.getMinFreePsram()`. They cover the same memory pools as `Free heap` / `Free PSRAM`, so the numbers compare directly.
- The marks only fall and reset on reboot. The A5 leak check must therefore compare the *free* values before and after; the low marks show the peak use.

Verification: 326/326 under `native` and the ASan/UBSan gate; `pio run` SUCCESS v1.42.0 build 100 (RAM 55.8 %, Flash 44.2 %). **Flashed and hardware-verified 2026-12-12**, live smoke test 16/16.

Measured on the board (bytes):

| | Free heap | Min heap | Free PSRAM | Min PSRAM |
|---|---|---|---|---|
| after boot (16 s) | 74728 | 74228 | 8192640 | 8185616 |
| after the smoke test (144 s) | 73576 | 20040 | 7902788 | 5737648 |

Two points for A5: internal heap dips to ~20 KB at the worst moment, and ~290 KB of PSRAM is still in use after the test. The cause of the second is not checked (possibly the WAV kept for `play`), so take the A5 baseline after the first full cycle, not after boot.

Flash note: after the upload the board stayed silent in the bootloader. `esptool --before no-reset --after watchdog-reset chip-id` started the app without a USB re-seat.

## 2026-12-12 - fix: the THINK face actually looks like thinking (v1.41.1, v1.41.2)

Source change -> version PATCH **1.41.0 -> 1.41.1 -> 1.41.2**.

User feedback from the hardware check: THINK was "expressionless". Two causes:
1. The gaze offset (`gazeX/gazeY`) was computed but never drawn. The v1.26.0 flat discs dropped the pupil, so "look up-right" did nothing.
2. Eyebrows are off by default (`browEnable = 0`; only ANGRY forced them on), so nothing else carried the expression.

Change:
- v1.41.1: `render()` shifts each whole eye (and its brow) by the gaze. THINK glances up-right, slides to up-left, holds, and slides back on a 4 s cycle (new pure `faceThinkGlanceDx()`). Idle gaze no longer drifts (it would now visibly jump). SAD's downward gaze now really drops the eyes.
- v1.41.2: THINK turns the brows on and makes them quizzical (new `Params::browAsym`): the brow on the side the eyes look toward rises and arches, the other drops and flattens. The pressed mouth is shorter and pulled toward that side. The glance is wider: step `irisR/4`, max 80 % of `irisR` (was `/5` and 55 %).
- Tests: new `test_think_glance_cycle`, `test_gaze_idle_rests_centred`; THINK pose asserts brows on + asymmetric. 326/326 under `native` and the ASan/UBSan gate. User confirmed THINK on the board.

## 2026-12-12 - feat: the idle face falls asleep with floating Zs, no more bobbing (v1.41.0)

Source change -> version MINOR **1.40.1 -> 1.41.0**.

User feedback from the hardware check: the idle face "jumping up and down" was annoying, and the sleepy face "looks depressed". They wanted something comical instead, like floating Zs.

Change:
- The breathing bob that moved the whole face canvas is gone; the face stays still. The idle smile still breathes slightly.
- SLEEPY is now peacefully asleep instead of heavy drooping half-lids: closed, gently curved "‿ ‿" eyes (new `eyeStyle 2` in `face_sprite`), relaxed brows, centred gaze, and a tiny content smile.
- New pure `faceZzzAt()` in `face.cpp`: three "Z"s rise from above the right eye, drift right with a slight sway, grow (Montserrat 14 → 20 → 28) and fade out at the top. They are staggered over a 3 s cycle. LVGL labels in `main.cpp` follow it.
- The face now falls asleep after **20 s** of quiet idle (was 60 s): `Face::kSleepyIdleMs` and the preset default `sleepyIdleMs`. A face preset already saved in NVS still keeps its own value.
- Tests: updated sleepy pose/mood tests; new `test_zzz_rise_grow_fade`. 325/325 under `native` and the ASan/UBSan gate; device build SUCCESS. User confirmed the Zs on the board.

## 2026-12-07 - fix: second part of a long answer was thrown away (v1.40.1)

Source change -> version PATCH **1.40.0 -> 1.40.1**.

Found on the board by the `say` long-answer test: part 2 arrived 5 s before part 1 ended, but it never played. SPEAK then waited out the 20 s gap and stopped. `pollNetJobs()` discards any finished job that no serial command is waiting for (outside THINK), so it ate the prefetched part. It now leaves the result alone while `g_speakPending`. This is exactly the class of bug the new smoke step (`say` + `speak: part 3`) exists to catch.

## 2026-12-07 - feat: long answers play in full, spoken in parts (v1.40.0)

Source change -> version MINOR **1.39.2 -> 1.40.0**.

Symptom: playback "only lasts a little bit", so long answers were cut off.

Causes (three stacked limits):
1. Groq Orpheus takes **at most 200 characters per TTS request** (Groq docs), and silently drops the end of a longer input. Measured 2026-12-07: 450 chars came back as 20 s of audio instead of ~30 s.
2. The board clipped the spoken text to `AI_TTS_CHARS` (600).
3. The system prompt said "Reply in one or two short sentences."

Change:
- New pure module `tts_chunk` (`ttsChunkLen` / `ttsSkipSpace`): cuts the reply into pieces of up to `AI_TTS_CHUNK` (180) chars at a sentence end, else a clause break, else a space. It never splits a UTF-8 character and never splits "3.14". Suite `test_tts_chunk` (10).
- `ai_pipe`: the TTS hop is now `ttsHop()`. `aiPipeRun` speaks only the first chunk, so replies also start sooner. The new `aiTtsRun()` speaks any later chunk through the same provider chain and checks. Tests for both.
- main.cpp: a new `NJ_TTS` worker job. While chunk N plays, chunk N+1 is fetched, and each chunk hands straight over to the next (log `speak: part N (x.x s)`). If a part is late, SPEAK waits up to 20 s, then stops cleanly. BOOT cancel, errors and a new question all stop the parts. The crash sentinel covers TTS jobs too. Shared `fillPipeCfg()` builds the job config.
- The system prompt now allows full answers when the user asks for detail, a story or a list, and still keeps everyday answers short (spoken, no markdown).
- New serial command `say <text>`: speaks any text through the parts path (a bench check that needs no microphone).
- `tools/smoke_test.ps1`: `say`s a 447-char paragraph and requires `speak: part 3` and a `last part`.

Limits now: an answer can be as long as `AI_REPLY_LEN` (8 KB, several minutes of speech). Each part is small, so `AI_TTS_WAV_CAP` no longer bounds the length.

Verification: ASan+UBSan 324/324, `pio test -e native` 324/324, `pio run` OK.

## 2026-12-07 - fix: Groq TTS "deep and distorted" = 24 kHz audio played as 16 kHz (v1.39.2)

Source change -> version PATCH **1.39.1 -> 1.39.2**.

Symptom: Groq (Orpheus `troy`) speech sounded deep and distorted, while Azure and GCP sounded fine. Earlier entries (v1.11.1, v1.13.0) blamed it on the voice's "slow, breathy texture" and added the `[fast]` cadence hint.

Cause, measured 2026-12-07 against the live API with the firmware's exact body: Groq does NOT resample when asked for `"sample_rate":16000`. It returns its native 24 kHz samples with a WAV header that SAYS 16000 Hz. The same text came back as the same 184,312 data bytes with and without the field: headers 16000 Hz (5.76 s) vs 24000 Hz (3.84 s). The board trusted the header and played every reply at 2/3 speed, roughly 7 semitones low.

Change: `apiBuildTts` no longer sends `sample_rate`. The header is now truthful (24 kHz) and `audio_io` resamples to the 16 kHz I2S rate (existing `resample.cpp` path). test_api / test_ai_client now assert the field is absent.

Side effects: a 24 kHz reply is 1.5x the bytes, so the 2 MB `AI_TTS_WAV_CAP` now holds ~43 s of Groq speech (was ~64 s nominal). The `[fast]` hint was added to compensate for the slowdown. Speech now plays at its true speed, so if it sounds rushed, use `ttshint none` (live, persists; no reflash needed).

## 2026-12-07 - fix: real cause of the AI-question crash, uninitialised TTS config (v1.39.1)

Source change -> version PATCH **1.39.0 -> 1.39.1** (crash fix).

Context: v1.39.0 still reset the board on every voice question, although all 310 host tests passed. Reproduced on the board with `record`, capturing the USB serial directly (the relay does not reattach after a reset, which is why earlier captures came back empty). The next boot logged `prev boot CRASHED in AI job (hop TTS)`.

Cause: the v1.36.0 TTS provider chain added `ttsProv` / `apiTtsAzure` / `apiTtsGcp` to `AiPipeCfg`, but main.cpp builds the config as `AiPipeCfg cfg;` (default-init) and never set them. On the device they were stack garbage, so `strcmp(cfg.ttsProv, "azure")` read a wild pointer, a LoadProhibited PANIC. v1.39.0's shadowing/double-free fix was real, but it was on a later path.

Why the tests missed it: every host test builds the config with `AiPipeCfg c{}` (value-init zeroes every field), so the TTS fields were always NULL there. The on-device smoke test only ran `chat`, which is text-only and never reaches the TTS hop.

Change:
- `AiPipeCfg`: every field now has a default member initializer (nullptr / false / 0), so a forgotten field is "unset", never garbage.
- main.cpp: `AiPipeCfg cfg{};`, and it sets `ttsProv` / `apiTtsAzure` / `apiTtsGcp` to "" (auto chain; no Azure/GCP proxy on the device, so it lands on Groq as before v1.36.0).
- Tests: `test_cfg_default_init_is_safe` default-inits a cfg on 0xA5-poisoned memory, like the device stack, and requires every field to be safe (verified: it FAILS against the v1.39.0 header). `test_tts_provider_fields_unset_still_speaks`.
- `tools/smoke_test.ps1`: a full voice pipeline step (`record` -> STT -> LLM -> TTS) with asserts on `STT ok`, `speech ok`, `job done: code 2xx`, and a hard fail on `CRASHED in AI job`.

Verification: ASan+UBSan 312/312, `pio test -e native` 312/312, `pio run` OK.

## 2026-12-07 - fix: TTS-failover crash reset + feat: compact centred kawaii face + no scrollbar flash (v1.39.0)

Source change -> version MINOR **1.38.0 -> 1.39.0** (the face layout changes).

Context: on the device, v1.38.0 looked better but not kawaii enough. The eyes sat far apart and far from the mouth, and a line flashed down the right-hand edge.

Change:
- **CRASH FIX (board reset after a BOOT-press question):** the log stopped right after `LLM ok`. In `aiPipeRun`'s TTS failover loop (v1.36.0), locals named `ttsOut` / `ttsLen` shadowed the out-params, so the failure check `!*ttsOut` dereferenced a NULL local whenever a provider's POST failed. That is a LoadProhibited reset, and it also wiped the live-pushed face. A retryable failure (429/5xx/-1) also freed the request body twice. The locals are renamed `wav` / `wavLen`, the check is `!wav`, `tts` is nulled after its free, and `ttsCode` now records the failure code. New tests `test_tts_transport_failure_no_crash` and `test_tts_429_no_double_free`.
- **Right-edge line:** this was LVGL's scrollbar. The full-screen face canvas bobs +/-2 px, so it stuck out past the screen edge and made the screen scrollable. The screen is now non-scrollable with the scrollbar off (`main.cpp`, after `lv_obj_create`).
- **Layout:** the face is pulled into a compact centred block, about 164x110 px. `irisR` 32 -> 24 (calm oval 48x77), `eyeSep` 200 -> 116 (centres x=102/218), `eyeCy` 64 -> 100, `mouthThick` 10 -> 8. Every mouth is smaller and moved up to sit just under the eyes (calm: chord 60, depth 14, tips at y=152).
- **Studio:** the defaults, sliders and mouth table mirror the new values.

Verification: ASan+UBSan `tools\test_native_san.ps1` 310/310 and `pio test -e native` 310/310 (face default-value asserts updated). `pio run` OK. The layout was first pushed live to the board with `face facepreset set`.

## 2026-12-07 - feat: kawaii face redesign after docs/face_and_mouth.png (v1.38.0)

Source change -> version MINOR **1.37.0 -> 1.38.0** (the whole face looks different).

Context: the user wanted the face to look like the reference `docs/face_and_mouth.png` (git-ignored): flat deep navy (#1B2559), two TALL solid mint ovals (#A6DDD3, ~5:8) set wide near the screen edges about a quarter of the way down, and ONE thick round-capped mint smile (a shallow "U") about 80% down. No pupils, no highlights. They also asked for every mood's proportions to be reviewed toward kawaii.

Change:
- **Layout:** the eye canvas is now the full 320x240 screen (it was a 240x176 box, too narrow for wide-set eyes). Eyes: half-width 32, centres x=60/260, y=64, calm squash 160 (a 64x102 oval). New preset fields `bg`, `eyeSep`, `eyeCy`, `mouthThick` (JSON `"bg":[r,g,b]`, `"layout":[sep,cy,thick]`).
- **Colour:** mint eyes + mouth on navy. `render()` clears to the background, and the soft rim blends into it instead of into black.
- **Mouth:** calm / happy / sad / angry are ONE 10 px round-capped stroke. The new pure `faceMouthArc()` (face.h) turns chord + depth into the circle `lv_arc` needs, and the studio uses the same math. Alert / think / talk / sleepy / surprised are soft pills (bar radius 99 = full pill).
- **Moods:** alert 168, think 150, talk 160, sad 130 + 60% lid, angry 140 + brows (forced on, tighter so they fit above the high eyes), happy "^^" on ky = irisR, surprised 145, sleepy only the bottom cap (lid cap 22).
- **Removed from the face:** the LISTEN orbit dots + THINK ring (`FACE_ACCENT_WIDGETS 0`). They overlapped the wide-set eyes.
- **Fix:** THINK's bottom lid used the top-lid formula, so "2% from the bottom" hid ~98% of the eye (also in the studio). It now rises from the bottom edge.
- **Studio:** mirrors all of the above on a 320x240 canvas. New sliders for eye height + mouth stroke. New `v1.38 Kawaii` preset; the old look is kept as `v1.27 Kawaii (old cyan)`. The contact sheet shows each mood at its own lid. Fixed the rim-softness slider, whose 8..45 range turned 0.24 into 8 once touched.
- Screenshots: `docs/screenshots/face-v1.37-before.png`, `face-v1.38-kawaii-after.png` (studio contact sheets).

Verification: host suites `test_face` (29), `test_face_preset` (13), `test_face_sprite` (15) pass under g++ ASan+UBSan. The other standalone suites still pass. **Not yet done:** `pio run` (no PlatformIO registry access from the cloud session) and the hardware check (watch for full-screen repaint speed during the breathing bob). If an older preset was saved as current, run `face facepreset current kawaii` to see the new default.

Build fix (on the PC, same version): the first `pio run` failed because the new pure function `faceMouthArc()` clashed with main.cpp's LVGL object of the same name (`static lv_obj_t* faceMouthArc`). The object is renamed `faceMouthArcObj`. v1.38.0 (build 88) then built, flashed and passed the live smoke test, and `face facepreset current kawaii` applied. The breathing-bob smoothness still needs checking by eye on the device.

---
## 2026-12-07 - feat: live face tuning from the studio, no reflash (v1.37.0)

Source change -> version MINOR **1.36.0 -> 1.37.0** (new serial commands + studio feature).

Context: the Face Sprite Studio and the firmware were disconnected. Every look had to be exported, pasted, rebuilt and flashed before it could be seen on the TFT, which made iterating on the kawaii face slow.

Change:
- **`src/face_preset.{h,cpp}`** - new pure `facePresetMergeJson(json, base, out)`: a PARTIAL preset JSON overlays the CURRENT settings (missing fields keep their value; `facePresetFromJson` still falls back to `kDefaultSettings`). Both share one parser.
- **`src/face.{h,cpp}`** - pure `faceMoodFromName` / `faceMoodName` / `faceApplyMoodOverride` for the mood preview pin.
- **`src/main.cpp`** - `face facepreset set <json>` merges + applies live (RAM only; `face facepreset save <name>` keeps it). `face mood <calm|alert|think|talk|sad|happy|surprised|sleepy|angry|auto>` pins a mood on the TFT. `Serial.setRxBufferSize(2048)` so a whole preset line fits.
- **Studio** (`tools/sprite_lab/FaceSpriteLab`) - **Send to device** button, **auto-send on change** (400 ms debounce) and **show this mood on the TFT**. New `POST /api/push` appends the commands to repo-root `cmd.in`, which `tools/serial_relay.py` forwards, so the relay stays the one serial owner (AGENTS rule 5).
- Tests: `test_face` +2 (mood names, override), `test_face_preset` +2 (merge keeps base, alias + malformed input).

Verification: host suites `test_face` (27/27) + `test_face_preset` + `test_face_sprite` pass under g++ with `-fsanitize=address,undefined` in the cloud session. **Not yet done:** `pio run` (the PlatformIO registry was unreachable from the cloud session) and the hardware check.

---
## 2026-12-07 - feat: Azure → GCP → Groq TTS provider chain (v1.36.0)

Source change -> version MINOR **1.35.0 -> 1.36.0** (new feature: TTS provider chain with failover).

Symptom / context: TTS was Groq-only (cfg.apiTts). No failover when Groq 429s/refuses; no Azure/GCP TTS path even though local proxies exist.

Root cause: ai_pipe.cpp TTS hop hard-coded Groq via cfg.apiTts/cfg.apiBase with no provider selection, cooldown, or anomaly retry.

Fix / change:
- **`src/ai_pipe.cpp`** — TTS hop rewritten: provider chain Azure → GCP → Groq (auto, or forced via cfg.ttsProv), per-provider key/cooldown eligibility (aiNextTtsEligible), content-anomaly retry per provider (wavAnomalous), THINK budget guard before each attempt, cooldown clear on success.
- **`src/ai_client.{h,cpp}`** — AiTtsKind enum, aiTtsModelFor/aiTtsVoiceFor, aiNextTtsEligible, aiNoteTtsFailure/aiClearTtsCooldown, AiTtsCooldowns.
- **`src/ai_pipe.h`** — cfg.ttsProv, cfg.apiTtsAzure, cfg.apiTtsGcp, ttsCds type changed to AiTtsCooldowns*.
- **`src/main.cpp`** — g_ttsCds type changed AiCooldowns -> AiTtsCooldowns.
- **`src/version.h`**: 1.35.0 -> 1.36.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `pio test -e native` (299/299 pass); `pio run -e freenove_esp32_s3_wroom` SUCCESS; `tools/test_native_san.ps1` (ASan+UBSan).

---

## 2026-12-06 - fix: THINK eyes tiny bottom sliver + idle mouth aligned with Think (v1.35.0)

Source change -> version MINOR **1.34.0 -> 1.35.0** (user-visible behaviour change: THINK mood removes a much smaller bottom sliver; idle mouth aligned vertically with Think mouth).

Symptom / context: user reports THINK mood "cuts way too much off the eyes" — wants only a small piece off the bottom, not a huge amount. Also the idle mouth looks odd and should sit at the same y as the Think mouth so they share start/endpoints.

Root cause: THINK used openPct=90 (10% covered — too much) and idle mouth arc was at H/2+38 while Think bar was at H/2+40.

Fix / change:
- **`src/face_sprite.{h,cpp}`** — THINK now uses openPct=98 (2% covered), squash=98 (barely narrowed), lidDir=1 (bottom cover), gaze up-right.
- **`tools/sprite_lab/FaceSpriteLab/Art/ArtPose.cs`** — same THINK values ported to studio.
- **`tools/sprite_lab/FaceSpriteLab/Art/FaceRenderer.cs`** — Calm arc mouth y changed H/2+38 → H/2+40 (same as Think bar).
- **`src/face_preset.cpp`** — kDefaultSettings calmY changed 36 → 40 to match thinkY.
- **`src/version.h`**: 1.34.0 -> 1.35.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `pio test -e native` face suites; `pio run` SUCCESS; `tools/test_native_san.ps1` (ASan+UBSan).

---
## 2026-12-06 - fix: SAD/ANGRY frown mouth sits lower at same y as Calm smile (v1.34.0)

Source change -> version MINOR **1.33.0 -> 1.34.0** (user-visible behaviour change: SAD and ANGRY frown mouths moved down to the same y-position as the Calm smile).

Symptom / context: in the Face Sprite Studio, the SAD (droop) and ANGRY frown mouths were rendered at y = H/2 + 12 ("in the middle of the eyes") while the Calm smile is at y = H/2 + 38 — so the frowns sat too high and looked disconnected from the face.

Root cause: the studio's `DrawMouth` used `H/2 + 12` for the default frown case (shared by Sad/Angry), and firmware `kDefaultSettings` shipped `sadY=12` vs `calmY=36`.

Fix / change:
- **`tools/sprite_lab/FaceSpriteLab/Art/FaceRenderer.cs`** — separated Sad and Angry from the default frown case; all three now use `y = H/2 + 38` (same as Calm smile).
- **`src/face_preset.cpp`** — `kDefaultSettings` `sadY` changed `12 -> 36` to match `calmY`, so Sad and Angry (which shares `sadY`) sit lower at the same area as the Calm smile.
- **`src/version.h`**: 1.33.0 -> 1.34.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `pio test -e native` face suites; `pio run` SUCCESS; `tools/test_native_san.ps1` (ASan+UBSan).

---
## 2026-12-06 - feat: thinking face looks up, bottom sliver removed instead of top (v1.33.0)

Source change -> version MINOR **1.32.0 -> 1.33.0** (user-visible behaviour change: the THINK mood now looks up and removes a small sliver from the bottom of each eye instead of covering the top, so it no longer reads as sleepy).

Symptom / context: the THINK mood used `openPct <= 62` with top-lid coverage, which made the eyes look heavy-lidded/sleepy rather than thinking.

Root cause: the eyelid always covered from the top of the eye, and THINK squinted heavily (openPct 62, squash 70).

Fix / change:
- **`src/face_sprite.{h,cpp}`** — new `Params.lidDir` (0 = cover from top default, 1 = cover from bottom). THINK now uses `lidDir = 1`, `openPct = 90`, `squash = 95`, and looks up-right (`gaze = (2, -3)`), so only a small bottom sliver is removed and the eyes look up.
- **`tools/sprite_lab/`** — studio `PoseFor`/`DrawEye` ported identically (Pose.LidDir, DrawEye lidFromBottom).
- **`src/version.h`**: 1.32.0 -> 1.33.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `pio test -e native` face suites 48/48; `pio run` SUCCESS v1.33.0; `tools/test_native_san.ps1` (ASan+UBSan) 299/299.

---
## 2026-12-06 - fix: eyebrows off by default + thinner mouth stroke to match studio (v1.32.0)

Source change -> version MINOR **1.31.0 -> 1.32.0** (fix behaviour mismatch between the studio default and the flashed firmware).

Symptom / context: user flashed the firmware and saw (a) eyebrows on the default face even though the studio default has them off, and (b) a mouth that looks tiny/chunky and nothing like the studio's thin small semi-circle smile.

Root cause: two firmware bugs — `FaceSprite::poseFor()` hardcoded `g.browEnable = true` instead of reading `design().browEnable` (so brows were always drawn), and the LVGL mouth arc was created with `arc_width = 8` (chunky) instead of the studio's thin `thick:3` stroke.

Fix / change:
- **`src/face_sprite.cpp`** — `poseFor()` now initializes `g.browEnable = design().browEnable` and `g.browLift = design().browLift` from the live design (default `browEnable=0` → no eyebrows on the default face; knob stays re-enableable via preset/studio).
- **`src/main.cpp`** — `faceMouthArc` created with `arc_width = 3` (was `8`) to match the studio's small cuter semi-circle smile.
- **`src/version.h`**: 1.31.0 -> 1.32.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `pio test -e native` face suites + `pio run` + sanitizer gate to be re-run before flashing.

---
## 2026-12-06 - feat: smaller cuter mouth (v1.31.0)

## 2026-12-06 - feat: smaller cuter mouth (v1.31.0)

Source change -> version MINOR **1.30.0 -> 1.31.0** (user-visible behaviour change: the default smile is smaller and cuter).

Symptom / context: user wants the mouth smaller and cuter.

Root cause: the v1.30.0 semi-circle smile (calm 38×20, happy 54×28) was still a bit large for a sweet kawaii look.

Fix / change:
- **`tools/sprite_lab/FaceSpriteLab/Art/FaceRenderer.cs`** — Calm `Arc(38,20,H/2+38,thick:3)`, Happy `Arc(54,28,H/2+22,thick:5)` — smaller semi-circle smile with a thinner, cuter stroke.
- **`src/face_preset.cpp`** — `kDefaultSettings` calm mouth `38×20`, happy mouth `54×28` to match the studio default.
- **`src/version.h`**: 1.30.0 -> 1.31.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `dotnet build` (studio) 0 errors; `pio test -e native` face suites + `pio run` + sanitizer gate to be re-run before flashing.

---
## 2026-12-06 - feat: default kawaii without eyebrows, uniform semi-circle smile (v1.30.0)

Source change -> version MINOR **1.29.0 -> 1.30.0** (user-visible behaviour change: eyebrows are off by default in the flashed kawaii look, and the smile is a cleaner uniform-thickness semi-circle).

Symptom / context: user wants no eyebrows on the default face and a mouth that's more like a true semi-circle with even thickness from end to end.

Root cause: the studio default preset shipped `browEnable=true` (brows visible by default) and the studio's `Arc()` used a parabolic `(1-t*t)` shape scaled by `boxH*0.9`, which is not a true semi-circle and makes the stroke look uneven at the ends.

Fix / change:
- **`tools/sprite_lab/`** — Studio default `browEnable=false` (Eyebrows checkbox unchecked), brows only drawn when `BrowEnable`; `Arc()` rewritten as a true circular semi-circle (`sqrt(1-t*t)*radius`, height == width/2) with uniform `thick` stroke from end to end. Default preset "v1.27 Kawaii (current)" is blush-off + brow-off.
- **`src/face_preset.cpp`** — `kDefaultSettings` ships `browEnable=0` to match the studio default.
- **`src/version.h`**: 1.29.0 -> 1.30.0 (MINOR). docs/CHANGELOG.md + STATUS.md updated.

Verification: `dotnet build` (studio) 0 errors; `pio test -e native` face suites + `pio run` + sanitizer gate to be re-run before flashing.

---
---
## 2026-12-06 - feat: expressive eyebrows, elongated eyes + semi-circle smile, no blush by default (v1.29.0)

Source change -> version MINOR **1.28.0 -> 1.29.0** (new feature + user-visible behaviour change: the face now has manipulatable eyebrows for angry/sad/surprised expressions, default eyes are more elongated like `docs/face.png`, the smile is a fuller semi-circle, and blush is off by default).

Symptom / context: user wants to (a) manipulate an eyebrow so the eyes can look angry, (b) remove blush from kawaii, (c) default eyes more elongated like `docs/face.png`, (d) a fuller semi-circle smile, and (e) understand how to save a look / influence what gets flashed. The v1.27 \"^^\" happy-arch peak knob works in code but only affects the HAPPY mood; the new eyebrow slant knob is the clearer expression control.

Root cause: expression was limited to the eyelid/mouth; there were no eyebrow primitives, the default calm eye squash (102) made round discs rather than the elongated ovals in the reference photo, the calm/happy mouth arcs were taller than a true semi-circle, and blush was on by default.

Fix / change:
- **`src/face_sprite.{h,cpp}`** — new `FACE_ANGRY` mood + per-mood eyebrow configs in `poseFor()`; `drawEye()` now paints an eyebrow above each eye driven by `browLift`/`browSlant`/`browCurve`/`browThick`/`browEnable` (inner brows slant down for angry, up for sad, arched for happy/surprised). `FaceSprite::Design` + `Settings` gained the brow fields (preset-storable). Calm squash `102->120` (elongated oval).
- **`src/face.h`** — added `FACE_ANGRY` to `FaceMood`.
- **`src/face_preset.{h,cpp}`** — `Settings` gained brow fields + JSON (de)serialization + round-trip checks; `kDefaultSettings` now ships `blushOpa=0` (no blush), calm mouth `46x24` and happy mouth `70x35` (true semi-circles).
- **`src/main.cpp`** — `applyPresetSettings()` applies the brow design; `faceMoodCommon()` renders `FACE_ANGRY` as a frown arc (no blush).
- **`tools/sprite_lab/`** — Studio gained Brow height/slant/thickness/curve/enable knobs + an Angry mood, default preset is blush-off, and the Export tab now emits a paste-ready `FacePreset::kDefaultSettings` patch so the baked-in flashed default can be set from the studio.
- **Saving / flashing (user ask #6):** two paths — (i) Studio → **Export** tab → copy the C++ / `kDefaultSettings` patch into `src/face_sprite.cpp`/`src/main.cpp`/`src/face_preset.cpp` → bump version → `pio run` → flash (changes the baked-in default); (ii) on the board, `facepreset save <name>` / `facepreset current <name>` / `facepreset apply <name>` store and switch looks in NVS without rebuilding (the runtime look, not the baked-in default). The flashed default = `kDefaultSettings` + `FaceSprite::Design` defaults + `kMouthCol`/geometry.

Verification: `pio test -e native` face suites pass (test_face_sprite 13/13, test_face 25/25, test_face_preset 10/10). Firmware `pio run` + sanitizer gate to be re-run before flashing.

---
## 2026-12-06 - feat: savable/loadable face + mood design presets (JSON) — multiple loadable types, switchable at runtime (v1.28.0)

Source change -> version MINOR **1.27.1 -> 1.28.0** (user-visible: the face + mood design can now be saved to / loaded from JSON, with multiple named presets and live switching).

Symptom / context: the user asked to \"save the settings of each Mood and design into a savable and loadable json\" so they can \"have multiple Loaded types and change if needed.\" Previously every face/mood/design value was hardcoded (eye colour, soft rim, arch peak/thick, blush col/opa/size, mouth colour, per-mood mouth geometry, mood timings) — retuning required a firmware rebuild + flash.

Root cause: no persistence layer existed for the avatar's expressive settings; the Sprite Studio (`tools/sprite_lab/`) could export C++ constants but there was no way to store several looks on the board and switch between them.

Fix / change:
- **New pure module `src/face_preset.{h,cpp}`** — `FacePreset::Settings` struct (all tunable design + mood fields, 1:1 with the Sprite Studio knobs), a minimal hand-rolled JSON writer/reader (no ArduinoJson dependency), built-in defaults (shipped v1.27.1 kawaii look), and round-trip validation. Host-testable under `pio test -e native`.
- **`src/face.h` / `src/face.cpp`** — mood timings (`kHappyHoldMs`, `kSurpriseMs`, `kSleepyIdleMs`, `kBlinkPeriodMs`, `kBlinkClosedMs`) are now runtime-overridable (`extern` + definitions) instead of `const` compile-time constants.
- **`src/face_sprite.{h,cpp}`** — eye colour, soft rim, arch peak/thick are now runtime-configurable via `FaceSprite::Design` + `setDesign()`/`design()`; `drawEye()` reads from the live design instead of hardcoded literals.
- **`src/main.cpp`** — runtime `g_faceSettings` + `g_facePresetName` replace the `static const` colour constants; `createFace()` / `faceMoodCommon()` / `faceEyesUpdate()` read from `g_faceSettings`; new `applyPresetSettings()` re-applies a preset to sprite design, mood timings, and LVGL widget styles without rebuilding. NVS namespace \"face\" stores each preset as a JSON string (key = preset name, key \"cur\" = current, key \"names\" = saved list). New serial command **`facepreset <list|load|save|current|delete|apply> [name]`** (via `face <subcommand>`) plus `facepreset` added to `help`. The current preset is loaded at boot before `createFace()`.

Verification: `pio test -e native` + `tools\\test_native_san.ps1` (ASan+UBSan) — full host suite passes. `pio run` -> SUCCESS v1.28.0. Not flashed.

---

## 2026-12-06 - fix: EYES avatar layering - the opaque eyes canvas was covering the mouth/blush/orbit widgets (v1.27.1)

Source change -> version PATCH **1.27.0 -> 1.27.1** (behaviour correction, found
pre-flash while wiring the studio to the v1.27 face).

Root cause: in `createFace()` the PSRAM eyes `lv_canvas` (opaque TRUE_COLOR,
240x176 covering x40..280,y32..208 of the 320x240 screen) was created AFTER the
mouth arc / mouth bar / blush / LISTEN orbit dots / THINK ring. An LVGL child
created later draws on top of earlier siblings, so on the first flash of the
canvas-based eyes (v1.25+ — which were never flashed) the mouth, the blush and
the orbit dots would all have been hidden behind the black canvas.

Fix / change: create the face canvas FIRST in `createFace()` (the black base
layer), then the shared mood widgets on top (their positions sit within the
canvas area, so the canvas fills the black behind them). The SAD frown arc also
gets its true top-half angles `bg_angles(180,360)` set at creation time
(previously 25,155) to match `faceMoodCommon`.

Verification: `pio run` -> **SUCCESS v1.27.1 build 65** (RAM 55.7%, Flash
41.7%). Pure modules untouched -> `pio test -e native` **288/288 PASS** and
`tools\test_native_san.ps1` **288/288 PASS** still green. **Not flashed.**
This is exactly the class of layering mismatch the new studio workflow is meant
to catch before flashing.

---
## 2026-12-06 - tools: Face Sprite Studio upgraded to the v1.27 KAWAII face - 9 moods, blush, ^^ arch, per-mood mouths, expression knobs + example presets

Source change -> **tools-only** (no firmware change, no version bump): the
zero-firmware validation loop the user asked for ("stop the flash-and-loop,
come up with examples, validate in the studio before it goes to the firmware").

Why: the studio previously mirrored the pre-v1.27 math (6 moods, no blush, no
happy "^^" arch, bar-only mouths, `soft` 0.16) — so it could not show anything
we shipped in v1.27.0, and A/B'ing expressions had to happen on-flash.

- `tools/sprite_lab/FaceSpriteLab/Art/*`:
  - `Mood` + `Pose` gain HAPPY / SURPRISED / SLEEPY and `Pose.EyeStyle`;
    `ArtPose.PoseFor()` mirrors v1.27 (Happy squash 45 arch, Surprised squash
    128, Sleepy open<=32, Think<=62, Sad<=55). Contact sheet = **9 moods**
    (720x528).
  - `FaceRenderer`: `soft` from art (was hard 0.16), the HAPPY "^^" arch
    branch (peak/thickness knobs), **blush cheeks** (colour/opa/size, drawn
    CALM-HAPPY-SURPRISED-ALERT at the firmware positions), and the **per-mood
    mouths** (idle smile arc, big smile, round "o", thin line, bars, true
    frown) positioned exactly like `faceMoodCommon` (canvas = screen - 40,32).
  - New `ArtParams` expression knobs: `soft`, `blush`/`blushCol`/`blushOpa`/
    `blushSize`, `archPeak`/`archThick`, `smileScale` — the C++ export emits
    matching constants for `face_sprite.cpp` + `main.cpp` so a chosen look
    ports 1:1.
  - Presets: `v1.27 Kawaii (current)` (the shipped look) + 3 example
    expression starts — `Kawaii soft glow`, `Kawaii cheeky blush`,
    `Robot minimal (no blush)` — plus the superseded/rejected history.
- `wwwroot/index.html`: 9-mood strip + dropdown, "Expression knobs (v1.27)"
  panel, blush checkbox, contact sheet to 720x528, reset -> v1.27 kawaii.

Verification: `dotnet build` clean (0 warnings); ran the lab on :5190 and
checked the JSON APIs — 10 presets, all 9 moods render with the right geometry
(Sleepy open 32 / Sad 55), **pixel checks pass**: HAPPY arch pixel exactly
(44,236,250) with the socket black, CALM blush exactly (110,59,69) = opa-110
pink blend, CALM smile & SAD frown cyan; contact 720x528; export carries
`soft`/`kBlushCol`/`archPeak`/`archThick`/`smileScale`. Run:
`tools/sprite_lab/run_sprite_lab.cmd` -> http://localhost:5180.

---

## 2026-12-06 - feat: Avatar EYES gets kawaii touches + THREE new expression moods - HAPPY (^^), SURPRISED, SLEEPY (v1.27.0)

Source change -> version MINOR **1.26.0 -> 1.27.0** (user-visible: the face now
expresses delight, surprise and sleepiness, and has blush cheeks + a smile).

Symptom / context: the user's terse ask was "Better_cuter_view_with_expressions";
asked to pick a direction, they answered **"Make it cuter with kawaii touches and
add the other moods to it too."** This is the fourth avatar iteration in the
taste loop (v1.24 flat discs -> v1.25 glossy -> v1.26 flat + animated ->
v1.27.0 kawaii + expressive): the flat glowing robot-eye look they chose is KEPT,
and cuteness/expression is layered on top.

Root cause: at v1.26 the face only spoke the five base moods (CALM / ALERT /
THINK / TALK / SAD) with a flat mouth bar — nothing "cute" (no cheeks, no smile)
and nothing reactive beyond the state machine (no delight after a reply, no
surprise on listen, no dozing while idle).

Fix / change:

- **`src/face.h` / `src/face.cpp`** — `FaceMood` grows three moods:
  **`FACE_HAPPY`** (IDLE for `Face::kHappyHoldMs` (3.5 s) after a spoken reply
  finishes — the glue sets `g_faceHappyUntil`, `faceParamsFor(..., happy)` picks it),
  **`FACE_SURPRISED`** (first `Face::kSurpriseMs` (600 ms) of LISTEN — "oh!"), and
  **`FACE_SLEEPY`** (IDLE after `Face::kSleepyIdleMs` (60 s) of quiet — napping).
  `sad` still beats everything; HAPPY only applies while IDLE. New pure constants
  `kHappyHoldMs` / `kSurpriseMs` / `kSleepyIdleMs` in `namespace Face`.
- **`src/face_sprite.{h,cpp}`** — `Params` gains `eyeStyle`:
  - `0` = flat glow disc (unchanged), `1` = the **HAPPY "^^" arch**: a thick
    upward-curving slit at the top of each socket (parabola
    `top = cy - 0.80*ky*(1-fx^2)`, thickness `0.55*ky`) — closed smiling eyes,
    flat cyan, no eyelid.
  - SURPRISED pose = extra-wide/tall disc (squash 128, fully open, centred);
    SLEEPY pose = heavy lids (openPct clamped to 32, squash 96, gaze down).
  - The disc rim AA softened (`soft` 0.16 -> 0.24) — a gentle "glow" edge (the
    kawaii softness; still flat inside, still no pupil/glint/gradient).
- **`src/main.cpp`**:
  - **Blush cheeks** (`kBlushCol` warm pink 255,138,160, bg_opa 110): two soft
    discs tucked below-outer of each eye; shown on CALM/HAPPY/SURPRISED/ALERT and
    gently pulsing with the breathing swell; hidden otherwise.
  - **Mouths per mood** (reusing the existing LVGL arc + bar): CALM = a small
    breathing **smile arc** (the "always-present smile"), HAPPY = a bigger delightful
    smile, SURPRISED = a round **"o"** (bar with radius = half), SLEEPY = a thin
    relaxed line; ALERT/THINK/TALK keep the flat bar; SAD now draws a **true frown**
    arc (top half = `bg_angles(180,360)`) — LVGL arcs sweep clockwise from 0° (3
    o'clock, 90° = bottom), so the old `(25,155)` "frown" was actually a belly-down
    arc; both halves are now geometrically correct (smile = `(0,180)`).
  - `machineStep` sets `g_faceHappyUntil = now + kHappyHoldMs` at both
    EF_PLAYBACK_DONE points (deadline-tick and audio-pump finish); `faceCb`
    passes `happy` into `faceParamsFor`; the sprite repaint key now includes
    `eyeStyle` so a disc->arch switch repaints.
- **`tools/gen_face_eyes.py`** — preview mirrors the new moods + renders the
  "^^" arch as `^`; frames list gains HAPPY / SURPRISED / SLEEPY.
- **Tests** — `test_face` +4 (`test_mood_happy_after_reply`, `test_mood_surprise_window`,
  `test_mood_sleepy_after_long_idle`, `test_mood_maps_state` updated for the
  LISTEN-at-t0 = SURPRISED mapping); `test_face_sprite` +4 (happy-arch pose +
  surprised/sleepy poses + `test_render_happy_arch` pixel test; the boundary
  canary now also runs the arch painter). All hand-built poses set `eyeStyle`
  explicitly.

Verification: `pio test -e native` -> **288/288 PASS** (281 prior + 7 new);
sanitizer gate `tools\test_native_san.ps1` -> **288/288 PASS** (clang
ASan+UBSan, fatal on first violation); `pio run` -> **SUCCESS v1.27.0 build 64**
(RAM 55.7%, Flash 41.7%; +~2 KB flash for the arch painter + blush, no RAM delta
since the blush are two tiny LVGL objects). **Not flashed** (one COM owner; flash
is the user's call). Hardware-verify: idle smile + gentle blush, `listen` = a
surprised "o" + wide eyes for ~0.6 s then settled ALERT, `think` squint, `speak`
voice mouth, a REAL reply ending in ~3.5 s of "^^" + big smile + blush, ~60 s of
quiet IDLE = dozing heavy-lidded face, AI error = droop + true frown, and the
soft glow rim on the flat discs.

---
## 2026-12-06 - tools: NEW "Face Sprite Studio" web lab (tools/sprite_lab) — zero-firmware face-art iteration

Source change -> **tools-only** (no firmware change, no version bump): a new
local web studio mirroring `tools/tts_blazor` for iterating on the EYES face
art before touching `src/face_sprite.cpp`.

Why: the face art went v1.24 flat → v1.25 glossy → v1.26 flat through three
firmware rebuilds to find a taste. The lab makes that loop zero-firmware:
render every mood + a blink live with the EXACT firmware math (C# port of
`FaceSprite::poseFor()` / `drawEye()`), A/B the past looks as presets or mix
new ones with toggles (flat vs gradient, pupil, glint, colours, roundness,
eye separation, v1.25 glossy → v1.26 flat), compare against the git-ignored
`docs/face*.png` reference (served locally, blended overlay), and **export
the paste-ready C++ constants** so the chosen direction ports 1:1.

- `tools/sprite_lab/` — .NET 10 minimal-API server (`FaceSpriteLab`) + one
  static `wwwroot/index.html` (Studio / Compare / Contact sheet / Export /
  decision-log tabs), published to `publish/`, port **5180**.
  Run: `tools/sprite_lab/run_sprite_lab.cmd` (publishes + serves; keep the
  window open); stop: `stop_sprite_lab.cmd`.
- Endpoints: `/api/presets` (6 A/B directions), `/api/render` (mood + openPct
  or TALK amp), `/api/contact` (6-mood sheet), `/api/blink` (loop), `/api/export`
  (C++ block + art JSON), `/api/reference` (docs/face*.png), `/api/health`.
- The renderer is a faithful port (same pose table, eyelid, AA band) — the
  flashed result matches the preview.

Source change -> version MINOR **1.25.0 -> 1.26.0** (user-visible: the avatar's
eyes + mouth changed look).

Symptom / context: the user's verdict on v1.25.0's glossy Anki/Vector eyes:
"the eyes look too polished now with pupils and dont look robotics like most
robot personal assistants or like docs/face.png". They want the reference
photo look — two FLAT round glowing lights (no internal detail) with the same
sprite animation kept.

Root cause: v1.25.0 painted each eye with a radial-gradient iris, a defined
dark pupil, and a white specular glint (`src/face_sprite.cpp` drawEye) —
"polished"/cute, not robotic; the mouth was a soft white bar. (v1.24.0's flat
discs were the right colour/detail but the wrong execution: no animation at
all.)

Fix / change:

- **`src/face_sprite.{h,cpp}`** — `drawEye()` now paints a **flat solid cyan
  disc** (44,236,250 — matching the reference photo's measured ~46,241,250):
  no radial gradient, no pupil, no glint. Kept: the **eyelid** (blink / THINK
  squint / SAD droop), the per-mood **vertical squash**, and the soft AA rim.
  `poseFor()` still emits `pupilPct`/gaze for API stability + the repaint key,
  but the painter ignores them.
- **`src/main.cpp`** — the mouth bar (`kMouthCol`) recoloured from soft-white
  to the **same flat cyan** as the eyes (reference face.png shows a little
  cyan bar under the eyes); all glossy references in comments/log updated.
- **`tools/gen_face_eyes.py`** — preview mirrors the flat disc (dropped the
  `#` pupil / `o` glint chars).
- **Tests** — `test_render_flat_discs_no_pupil` replaces the old pupil/iris
  test: flat fill (no gradient), no dark pupil, no white glint, eyelid cover.
  Pose tests unchanged. **Full host matrix + sanitizer re-run.**

Still animated: smooth lid blink (~2.8 s), per-mood shapes (round / wide /
squint / droop), breathing bob, and the cyan mouth bar that breathes in IDLE,
parts on LISTEN, presses on THINK and opens with the voice on SPEAK.

Source change -> version MINOR **1.24.0 -> 1.25.0** (user-visible: the avatar's
eyes + mouth changed look).

Symptom / context: the user rejected the v1.24.0 flat discs — "the eyes look
terrible, they are just circles with a flouresant blue colour and a green
mouth with the eyes moving and the moth not. The mouth has a blue dot at it
also! this feels far away from an animated and sprite level animation". Asked
for a direction, they chose **"Back to real sprite frames: ... Anki/Vector
style with defined pupils, shading and per-mood frames that animate."**

Root cause: v1.24.0 rendered each eye as ONE flat cyan `lv_canvas`-free disc
(40,232,250) — no shading, no pupil, no highlight — so it read as a neon
circle. The mouth was drawn in the tier **accent** (default LOW = green
90,220,120) and outside SPEAK stayed **frozen** (a static smile arc). The
"blue dot at the mouth" was the **LVGL arc knob** (the little drag-handle
`lv_arc` draws at its value end in LVGL's default theme-blue) on the smile
`faceMouthArc` — always rendered, never hidden.

Fix / change:

- **New pure module `src/face_sprite.{h,cpp}`** — the sprite art + renderer
  (dev rule 1.6, host-tested). `FaceSprite::poseFor()` is the frame picker
  (mood → width/squint/squash, pupil %, gaze offset); `FaceSprite::render()`
  paints two glossy eyes into a caller RGB565 buffer: radial-gradient iris
  (deep navy rim → bright cyan centre), a **defined dark pupil** that tracks
  gaze, a **white specular glint**, and an **eyelid** that closes for
  blink / THINK squint / SAD droop. Strictly bounded + canary-tested.
- **`src/main.cpp`** — the two flats discs (**removed**; `faceEyeNew`,
  `kEyeColour`) are replaced by one `lv_canvas` in PSRAM
  (240x176 = 84 KB, internal-heap fallback) filled by `FaceSprite::render()`
  and repainted **only when the pose key changes** (blink ~2.8 s, gaze
  ~800 ms, talking amplitude), plus the breathing bob moves the canvas.
- **Mouth (fix the "green, frozen, blue-dot" complaints):** recoloured to a
  soft white (`kMouthCol 235,238,245`) — no green; the everyday mouth is now
  a **small rounded bar that animates in every mood** (breathing in idle,
  parted on LISTEN, pressed on THINK, opening wide with the voice on SPEAK);
  the SAD frown arc keeps the LVGL **arc knob fully hidden**
  (`LV_PART_KNOB` bg_opa 0 + zero size) so the blue dot is gone.
- **`tools/gen_face_eyes.py`** (new) — dependency-free ASCII preview of every
  sprite pose (mirrors `poseFor`), so the art is reviewable without flashing.
- **`test/test_face_sprite/test_face_sprite.cpp`** (new, 8 tests) — pose
  picker mapping (round/wide/think/talk/sad), gaze clamping, and the
  **render buffer-boundary canary** + pixel checks (pupil dark, iris bright,
  glint white). Registry stays ONE skin (`eyes`).

Verification: `pio test -e native` -> **281/281 PASS** (273 prior + 8 new
sprite tests); sanitizer gate `tools\test_native_san.ps1` ->
**281/281 PASS** (clang ASan+UBSan); `pio run` -> **SUCCESS v1.25.0 build 61**
(RAM 55.7%, Flash 41.7%; +~33 KB flash for the renderer, -0 RAM vs v1.24.0
since the 240x176 canvas lives in PSRAM). **Not flashed** (one COM owner;
flash is the user's call). Hardware-verify: idle round eyes + smooth lid
blink + gaze wander, LISTEN wide big-pupil, THINK half-lid squint up-right,
TALK mouth+eyes open with the voice, SAD droop+frown, and "the blue dot at
the mouth is gone".

---
## 2026-12-06 - feat: EYES face = two smooth single-colour round cyan discs - no pupils / no light edge; blocky sprite art removed (v1.24.0)

Source change -> version MINOR **1.23.0 -> 1.24.0** (user-visible: the avatar's
eyes changed look).

Symptom / context: the user rejected the sprite EYES look — "the eye colours are
bad, it looks boxy and I dont like the contrast between the white edge and inner
blue ... [docs/face.png] is entirely one colour and roundy with no pupils". The
v1.20.0 art painted each eye as a 7x10 rectangle of 8x8-px blocks (56x80 px):
a near-white light-blue edge (185,232,255), a blue body (60,170,255) and a
deeper-blue pupil (18,70,140) — exactly the boxy, high-contrast look they meant.

Root cause: pixel-art sprites scaled x8 onto a 160x160 canvas are blocky by
construction, and the 3-tone palette (highlight edge + body + pupil) created
the unwanted white-edge/blue-inner contrast. `docs/face.png` — the look they
want — is two SOLID, ROUND, single-colour eyes (cyan, ~RGB 40,232,250), no
pupils, no edge.

- **`src/main.cpp`** — EYES is now **two LVGL disc objects**: solid flat cyan
  `lv_color_make(40, 232, 250)` (sampled from `docs/face.png`), round (radius =
  half the smaller side), single colour, no pupils and no edge. Per-mood
  behaviour preserved as smooth geometry in `faceEyesUpdate()`: CALM round +
  idle gaze-wander, smooth blink squash via `eyeOpenPct`, LISTEN wide,
  THINK squint + gaze up-right, TALK opens with the playback amplitude,
  SAD droop + squash, plus the subtle breathing bob. Removed the whole sprite
  pipeline: the `SpriteSkin` struct/painter, `eyesFrameFor`, the 160x160
  PSRAM canvas (frees 51 KB; RAM 55.9% -> 55.7%) and the `face_eyes_art.h`
  include.
- Deleted `src/face_eyes_art.h` (10-frame pixel art) and
  `tools/gen_face_eyes.py` (its generator) — no sprite art remains.
- `test/test_face.cpp` — dropped the `kEyesFrames` art-shape canary (no
  sprite-art data any more); registry tests unchanged.
- **Verification:** `pio test -e native` -> **273/273 PASS**; sanitizer gate
  `tools\\test_native_san.ps1` -> **273/273 PASS**; `pio run` ->
  **SUCCESS v1.24.0 build 59** (RAM 55.7%, Flash 41.6%). **Not flashed** (one
  COM owner) — flash + eyeball the round single-colour eyes under
  `idle/listen/think/speak` + a real reply.

---

Source change -> version MINOR **1.22.0 -> 1.23.0** (user-visible: a small
build-version tag now appears top-left on the face).

Symptom / context: after the avatar became a single EYES skin the user asked
to "put the version of the build in discretel font at the top left".

- **`src/main.cpp` `createFace()`** — added a small LVGL label in the top-left
  corner showing `fwVersionShort()` (e.g. `v1.23.0 b58`), using the smallest
  built-in font (`LV_FONT_DEFAULT`, montserrat 14) in a low-contrast grey so
  it reads but never distracts from the eyes. No new fonts or RAM bloat.
- **Verification:** `pio test -e native` -> **274/274 PASS**; sanitizer gate
  `tools\\test_native_san.ps1` -> **274/274 PASS**; `pio run` ->
  **SUCCESS v1.23.0 build 58** (RAM 55.9% / Flash 41.7%, unchanged from
  v1.22.0). **Not flashed** (one COM owner) — confirm the tag on the board.

---
## 2026-12-06 - feat: Avatar pruned to ONE face - EYES (blue) only; dot + tamagotchi removed (v1.22.0)

Source change -> version MINOR **1.21.0 -> 1.22.0** (user-visible: only the
default EYES skin remains).

Symptom / context: after the 3-skin v1.21.0 the user said "Lets just concentrate
on getting the default ...eyes (just blue eyes right and remove everything else".

- **Pruned to one skin** — dot + tamagotchi removed:
  - `face.h`/`face.cpp` registry 3 -> 1 (`FACE_SKIN_EYES = 0`, count 1). A
    stored NVS `fc` index from an older build (0/1/2) now maps to EYES.
  - Deleted `src/face_tamagotchi_art.h`; removed `kSpriteTamagotchi`,
    `spriteFrameFor`, the DOT procedural disc-eye widgets + `faceDotUpdate`,
    and trimmed `faceApplySkin`/`createFace`/`faceCb`/CLI help to the
    EYES-only sprite path. Renamed the shared `faceDotMoodCommon` ->
    `faceMoodCommon`. The EYES behaviour (mood shapes, gaze, blink, pupils,
    talking eyes) is unchanged.
- **Tests:** `test_face` registry asserts to 1 skin + the art canary now
  checks only the `eyes` art set; `test_cli` face-arg lines trimmed.
  `pio test -e native` -> **274/274 PASS**; `tools\\test_native_san.ps1` ->
  **274/274 PASS**. `pio run` -> **SUCCESS v1.22.0 build 57** (RAM ~55.9%
  [-0.2 from the prune], Flash ~41.7%). **Not flashed** (one COM owner) —
  hardware-verify the EYES skin.

---

## 2026-12-06 - feat: Avatar pruned from 8 to 3 faces - dot | tamagotchi | eyes - handoff to give dot + tamagotchi the same Anki emotions/flows (v1.21.0)

Source change -> version MINOR **1.20.0 -> 1.21.0** (user-visible: only three
faces remain; the default face is now EYES).

Symptom / context: after the 8-skin v1.20.0 the user said they only like `dot`
and `tamagotchi` (plus the new `eyes`), and asked to **remove all other faces
bar these 3** and hand off to start building the same Anki emotions/flows into
`dot` + `tamagotchi`.

- **Pruned to three skins** — retro/ring/anki/bmo/aibo removed:
  - `face.h`/`face.cpp` registry 8 -> 3 (`FACE_SKIN_DOT|TAMAGOTCHI|EYES`,
    count 3, renumbered 0..2 — a stored NVS skin index from an older build may
    now map differently; re-pick on first boot).
  - `dot` (flat disc eyes, procedural) kept; `tamagotchi` + `eyes` are the two
    sprite skins on the one shared canvas; `ring` (procedural) removed.
  - Deleted `src/face_retro_art.h` / `face_anki_art.h` / `face_bmo_art.h` /
    `face_aibo_art.h`; removed the ring palette/widgets/updater, the 4 pruned
    sprite palettes + their `spriteSkinFor` entries + `ringEye()`, and trimmed
    `faceApplySkin`/createFace/faceCb/CLI-help.
  - `spriteFrameFor` now uses `TAMAGOTCHI_FRAME_*` (no longer depends on the
    deleted retro header).
  - **Default face = `eyes`** (the full-Anki face) for both the fresh-NVS and
    invalid-stored-value fallback.
- **Handoff target (next session):** give `dot` + `tamagotchi` the SAME Anki
  emotions/flows as `eyes` (mirror `eyesFrameFor`): shape per mood, look-at-you
  gaze, emotional blink, growing pupils when listening, idle wander, talking
  eyes. For `tamagotchi` that means more frames + a custom `frameFor` picker;
  for `dot` (procedural) extend `faceDotUpdate` with the same mood shapes.
- **Tests:** `test_face` registry asserts to the 3 skins + the art canary now
  checks only the two remaining art sets (`tamagotchi` 7, `eyes` 10); `test_cli`
  face args trimmed. `pio test -e native` -> **274/274 PASS (22 suites)**;
  `tools\\test_native_san.ps1` -> **274/274 PASS**. `pio run` ->
  **SUCCESS v1.21.0 build 56** (RAM ~56.1% [-0.7 from the prune],
  Flash ~41.8%). **Not flashed** (one COM owner) — hardware-verify after the
  handoff builds the dot/tamagotchi emotions.

---

## 2026-12-06 - feat: Avatar adds EYES - the "full Anki" skin - two big glowing blue eyes with complete Anki behaviour (v1.20.0)

Source change -> version MINOR **1.19.0 -> 1.20.0** (user-visible: a new
face skin with a real behaviour engine).

Symptom / context: after the 7-skin v1.19.0, the user said they only like dot
and tamagotchi, and asked for "another one where it's just full blue eyes
looking at me like anki", wanting the actual Anki eye BEHAVIOUR, not just a
drawing. A design discussion covered Cozmo/Vector's repertoire (emotion = eye
shape, gaze/looking, emotional blink, pupil size = arousal, idle aliveness);
the user answered **"GO full Anki"** -> implement the complete set.

- **New `eyes` skin (`face eyes`)**: just two BIG glowing cool-blue eyes on
  black (Vector-style), nothing else, rendered on the shared sprite canvas.
  Own pixel art in `src/face_eyes_art.h` (generated by the new
  `tools/gen_face_eyes.py`) - 10 animated frames, deeper-blue pupil +
  light-blue highlight over cool-blue.
- **Custom frame picker (`eyesFrameFor`)**: a new optional `frameFor` member
  on `SpriteSkin` lets a skin choose its own frame from FaceParams (the five
  7-frame skins keep the standard mood mapping; EYES uses the full Anki
  behaviour). Encoded:
  - shape per mood: ROUND (calm) / WIDE (listen) / THINK (squint) /
    TALK_SOFT + TALK_OPEN (speak, by playback amplitude) / SAD (droop)
  - "looking at you": ROUND keeps a centred pupil by default
  - emotional blink: slow heavy-lid BLINK in calm, quick BLINK_ALERT in alert
  - pupils grow while LISTEN (WIDE = big pupil - the arousal cue)
  - idle gaze-wander: LOOK_L / LOOK_R follow the existing gazeDx drift
  - talking eyes: TALK_OPEN / TALK_SOFT switch on amplitude while SPEAK
  - sad: eyes droop low + heavy lid, slow feel
- **Registry 7 -> 8** (`face.h/cpp`): `FACE_SKIN_EYES = 7`, count 8; old
  stored NVS values 0..6 unchanged (eyes appended). `face eyes` / BOOT tap /
  NVS `fc`; CLI help + `runFaceCmd` list updated.
- **Tests:** `test_face` art canary now accepts a skin's own frame count
  (>= 7) and validates the EYES grids; registry asserts cover all 8 names /
  parses / next-wrap (count 8). `test_cli` +1 (`face eyes`). `pio test -e
  native` -> **274/274 PASS (22 suites)**; `tools\\test_native_san.ps1` ->
  **274/274 PASS**. `pio run` -> **SUCCESS v1.20.0 build 55** (RAM ~56.8%,
  Flash ~41.9% - the 10 EYES frames are small const art on the SAME canvas).
  **Not flashed** (one COM owner) - hardware-verify: `face eyes` + the four
  force-states + a real reply's mouth; the user keeps the winner.

---

## 2026-12-06 - feat: Avatar grows 3 -> 7 skins - ANKI + TAMAGOTCHI + BMO + AIBO, all RETRO-family sprites on ONE shared canvas (v1.19.0)

Source change -> version MINOR **1.18.0 -> 1.19.0** (user-visible: four new
face skins + the default face becomes RETRO).

Symptom / context: user reviewed v1.18.0: *"I love the retro with blue eyes
and hate the others as they are not simple or like Anki. I want 2 more retro
styles, which one is like Anki, or some other personal Assistant that already
exists (and it retro style)."* Asked which second skin; the user picked
**all four**: Anki + Tamagotchi + BMO + Aibo.

- **Four new RETRO-family skins** (all OUR OWN pixel art — no external
  assets / no licence obligations; same "recreated, not copied" treatment the
  Cozmo motif has had since v1.17):
  - **ANKI** (`face anki`): the `docs/face.png` Cozmo look redrawn as a
    blocky sprite — dark charcoal faceplate, **ASYMMETRIC glowing cool-blue
    eyes (SMALL left / BIG right)** + a smile (7 animated frames).
  - **TAMAGOTCHI** (`face tamagotchi`): 90s digital-pet look — egg shell +
    antenna (tip glows on LISTEN) + a dark LCD screen with two big blue eyes.
  - **BMO** (`face bmo`): boxy game-console pal — square body + antenna +
    dark screen bezel with two big blue eyes + smile.
  - **AIBO** (`face aibo`): retro robot pup — rounded silver head + dark
    floppy ears + two big close-set glowing eyes.
  - Each is **7 frames** (IDLE/BLINK/LISTEN/THINK/SPEAK1/SPEAK2/SAD — the
    same semantics as RETRO), a 20x20 grid, minimal cool-blue palettes
    (`src/face_anki_art.h` / `face_tamagotchi_art.h` / `face_bmo_art.h` /
    `face_aibo_art.h`).
- **One shared sprite canvas (refactor):** the five RETRO-family skins now
  share a SINGLE 160x160 PSRAM canvas (51 KB) through a generic `SpriteSkin`
  (frames + palette) painter in `src/main.cpp`. Repaint is keyed on
  `skin<<8|frame`, so both a frame change AND a skin switch repaint; adding a
  skin is just art + palette + one registry row. RAM only +0.7%.
- **Skin registry 3 -> 7** (`face.h/cpp`): `FACE_SKIN_DOT|RETRO|RING|ANKI|
  TAMAGOTCHI|BMO|AIBO` (count 7, old stored NVS values unchanged);
  `face <skin>` / BOOT tap / NVS `fc` all cycle the new skins; CLI help +
  `runFaceCmd` list updated.
- **Default face now RETRO** (the user's favourite), not DOT — both a fresh
  NVS boot and the invalid-stored-value fallback land on RETRO.
- **Tests:** `test_face` +2 — `test_skin_count` and `test_sprite_art_shape`
  (a canary that every one of the 5 art sets is exactly 7 frames x 20 rows x
  20 chars of valid painter roles, so a typo in the pixel grids can never
  ship; it caught three 21/22-char rows during development); registry asserts
  extended to all 7 names/parses/next-wrap; `test_cli` +4 face-arg parses.
  `pio test -e native` -> **274/274 PASS (22 suites)**;
  `tools\\test_native_san.ps1` -> **274/274 PASS**. `pio run` ->
  **SUCCESS v1.19.0 build 52** (RAM ~56.5% [+0.7], Flash ~41.9% [+0.2 = the
  sprite art constants]). **Not flashed** (one COM owner) — hardware-verify:
  `face retro|anki|tamagotchi|bmo|aibo` + the four force-states + a real
  reply's mouth + tier accent; the user keeps the winner.

---

## 2026-12-06 - feat: Avatar GLOW replaced by RETRO - blocky sprite face + big cool-blue "EVE" eyes (v1.18.0)

Source change -> version MINOR **1.17.0 -> 1.18.0** (user-visible redesign: the
v1.17 `glow` skin was rejected; replaced by a sprite-based `retro` skin).

Symptom / context: user reviewed v1.17 and said: *"this looks terrible and
nothing like Anki ... it looks to be using LVGL primitives instead of animated
sprites, like Anki ... There are many colours rather than just the cool blue
eyes like EVE in Wall-E. so redo it like this and you had something like this
previously also in a simple blocky retro style."* So the previous procedural
layered-circle GLOW (LVGL primitives + multi-colour halo/core) was wrong;
the user wanted the ANIMATED-SPRITE / pixel-art rendering (the v1.16 CHIBI
"blocky retro" look) with a single cool-blue glowing-eye motif.

- **`glow` skin removed, `retro` skin added** (v1.18.0): a 20x20 pixel-art
  character painted x8 onto a 160x160 PSRAM canvas (same canvas pipeline the
  user liked from the v1.16 CHIBI — `src/face_retro_art.h`). It's a blocky
  retro **gadget with two BIG glowing COOL-BLUE eyes** (the EVE vibe) and a
  **minimal blue-only palette**: cool grey-white head `#`, cool-blue eye `B`,
  light-blue highlight `C`, blue mouth `m` — no tier-colour wash (the old skin
  tinted everything; this stays blue). **Seven animated sprite frames** mapped
  from the pure `FaceParams` mood/blink/amplitude: IDLE / BLINK / LISTEN
  (eyes grow + blue ear dots) / THINK (half-lid eyes + shared sweeping ring) /
  SPEAK1·SPEAK2 (jaw opens with playback amplitude) / SAD (droop + frown).
- **Rendering:** `retroPaintFrame()` paints only when the frame index changes
  (blink is the only per-~2.8 s redraw), then a subtle breathing bob; the
  shared mouth/LISTEN-orbit/THINK-ring mood widgets are unchanged.
- **Skin registry** (`face.h/cpp`) renamed `FACE_SKIN_GLOW` -> `FACE_SKIN_RETRO`
  (name `glow` -> `retro`); **dot** and **ring** are unchanged (kept).
- **Tests:** `test_face` skin-registry asserts updated (`retro`; `glow` now
  asserts unknown) · `test_cli` arg strings refreshed. `pio test -e native` ->
  **272/272 PASS (22 suites)**; `tools\\test_native_san.ps1` ->
  **272/272 PASS**. `pio run` -> **SUCCESS v1.18.0 build 51** (RAM 55.8%,
  Flash 41.7%). **Not flashed** (COM port has one owner) — hardware-verify:
  `face dot|retro|ring` + the four force-states + a real reply's mouth; the
  user keeps the winner.

---

Source change -> version MINOR **1.16.0 -> 1.17.0** (new user-visible feature:
the face is now THREE variants of the single look the user liked — flat-disc
`dot`, the Cozmo-style glowing-eyes `glow`, and hollow-ring `ring`; the
pixel-art `chibi` + Twemoji `emoji` skins were dropped).

Symptom / context: "I only liked face dot. But I want 3 type of face dot." The
user also pointed at a reference image (`docs/face.png`) they keep seeing and
asked whether it is reusable. Analysed the image (Pillow): it is a *photo* of an
**Anki Cozmo** desktop robot — asymmetric glowing cyan eyes (small left, big
right) + a small smile on a dark faceplate. Licence verdict: the **Cozmo ASSETS
are proprietary** (© ANKI LLC, "All Rights Reserved"; Digital Dream Labs' GitHub
has no public repos), so we do NOT copy them — but the "two glowing dots + smile
on black" look is a **generic minimal motif**, so we recreate it procedurally
from our own LVGL primitives (no art copied, nothing to attribute). User chose:
**dot + glow + ring, drop chibi/emoji.**

- **Skin set becomes the DOT family** (`face <dot|glow|ring>`): all three are
  the same engine (disc eyes from `dotCircle`, `lv_arc` mouth, LISTEN orbit
  dots, THINK sweeping ring) — only the EYES differ:
  - **DOT** (default): flat dark discs + white glints — unchanged, kept as-is.
  - **GLOW** (`face glow`): the docs/face.png look — each eye is three layered
    discs (dim halo -> mid -> bright core); **small left (d16/26/40), big right
    (d28/42/58)**; cyan-white glow tinted toward the tier accent (LISTEN makes
    it brighter, SPEAK/SAD warms the core). Recreated, not copied.
  - **RING** (`face ring`): hollow rounded rings (transparent fill + thick
    border) — the black screen is the pupil; blink squashes to a slit.
- **Shared mood layer** extracted once: `faceDotMoodCommon()` renders the mouth
  (smile arc / frown arc / flat bar / amplitude-driven bar), LISTEN orbit dots
  and THINK ring for every skin — each skin's updater just moves its eyes then
  calls it (~60 LOC saved).
- **Removed chibi + emoji** (the v1.16.0 pixel-friend and Twemoji pack): deleted
  `src/face_chibi_art.h`, `src/face_emoji_art.h`, `tools/face_emoji_gen.py`,
  the lv_img/lv_canvas machinery and the `FACE_EMOJI_READY` gate. **Frees the
  ~95 KB emoji flash + the 51 KB PSRAM canvas** — Flash back to **41.7%**,
  RAM **55.7%**. Twemoji CC-BY attribution removed from STATUS (art gone).
- **Pure registry** (`face.h/cpp`) renamed to the DOT family
  (`FACE_SKIN_DOT|GLOW|RING`, names `dot|glow|ring`); default skin = **dot**
  (the user's favourite, also the NVS `fc` fallback). `faceCycleSkin()` no
  longer needs to skip a "not-built" skin.
- **Tests:** `test_face` skin-name tests updated (glow/ring; `chibi` now asserts
  unknown) and `test_cli` args refreshed. `pio test -e native` ->
  **272/272 PASS (22 suites)**; `tools\\test_native_san.ps1` ->
  **272/272 PASS**. `pio run` -> **SUCCESS v1.17.0 build 50** (RAM 55.7%,
  Flash 41.7%). **Not flashed** (COM port has one owner) — hardware-verify:
  BOOT-tap / `face dot|glow|ring`, the four force-states, a real reply's mouth,
  tier accent; the user keeps the winner.

---

Source change -> version MINOR **1.15.0 -> 1.16.0** (new user-visible feature:
the board becomes a clean "black background + one face" screen; the user picks
between three look-and-feels live, and the dashboard chrome is gone).

Symptom / context: the user reviewed the v1.15.0 avatar (procedural face on the
right half next to the chat panel) and was not happy with it. Requested: a
**simple entire black background and just a face on the screen** (unless there
is an error), something **cute** that **animates when going into each mode**,
and design samples to choose between *before* implementing. Online-reuse
research (checked live): Xiaozhi-esp32 (MIT) emotion-pack face system +
assets generator, Twemoji art (CC-BY 4.0), LVGL v7 smart-gadget procedural
face (MIT), ESP-BOX (Apache-2.0). User chose **C (DOT) + B in both variants**,
so this build ships all three as selectable skins.

- **Full-screen face mode (`createUi`)**: the dashboard chrome (title, clock,
  day, battery, status, chat panel, hint) is no longer created — the screen is
  one black `scr` + the face + the red AI-error banner (the only non-face
  element; while it is visible the face itself turns sad). All the removed
  info stays reachable over serial (`info`, `batt`, `log`, `state`).
- **Three interchangeable skins over one pure `FaceParams`** (the pure module
  is the single source of truth, extended with a shared expressive layer):
  - `face.h` gains **`FaceMood`** (CALM/ALERT/THINK/TALK/SAD — state maps to
    mood, an AI-error overrides to SAD), **gaze** (pupil drift dx/dy -3..3:
    IDLE wanders lazily, THINK looks up-right, SPEAK looks down, SAD droops),
    and a **skin registry** (`FACE_SKIN_DOT|CHIBI|EMOJI`,
    `faceSkinName/IndexForName/NextIndex`) — all pure + host-tested.
  - **DOT** (`face <dot>`): geometric kawaii — two dark disc eyes with white
    glints (blink shrinks the disc), an `lv_arc` mouth that morphs
    smile arc / frown arc / flat bar / amplitude-driven open mouth, six orbit
    dots while LISTEN, a sweeping ring while THINK. Zero assets.
  - **CHIBI** (`face <chibi>`, default): our own **20x20 pixel friend** (in
    `src/face_chibi_art.h`, 7 frames: idle/blink/listen/think/speak1/speak2/
    sad — own art, no licence obligations), painted x8 onto a 160x160
    `lv_canvas` in PSRAM (51 KB, internal-heap fallback) **only when the frame
    changes**; the rest is a breathing bob. Face = cream, pupils = dark,
    mouth/ears/antennae = tier accent (LOW green / MEDIUM blue / HARD amber).
  - **EMOJI** (`face <emoji>`): Xiaozhi-style **Twemoji emotion pack** — 6
    frames (🙂 listen 😮 think 🤔 talk 😄/😆 sad 😢), 96px RGB565 generated by
    the new `tools/face_emoji_gen.py` (downloads + converts, Pillow) into
    `src/face_emoji_art.h`, shown via one `lv_img` at zoom 200 (192px).
    **Licence:** Twemoji is CC-BY 4.0 — attribution kept in STATUS.md and the
    generated header. Until the tool is run, `FACE_EMOJI_READY=0` and the skin
    correctly refuses to activate with a serial hint (DOT + CHIBI always work).
- **Switching + persistence**: new serial command **`face`** /
  **`face <dot|chibi|emoji>`** (via `cli` CMD_FACE, help text updated) and a
  **BOOT tap** while IDLE cycles skins — A/B on hardware without serial; the
  choice is persisted in NVS key `fc` (`aiConfigLoad/Save`).
- **Interaction change**: BOOT tap no longer scrolls the chat (there is no chat
  panel) — it cycles the face skin. PTT hold is unchanged.
- **Tests:** `test/test_face` +10 (mood per state, SAD override, gaze by state
  + idle drift determinism + sad droop, skin names/parse/next-wrap) and
  `test_cli` +3 asserts (`face` parses). `pio test -e native` ->
  **272/272 PASS (22 suites)**; `tools\\test_native_san.ps1` (mandatory
  ASan+UBSan gate — the change allocates the 51 KB chibi canvas) ->
  **272/272 PASS**. `pio run` -> **SUCCESS v1.16.0 build 49**
  (RAM **55.8%** [+~1 KB], Flash **45.1%** [+~95 KB = the 6 emoji frames]).
  **Not flashed** (COM port has one owner; flashing is the user's call) —
  hardware-verify: `face dot|chibi|emoji` + the four force-states + a real
  reply's mouth + tier accent, then pick the winner (`face <skin>` persists).

---

Source change -> version MINOR **1.14.1 -> 1.15.0** (new user-visible feature: the
board's assistant now has an animated procedural face, driven by the state machine +
playback amplitude + per-tier accent).

Request: "move onto the next roadmap item" -> the **Avatar (face)** Phase-2 element
([`ROADMAP-face.md`](archive/ROADMAP-face.md) was PLANNED, nothing built).

- **New pure module `src/face.{h,cpp}`** (dev rule §1.6, Arduino-free, host-tested): the
  deterministic analog of "what the face should look like right now".
  - `FaceParams { eyeOpenPct, mouthOpenPct, thinkPct, listening, accent, breathePct }`.
  - `faceParamsFor(state, nowMs, sinceMs, ampPct)` — a periodic **blink** (every 2.8 s,
    ~180 ms), a gentle **idle breathing** swell, a **mouth** that opens 8→100 with
    playback amplitude while SPEAK (lips pressed otherwise), a **THINK** 0..100 sweep
    (drives the spinner), and a `listening` flag.
  - `faceAccentForTier(0|1|2)` -> **LOW green / MEDIUM blue / HARD amber** (the
    per-tier accent ROADMAP-models.md defines), `faceAccentBlend()` for smooth fades.
- **`audio_io` gains `audioPlayAmpPct()`** — live playback peak (0..100) over a ~50 ms
  mono-16 PCM window around the current cursor, so the face mouth reacts to the speech
  energy actually about to play, not wall-clock progress.
- **LVGL widget (thin glue in `src/main.cpp`)**: a head card + two blinking eyes + a
  talk mouth + LISTEN "ears" (headphone highlight) + a THINK sweeping `lv_arc` ring.
  A ~40 ms `faceCb` lv_timer feeds every widget from `FaceParams` each frame. The
  **accent follows the effective tier** (`g_jobModel` spoken tier wins, else the armed
  `g_modelName`) and fades across a tier change. The chat panel was narrowed to the
  **left half** (still scrollable) so the face owns a 150x150 right-half zone; the
  header labels are unchanged.
- **Tests:** new `test/test_face` (**13**): accent tiers + unknown-fallback + blend
  endpoints/clamp; blink open/busy/reopen at fixed `Face` phases; SPEAK mouth tracks +
  clamps amplitude; per-state listening/mouth; THINK sweep determinism; default accent.
  `pio test -e native` -> **264/264 PASS (22 suites)**; `tools\\test_native_san.ps1`
  (ASan+UBSan — mandatory; writes nothing but the pure face math) -> **264/264 PASS**.
  `pio run` -> **SUCCESS v1.15.0** (`build_info/last_build.txt`). **Not flashed** (COM
  port has one owner; flash is the user's call). Hardware-verify pending: blink in
  IDLE, ears in LISTEN, ring in THINK, mouth opening during an AI reply, tier accent
  changing with `model`/spoken names.

---

Source change -> version PATCH **1.14.0 -> 1.14.1** (behavior correction of the v1.12.0
content-anomaly retry, found live during the v1.14.0 `ttshint` A/B).

- **Symptom (live, 2026-12-05, during the `ttshint`/`voice` A/B on v1.14.0):** switching to
  `voice hannah` made every reply "really slow". The board log showed WHY: `TTS stats: 5999 ms,
  peak 23472, quiet 52268/95996 (54%)` → `TTS content anomaly (pause-packed/short render) -
  retrying once` → the SECOND draw was **byte-identical** (same 5999 ms / 54%) → `still anomalous -
  playing anyway (2nd draw)`. The TTS hop took **9.48 s** for a 4.4 s job. A `cheerful`/troy turn
  also misfired at 46% quiet. The retry's quiet-only rule (`>45% dead air on >= 2 s`) was calibrated
  against troy's ~27%-quiet normal draw — but quiet% is VOICE-DEPENDENT: hannah legitimately
  renders ~46-54% quiet on every draw (same signature as the real 2x anomaly at 52.7%), so the rule
  fired on nearly every hannah-style turn, doubled the wait, and the re-POST was pure waste because
  Orpheus's render is deterministic for a fixed input.
- **Root cause:** the v1.12.0 anomaly signature used quiet% ALONE; there is no quiet% threshold that
  separates the real 2x-length anomaly (52.7% quiet) from legitimate pausy-voice cadence (54% quiet).
- **Fix (`src/wavstats.{h,cpp}`):** the pause-packed rule now ALSO requires the draw to be far longer
  than the provider's normal per-character cadence: `ms >= inputChars * 550` (~1.8 chars/s; normal
  Orpheus paces ~3-4 chars/s ≈ 270 ms/char, the real bad draw was ~1.6 chars/s ≈ 630 ms/char, so
  550 ms/char sits between). `wavAnomalous(st, rate, inputChars)` — the TTS hop passes the spoken
  char count. A naturally pausy voice at a NORMAL duration never trips; a genuine 2x-length render
  still does (documented 10.1 s / 16 chars case -> anomalous). The <40 ms and >=90%-silent rules are
  unchanged. Regression test: hannah-shape (6.0 s, ~50% quiet, 22 chars) must NOT trip; the 2x shape
  (10.0 s, ~50% quiet, 16 chars) MUST. test_ai_pipe's pause-packed mock becomes a real 20 s 2x draw
  (30-char reply needs >= 16.5 s to trip) instead of the old 2 s clip.
- **Verification:** `pio test -e native` -> **251/251 PASS** (test_wavstats +1 hannah regression,
  test_ai_pipe pause-packed mock updated to a real 20 s 2x draw); `tools\\test_native_san.ps1`
  (mandatory - reads PCM buffers) -> **251/251 PASS**; `pio run` -> see `build_info/last_build.txt`
  (expected v1.14.1). Not flashed.
- **Also noted for the A/B:** `voice hannah` itself renders slowly (6.0 s for "Sure! 2+2 equals 4.",
  54% quiet) — the misfire fix stops the pointless 2x wait, but hannah remains a slow cadence.
  The `[fast]`/`cheerful` delivery choices were all under test when this was found.

---

## 2026-12-05 - feat: runtime voice-naturalness knobs - `ttshint <direction>` + `volume <0-100>` (v1.14.0)

Source change -> version MINOR **1.13.0 -> 1.14.0** (two new user-visible serial
commands, NVS-persisted: the v1.13.0 cadence hint is now runtime-tunable and the
codec output gain is now live-settable).

- **Symptom / context:** after v1.13.0 the replies are quicker but "still not natural like it does
  on the pc". The v1.13.0 live board log (`smoke-20261205-181400.log`) proves the digital path is
  byte-exact and correctly paced: `[AUDIO] TTS WAV: 16000 Hz mono, 16-bit (already board rate)`,
  `[AUDIO] TTS stats: 2360 ms, peak -1.8 dBFS, 0.00% near-full, 14.6% quiet`, `playback done: 2360 ms
  audio in 2291 ms wall` (the ~69 ms gap is the DMA-ring tail, not a clock error), no short I2S
  writes. The PC (Persona Lab) plays the same 16 kHz WAV at its native rate, so the digital signal
  is identical — the audible difference is the ANALOG chain (tiny speaker, codec + amp, and the
  gain staging: the [fast] TTS track peaks **-1.8 dBFS**, and the codec output runs at 90/100).
- **Remaining variable = gain staging + delivery/voice choice, and it needed to be tunable on
  hardware without a rebuild (an ear can't be unit-tested).** Spectral analysis of the current
  renders (centroid 1902-2165 Hz, 0% near-full) shows none is "robotic" in the sample domain.
- **Fix = two runtime knobs (both NVS-persisted):**
  1. **`ttshint <fast|cheerful|excited|whispers|slow|none>`** — makes the v1.13.0 `TTS_SPEED_HINT`
     runtime-selected: `AiPipeCfg.ttsHint` (null -> module default "[fast] ", "" -> disabled) is
     prepended to the SPOKEN text in the TTS hop, still gated on the Orpheus model id so a future
     non-Orpheus provider never speaks the tag literally. Only the provider's documented directions
     are accepted (an unknown "[x]" would be spoken). Wired through `cli` (CMDs TESTED in test_cli),
     `runTtsHintCmd`, NVS key `dh` (loaded only when present so a stored "" survives reboot).
  2. **`volume <0-100>`** — live ES8311 DAC output gain via new `audioSetVolume()` in audio_io
     (create/set/delete handle, same pattern as the mic-gain setup; log `[AUDIO] output volume = N`),
     applied at boot after `aiConfigLoad`, persisted NVS key `vl`, default stays 90 (L6's tuning for
     the quiet mic echo). The idea: TTS peaks at -1.8 dBFS, so dropping to ~70 often removes analog-
     stage grit on transients.
- **Tests:** test_cli +4 (`ttshint cheerful`/`ttshint none`/`volume 70`/bare `volume` parse);
  test_ai_pipe +3 (`cfg.ttsHint` override carries `[cheerful]` in the TTS body while the written
  reply stays clean; explicit "" disables the tag entirely; a non-Orpheus ttsModel never gets the
  tag). `pio test -e native` **250/250 PASS**; `tools\\test_native_san.ps1` (mandatory — writes
  buffers) **250/250 PASS**; `pio run` -> see `build_info/last_build.txt` (expected v1.14.0).
- **Next on hardware (by ear, no rebuild):** boot, then A/B `volume 70` vs `volume 90`, and
  `ttshint none|cheerful|excited` vs the default `fast` — the combination of gain + direction/
  voice is the last un-provable-in-code variable; the winners can then be baked as defaults.

---

## 2026-12-05 - fix: "still slow and distorted" - Orpheus "[fast]" cadence hint on the TTS hop (v1.13.0)

Source change -> version MINOR **1.12.0 -> 1.13.0** (user-visible: replies now speak at the
provider's "fast" vocal direction instead of its slow default cadence).

- **Symptom (reported again after v1.11.2/v1.12.0):** the assistant's spoken replies "still sound slow
  and distorted". The 2026-12-05 A/B had concluded "the slow is the provider's render" — but the user
  pushed back, so this session re-ran the whole chain from the ground up with live data.
- **What was re-verified (live, 2026-12-05):**
  1. **Digital chain is correct end-to-end.** A live Groq call with the firmware's EXACT body
     (`canopylabs/orpheus-v1-english`, voice `troy`, `sample_rate=16000`, input "2 plus 2 equals 4.")
     returned **169 030 B / 16 kHz mono 16-bit** — and two consecutive draws were **byte-identical**
     (5,279 ms each; matches the v1.11.2 PC analysis of 5279.8 ms exactly), proving the render is
     deterministic today. No digital clipping: peak −3.6 dBFS, 0.00% near-full-scale, quiet ~26.5%.
  2. **The board's playback path is correct at 16 kHz** (previous pacing log 4590 ms audio in 4508 ms
     wall, zero short I2S writes); the ES8311 clock-chain ratios are correct for the actual
     4.096 MHz MCLK / 512 kHz BCK / 16 kHz WS (the codec runs the SAME divider row for 16k@4.096 M and
     44.1k@11.2896 M — both 256×fs — so the leftover `EXAMPLE_SAMPLE_RATE 44100` default in
     `lib/es8311/es8311.h` is harmless); the mono-left I2S slot is exactly what the board's speaker
     chain consumes (L5 lesson: "ES8311 outputs the LEFT slot").
  3. **The "slow" is the provider's DEFAULT CADENCE, and it is big and measurable.** The same text
     without any direction = **5,279 ms** for a 6-word phrase (a human takes ~1.5–2 s). With the
     documented `[fast]` vocal direction (ROADMAP-AI §TTS / TTS Persona Lab list it) = **99 910 B /
     3 119 ms = 41% shorter**, still clean (peak −1.8 dBFS, 0% near-full, ~35% quiet — far under the
     45% v1.12.0 anomaly threshold, so the content-retry cannot misfire). A `[fast]`/`hannah` draw =
     3 359 ms. The periodic 2.045×-length "pause-packed" draws (10.1 s / 52.7% quiet — the 17:34 turn)
     are a separate non-determinism that v1.12.0's content-anomaly retry already catches — **but
     build 43 was never flashed**, so the board (v1.11.2 today) still plays them as-is.
  4. **The "distortion" is not digital clipping** (0.00% near-full-scale on every draw this session).
     It is the breathy `troy` voice texture at 16 kHz on a small speaker, plausibly boosted by the
     codec's output volume 90/100 overdriving the analog amp on transients.
- **Fix = Orpheus cadence hint on the TTS hop (`src/ai_pipe.cpp`).** Compile-time `TTS_SPEED_HINT`
  (default `"[fast] "`, empty disables) is prepended to the SPOKEN text only — the copy built inside
  the TTS hop, never the written reply/transcript — and is gated on `ttsModel` containing `orpheus`
  (so a future non-Orpheus TTS provider never speaks the tag literally). The hint counts toward
  `AI_TTS_CHARS` so a max-length reply still speaks `AI_TTS_CHARS` real words.
- **Verification:** host test `test_tts_body_carries_speed_hint_but_reply_is_clean` (the TTS body
  starts `"input":"[fast] The capital of France is Paris."` and the caller's written reply has NO
  `[fast]`). Live A/B numbers above. `pio test -e native` + `tools\\test_native_san.ps1` (mandatory —
  this writes the speak buffer) → **247/247 PASS**. `pio run` → see `build_info/last_build.txt`
  (expected v1.13.0).
- **Not changed (flagged):** output volume stays 90 (tuned for the quiet mic-echo path in L6; a
  TTS-only volume reduction is a follow-up if the analog overdrive theory needs proving by ear). The
  v1.12.0 anomaly retry still needs flashing alongside this build for the stray 2×-length draws.

---

## 2026-12-05 - feat: TTS content-anomaly retry - a pause-packed/broken Orpheus render is re-requested once (v1.12.0)

Source change -> version MINOR **1.11.2 -> 1.12.0** (new user-visible behaviour: the pipeline
now re-requests a TTS reply whose CONTENT looks broken).

- **The "much worse" turn (17:34) explained by a live A/B:** the board (v1.11.2 build 42, flashed
  17:32:59) returned 345 670 B / **10.11 s** for "2 plus 2 equals 4.", with `TTS stats: 10110 ms,
  peak −8.1 dBFS, 0.00% near-full, 52.7% quiet` — and a PC reproduction of the **same** request
  (~a minute later) returned **169 030 B / 5.28 s again** (2.045x longer on the board's draw: the
  exact "2x-length provider render" anomaly seen before, now with a per-turn stats proof). The
  firmware did not change sound behavior in v1.11.2 (diff = one added log line); the bad draw is
  Groq Orpheus being non-deterministic: sometimes it pads the reply with ~1.1 s of INTERNAL dead
  air on top of the normal ~0.7+0.5 s padding, making identical text render ~2x slower.
- **Fix = content-anomaly retry (ONE re-request, budget-guarded):** `src/wavstats.h/cpp` gains
  `wavAnomalous()` (pure, host-tested) — a reply is anomalous when it is < 40 ms of PCM, >= 90%
  silent over >= 250 ms, or >= 2 s with > 45% near-silence (the measured normal render is ~27%
  quiet, the bad draw ~55%: wide margin both ways). `ai_pipe.cpp`'s TTS hop now checks every 2xx
  WAV's content: transport failures keep the C3 policy (no same-provider retry), but a CONTENT
  anomaly re-POSTs the identical body ONCE before playback (same provider — the next draw is
  usually normal, proven live; THINK-budget guard, so a busy session pays nothing extra). If the
  second draw is still anomalous it is **played anyway** (speech beats silence; the job never
  hard-fails on a weird draw). Every reply also logs `[AI] TTS stats: <ms> ms, peak <n>,
  quiet <q>/<n> (<p>%)` at the hop (complements the `[AUDIO] TTS stats:` line at playback).
- **Tests:** `test_wavstats` +5 anomaly rules (normal-not-tripped, pause-packed, short, all-silent,
  empty); `test_ai_pipe` +3 (anomaly→normal retries once with the good draw, anomaly→anomaly
  plays the second draw, normal content does NOT retry and keeps the exact 3-call shape).
  **246/246 native + sanitizer; `pio run` SUCCESS v1.12.0 build 43. Not flashed.**
- Next board flash: a bad draw logs `TTS content anomaly ... retrying once` and usually plays a
  normal-length second draw — the "sounds slow" turns become self-healing.

---

## 2026-12-05 - fix: prove TTS playback - definitive PC/board A/B + per-turn stats tripwire (v1.11.2)

Source change -> version PATCH **1.11.1 -> 1.11.2**.

- **Symptom (reported again after v1.11.1):** "playback still sounds slow and distorted".
- **Definitive A/B (close the debate):** reproduced the exact TTS call from the live log
  (`canopylabs/orpheus-v1-english`, voice `troy`, input "2 plus 2 equals 4.",
  `sample_rate=16000`) on the PC and analyzed the WAV. The host numbers match the
  board's log **sample-for-sample**: reply 169 030 B (identical to `speech ok:
  169030 B`), fmt 16 kHz mono 16-bit, `dataOffset` 78, raw duration **5279.8 ms**,
  lead silence **510 ms** (= the board's `trimmed 510 ms lead`), speech span
  4.53 s (= the board's 4.59 s post-trim, which keeps its 60 ms tail), peak −3.6 dBFS,
  **0.0% near-full-scale**, ZCR 0.071 (clean speech). The board played a byte-identical,
  correctly-paced (4590 ms audio in 4508 ms wall ≈ exact 16 kHz minus the ~90 ms DMA ring
  tail) copy of what the provider returned. **The "slow" is the provider's render**
  — Orpheus "troy" genuinely takes ~4.5 s to say "2 plus 2 equals 4." — and the
  "distortion" is not clipping (digits verified); it is the voice's breathy quality.
  Also re-verified the ES8311 clock chain: the codec's 44.1 kHz-vs-16 kHz config produces
  **byte-identical divider registers** (both MCLK = 256×fs rows share pre_div/mult/div/osr),
  so the codec is consistent with the actual 4.096 MHz MCLK / 512 kHz BCK / 16 kHz WS the
  ESP32-S3 I2S emits — not a codec clock bug.
- **Fix = self-verifying tripwire:** new pure module **`src/wavstats.{h,cpp}`** (one-pass
  peak/near-full/quiet/duration stats) wired into `audioSetWav` after normalize+trim, so
  **every** AI reply logs `[AUDIO] TTS stats: <ms> ms, peak <x.x> dBFS, <p>% near-full,
  <q>% quiet` (what the ear actually hears) plus WARNING lines for the old complaint
  signatures: ≥5% of samples within 0.5 dB of full scale (clipping), >60% near-silence
  (dead air / provider failed), or <50 ms of playable speech. A future "still sounds
  slow/wrong" report is now checkable from the log against the provider, not by ear.
  `test/test_wavstats` (7) incl. threshold boundaries + the realistic Orpheus shape.
- **Verification:** `pio test -e native` → **238/238 PASS** (231 + 7 wavstats);
  `tools\test_native_san.ps1` (ASan+UBSan gate — reads PCM buffers) → **238/238 PASS**.
  `pio run` → **SUCCESS v1.11.2 build 42**. **Not flashed** (serial relay owns the COM
  port; flash is the user's call). Next board turn should show the `TTS stats:` line.

---

## 2026-12-05 - fix: TTS replies "sound very slow" - trim Orpheus dead padding + playback diagnostics (v1.11.1)

Source change -> version PATCH **1.11.0 -> 1.11.1**.

- **Symptom:** the assistant's voice reply "sounds very slow" even though the v1.5.6/v1.5.7
  sample-rate normalizer had been on the board for weeks.
- **What was checked (live, 2026-12-05):** a real Groq Orpheus `/audio/speech` call with the
  firmware's exact body (`canopylabs/orpheus-v1-english`, voice `troy`,
  `response_format=wav`, `sample_rate=16000`) returns a **PCM mono 16 kHz 16-bit** WAV - the
  board's fixed I2S rate, so the sample-rate path is NOT the cause (duration is correct). The
  reply layout is RIFF/data size = `0xFFFFFFFF`, a **`LIST`/`INFO` chunk before `data`**
  (FFmpeg `Lavf` tag) and `dataOffset` 78. **Root cause of the "slow" feel: the reply is
  26% dead air** - **0.69 s leading + 0.48 s trailing near-silence** (measured noise floor
  <= 36/32767; speech onset >= 500). Every reply starts with a ~0.7 s dead gap and ends with
  ~0.5 s, which reads as "the assistant is slow" at any sample rate.
- **Fix:**
  - **New pure module `src/silence.{h,cpp}`** - windowed (10 ms) silence trimmer for 16-bit
    mono PCM (`silenceLeadingSkip` / `silenceTrailingKeep`), threshold 120 (~ -48 dBFS, a wide
    margin between the measured 36 noise floor and the 500 onset), min-trim 50 ms, keep-minimum
    100 ms, keep-tail 60 ms. Arduino-free; host-tested by **`test/test_silence` (8 tests)**
    incl. the realistic Orpheus shape + edge cases.
  - **`src/audio_io.cpp` `audioSetWav`** now trims the padding **zero-copy** after the
    normalize step (16 kHz mono 16-bit guaranteed there): it moves the parsed data window
    (`sInfo.dataOffset`/`dataSize`) past the lead silence and drops the trail, logging
    `[AUDIO] TTS WAV trimmed <N> ms lead / <M> ms trail silence`. Recordings are untouched
    (only the AI-TTS injection path runs the trim).
  - **Playback pacing diagnostics + DMA drain** in `audio_io.cpp`: `audioPlayStart` records
    the expected audio ms + wall start; `audioPlayPump` counts **short I2S writes** (the only
    mechanism that can stretch a 16 kHz clip beyond its real duration) and reports
    `[AUDIO] playback done: <N> ms audio in <M> ms wall (<K> short I2S writes)` - so a future
    "still slow" report is self-diagnosing instead of requiring an ear. `audioPlayStop` (the
    cancel/free path) waits out the ~90 ms I2S TX DMA ring (`I2S_TX_RING_BYTES` 2880) before
    freeing the WAV so a cancelled playback is never freed while the DMA is still reading it.
  - **`test/test_wav` +1**: `test_parse_real_groq_orpheus_shape` - the exact live reply layout
    (0xFFFFFFFF RIFF/data, LIST/INFO before data, dataOffset 78, data size clamped).
  - Also fixed two clang `-Wpointer-bool-conversion` warnings in the C3 code (`src/ai_pipe.cpp`
    `ep.key[0]`/`tep.key[0]` instead of `array && array[0]`) that made
    `tools\test_native_san.ps1` abort on stderr under PowerShell 7.3+.
- **Verification:** `pio test -e native` → **231/231 PASS** (222 -> 231: +8 silence, +1 wav);
  **`tools\test_native_san.ps1`** (ASan+UBSan gate - mandatory, this reads PCM buffers) →
  **231/231 PASS**. `pio run` → **SUCCESS v1.11.1 build 41** (RAM ~55.6%, Flash ~42.1%).
  Next board run should show `[AUDIO] TTS WAV trimmed ~690 ms lead / ~480 ms trail silence`
  and `playback done: ~3400 ms audio in ~3500 ms wall`.

---

Source change -> version MINOR **1.10.4 -> 1.11.0** (ROADMAP-hardening Track C; new behaviour:
the pipeline now enforces the THINK deadline itself, and failover cooldowns survive across
questions instead of resetting per job).

- **Decided + implemented the mid-pipeline failover policy** (documented in `STT-TTS-PIPELINE.md`
  §6.1/§7): every `aiClassify` bucket maps to exactly one per-hop action -
  **RETRYABLE/TRANSPORT** (429/5xx/HTTP <=0 incl. the live Groq `HTTP -1` connection refusal,
  Models §5.9 rows 1/3) = **failover** (10 s cooldown, try the next eligible candidate; no blind
  same-provider retry - it burns the THINK budget with no new info);
  **MISCONFIG** (401/403) and **TEXT_ERROR** (400/413) = **abort on first failure** (the next
  provider fails identically, no cooldown); **OK** = proceed **and clear that provider's
  cooldown** (a success means the provider recovered - the cooldown RESET timing).
- **THINK budget guard INSIDE the pipeline** (`cfg.budgetMs` = `THINK_TIMEOUT_MS` 40 s on
  device): before every hop attempt / failover step, elapsed >= budget aborts with **-929**
  (`AI_BUDGET_EXCEEDED`) and logs `failover: budget guard - deadline reached in <HOP> hop -
  aborting`. Previously only the state machine abandoned the *session* at 40 s; the worker job
  could keep burning failover attempts. Host tests exercise it at 15/20 ms budgets.
- **Cooldowns are now SESSION-scoped + cleared on success.** `main.cpp` owns
  `g_sttCds/g_llmCds/g_ttsCds` and hands them to every job through `AiPipeCfg` (NULL = run-local,
  so host tests/legacy callers are unchanged). A provider that 429'd/refused on the LAST question
  is genuinely skipped by the NEXT one (PTT *and* `chat` share the windows) within the 10 s
  backoff; the instant it answers, `aiClearCooldown` / the new `aiClearSttCooldown` reset the
  window.
- **Tests:** `test_ai_pipe` +4 (budget guard at the LLM gate mid-pipeline; budget guard stops an
  otherwise-viable STT 429 failover; STT session cooldown set -> respected by the next run ->
  cleared on success; LLM cooldown set on transport refusal -> cleared on success);
  `test_ai_client` +2 clear-window assertions. `pio test -e native` + `tools\\test_native_san.ps1`
  (ASan+UBSan, always run - this changes control flow around every hop) -> **222/222 PASS**.
- Docs: STT-TTS-PIPELINE §6.1 policy table, ROADMAP-hardening C3 -> DONE, STATUS, memory-bank.
- **Deferred by design:** the OpenRouter `:free` LLM rotation + the paid backup stay
  Persona-Lab/Voice scope (`Data/ai-chain.json`). The LLM/TTS hops keep the tier's single
  candidate today - a retryable result there cools the provider down and fails cleanly with the
  raw code + class; the retry is the user's next question once the backoff ends.

---


## 2026-11-29 — LLM model-name buffer truncation — the oracle HARD-tier fix (v1.10.4)

Source change → version PATCH **1.10.3 → 1.10.4** (buffer-size fix). Found live during the §5.7
re-verify after the PSRAM fix: the oracle tier now reaches OpenRouter (TLS works) but gets
`HTTP 400` with `nvidia/nemotron-3-ultra-550b-a5 is...`.

- **Root cause:** the oracle LLM model in the registry is `nvidia/nemotron-3-ultra-550b-a55b:free`
  (38 chars + NUL = 39 B), but `src/main.cpp` held it in `char g_chatModel[32]`. `runChatModelCmd(e.llm)`
  → `strlcpy(..., sizeof(g_chatModel))` silently truncated it to `nvidia/nemotron-3-ultra-550b-a5`
  (31 chars + NUL), which is not a real OpenRouter model → 400 from the provider.
- **Why it was latent:** host tests feed the mock HTTP layer (truncated name is invisible), and
  on the board TLS was broken (`MBEDTLS_ERR_SSL_ALLOC_FAILED`, §5.9 #7) so the request never reached
  a real provider until v1.10.3's PSRAM fix unblocked TLS. This is the exact §1.6 buffer class
  (caller-supplied buffer too small → silent truncation) caught live.
- **Fix:** `g_sttModel/g_chatModel/g_ttsModel` `[32] → [64]` (stt/tts still fit in 32 but the three
  model fields get a uniform, future-proof length; `g_ttsVoice[16]` unchanged — voices are short).
- **Verification:** `pio run` → **SUCCESS v1.10.4 (build 37)**; `pio test -e native` +
  `tools\\test_native_san.ps1` (ASan+UBSan — mandatory, buffer sizing touched) → **218/218 PASS**;
  flashed + **`ask oracle What is 3+3?` → HTTP 200** from OpenRouter `nvidia/nemotron-3-ultra-550b-a55b:free`
  (full name logged, reply "3 + 3 equals 6") — first successful HARD-tier call. **Models §5.7 end-to-end
  is now fully verified live: Groq LOW/MEDIUM `HTTP 200` and OpenRouter HARD `HTTP 200`.**
- Docs: Models §5.7 oracle check marked done; STATUS + memory-bank updated.

---

## 2026-11-29 — LVGL framebuffer to PSRAM — the TLS heap-headroom fix (v1.10.3)

Source change → version PATCH **1.10.2 → 1.10.3** (memory-layout only; requested "don't shrink the TLS
buffer — free internal RAM instead"). Fixes the proven blocker: every HTTPS call failed
`MBEDTLS_ERR_SSL_ALLOC_FAILED` (v1.10.2 diagnostic, ROADMAP-models §5.9 #7) because mbedTLS needs ~32 KB
contiguous internal RAM for its 16 KB in/out record buffers + handshake against only ~51 KB free
internal heap (RAM 63.4% used).

- **Moved the LVGL partial-flush framebuffer out of internal static RAM into PSRAM.** The old
  `static lv_color_t buf[TFT_W * 40]` was **25,600 bytes of internal SRAM** doing a pure-pixel job
  (`my_disp_flush` only `pushColors` it to the TFT — no DMA-contiguity/stack requirement). New
  `allocLvDrawBuf()`: `heap_caps_malloc(MALLOC_CAP_SPIRAM)` first → internal-heap fallback → tiny
  static fallback (64 px, and `g_lvBufPx` reports the true px count so `lv_disp_draw_buf_init` can
  never overrun the fallback). Logs `draw buf: 25 KB PSRAM|internal (fallback)` at boot.
- **Effect:** free internal heap ~51 KB → ~76 KB, comfortably above the ~32 KB TLS session need —
  with **no shrink** of any TLS buffer. Same reasoning as the codebase already uses for the audio
  capture / TTS-WAV / LLM-JSON buffers (all PSRAM-first).
- **Why not "expand internal SRAM"?** Internal DRAM on the S3 is fixed silicon (~327 KB); you cannot
  grow it. The 8 MB PSRAM is external (slower, cache-mapped) and works for bulk pixel/payload buffers
  but not for the things that truly need internal RAM (task stacks — PSRAM stacks wedge the board,
  v1.5.2; WiFi/lwIP DMA buffers; TLS crypto DMA). So the fix is "PSRAM for what doesn't need SRAM",
  which is what this change does.
- **Verification:** `pio run` → **SUCCESS v1.10.3**; `pio test -e native` +
  `tools\\test_native_san.ps1` (ASan+UBSan — mandatory, this allocates memory) → **218/218 PASS**;
  flashed + re-probed `https://api.groq.com/...` → **HTTP 200** (first successful live TLS all session).
- Docs: STATUS + ROADMAP-models §5.9 #7 marked FIXED; memory-bank updated.

---

## 2026-11-29 — mbedTLS error diagnostic for the board-wide port-443 refusal (v1.10.2)

Source change → version PATCH **1.10.1 → 1.10.2** (no behaviour change — only transport-failure
logging that lets us *tell apart* a network/port block from a cipher/handshake failure).

Request: "is the connection refused because we don't have the correct ciphers?" → traced
`HTTPClient`'s error mapping and found it collapses EVERY connect-stage failure (TCP refused, DNS,
TLS handshake/cipher) into a single `-1` (`HTTPC_ERROR_CONNECTION_REFUSED`), while the framework
suppresses the raw mTLS code at the default log level — so the two cases were indistinguishable in
the log. Evidence said "not ciphers" (same binary did TLS 200 to Groq at 16:12; every HTTPS host
fails while HTTP works on the same host), and this change makes that provable.

- **New `net_http.cpp` helper `logTlsFailure()`** — calls `NetworkClientSecure::lastError(buf,size)`
  (returns the raw mbedTLS error int **and** fills the buffer with `mbedtls_strerror` text) before
  `http.end()` tears the client down, and logs `tls: <stage> failed: err = <code> (<text>) after +N ms`.
  Raw-code interpretation (documented at the helper): `-1` = socket `connect()` failed before TLS
  started (transport/port-443 block, **not** ciphers); `-0x7200` = `MBEDTLS_ERR_SSL_HANDSHAKE_FAILURE`
  (handshake began); `-0x7780` = fatal alert; `-0x100` = `SSL_ALLOC_FAILED` (heap).
- **Wired into all three TLS request paths** — `ngHttpGet` (`GET`), `ngPostWav` (`POST(wav)`),
  `ngPostHdr` (`sendRequest`, the AI STT/LLM/TTS hops) — each fires only when `code < 0 && u.tls`.
- Deliberately placed in **our `net_http.cpp`**, not the framework's `ssl_client.cpp` (which lives
  outside the repo and would be wiped on a reinstall).
- **Verification:** `pio run` → **SUCCESS v1.10.2**; `pio test -e native` + `tools\\test_native_san.ps1`
  (ASan+UBSan gate — mandatory, this writes buffers) → **218/218 PASS**. Then flashed + live-probed:
  **root cause proven — `err = -32512 (SSL - Memory allocation failed)` = `MBEDTLS_ERR_SSL_ALLOC_FAILED`**
  on EVERY https host (Groq, OpenRouter, GitHub, Google, example.com) while `http://example.com` → 200
  and PC TLS → 200. mbedTLS needs ~32 KB contiguous DMA-capable internal RAM for its 16 KB in/out
  record buffers + handshake, but the board has only ~51 KB free internal heap → the TLS-session alloc
  fails in ~30–40 ms *before any network I/O*. **This is a firmware heap-headroom problem — NOT ciphers
  and NOT a network/port-443 block** (the §5.9 #7 hypothesis is corrected with the live data). It also
  likely explains the original 19:31 Groq `HTTP -1`. Fix belongs in hardening Track A (TLS buffer
  sizing / headroom / free-internal-RAM-before-hop); end-to-end voice (§5.7) re-runs once that lands.
- Docs: Models §5.9 #7 corrected with the proven root cause; STATUS + ROADMAP-models updated.

---

## 2026-11-29 — Models hw-verify attempt (v1.10.1, build 34)

Follow-up to the v1.10.1 prep: flashed + ran the §5.7 acceptance on hardware.

- **Flashed v1.10.1 build 34** to the board (COM4/COM5 drifted during the session — known quirk, relay
  re-attached on COM5).
- **Verified live:** `model` (shows default `echo [LOW / groq]` + registry details), `model atlas`
  → `tier 'atlas' [MEDIUM / groq] armed` (`openai/gpt-oss-120b`), `model oracle` →
  `tier 'oracle' [HARD / openrouter] armed` (chat base `openrouter.ai`, key `<per-step>` — the OpenRouter
  key now filled from `SECRETS.md`, no more `hint:` log), `model echo` restores LOW.
- **`record` proved the C1 STT failover chain on hardware:** Groq → `transport`, cooldown → Azure →
  `transport`, cooldown → GCP → `transport`, cooldown → `AI unreachable (code -1, transport) - all
  providers failed`; clean session end, no `PANIC`, no boot loop.
- **Blocked the remaining end-to-end voice acceptance:** at verify time EVERY outbound HTTPS from the
  board was refused (`HTTP -1 | 0 B | +25–40 ms` — Groq, OpenRouter, GitHub, Google, even
  `https://example.com`) while `http://example.com` → 200 and PC-side TLS to GitHub/OpenRouter → 200.
  New Models §5.9 #7 documents it; the firmware handled every hop per the transport policy (no
  fabricated `AI error`). Re-run `record`/`ask` when 443 frees.
- **Docs:** STATUS snapshot + Models row + next-actions updated, ROADMAP-models §5.7 + §5.9 #7,
  memory-bank updated.

---

## 2026-11-29 — Models hw-verify prep (v1.10.1)

Source change → version PATCH **1.10.0 → 1.10.1** (no behaviour change — only the key config that
turns the `oracle`/OpenRouter HARD tier on).

Request: "do the next item" → Models hw-verify (ROADMAP-models §5.7).

- **Filled `MODEL_KEY_OPENROUTER` in the git-ignored `src/secrets.h`** (from `SECRETS.md`) — the
  HARD tier (`oracle`) resolves its LLM to OpenRouter's `:free` rotation, and with the key missing
  `applyModel` would log `hint: fill src/secrets.h` and the hop would 401. The version gate
  fingerprints `src/*.h`, so filling the key is a source change → this PATCH bump.

---

## 2026-11-29 — C2 shipped: spoken-name routing wired into the pipeline (ROADMAP-hardening Track C) (v1.10.0)

Source change → version MINOR **1.9.0 → 1.10.0** (user-visible: a leading tier name in the
spoken question routes THIS question to that tier — "atlas, what is …" behaves like `model atlas`
for that one question).

Request: "push the next item in roadmap-hardening" → C2 (wire the built-but-never-called
`name_extractor`).

- **`name_extractor` is now called from device code** — `src/ai_pipe.cpp` runs
  `extractName(userText,…)` right after the STT hop. A leading registry word ("atlas, what is …")
  routes THIS question to that tier before the LLM hop — **one-shot**, the persisted default /
  per-step config is untouched:
  - the LLM + TTS hops follow the spoken tier: model ids + voice + provider base come from the
    registry entry (`model <name>` semantics), so "oracle, …" resolves its LLM to OpenRouter's
    `:free` model under `allowPaid=false`,
  - the name is stripped so the LLM sees only the question ("what is …"),
  - anonymous transcripts stay on the armed default (LOW/echo); a transcript that is ONLY a tier
    name (no question) keeps its full text (degenerate guard).
- **Transparency:** `aiPipeRun` reports which tier actually answered via a new `tierUsed` out
  param → `g_jobModel` → the transcript labels it: `A: (atlas) …`. An armed CLI default
  (`model atlas`) still shows `A: (atlas) …`; anonymous → `A: …`.
- **Tests:** `test_ai_pipe` +3 (the mock now echoes request bodies so the LLM model can be
  asserted): spoken "atlas, …" uses the ATLAS model (`openai/gpt-oss-120b`), NOT the armed
  echo/20b default, with the leading name stripped; anonymous stays on the armed model; spoken
  "oracle, …" hops to OpenRouter's `:free` model and stays eligible under `allowPaid=false`.
  `name_extractor`'s private `copyStr` helper renamed `nxCopyStr` so the two modules co-compile
  in one host translation unit (anonymous namespaces merge when `#include`d).
- **Verification:** `pio test -e native` → **218/218 PASS (19 suites)**;
  **`tools\\test_native_san.ps1` (ASan+UBSan gate — mandatory, this change writes text buffers /
  ownership transfers) → 218/218 PASS**; `pio run` → **SUCCESS v1.10.0 build 33** (RAM 63.4 %,
  Flash 42.0 %).
- Docs: ROADMAP-hardening **C2 ✅** (C3 next), STATUS updated, STT-TTS-PIPELINE §6/§7 note,
  memory-bank updated.

---
## 2026-11-29 — C1 shipped: `ai_client` failover wired into the pipeline (ROADMAP-hardening Track C) (v1.9.0)

Source change → version MINOR **1.8.1 → 1.9.0** (user-visible: a provider that is refused/rate-limited no
longer ends the session — the STT hop fails over to the next eligible adapter).

Request: "start on C1" (ROADMAP-hardening Track C — wire the built-but-never-called `ai_client` failover).
Motivating live case (ROADMAP-models §5.9 #1): 2026-11-29 Groq refused the LLM hop with **`HTTP -1`
(connection refused)** on a healthy WAN (`ping` OK, same call returned 200 at 16:12); before this change
that surfaced as a bare `AI error (code -1) - no reply` with zero recovery.

- **STT hop now runs the real failover chain `groq → azure → gcp` (`Data/ai-chain.json`)** — all three
  adapters already existed in `ai_pipe.cpp`, so the hop loops over eligible candidates using the pure
  `ai_client` machinery (`aiClassify` / `aiNextSttEligible` / `AiSttCooldowns`). A **429/5xx/transport**
  (incl. `HTTP -1`) fails over to the next adapter and the session completes; 401/403 (bad key) and
  400/413 (abort) do NOT fail over (the next provider would fail identically). `sttprov azure|gcp` still
  forces that adapter FIRST, then falls back.
- **LLM + TTS hops are now tier-aware + classified** via `aiEndpointFor` (per-step base/path/key resolved
  from the selected `ModelEntry`) and `aiClassify`. A retryable LLM/TTS result cools the provider down
  (`AiCooldowns`, 10 s) and fails CLEANLY with the raw code + class logged — never a fabricated -9xx.
  Oracle's `:free` model rotation + the paid backup are explicitly scoped to **C3** (this change proves
  the `allowPaid=false` model-level gate: the oracle primary `…:free` stays eligible, the `deepseek`
  paid backup is blocked before any network call → clean `-934`).
- **`allowPaid=false` is now a real, model-level gate.** `aiProviderPaid(OPENROUTER)=true` by policy
  (ROADMAP-voice §5) but `aiModelFree("…:free")` overrides it, so the oracle/HARD tier (`:free` rotation)
  keeps working under the free-only policy while the paid backup is gated. Compile-time `AI_ALLOW_PAID`
  in `main.cpp` controls it.
- **Preflight can no longer mistake per-provider refusal for dead WAN.** `startThinkJob` now probes an
  independent well-known host (`NET_PING_URL`) when the STT base TCP probe fails: WAN up + provider
  refusing → the job starts anyway so the chain can fail over; WAN also down → fast `"AI offline"`.
- **`chat` CLI + THINK-result messages show the failure class.** `chat` prints `(code -1, transport) -
  provider refused` instead of a bare code; `pollThinkNetResult` reports `AI unreachable (code -1,
  transport) - all providers failed` only after every eligible provider has genuinely failed.
- **New pure primitives in `src/ai_client.{h,cpp}`:** `AiSttKind`/`AiSttCandidate`/`AiSttCooldowns` +
  `aiNextSttEligible`/`aiNoteSttFailure`/`aiInSttCooldown`/`aiSttKindName`, `aiProviderPaid()`,
  `aiModelFree()`. All Arduino-free + host-tested.
- **Tests:** `test_ai_pipe` +7 — STT **429 → azure completes**, STT **transport `-1` → azure
  completes**, whole-STT-chain refuses → raw `-1`, LLM transport `-1` → clean + cooldown, tier entry
  routes LLM to OpenRouter (STT stays Groq), oracle `:free` eligible under `allowPaid=false`, paid
  `deepseek` gated (`-934`, no network call). `test_ai_client` +5 (chain eligibility/cooldown/policy).
  `pio test -e native` → **215/215 PASS (18 suites)**; **`tools\test_native_san.ps1` (ASan+UBSan
  gate — mandatory, this change manipulates buffers/heap) → 215/215 PASS**.
- Docs: ROADMAP-hardening **C1 ✅** (C2 next), STT-TTS-PIPELINE §6/§7 failover rows + invariant,
  STATUS updated.

---

## 2026-11-29 — buffer-limit test suite (ROADMAP-hardening B4 done) + exact-fit fix (v1.8.1)

Source change → version PATCH **1.8.0 → 1.8.1** (test coverage + one small parser
correction; the tests surfaced it).

Request: "is there a test we can setup testing the limits of these buffers?"

- **Three test levels, all wired:**
  1. **Compile time** (already there) — `ai_buffers.h` `static_assert`s refuse impossible sizes
     on every build.
  2. **Host boundary tests (new)** — `test_ai_pipe` +6 and `test_api` +1, closing
     ROADMAP-hardening **B4**:
     - STT transcript > `AI_TEXT_LEN` → **-921** (input is strict on purpose: never silently
       cut the user's own question).
     - LLM body truncated at the transport cap → **-933** (the soft parser must NOT mask a
       damaged body as a length clip).
     - LLM reply == `AI_REPLY_LEN-1` (exact fit) → **200**, complete, no "clipped" log.
     - TTS at the min-playable boundary → **-943** at `44+16` B, **200** at `44+17` B.
     - TTS WAV filling `AI_TTS_WAV_CAP` = **2 MB** exactly → **200**, full-cap buffer math
       proven byte-for-byte under ASan.
     - RTC hop-sentinel asserted as `STT`/`LLM`/`TTS` in the overflow/truncation/exact tests.
  3. **Live smoke** — `smoke_test.ps1` now runs `buffers` and `FAIL`s on any
     `LLM failed`/`-933`/`-941`/`AI error (code -9…)` in the log.
- **Parser fix the tests exposed:** a JSON string that fills the buffer EXACTLY (cap−1 chars +
  the closing quote) was misreported as truncated. `readJsonStringValueEx` now recognises the
  exact fit — so an exactly-`AI_REPLY_LEN`-sized answer is delivered complete with no false
  "LLM reply clipped" log.
- **Verification:** `pio test -e native` → **203/203 PASS** (18 suites); `tools\test_native_san.ps1`
  (ASan+UBSan, incl. the 2 MB full-cap WAV) → **203/203 PASS**; docs updated (`STT-TTS-PIPELINE`
  §5.2 limit matrix, `ROADMAP-hardening` B4 ✅).

---

## 2026-11-29 — longer spoken answers: TTS WAV cap 512 KB → 2 MB (v1.8.0)

Source change → version MINOR **1.7.0 → 1.8.0** (user-visible: the assistant can now say ~64 s
instead of ~16 s).

Request: "TTS output WAV needs to be bigger — how much space is there available?"

- **Answer (measured, not guessed):** the FNK0104A board booted with **8,374,504 B free of 8 MB
  PSRAM**. Peak use during a reply = recording (≤ 480 KB) + the WAV download (the cap) + a
  temporary ≤ ⅔× normalized copy if a provider ignores 16 kHz. So `AI_TTS_WAV_CAP = 2 MB`
  peaks at ~4 MB (~50 % headroom); 3 MB (~5.6 MB peak) is the safe maximum; 4 MB (~7.2 MB
  peak) risks fragmentation and is not recommended.
- **Changed in `src/ai_buffers.h`** (the one tuning surface): `AI_TTS_WAV_CAP` 512 KB → **2 MB
  (≈ 64 s of 16 kHz mono)** and `AI_TTS_CHARS` 200 → **600** (safe under both 16 kHz ≈ 64 s and
  a 24 kHz provider ≈ 43 s). Both `ai_pipe.cpp` (TTS hop) and `net_http.cpp` (`kMaxRespBytes`)
  already read the knob — no other code changed. Playback streams from the buffer, so playing
  longer costs no extra memory.
- **Docs:** `ai_buffers.h` comments, `STT-TTS-PIPELINE.md` §4.3 / §5 / §5.1 updated with the
  headroom table and the "how to go longer" workflow (3 MB ≈ 96 s).
- `pio test -e native` + `tools\test_native_san.ps1` → **197/197 PASS**; `pio run` →
  **SUCCESS v1.8.0**.

---

## 2026-11-29 — AI buffers: one tuned-and-documented surface (`src/ai_buffers.h`) + `buffers` command (v1.7.0)

Source change → version MINOR **1.6.1 → 1.7.0** (new user-visible diagnostics + config surface).

Request: "make these buffers hugely configurable and super documented in clear and simple language."

- **New `src/ai_buffers.h` — the ONE place to tune AI answer sizes.** Every text/audio buffer
  constant moved here from `ai_pipe.h` (which now just includes it), each with a plain-English
  block: what it holds, the units (chars / B / seconds), the failure if too small, the memory
  cost if too big, and the tuning workflow. Also consolidates the previously hard-coded **512 KB
  TTS-WAV cap** (`ai_pipe.cpp` / `net_http.cpp` now both use `AI_TTS_WAV_CAP`).
- **The chain linkage is documented AND enforced:** `AI_JSON_CAP` is derived (`AI_REPLY_LEN*2 +
  4096`); five `static_assert`s run on EVERY build (device + host) and refuse impossible
  combos with a message saying what to change (e.g. `AI_TTS_CHARS` > `AI_REPLY_LEN` won't
  compile).
- **New serial command `buffers`** — prints what THIS build is configured with in plain
  language (STT / written-reply / body / spoken / WAV-seconds) plus a "how to tune" line.
  Added to `help`. Parsed in `cli.*` (host-tested).
- **New host suite `test/test_ai_buffers`** — re-verifies the chain arithmetic at run time and
  prints the tuning report; `test_cli` +1 for the `buffers` token.
- **Docs:** `STT-TTS-PIPELINE.md` gained a plain-language "Buffer sizing guide" section
  (the two kinds of size + a tuning table); `help` lists `buffers`.
- Tests: `pio test -e native` + `tools\test_native_san.ps1` → **198/198 PASS** each; `pio run`
  → **SUCCESS v1.7.0**.

---

## 2026-11-29 — long replies, take 2: tighten the buffer chain so it is coherent (v1.6.1)

Source change → version PATCH **1.6.0 → 1.6.1** (tuning of the same unflashed feature).

Review pushback: "are the 3 stages linked? if so 128 KB seems very large next to a 4 KB buffer
… more like 32 KB → 8 KB, and then TTS will need to be bigger again as it's voice not text."
Fair on all three counts:

- **Yes, the text stages are LINKED**, and the linkage is now encoded:
  `AI_JSON_CAP = AI_REPLY_LEN*2 + 4096` (JSON escaping can double the reply, plus
  `choices[]`/framing/usage). A 128 KB body next to a 4 KB reply was disproportionate.
- **Written reply raised to `AI_REPLY_LEN = 8192`** (the "8 KB" suggestion) — the master of
  the LLM stage. `AI_JSON_CAP` = 20 KB follows automatically (was 128 KB).
- **Voice is the exception, in the direction the reviewer predicted — the TTS *output* is
  bigger (512 KB, time-sized at ~32 KB/s ≈ 16 s of 16 kHz mono audio), which is exactly why
  the *spoken input* must be SMALL, not big.** `AI_TTS_CHARS` 3500 → **200**: a longer clip
  would be cut at the 512 KB download cap and play truncated. The written `AI_REPLY_LEN` 8 KB
  keeps the whole answer for the transcript/chat.
- Tests re-run: `test_ai_pipe::test_llm_long_reply_survives_pipeline` now feeds a **10000-char**
  reply (past the new 8192 written cap) — still 200, reply clipped at 8191, TTS body capped at
  200. `pio test -e native` + `tools\test_native_san.ps1` → **194/194 PASS** each; `pio run`
  **SUCCESS v1.6.1**.

---

## 2026-11-29 — long replies: no more `AI error -933`/`-941` at length (v1.6.0)

Source change → version MINOR **1.5.7 → 1.6.0** (user-visible feature).

- **Symptom:** asking for anything but a one-liner showed `AI error (code -933) - no reply`.
  Root cause was a **misaligned buffer chain**, not the network: the 32 KB `AI_JSON_CAP` body
  (PSRAM-backed) was fine, but the LLM text was extracted into a **112-byte** `g_jobReplyText`
  (`AI_TEXT_LEN`), so any answer over 111 chars failed the parse → `-933`; and the TTS request
  was built through a fixed **1 KB** stack escape buffer (`apiBuildTts`), so a ≈900-char reply
  then failed `-941`.
- **Fix — one master constant + coherent derived buffers, with truncation (never failure) at
  the two intentional boundaries:**
  - `AI_REPLY_LEN = 4096` — max **written** reply kept (`g_jobReplyText[AI_REPLY_LEN]`).
    Extracted with the new **`apiJsonStringSoft`** (`src/api`): a value longer than the buffer
    is **clipped** (NUL-terminated) and still succeeds; it fails only on a genuinely
    malformed/body-truncated reply. Strict `apiJsonString` contract + its tests unchanged —
    the length-clip is ROADMAP-hardening B4's boundary now returning **200 with a clipped
    reply instead of `-933`**.
  - `AI_TTS_CHARS = 3500` — max chars sent to the TTS provider (Groq Orpheus ~1200-token
    input limit). The **spoken** text clips; the written reply stays full for the transcript.
    `apiBuildTts` now builds the JSON **incrementally** (no fixed 1 KB escape buffer) and
    `ai_pipe.cpp` allocates the speak-copy + TTS body on **PSRAM** (`plat.alloc`), keeping the
    32 KB worker stack clear for the TLS dive (v1.5.1 lesson).
  - `AI_JSON_CAP` 32 KB → **128 KB** (PSRAM, trivial on 8 MB) — the raw JSON body can always
    carry a full `AI_REPLY_LEN` reply + framing; it is never the binding constraint.
  - `chat` CLI uses the same soft extract into a heap `AI_REPLY_LEN` buffer; the on-screen
    transcript ring line grew 48 → **512 chars** (`Transcript::kLineLen`) so a real answer is
    readable on the TFT (the label wraps / scrolls in the chat panel).
- **Tests:** `test_api` +4 (`apiJsonStringSoft` clips-to-cap, soft must NOT mask an
  unterminated body, long `apiBuildTts` with a canary past cap, tiny-cap fails cleanly);
  `test_ai_pipe` +1 — a **5000-char** mock reply now completes the whole pipeline (200) with
  the reply clipped at 4096 and the TTS body capped at 3500 (this exact input used to
  return `-933`). `pio test -e native` → **194/194 PASS**; `tools\test_native_san.ps1`
  (ASan+UBSan gate — mandatory, this change allocates/copies buffers) → **194/194 PASS**.

---

## 2026-11-29 — fix: TTS still slow/deep — broaden to stereo downmix + always log the WAV format (v1.5.7)

Source change → version PATCH **1.5.6 → 1.5.7**.

- **Symptom:** after v1.5.6, the assistant reply is "still weird … a bit slow and very
  deep." Slow + low-pitched = the audio is still not reaching the fixed 16 kHz I2S as
  16 kHz mono.
- **What was checked:** the ESP_I2S library + prior hardware evidence confirm the S3's
  I2S (`I2S_SLOT_MODE_MONO`, `I2S_STD_SLOT_LEFT`) really is 16 kHz and plays a 16 kHz
  mono WAV at the correct speed/pitch (the L5/L6 recordings replay at matching
  durations). So the player is not the cause; the TTS WAV still wasn't being
  normalised in every case.
- **Root cause / gap in v1.5.6:** `audioSetWav` only resampled **mono** 16-bit WAVs —
  a **stereo** TTS WAV (some providers return stereo, or the extensible WAV decodes as
  stereo) was skipped with a "may play wrong" log and then played through the mono I2S
  at the wrong speed. Also, if the WAV *was* already mono 16-bit there was no log, so a
  header/rate mismatch was invisible.
- **Fix:**
  - **`src/resample.{h,cpp}`** gained `resampleToMono16` / `resampleToMonoCount`: the
    single normaliser that **downmixes stereo→mono ((L+R)/2) AND resamples** to the
    board rate in one pass (handles mono or stereo, any 16-bit sample rate).
  - **`src/audio_io.cpp` `audioSetWav`** now uses that normaliser for any 1- or 2-channel
    16-bit WAV and **always logs the parsed format** — `[AUDIO] TTS WAV: <rate> Hz mono,
    16-bit (already board rate)` or `[AUDIO] TTS WAV normalized <rate> Hz x<ch> ch (<bit>
    bit) -> 16 kHz mono (<N> B)` — so the next test tells us the exact rate/channels
    the provider actually returned.
- **Verification:** `pio test -e native` → all suites PASS (incl. `test_resample`, now
  **10 tests** + stereo-downmix + a stereo canary); **`tools\test_native_san.ps1`**
  (ASan+UBSan) PASS (memory-touching change → gate is mandatory and run).
  `pio run` → **v1.5.7**. **Re-flash and re-ask**; then check the serial log for which
  of the two `[AUDIO] TTS WAV …` lines appears — that pins the provider's actual rate.

---

## 2026-11-29 — fix: assistant TTS playback slow / wrong pitch (v1.5.6)

Source change → version PATCH **1.5.5 → 1.5.6**.

- **Symptom:** the voice reply from the assistant is "slow and not correct" — slow
  and wrong-pitched, not a stutter.
- **Root cause:** the board's I2S plays at a **fixed 16 kHz** (`src/audio_io.cpp`
  `SAMPLE_RATE`), but the TTS WAV's actual sample rate was **never verified or
  resampled** — `audioPlayPump` wrote whatever PCM the reply contained straight to
  the 16 kHz I2S. The firmware *requests* 16 kHz (`apiBuildTts` sends
  `"sample_rate":16000`), but a provider can ignore that and return its native
  rate (Groq/OpenAI default **24 kHz**, Gemini 24 kHz, OpenRouter per-model). A
  24 kHz WAV played on the 16 kHz I2S runs at 16/24 = **0.67× — slow + low pitch**,
  exactly the reported symptom and exactly the risk `docs/archive/assistant/S3_network.md`
  warned about ("the reply must match the 16 kHz mono I2S config or be resampled,
  else it plays at the wrong speed").
- **Fix:**
  - **New pure module `src/resample.{h,cpp}`** — linear-interpolation resampler
    for 16-bit mono PCM (`resampleOutCount` sizes the output exactly,
    `resampleMono16` converts srcRate→dstRate and never reads past the last input
    sample). Arduino-free, host-tested by **`test/test_resample` (7 tests)** incl.
    an exact-size **canary** (FOUNDATION §1.6) and the realistic 24k→16k case.
  - **`src/audio_io.cpp` `audioSetWav`** now normalizes any injected WAV to the
    board's fixed 16 kHz mono before playback: if it isn't already 16 kHz mono
    16-bit, it builds a resampled WAV in PSRAM, replaces the buffer (keeping
    ownership), and logs `[AUDIO] TTS WAV resampled <src> Hz -> 16000 Hz`. This
    centralizes the fix so ANY WAV injection path (AI TTS, future LAN/Pi tier) is
    handled, and makes playback speed/pitch correct regardless of provider.
- **Verification:** `pio test -e native` → all suites (incl. new `test_resample`)
  PASS; **`tools\test_native_san.ps1`** (ASan+UBSan gate) PASS (this change
  allocates + resamples buffers → the memory-touching gate is mandatory and run).
  Re-flash and re-ask the assistant; the reply should play at the correct speed.

---

## 2026-11-29 — security: no hardcoded cloud keys in committed code (v1.5.5)

Source change → version PATCH **1.5.4 → 1.5.5**.

GitHub Push Protection blocked the first push attempt with **two real API keys in
`src/main.cpp`** (Groq `AI_API_KEY` default + Azure Speech `AI_STT_AZURE_KEY`
default). The push was rejected pre-upload, so the keys never left the machine —
no rotation required, but the keys must not sit in the repo for the next push.

- **Removed both baked-in keys from `src/main.cpp`** — they now default from the
  git-ignored `src/secrets.h` (single secrets surface, AGENTS.md rule 5):
  `AI_API_KEY` → `MODEL_KEY_GROQ`; `AI_STT_AZURE_KEY` → new `MODEL_KEY_AZURE`.
- The repo-local (ignored) `src/secrets.h` was filled from `SECRETS.md` with the
  real Groq + Azure values so the device keeps working with zero committed secrets.
- Compile-time `-D AI_API_KEY='…'` / `-D AI_STT_AZURE_KEY='…'` overrides unchanged.
- Repo hygiene (`.gitignore`): `.NET` build artifacts
  (`tools/tts_blazor/**/bin`, `**/obj`, `publish/`, `.vs/`) and Python caches
  (`**/__pycache__/`, `*.py[cod]`).
- **Local pre-commit secret guard (new, committed):** `tools/git_hooks/pre-commit`,
  wired via repo-local `core.hooksPath`. Blocks (a) secret-holder files staged via
  `git add -f` (`SECRETS.md`, `AI_API_NOTES.md`, `secrets.h`, any `keys.json`) and
  (b) staged content matching real API-key shapes. `.gitignore` now also excludes
  **any** `keys.json` and `.env*`. New `.gitattributes` pins hook files to LF so
  the Git-for-Windows `sh` shebang works.

---

## 2026-11-29 — rules: sanitizer gate is MANDATORY for memory-touching changes

Documentation/process rule (no firmware change, no version bump).

- **`AGENTS.md` (new, repo root)** — the auto-loaded AI-agent rules file: any change that touches memory
  or buffers **must** pass the ASan/UBSan gate (`tools\test_native_san.ps1` → `pio test -e native_san`)
  plus the baseline `pio test -e native` before shipping; also codifies the version/changelog rules
  (bump `src/version.h`, log `docs/CHANGELOG.md`, report `build_info/last_build.txt`), pure-module +
  canary conventions, the one-owner serial rule and the secrets/Mermaid rules.
- **`docs/FOUNDATION.md` §1.6** — added the **"⚠️ MANDATORY GATE"** bullet: run the sanitizer gate for any
  change touching allocation/free/realloc (`malloc`/`free`/`heap_caps_*`/PSRAM/`new`/`delete`), buffer
  sizing/offsets/ownership transfers, any write into a caller-supplied buffer
  (`memcpy`/`strcpy`/`snprintf`/`memmove`), or any parser/decoder over buffers (`dechunk`, `wav`, `api`,
  `uri`, `multipart`, `transcript`, `logbuf`, `audio_io`, `net_http`). Verdict is binary: **clean 179/179
  under ASan+UBSan, or the change does not ship.**

Why: the v1.5.2/v1.5.3 buffer-boundary bugs (apiBuildStt/apiJsonEscape NUL overruns) passed ordinary unit
tests — the gate now exists (B2), so it is used.

---

## 2026-11-29 — B2 of ROADMAP-hardening shipped: the ASan/UBSan gate is real

Made the sanitizer gate from FOUNDATION dev rule §1.6 / ROADMAP-hardening B2 actually run, instead of
being an unfulfilled "when available" promise. **Dev-tooling change only — no firmware behaviour change,
no version bump.** Both gates verified:

| Gate | Command | Result |
|---|---|---|
| Normal host suite | `pio test -e native` (host g++) | **179/179 PASS** |
| **ASan + UBSan gate** | `tools\test_native_san.ps1` → `pio test -e native_san` (llvm-mingw clang) | **179/179 PASS** |

- **Toolchain installed:** [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) `20261117-ucrt-x86_64` →
  `C:\Users\karle\.san-toolchain\...` (clang 23.1.6, target `x86_64-w64-windows-gnu`, ships the ASan/UBSan
  runtimes). The installed WinLibs g++ could not link `-fsanitize` (`cannot find -lasan/-lubsan`) — this
  is the fix for that.
- **New `[env:native_san]`** (`platformio.ini`) with `-fsanitize=address,undefined`,
  `-fno-sanitize-recover=undefined`, `-g -O1`, `-Wl,--disable-dynamicbase`; **new `tools/san_env.py`** swaps
  that env's compiler to clang (the native builder hard-selects `gcc/g++` by name, so the post-extra-script
  overrides `CC/CXX/LINK` with the concrete clang binaries; every other env untouched).
- **New runner `tools/test_native_san.ps1`** — puts the llvm-mingw `bin` (runtime DLLs: `libc++.dll`,
  `libclang_rt.asan_dynamic-x86_64.dll`, `libwinpthread-1.dll`, ...) on PATH, then runs `pio test -e native_san`.
- **`[platformio] test_envs = native`** — plain `pio test` stays the default g++ gate; the sanitizer gate is
  an explicit invocation.
- **Negative probe (proves the gate catches the bug classes it exists for):** a 10-line probe compiled with
  the env's flags — a 1-byte write past an 8-byte `malloc` block produced
  `ERROR: AddressSanitizer: heap-buffer-overflow ... WRITE of size 1 ... 1 bytes after 8-byte region`
  (exit 1); `2147483647 + 1` produced
  `runtime error: signed integer overflow` (exit 1 with `-fno-sanitize-recover=undefined`).
- **`-fno-sanitize=enum` (documented):** the firmware deliberately defensive-tests out-of-range enum values
  (`stateName`/`chatRoleName`/`aiStepName` return sentinels; fixtures pass e.g. `(AssistantState)99`).
  Loading an invalid enum value is technically UB, so that one noisy check is disabled; every other
  ASan/UBSan check stays fatal. (Same config mainstream projects use for the same reason.)
- **Fixture hygiene surfaced by the new compiler:** `test_multipart` now includes `<cstdlib>`;
  `test_ai_pipe` declares the empty `setUp`/`tearDown` stubs Unity expects for custom-`main` suites.

---

## 2026-11-29 — B1 + A3 of ROADMAP-hardening shipped: host-tested chunked decoder + broader heap-integrity gates (v1.5.4)

First two items of the hardening track ([`ROADMAP-hardening.md`](archive/ROADMAP-hardening.md)) implemented and verified
(`pio test -e native` 161→**179/179 PASS, 17 suites**; device build **v1.5.4 build 18** SUCCESS,
RAM 58.6 %, Flash 41.8 %).

### B1 — the chunked de-chunker is now pure + host-tested (the biggest testing gap)
- **New `src/dechunk.{h,cpp}`** — Arduino-free HTTP/1.1 chunked transfer-encoding decoder: a streaming
  `Dechunker` (`dechunkInit`/`dechunkFeed`) + a memory-buffer `dechunkBody()`. It owns the framing parse
  (hex size lines, `;ext`, per-chunk CRLF/LF, the terminating **0-chunk** — the stop rule that fixed the
  Groq/TTS truncation bug in v1.5.2) and adds two safe strictness rules the old inline reader lacked:
  **>8 hex digits is MALFORMED (no uint32 wrap)** and a missing data-CRLF is MALFORMED. It never writes
  past `cap` (DE_OUT_FULL).
- **`src/net_http.cpp` `readReply` now drives this decoder** for the chunked path (bulk-reads the socket
  into a 1 KB staging area and feeds it; deadlines/idle stay in the transport). Content-Length path
  unchanged. The byte-at-a-time feed == `dechunkBody` is proven by a parity test.
- **New `test/test_dechunk` (18 tests)** covering: single/multi/odd chunks, chunk extensions, bare-LF
  framing, trailer-after-0 ignored, embedded CR/LF inside data, empty body, exact-fit-at-cap,
  **cap truncation mid-chunk (canary must stay untouched)** — the §1.6 bug class —, bad hex, missing data
  CRLF, oversized size (no wrap), truncated bodies, null args, a Groq-WAV-like 600-byte binary payload
  decoded byte-exact, and streaming-feed == body-decoder parity.

### A3 — on-device heap-integrity gates at every large PSRAM buffer hand-off
- `audio_io.cpp`: `heap_caps_check_integrity_all(true)` now runs + logs `[AUDIO] heap integrity after
  <TTS wav swap|playback stop|capture start>: OK/CORRUPT` right after each buffer ownership change —
  alongside the existing `[AI] heap integrity before body free` gate at the STT free. A silent heap
  scribble is now surfaced at three more points instead of at the next free()'s heap walk.

Per dev rules §4/§5: version bumped to **v1.5.4**; every item above is logged here with its reason.

---
## 2026-11-29 — roadmap created: platform hardening (review follow-ups)

- New **`docs/ROADMAP-hardening.md`** — the itemized action list for everything found in the 2026-11-29
  review of the v1.5.2 PSRAM/heap/Groq-chunking work, so each finding can be tracked to done:
  - **Track A — Memory & heap (P0 first):** A1+A2 already fixed in v1.5.3 (this session) · A3 broaden
    on-device heap-integrity gates beyond the STT body free · A4 volatile cross-core job handoff ·
    A5 leak tripwire · A6 readReply exact-size allocs · A7 consolidate the PSRAM/fallback allocator ·
    A8 low-water memory telemetry.
  - **Track B — Test coverage (P0 first):** B1 host-test the chunked de-chunker (the biggest gap —
    `readReply` is ESP32-only glue with zero host tests) · B2 ASan/UBSan toolchain (the installed WinLibs
    UCRT g++ cannot link `-fsanitize` — probed live) · B3 canary audit of every pure writer (§1.6) ·
    B4 pipeline-cap boundary mocks · B5 live regression gate for the two bug classes.
  - **Track C — Functional wiring:** C1 wire `ai_client` failover (`aiEndpointFor`/`aiNextEligible`
    `AiCooldowns`) into the firmware (built+tested but never called today) · C2 wire `name_extractor`
    spoken-name routing · C3 mid-pipeline failover policy within the THINK budget.
  - **Track D — Docs:** STATUS drift fixed (suite/test counts, build version, S5/S6 hw-verify status).
- **STATUS.md** updated: snapshot matches reality (161/161 PASS, 16 suites; v1.5.3 build 16; S1–S6
  hw-verified), a "Hardening" row + section added, "Next actions" now leads with the roadmap.
- No firmware change in this entry — the two memory fixes it refers to are already logged above (v1.5.3).

---

## 2026-11-29 — review pass: two latent memory-safety fixes (v1.5.3)

Post-review of the v1.5.2 PSRAM/heap/chunked-Groq work (`pio test -e native` 160→**161/161 PASS**,
16 suites). Two memory-safety defects found by canary probing, both in the exact class §1.6 exists to
catch — **neither is reachable in the current firmware** (all live callers use large buffers + their own
fit guards and on-device capture never exhausts PSRAM), so no behaviour change; this closes the latent
overruns before they can bite at another call site:

1. **`apiJsonEscape` (src/api.cpp) wrote its terminating NUL one byte past `cap` when the escaped
   output exactly filled the caller's buffer** (e.g. `cap == 2` with input `"` → wrote `buf[2]`). The
   fix omits the NUL and returns `cap` ("did not fit") per the documented contract. Regression test:
   `test_api::test_escape_small_cap_canary` (canary past `cap` must stay untouched). Same root class as
   the v1.5.2 `apiBuildStt` PSRAM-block-header corruption.
2. **`audio_io.cpp` `audioCapturePump` copied `got` bytes even when `ensureCaptureCapacity` had just
   failed to grow the buffer** → a `memcpy` past the last good `sCapCap` (heap overrun, only reachable
   if PSRAM *and* internal RAM both refuse a ≤480 KB allocation). Fix: `ensureCaptureCapacity` returns
   a bool; the pump skips the write on failure (partial capture > heap corruption).

Also bumped `src/version.h` to **1.5.3** (PATCH = bug fix) per dev rule §4. Full review write-up with the
remaining (non-blocking) gaps: `docs/STATUS.md` next actions / ask-me-anything.

---
## 2026-11-29 — fix: asking the assistant froze + PANIC-rebooted (STT heap corruption), then TTS wouldn't play (chunked WAV)

**Two separate, real bugs. Verified end-to-end on v1.5.2 build 15: `record` and
hold-BOOT push-to-talk both complete STT → LLM → TTS → playback with the board idling
normally (`playback done`, BEATs continuous, zero freezes).**

### Bug 1 — whole-board freeze + PANIC in the STT hop (`src/api.cpp` + `src/ai_pipe.cpp`)

- **Symptom (reproduced live 3x):** asking the assistant — `record` or hold-BOOT —
  froze both core-1 tasks right after the STT HTTPS reply was read (`tls: ended`,
  then no `STT ok`, no BEATs), and minutes later the board PANIC-rebooted. Every
  next boot reported `Reset: PANIC (crash: exception / possible stack overflow)`
  + `[BOOT] prev boot CRASHED in AI job (hop STT)` (RTC sentinel).
- **Root cause — a 1-byte heap overrun, not the stack (a long red herring).**
  `apiBuildStt` built the closing multipart boundary with `snprintf`, whose
  terminating NUL landed at `out[totalLen]` — exactly **one byte past** the
  exact-size `heap_caps_malloc(lay.totalLen)` PSRAM block → corrupted the **next
  block's heap header**. When the STT hop later `free()`d that block, the heap
  walk hit the corrupt header and **looped forever on a spinlock** → both cores
  froze → later panic.
- **`[AI] heap integrity before body free: CORRUPT`** (a `heap_caps_check_integrity`
  hook added for debugging) was the smoking gun.
- **Why the unit tests missed it:** the host tests only checked the bytes the function
  *should* emit, not that it stayed in-bounds; the host toolchain tolerated the
  off-by-one instead of crashing. Only a canary/ASan check or (on-device) a heap
  walk sees a metadata write like this.
- **Fixes (v1.5.2):**
  - `src/api.cpp`: `apiBuildStt` now writes the closing boundary **binary-exact**
    (`memcpy` of exactly `tailLen`, no trailing NUL into the body).
  - `src/ai_pipe.cpp`: the STT body buffer is allocated `totalLen + 1` (explicit
    safety margin) so no writer can ever touch the next heap block.
  - Regression test: `test_api::test_stt_layout_and_build` now allocates `+64` slack,
    fills it with a canary, and fails if any byte past `totalLen` is written.

### Bug 2 — TTS reply rejected ("AI error (code 200) - no reply") (`src/net_http.cpp`)

- **Symptom (surfaced after Bug 1 was fixed):** STT + LLM + TTS all returned HTTP 200
  and the pipeline reported `speech ok: N B wav`, but `wavParse` rejected the WAV and
  the reply was discarded — so the assistant never spoke.
- **Root cause:** Groq/OpenAI return the TTS WAV as **HTTP chunked transfer-encoding**.
  `readReply` read the raw chunked bytes but treated "250 ms of silence" as body-done,
  so it **truncated the WAV mid-body and never de-chunked** — the buffer began with a
  chunk-size line (logged in hex: `2d 34 65 0d 0a …` = `"2d4e\r\n"`) + partial WAV.
- **Fix (`src/net_http.cpp`):** `readReply` now parses chunked framing — reads each
  chunk's hex size line, copies the chunk data, skips the trailing CRLF, and stops at
  the terminating 0-length chunk (full http de-chunk, then the clean WAV parses and
  plays). Content-Length bodies keep the fast exact-length path.
- **Wrap-safety hardening + tests:** `wav.cpp` no longer lets an unknown/oversized
  chunk size wrap the scan cursor (`test_wav` +2 cases). The worker also logs the WAV
  reply header as hex when `wavParse` fails, so a reject is self-explanatory.

### Red herrings ruled out (for the record, v1.5.2 builds 8-12)
- **Worker stack in PSRAM:** `malloc(NET_JOB_STACK)` lands in PSRAM on this Arduino build
  (plain stack-size bumps 48 → 64 KB only moved Free PSRAM). The stack is STILL moved to
  internal DRAM and reserved at the **top of setup()** (`armNetWorker`, 32 KB,
  `NET_JOB_STACK` comment documents the trap) as a health benefit, but it was **not** the
  freeze cause.
- **`Connection: close`** and sub-hop markers were added as diagnostic/hardening; neither
  was the fix.

### Process (v1.5.2, per request)
- New **FOUNDATION dev rule §1.5 — Changelog & change notes** — every firmware change logs
  a `docs/CHANGELOG.md` entry with the *reason*.
- New **FOUNDATION dev rule §1.6 — Memory safety & buffer boundaries** — writers must stay
  inside the given size; host tests pad + canary; sanitize (`-fsanitize=address,undefined`)
  on the native env; on-device heap-integrity assertion after large buffer ops.

### Verified on the board (v1.5.2 build 15)
- `record`: STT ok → LLM ok → `speech ok: 119110 B wav (3.72 s)` → **SPEAK → `playback done` → IDLE**.
- hold-BOOT: `U: What is the capital of Paris?` → `A: (atlas) Paris is the capital city of France.`
  → **SPEAK → `playback done` → IDLE**. BEATs continuous (no freeze); worker stack
  high-water 24 792 B (of 32 768); `heap integrity …: OK`.
- **Canonical architecture & wire-format reference:** [`docs/STT-TTS-PIPELINE.md`](STT-TTS-PIPELINE.md)
  now documents the STT→LLM→TTS hops (chunked-TE handling, multipart body, WAV quirks,
  failure diagnostics) — this entry is the historical log; that doc is the durable spec.

---

## 2026-11-29 — fix: network jobs "did not start" (`xTaskCreatePinnedToCore failed`)

- **Symptom:** a `ping`/`http` job issued right after a successful `chat` TLS
  POST failed with `[NET] netJobStart: xTaskCreatePinnedToCore failed - job not
  started`, so the board appeared to ignore the command. (First caught on
  v1.5.0 build 4 by the live smoke test.)
- **Root cause:** each network job created a *new* FreeRTOS task with a
  **48 KB internal-RAM stack** (the size the S6 AI pipeline needs for its deep
  TLS dive). Boot free heap is only ~103 KB, so allocating another 48 KB *after*
  TLS heap churn fragmented internal RAM failed — there was no contiguous block.
  It was pure fragmentation, not a leak (`info` free heap stayed ~102.8 KB before
  and after a `chat` job).
- **Fix** (`src/main.cpp`): replaced create-per-job with one **persistent
  network-worker task**. Its 48 KB stack is reserved **once in `setup()`** and
  the task lives forever, waiting on a binary semaphore (`g_jobReady`) for the
  shared one-at-a-time `g_netJob` slot. So no big stack is ever (re)allocated at
  job time — `netJobStart` now just fills the slot and `xSemaphoreGive`s. Boot
  prints `worker: armed (48 KB stack reserved once)`; a failed arm logs
  `worker: NOT armed` (jobs then refuse cleanly instead of silently).
- Verified: `pio run` **v1.5.1 SUCCESS** (RAM 58.6%, Flash 41.7%), full host suite
  190 assert-lines green. Flash **v1.5.1** and retest the chat-then-ping sequence.

---

## 2026-11-29 — firmware versioning (every build uniquely tagged)

- **New: `src/version.h`** — single source of truth for the **semantic** version
  (`FW_VERSION_MAJOR/MINOR/PATCH`, `FW_NAME`, `FW_AUTHOR`). Currently `1.4.0`.
- **New: `tools/version_gate.py`** — PlatformIO **pre** build script (wired
  `extra_scripts = pre:...` in `platformio.ini`, board env only). On **every** build it:
  1. auto-increments a monotonic **build number** (`build_number.txt`, git-ignored),
  2. stitches the full identity into a generated **`src/version_build.h`**
     (`FW_VERSION_BUILD`, `FW_VERSION_TIME`, `FW_VERSION_FULL`; git-ignored) that
     `main.cpp` compiles in,
  3. runs the **versioning check** — records a source fingerprint
     (`build_info/version_state.json`); if sources changed since the last build of the
     same semantic version it prints `BUMP REQUIRED`,
  4. writes **`build_info/last_build.txt`** (and appends `build_info/build_history.txt`)
     — **the AI must read this after any build and report the exact version flashed.**
- **Board shows its own version:** boot banner + `info` print `Firmware : vX.Y.Z (build N, <time>)`; new **`version`** serial command prints it; the TFT title shows
  `ESP32 assistant vX.Y.Z b<N>`. The version also lands in the on-board log ring.
- **Base rule added** — `docs/FOUNDATION.md` Development rules **§4** "Firmware
  versioning — every build is uniquely tagged" (bump rules, the `last_build.txt` report
  rule, and the never-flash-unchanged-version rule). Changelog note for adopters:
  `idle`, `listen`, `think`, `speak`, `record`, `play`, `vu`, `audio`, `state`, `batt`,
  `info`, **`version`**, `help`, `sm`, `log`, `wifi`, `ip`, `net`, `http`, `ping`,
  `post`, `api`, `apistt`, `apichat`, `apitts`, `key`, `chat`, `model`, `ask`, `chatmodel`,
  `sttmodel`, `ttsmodel`, `voice`, `sttprov`, `sttregion` are all still valid CLI tokens.

---

## 2026-11-29 — auto-smoke on every firmware upload ("push")

- **`tools/pio_after_upload.py`** — PlatformIO **post-upload hook** (wired via
  `extra_scripts = post:tools/pio_after_upload.py` in `platformio.ini`). After a
  **successful** `pio run -t upload` (and the VS Code Upload button, same CLI
  target) it automatically runs `tools\flash_smoke.ps1 -Auto` →
  `smoke_test.ps1` (**checks the live responses**: boot, no PANIC, WiFi/NTP,
  applyModel tiers, real LLM chat reply, HTTP GET 200, BEAT cadence) →
  `smoke_investigate.ps1` (**structures any failure**). If the smoke test fails,
  the **upload target is marked FAILED** so an unverified push can't be missed
  (the flash itself succeeded; the investigation output above the error has the
  cause). Opt out for quick flashes with `PLATFORMIO_AUTO_SMOKE=0`.
- **`tools/flash_smoke.ps1 -Auto`** — new mode used by the hook: skips the
  rebuild + reflash (PlatformIO already did both) but **still waits for the app
  console** (with the USB re-seat retry for the board left stuck in download
  mode) before the smoke test. The manual `flash_smoke.ps1` build+flash path
  sets `PLATFORMIO_AUTO_SMOKE=0` around its own internal `pio run -t upload` so
  the hooked smoke never double-runs behind this script's own step-4 smoke.
- **`tools/smoke_test.ps1` GET assertions fixed** — the `http GET` patterns now
  expect the real `GET http://example.com/ -> HTTP 200` format (trailing slash)
  logged by `src/net_http.cpp`; the old pattern (`example.com ` without `/`)
  would have false-FAILed a fresh build. First live auto-run also reconfirmed
  the pre-existing "old build on board" state (applyModel + net_http markers
  ABSENT) exactly as the smoke/investigate pipeline is meant to catch it.

---

## 2026-11-29 — dual testing setups: mock host tests + live smoke test

- **Main.cpp cleanup (module split, −489 lines):** audio I/O → `src/audio_io.{h,cpp}` (buffer owner +
  accessors, log callback), HTTP transport → `src/net_http.{h,cpp}` (`ngHttpGet/ngPostWav/ngPostHdr/ngPost`,
  TLS-phase + status logging), STT→LLM→TTS pipeline → `src/ai_pipe.{h,cpp}`. `logLine` now clamps the write
  length (fixes the stack over-read seen as garbage after long URLs). Device build SUCCESS; tests 158/158.
- **`LOG_HTTP_INFORMATION` (default 1):** all HTTP traffic logging (request URL/body, TLS markers, status +
  timing, reply bytes, `http`/`post` reply dumps) compiles out via `-DLOG_HTTP_INFORMATION=0`. Error lines
  (`>=400`, `tls: begin failed`) and AI hop summaries stay on.
- **Mock-based testing (`test/test_ai_pipe`, +10 tests):** `ai_pipe` is now Arduino-free with injected
  `AiPlat` (clock/alloc/entropy) + `AiHttp` (post/postHdr) provided on device by new `src/ai_transport.*`.
  Host tests drive the **real** pipeline against a fake clock + mock HTTP responder (OpenAI/Azure/GCP happy
  paths, 401/429/TTS-length failures, per-hop timing assertions, WAV upload size). `pio test -e native`
  = **158/158**.
- **Live smoke test (`tools/smoke_test.ps1`):** clears + starts the relay, scripts `info/ip/state/
  model atlas/chat/ping`, asserts on the live log (boot OK, clean reset, WiFi/NTP, applyModel model
  detail, live LLM reply, GET 200, no PANIC/boot-loop) and saves `smoke-<ts>.log`.

## 2026-11-29 — flash→smoke→investigate automation

- **`tools/flash_smoke.ps1`** — one command that: builds (optional) → flashes (retries
  automatically while waiting for the physical BOOT+RESET latch; detects the "stuck in download
  mode" state and asks for a USB re-seat, retrying) → waits for the app console → runs
  `smoke_test.ps1` → runs `smoke_investigate.ps1` on the captured log.
- **`tools/smoke_investigate.ps1`** — parses a smoke-*.log into a structured report: boot state,
  firmware build markers (new vs old build), command echo, AI+HTTP hop trace, error anomaly scan,
  warning categories, a BEAT-cadence hang check, and a verdict that reconciles "banner scrolled"
  vs a real boot failure.
- **Smoke script hardened** for boards already running when the relay attaches (boot/reset checks
  SKIPped with a note; wifi also matched from `ip`'s "WiFi status : connected").
- **Live bug caught by the smoke test:** Groq replies use U+202F (narrow no-break space); LVGL's
  Montserrat_14 lacks the glyph, so it flooded the log with `lv_draw_sw_letter` warnings for the
  whole run (drowning `ping`'s GET output). Fixed in `main.cpp` `appendTranscript` via
  `sanitizeAscii()` (non-printable/non-ASCII → `?`), rebuilt SUCCESS.

---

## 2026-11-29 — fail-fast AI pipeline (~10 s/hop) + TLS phase diagnostics

- **Live-test finding (from the shared relay session):** the board's HTTPS call to Groq **hangs**
  (PC does the same request in 314 ms), and there is **no panic/backtrace** — it's a *freeze*: the
  loop stays alive ~30 s then stalls, and the old 60 s THINK deadline never got to help. Same root
  fault that earlier manifested as a core-0 watchdog reset.
- **Fixes (deployed-ready, needs power-cycle to flash/test):**
  1. **Fail-fast** — new `AI_HOP_TIMEOUT_MS = 10000`: every AI hop (STT/LLM/TTS) now bounds TLS
     connect + handshake + read to ~10 s (`http.setTimeout` + `tls.setTimeout` + `readReply` idle
     cap). A hung call errors by ~10 s instead of anchoring 60 s.
  2. `THINK_TIMEOUT_MS` 60 000 → **40 000** as the overall backstop (3 × 10 s + margin).
  3. **TLS phase markers** (`tls: begin / setInsecure / sendRequest / reading reply / end`) so the
     next live session shows *exactly* where the call stalls.
- **Failover (Azure/GCP STT):** documented constraint — Azure & GCP native STT are **not**
  OpenAI-compatible (different request bodies/parsers), so they need adapters (the Voice-element
  work). The `ai_client` failover machinery (`aiNextEligible` + `AiCooldowns`, host-tested) is ready
  to drive retries to OpenAI-compatible secondary STT hosts; the azure/gcp adapters are the
  remaining piece.
- Tests **139/139 (15 suites)**; device build **SUCCESS** (RAM 57.0 %, Flash 41.5 %).

---

## 2026-11-29 (follow-up #5) — RTC crash sentinel + brownout mitigation
## 2026-11-29 (follow-up #4) — still resetting at THINK → RTC crash sentinel + brownout mitigation

- **New evidence:** serial stops at `thinking (network)...` → `state = THINK` with NOTHING after —
  no hop prints, no worker-stack line. Crash is *inside* the network task before the first hop
  (STT) returns, and the 48 KB stack change alone did not fix it → stack overflow is now unlikely
  to be the (only) cause. Remaining suspects: a different panic, or **brownout** (board is
  USB-powered; the TLS handshake at THINK is the biggest current spike → voltage dip on a marginal
  cable/port → brownout detector resets the chip).
- **Added (all survive the reboot):**
  1. **RTC crash sentinel** — `RTC_NOINIT` vars armed before the network task and per-hop.
     The next boot now prints `previous boot CRASHED mid-AI-job (hop STT/LLM/TTS/-)` — a
     definitive "died inside the pipeline, at this hop" even with zero live monitoring.
  2. **`Reset: <reason>`** on every boot banner (`esp_reset_reason()`): `PANIC (crash…)` vs
     `brownout / power glitch` vs `task watchdog` vs `USB` — the top-level cause without a trace.
  3. **`worker: job started`** marker + **`heap before AI job: N B free`** — separates
     "task never ran" from "crashed inside TLS", and flags low-memory situations.
  4. **`WiFi.setSleep(false)`** — no modem sleep = steadier current draw, fewer dips on USB power.
- Rebuilt **SUCCESS** (RAM 57.0 %, Flash 41.5 %). To finish the diagnosis, flash and read the
  **first two lines of the next boot** (`Reset: …` and `[BOOT] previous boot …`) — or run
  `tools/serial_capture.py --read 120` during the PTT to save the Guru-Meditation backtrace.

---

## 2026-11-29 — AI Timeout fix (THINK deadline vs 3-hop pipeline budget)

- **Symptom:** `"AI timeout - no reply"` after ~30 s in THINK even on a healthy network.
- **Root cause:** `THINK_TIMEOUT_MS` was **30 000 ms** — the hard deadline for the *whole*
  STT → LLM → TTS pipeline — but each of the 3 HTTPS hops is allowed up to
  `HTTP_TIMEOUT_MS` (30 000 ms) + a 30 s `readReply` idle cap. One slow-but-alive provider
  hop (normal on free tiers) therefore blew the 30 s budget and the machine abandoned a job
  that might have finished moments later. The documented wall-clock budget is ≤ 60 s
  (`ROADMAP-voice.md` §5) — the constant never matched it after S6 made the pipeline 3 calls.
- **Fixes:**
  1. `THINK_TIMEOUT_MS` 30 000 → **60 000 ms** (matches the documented ≤ 60 s budget).
  2. **WiFi fast-fail during THINK** — if the link drops while THINK-NET, `machineStep`
     abandons immediately with `"AI offline - network lost"` instead of sitting out the full
     deadline and misreporting it as a timeout. (`wifiMaintain` intentionally only reconnects
     in IDLE, so a mid-job drop previously had no recovery path.)
  3. **Per-hop diagnostics** — `runAiPipeline` now prints `[AI] STT/LLM/TTS ok|failed: code N
     in N ms` (and a pipeline total), so the next failure shows *which* hop and how long;
     distinguishes provider latency from WiFi/DNS/TLS stalls.
- WiFi credentials unchanged (verified network from L7/S3). Device build SUCCESS after fix.

### 2026-11-29 (follow-up) — "AI Timeout" again: dead-WAN fast-fail + current-hop diagnostics

- **Why it can still time out:** `WiFi.status() == WL_CONNECTED` only proves *association* — the
  AP can be up while there is **no route to the provider** (router/WAN/DNS-route broken). In that
  state each HTTPS hop stalls on a connect timeout (up to 30 s each); three hops exceed the THINK
  deadline and report a misleading "AI timeout". (The earlier WiFi fast-fail only catches a real
  *disconnect*, not a dead uplink.)
- **Fixes:**
  1. **Pre-flight connectivity probe** — `aiHostReachable()` does a bounded 3 s TCP connect to the
     AI base host (STT hop) before the pipeline starts. Dead WAN now fails in ~3 s with
     `"AI offline - cannot reach AI"` instead of stalling the whole pipeline.
  2. **`ip`/`net` now reports `AI reach: yes / NO - check router / internet`** — a one-command
     diagnostic for exactly this case.
  3. **Current-hop marker** — the worker sets `g_aiHop` (STT/LLM/TTS) before each call; if the THINK
     deadline ever still fires, the log now says `deadline while in <hop> hop (still waiting)`,
     plus the existing per-hop `[AI] <hop> ok|failed in N ms` prints.
- Rebuilt SUCCESS (RAM 56.9 %, Flash 41.5 %).

### 2026-11-29 (follow-up #2) — on-board log ring + `log` command

- **Why logs were "missing":** `logLine()` only streamed to Serial — once lines scrolled
  past on the monitor they were gone, so a failure was undiagnosable unless a monitor was
  attached at the exact moment.
- **Added:** `src/logbuf.h/.cpp` (pure ring, `test/logbuf` 7 tests) — `logLine()` now pushes
  every `[ms] [tag] msg` line into an on-board 48-line ring, and the new **`log`** serial
  command dumps it newest-first. Workflow: reproduce → wait → type `log` → paste.
- The AI hop diagnostics (`STT/LLM/TTS ok|failed in N ms`, `host unreachable`, pipeline
  totals) now go through `logLine` so they land in the ring too (live Serial output unchanged).
- Tests **139/139 (15 suites)**; device build **SUCCESS** (RAM 56.9 %, Flash 41.5 %).

### 2026-11-29 (follow-up #3) — "USB resetting during THINK": crash, not timeout → worker stack

- **Symptom:** no timeout text — the board **reboots** (Windows USB disconnect sound) as soon
  as THINK starts; serial just stops after "thinking (network)...".
- **Root cause:** the async network worker task ran with only a **16 KB stack**
  (`xTaskCreatePinnedToCore(..., 16384, ...)`). The S3 single-POST path hardware-verified at
  that size, but the **S6 pipeline** stacks ~3 KB of live caller buffers
  (`url[208]` + `chat[1024]` + `tts[1024]`) **on top** of `netPostBodyImpl`'s
  `NetworkClientSecure`/`HTTPClient`/`Uri`, and mbedTLS's TLS handshake adds transient stack →
  task stack overflow → FreeRTOS panic → reboot. (S6 was never hardware-verified —
  `STATUS.md` "S5/S6 hw-verify pending" — so this crash is only now surfacing.)
- **Fixes:**
  1. Worker task stack **16 KB → 48 KB** (`NET_JOB_STACK`); comment documents why.
  2. **Stack high-water meter** — the worker logs
     `worker stack high-water N B (of 49152)` after every job (also in `sm` dump), so we can
     see real headroom and prove the fix.
  3. **Reset-reason readout** — every boot prints `Reset: <reason>` (via `esp_reset_reason()`),
     so a crash-reboot now reads `PANIC (crash: exception / possible stack overflow)` instead
     of being an unexplained USB glitch. It survives the reboot.
- Tests **139/139 (15 suites)**; device build **SUCCESS** (RAM 56.9 %, Flash 41.5 %).

---

## 2026-11-29 — Phase 2 "Models (routing)" element built

- **New pure modules** (dev rule §1.6, host-tested in `test/model_registry`,
  `test/name_extractor`, `test/ai_client`):
  - `src/model_registry.h/.cpp` — canonical §5.2 tier table (`echo` LOW / `atlas` MEDIUM /
    `oracle` HARD), case-insensitive `modelByName`, `modelIsKnown`, `tierName`/`providerName`,
    `providerBaseUrl` + `providerApiKey` (keys from **git-ignored** `src/secrets.h`; placeholders
    now, fill from `SECRETS.md`). Enum values are `TIER_LOW/MEDIUM/HARD` because the Arduino
    framework `#define`s `LOW`/`HIGH` — the header must build on host **and** device.
  - `src/name_extractor.h/.cpp` — leading spoken-name parse: `"atlas, how do I…"` → `atlas` +
    `"how do I…"`; a leading word only counts when it matches the registry, so `"what is…"`
    keeps its full text → default LOW.
  - `src/ai_client.h/.cpp` — multi-provider adapter **over `src/api`** (no duplicated wire
    formats — the suite byte-compares ai_client bodies to direct `apiBuild*` calls):
    response classifier (`200/429/401·403/400·413/transport`), `aiEndpointFor` (per-step base +
    path + key), failover eligibility `aiNextEligible` (no-key / cooldown / `allowPaid` gates),
    per-provider cooldown windows (`AiCooldowns`).
- **Firmware wiring (thin glue in `src/main.cpp`):** new serial commands `model` (show tier +
  registry), `model <name>` (switch tier — writes the **same per-step NVS fields** the S6
  pipeline reads, plus new per-step keys `st`/`ct`/`tt`), and `ask <name> <prompt>` (one-shot
  LLM). Transcript tags the tier when one is selected (`A: (atlas) …`). `aiConfigLoad/Save`
  persist the new fields; boot/info/help updated. Per-step keys let the HARD tier run its LLM
  on OpenRouter while STT/TTS stay on Groq (§5.2).
- **§5.2 sync:** the registry carries row primaries only; backup chains (`groq→azure→gcp`) and
  the `:free` rotation still live in `Data/ai-chain.json` (one chain config).
- **Tests:** `pio test -e native` **132/132 PASS (14 host suites**, +3 model suites);
  `pio run` **SUCCESS** (RAM 56.9 %, Flash 41.4 %).
- **Remaining (hw-verify):** flash, fill `src/secrets.h`, end-to-end Groq + OpenRouter HARD
  calls. **Next element: Avatar (face).**

---

## 2026-11-28 — documentation reorganisation → Phase 2 is the active roadmap

- **Phase 1 archived:** `ROADMAP-MVP.md`, `ROADMAP-lessons.md`, `docs/assistant/` (S0–S7 devlogs)
  and `docs/lessons/` (L1–L9) moved to [`docs/archive/`](archive/README.md) — record only.
- **`ROADMAP-AI.md` split by Phase-2 element** (original kept in `docs/archive/`): voice pipeline +
  per-tier voices + Persona Lab → [`ROADMAP-voice.md`](archive/ROADMAP-voice.md); model routing →
  [`ROADMAP-models.md`](archive/ROADMAP-models.md).
- **New master [`ROADMAP-phase2.md`](archive/ROADMAP-phase2.md)** indexes the four elements — Avatar (face) ·
  Voice · Models (routing) · Local AI tier. `STATUS.md` / `README.md` now lead with Phase 2.

---

## Phase 1 — action log (2026-11-22 → 24)

- 2026-11-24: **S6 AI backend integration done** — S5's THINK now runs a real
  OpenAI-compatible **STT→LLM→TTS** pipeline instead of a raw WAV echo. New pure
  `api` module (`src/api.h/.cpp`, 14 host tests) builds the STT multipart +
  chat/TTS JSON bodies and parses `text`/`content` from the replies; the async
  worker (`NJ_PIPELINE`) runs the 3 calls and hands back the TTS WAV + `U:`/`A:`
  chat lines. Added `api <url>` / `key <k>` serial commands. The S5 machine is
  untouched (single-job contract kept), so all S5 fallbacks (offline / no
  endpoint / error → echo) still work. `tools/echo_server.py` now serves the
  three endpoints for keyless LAN tests (smoke-tested over HTTP). `pio test -e
  native` **98/98 PASS**; `pio run` **SUCCESS** (RAM 56.6%, Flash 41.1%).
  On-hardware verification pending (monitor checklist in devlog). Devlog:
  [S6_ai_backend.md](archive/assistant/S6_ai_backend.md). Next: **S7 Polish**.
- 2026-11-24: **S5 assistant state machine done** — replaced the hand-rolled
  S2/S3 flow with a formal, pure, host-tested automaton in
  `src/state_machine.h/.cpp` that owns state + `SmPhase` (why / which deadline
  is armed) + every decision (tap-vs-hold, cancel, THINK network-vs-stub,
  timeouts, playback completion) and returns `SmEffect` actions for `main.cpp`
  glue to execute. Removed `thinkPhase`/`beginListening`/`cancelSession` and the
  `thinkDoneAt/speakDoneAt/holdArmed/g_autoStopAt/g_thinkLive` statics.
  `pio test -e native` **84/84 PASS** (state_machine suite 5 → 25); `pio run`
  **SUCCESS** (RAM 56.5%, Flash 41.0% — Flash dropped). New serial: `sm` machine
  dump, `state` shows the phase. On-hardware verification pending (PlatformIO
  serial-monitor checklist in the devlog). Devlog:
  [S5_state_machine.md](archive/assistant/S5_state_machine.md). Next: **S6 AI backend integration**.
- 2026-11-23: **S4 UI shell done & hardware-verified** — restructured the S3 screen into a compact status header (title, net/NTP, state, clock/date, batt) + a **scrollable chat panel** (transcript ring 3→8 lines, wrapped label, auto-scroll to bottom). BOOT grew a dual role via a 600 ms hold threshold: **tap = scroll chat** (`[UI] tap - chat scroll up`, 3× captured), **hold = push-to-talk** (`state = LISTEN (PTT hold)` → `released after 3736 ms` → `record done - 102444 bytes` → THINK → SPEAK echo). New pure `chat` module classifies lines (U:/A:/reply/server → role tint). `pio run` **SUCCESS** (RAM 56.5%, Flash **41.0%** — 48 px clock font dropped); `pio test -e native` **64/64 PASS (10 suites)**. Devlog: [S4_ui_shell.md](archive/assistant/S4_ui_shell.md). Next: **S5 state machine**.
- 2026-11-23: **S3 hardware-verified** — board already ran the S3 build (flashed during the S2→S3 reflash); PC LAN IP 192.168.1.14, `tools/echo_server.py` on :8000. Serial captured: `ip` → WiFi `Watashi-wa-WaiFai-desu` IP **192.168.1.16** RSSI −53 dBm + **NTP synced**; `http …/tts.wav` → `reply 200 | 8192 B (wav)` (LAN GET, 8 KB cap); `post …/upload` → `POST 167980 B WAV` → `reply 200 | 167980 B (wav)` (**exact-byte server echo**); `record` → full network PTT `record done - 98348 B` → `THINK (network)` → `server WAV 98348 B (3.07 s) -> SPEAK` → 2.99 s playback → `IDLE`, `[BEAT] alive` mid-playback (loop stayed responsive). **S3 done.** Next: **S4 UI shell**.
- 2026-11-23: **S3 network module done** — WiFi STA join at boot + NTP (real clock/date on the TFT, `TZ_OFFSET_SEC` define, uptime fallback), and the S2 THINK stub replaced by a real TLS HTTP client when online: push-to-talk now **POSTs** the recorded WAV (multipart/form-data, `multipart.h`) to a configurable endpoint and SPEAK plays back the returned WAV; offline/no-URL/timeout it falls back to the S2 echo so the board stays usable standalone. All requests run on an async FreeRTOS worker task (core 0, 16 KB, one job at a time) so LVGL/button/serial stay live during HTTPS. New pure modules `uri` (request-target splitter; TLS vs plain) + `multipart` (single-part upload layout/writers) are Arduino-free and host-tested; `pio test -e native` **58/58 PASS (9 suites)**; `pio run` **SUCCESS** (RAM 56.5%, Flash 43.8% — WiFi/TLS/mbedTLS now linked). New serial: `wifi ip net http <url> ping post <url>`. Companion LAN echo server `tools/echo_server.py` smoke-tested (ping/tts.wav/multipart-echo). Devlog: [S3_network.md](archive/assistant/S3_network.md). Next: **S4 UI shell (LVGL)**.
- 2026-11-23: **S2 hardware-verified** — download-mode flash (port drifted COM5→COM4, upload OK, 768,128 B), power-cycle revived the USB console (COM5). Serial captured: boot banner `S2 audio I/O | boot OK` with `Audio ... OK` (heap 186,904 B, PSRAM 8,246,448 B); `vu` 17,152 samples/s, peak 40–122; a 5 s BOOT hold hit the max-length cap → `record done - 160044 bytes` → THINK → SPEAK echo → IDLE; `[BEAT] alive` logged **mid-playback** proves the non-blocking pump; `play` of a 4.22 s take replayed with ~4.15 s timing; a `vu` during a session returned `busy - not metering`. **S2 done.**
- 2026-11-23: **S2 audio I/O implemented** — real record/play replaces the S1 stubs: ES8311+I2S init (16 kHz mono, L6 recipe), hold-BOOT streams the mic into a growable **PSRAM** buffer, release finalizes a canonical WAV (`wav.h`), THINK (1.5 s stub) → SPEAK streams it back (echo placeholder until S6 TTS); non-blocking pumps keep LVGL/button/serial alive. New pure modules `wav` (header build/parse, chunk-walking for future TTS WAVs) + `audio_level` (peak/RMS/avg metering, future face amplitude). Serial: `record` (3 s echo) / `play` / `vu` / `audio`. `pio run` **SUCCESS** (RAM 48.9%, Flash 22.7%); `pio test -e native` **36/36 PASS** (7 suites). Devlog: [S2_audio_io.md](archive/assistant/S2_audio_io.md).
- 2026-11-23: **S1 hardware-verified** — flashed via the download-mode dance (port drifted COM5→COM4→COM5), power-cycled, then serial capture confirmed: full PTT cycle `LISTEN → THINK → SPEAK → IDLE` (1.5 s/2.5 s stubs) with `[LED]`/`[TXT]` logs; `info` boot banner OK (heap 202,264 B, PSRAM 8,385,972 B); `batt` → **4.120 V / 93 %**; `state` → IDLE. **S1 done.**
- 2026-11-23: **Dev rule §1.6 + S1 refactor** — adopted *modular + independently testable*: extracted the S1 logic into pure, Arduino-free modules (`battery`, `state_machine`, `transcript`, `button`, `cli` in `src/`), rewrote `src/main.cpp` as thin glue, added a `[env:native]` Unity test env (5 suites, one per module). The button suite **caught a debounce-timing bug** (window never reset after a confirmed press) → fixed in `src/button.cpp` (classic every-transition debounce). Installed WinLibs MinGW-w64 (host compiler). `pio test -e native` → **23/23 PASS**; device build SUCCESS (RAM 48.0%, Flash 21.2%).
- 2026-11-23: **S1 done** — assistant firmware skeleton (`src/main.cpp`): all hardware boots (TFT/LVGL, WS2812, BOOT, battery ADC), idle UI = big uptime clock + day + battery + state + 3-line transcript, L4 state machine drives the LED/status, BOOT = push-to-talk stub (IDLE→LISTEN→THINK→SPEAK→IDLE with 1.5 s/2.5 s stub timers). `pio run` **SUCCESS** (RAM 47.8%, Flash 21.2%). Enabled `LV_FONT_MONTSERRAT_48` in `lv_conf.h`. On-hardware verification pending (download-mode flash). Devlog: [S1_hardware_bringup.md](archive/assistant/S1_hardware_bringup.md). Next: **S2 audio I/O**.
- 2026-11-23: **Decision point resolved → Track B kickoff. S0 done.** All §6 open questions answered: **record-send-play + cloud AI API** (OpenAI-compatible STT→LLM→TTS), streaming deferred as a future task (transport kept swappable); **features = voice chat + clock + on-screen transcript**; **USB power only** (battery stays a display feature); Serial-on-USB already done (L1). Decisions + rationale: [`docs/assistant/S0_mvp_backend.md`](archive/assistant/S0_mvp_backend.md). Next: **S1 hardware bring-up**.
- 2026-11-22: Chose Path A (custom Arduino/PlatformIO assistant). Xiaozhi = reference only.
- 2026-11-22: **L9 done** — battery gauge (Ch.5): ADC GPIO9 with `analogReadMilliVolts ×2` → V, linear 3.0–4.2 V → % clamp. Extended the L8 LVGL shell with a third **PWR screen** (HOME→ABOUT→PWR→HOME ring, LED green/blue/amber) showing live `batt %/V` refreshed by the 1 s lv_timer, plus `batt` serial. Verified on a real battery: **4.12 V / 93 % → 4.09 V / 91 %** (stable, sane), gauge % user-confirmed on screen, BOOT ring navigation 12/12. Lesson note: [L9_battery.md](archive/lessons/L9_battery.md); code: `docs/lessons/code/L9_battery/main.cpp`. **Track A core labs (L1–L9) complete — only the optional L10 (SD/BLE) remains.**
- 2026-11-22: **L8 done** — first GUI: vendored **LVGL v8.4.0** into `lib/lvgl` (pruned, custom `lv_conf.h`) and ported the Ch.11/12 TFT_eSPI flush driver (ILI9341, 320×240 16bpp landscape, 320×40 draw buffer). Built a two-screen UI (HOME: labels + 1 s `lv_timer` runtime counter + NEXT button; ABOUT: version label + HOME button). No touch on the FNK0104A → the **BOOT button (L3)** is an `LV_INDEV_TYPE_BUTTON` indev that taps the focused button (its `btn_points[]` must track the focused button's centre — the `{0,0}` default silently clicks empty background). Verified: timer 61→74 s over 13 s; 9/9 BOOT-press→click→screen-switch cycles captured + user-confirmed (WS2812 mirror green/blue). Fixed the LVGL vendor traps: Freenove's `lv_conf_template.h` is `#if 0`-disabled, and the leftover `src/lv_conf.h` silently wins via `__has_include`/`LV_CONF_INCLUDE_SIMPLE`. Lesson note: [L8_lvgl.md](archive/lessons/L8_lvgl.md); code: `docs/lessons/code/L8_lvgl/main.cpp`.
- 2026-11-22: **L7 done** — first networking on this board (Ch.9). WiFi STA joined `Watashi-wa-WaiFai-desu` (IP 192.168.1.16, RSSI −63 dBm) with disconnect-reason logging; HTTP client GET `http://example.com/` → **200, 577 B**; port-80 web server (the Ch.9 page) served to the PC (`curl` 200, 572 B) and `/red|green|blue/ON|OFF` toggled the L4 WS2812 LED (user-confirmed). Fixed three core-3.3.12 traps: `HTTPClient::setTimeout()` is ms (instant −11 until fixed), TLS via `NetworkClientSecure.setInsecure()` (no `HTTPClient::setInsecure()`), `WiFiServer::accept()` (renamed from `available()`). Lesson note: [L7_networking.md](archive/lessons/L7_networking.md); code: `docs/lessons/code/L7_networking/main.cpp`. **This is the decision-point marker before Track B.**
- 2026-11-22: **L5 done** — ES8311 codec (I2C 0x18) + I2S (MCK4/BCK5/WS7/DOUT8, 44.1k stereo) + speaker: sine-tone engine (440/880 Hz + C-major melody), user-audible. Fixed two core-version traps: legacy-vs-new I2C driver conflict (boot abort at Wire.begin) and a 17 KB stack buffer (reboot on tone). `lib/es8311` vendored. Lesson note: [L5_audio_out.md](archive/lessons/L5_audio_out.md); code: `docs/lessons/code/L5_audio_out/main.cpp`.
- 2026-11-22: **L4 done** — WS2812 on GPIO42 (Freenove lib vendored into `lib/`): assistant state→colour machine (IDLE green, LISTEN blue, THINK amber, SPEAK red, OFF), all states verified on hardware + serial; BOOT button (L3) advances state; cycle mode; TFT status. Lesson note: [L4_rgb_led.md](archive/lessons/L4_rgb_led.md); code: `docs/lessons/code/L4_rgb_led/main.cpp`.
- 2026-11-22: **L3 done** — BOOT button (GPIO0) lab: poll+debounce (Ch.3) and interrupt (Ch.4) paths, CLICK/HOLD classification, TFT status screen; poll events captured over serial, interrupt edge counter verified on screen. Lesson note: [L3_buttons.md](archive/lessons/L3_buttons.md); code: `docs/lessons/code/L3_buttons/main.cpp`.
- 2026-11-22: **L2 done** — TFT bring-up finished: colour flash re-verified, plus fills, shapes (rect/roundRect/circle/triangle/line/pixel), text (fonts 1/2/4 + datum), fonts (FreeSans + 7-seg 48px + 75px digits) and rotation 0–3 demos, all triggerable over serial. `src/main.cpp` is now the L2 demo firmware. **Lesson code layout adopted:** each lab keeps its sketch in `docs/lessons/code/Lx_<topic>/main.cpp` (L1 → `code/L1_serial/main.cpp`, L2 → `code/L2_display/main.cpp`); the old `src/main copy.cpp` L1 backup was renamed into `code/L1_serial/main.cpp`. Lesson note: [L2_display.md](archive/lessons/L2_display.md).
- 2026-11-22: L2 partial — colour flash verified on hardware (red→green→blue→black→white).
- 2026-11-22: **L1 done** — Serial moved to USB console (CDC on boot); `tools/serial_capture.py` added; learned the flash-dance rule (download mode needed once console firmware runs).
- 2026-11-22: **L1 approved** — Mermaid-only diagram standard adopted; L1 note updated to match; next-lab choice still pending (L2 / L3 / L4).

## Phase 2 & TTS — action log (2026-11-23 → 28)

- 2026-11-23: **Phase 2 roadmap created** — face + voice + named-model routing defined.
  - **Face:** procedural LVGL face (option #1) + optional free CC0 sprite frames (#2); Xiaozhi/ESP-BOX as reference; Live2D/3D/Lottie deferred.
  - **Model routing:** multi-provider registry (Groq / OpenRouter / Gemini-later), names → low/medium/hard, **default = LOW**; chosen over Groq-only and Gemini-only options for flexibility.
  - **Free pipeline (verified):** Groq = STT + LLM + TTS on one free OpenAI-compatible key; OpenRouter = HARD/reasoning tier; Gemini = future adapter.
  - **Modules:** `model_registry`, `name_extractor`, `ai_client`, `face` — all pure + host-tested (§1.6).

---

- 2026-11-28: **TTS re-verified free on both keys** (Groq → 16 kHz, Gemini → 24 kHz on the existing Gemini key, native REST only; Wit.ai has **no TTS**; Azure free tier skipped). Full TTS investigation + outcomes were moved out of this roadmap to **[docs/ROADMAP-voice.md](archive/ROADMAP-voice.md)**.

- 2026-11-28: **TTS provider selection + failover agreed (free + volume)** — Groq is primary; the failover chain, access, and ranking are captured in **[docs/ROADMAP-voice.md](archive/ROADMAP-voice.md)** §2/§3; model routing → [`ROADMAP-models.md`](archive/ROADMAP-models.md). **Q1 answered:** *free is best + use many times* → `allowPaid=false`; Gemini reserve-only. **Next = Part 2:** §5 **model registry** (named low/medium/hard tiers → provider/STT/LLM/TTS) + §6 pure modules (`model_registry`, `name_extractor`, `ai_client`, `face`).

### Historical snapshot — Phase-2 "next steps" (as of 2026-11-28)

> Phase 1 has since advanced past S2 (see [STATUS.md](STATUS.md)); this "next steps" list is kept
> verbatim for the record — the live Phase-1 ordering lives in [`STATUS.md`](STATUS.md) / [`ROADMAP.md`](ROADMAP.md).

1. Finish Phase 1: **S2 audio I/O** (then S3→S7 in the original [ROADMAP.md](ROADMAP.md)).
2. In parallel with Phase 1 (no hardware needed): stub the pure Phase 2 modules
   (`model_registry`, `name_extractor`, `face`) + their Unity test suites.
3. Fold the Phase 2 items in during S4 (face widget), S6 (registry + live providers), S7 (polish).
4. When the original [ROADMAP.md](ROADMAP.md) is fully done, this roadmap becomes the active one.