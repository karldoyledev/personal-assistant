# L5 — Audio out (ES8311 codec + I2S + speaker)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.7.1 (`Sketch_07.1_Music`) · Files: `code/L5_audio_out/main.cpp`, `lib/es8311` (codec driver, vendored from the tutorial sketch)

## Question
- How do I bring up the ES8311 codec (I2C control) + I2S bus and make the speaker produce sound?
- What traps hide in the Arduino core's I2C drivers and in big local buffers?

## Details
- **Built:** exact port of the Ch.7.1 init — amp-enable **GPIO1 (LOW=on)**, I2C bus for the codec, I2S standard mode 44.1 kHz 16-bit stereo (LEFT slot), `es8311_codec_init()`. Then a **phase-continuous sine engine** writes L/R frames straight to I2S: `tone` (440 Hz × 2 s), `beep` (880 Hz), `melody` (C-major scale) — no SD card needed.
- **Key API:** legacy IDF I2C (`i2c_param_config`, `i2c_driver_install`, used by `es8311.cpp`), `I2SClass::setPins/begin/write`, `es8311_codec_init()`, `sinf` tone generation.
- **Pins:** I2S MCK 4 · BCK 5 · WS 7 · DOUT 8 (speaker) · DIN 6 (mic, unused) · I2C SDA 16 · SCL 15 @ 400 kHz · amp-enable GPIO1.
- **Verified:** `tone`/`beep`/`melody` all ran without crashing (serial logs) and **user confirmed audible sound from the speaker**.
- **Gotchas:** (1) `Wire.begin()` installs the Arduino core's new I2C driver, which **aborts at boot** when the ES8311 legacy IDF I2C driver then runs ("CONFLICT! driver_ng…") → install the legacy driver directly instead. (2) A ~17 KB tone buffer on the loop-task stack → **stack overflow / reboot on first tone** → make the buffer `static`. (3) `AP_ENABLE` LOW = amplifier enabled.

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| I2S (out) | MCK 4, BCK 5, WS 7, DOUT 8 | STD, 44.1 kHz, 16-bit, stereo, LEFT slot |
| I2S (in) | DIN 6 | unused for L5 (mic is L6) |
| Codec I2C | SDA 16, SCL 15 @ 400 kHz, addr 0x18 | legacy IDF driver, `I2C_NUM_0` |
| Amp enable | GPIO1, LOW = on | set once in `audioInit()` |
| Console | USB CDC COM4/COM5 @ 921600 | `tone beep melody info home help` |

## Steps taken
1. Vendored the `es8311` driver (`es8311.cpp/h/reg.h`) into `lib/es8311/` from the tutorial sketch folder.
2. Wrote `src/main.cpp` mirroring `driver_es8311_init()` (amp, I2C, I2S begin) + `es8311_codec_init()`, then a sine-tone engine (`playTone`), melody, serial console and TFT status.
3. Built (SUCCESS) → flashed → **board crash-looped at boot** → root-caused the I2C driver conflict, replaced `Wire.begin()` with a direct legacy `i2c_driver_install()`.
4. Re-flashed → first `tone` **rebooted the board** → root-caused the stack overflow, made the tone buffer `static`.
5. Re-flashed → `tone`/`beep`/`melody` verified on serial; **user confirmed audible sound from the speaker**.
6. Snapshot: `src/main.cpp` → `docs/lessons/code/L5_audio_out/main.cpp`.

## Findings & evidence

**Boot banner / `info`:**
```
ESP32-Display | L5 audio out lab | boot OK
Free heap  : 287368 bytes
Codec      : ES8311 @ 0x18 (I2C SDA 16 / SCL 15)
I2S        : MCK 4, BCK 5, WS 7, DOUT 8 @ 44100 Hz
```

**Tone (captured):**
```
[12583 ms] [CMD-IN] tone
[12623 ms] [AUDIO] tone 440 Hz for 2000 ms
[14601 ms] [AUDIO] tone done        ← 2.0 s, board stayed alive
```

**Melody (captured):** `C4 D4 E4 F4 G4 A4 B4 C5`, each `tone 262…523 Hz for 350 ms` + `tone done`, no crashes.

Observations:
- The speaker path works end-to-end: Amp(GPIO1) → ES8311 DAC over I2S → speaker.
- Writing raw PCM to `I2SClass` works with the codec in STD stereo/LEFT slot (L+R frames both carry the tone).
- The Arduino core 3.x/IDF 5 combination is stricter than the core the Freenove tutorial was built for — both crash fixes above are core-version-related, not board-related.

## Issues & fixes
| Issue | Fix |
|---|---|
| **Boot crash-loop** `E i2c: CONFLICT! driver_ng is not allowed to be used with this old driver` | `Wire.begin()` (new I2C) conflicts with the legacy IDF I2C calls inside `es8311.cpp` → install the **legacy** driver directly: `i2c_param_config` + `i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, …)` and drop `Wire` |
| **Reboot on first `tone`** (board crashes the instant PCM is generated) | Tone buffer `int16_t chunk[4410*2]` (17.6 KB) exceeded the loop task stack (~8 KB) → make it `static` (global RAM) |
| Re-flash while CDC firmware runs | Download mode: hold BOOT + tap RESET + release BOOT |
| Console silent after download-mode flash | Power-cycle the board |
| VS Code monitor holds COM5 | Stop `device monitor` processes before scripted capture |
| Core dump warnings during crash loop | Harmless (flash config self-resets on next clean boot) |

## Code
- `code/L5_audio_out/main.cpp` — the lab sketch (codec/I2S init, sine-tone engine, melody, serial + TFT).
- `lib/es8311/` — vendored Freenove ES8311 driver (`es8311_codec_init()` and friends).

## Acceptance
- [x] ES8311 codec initialised over I2C (addr 0x18) + I2S (STD 44.1 kHz, 16-bit)
- [x] Amp enabled (GPIO1 LOW) and speaker output working
- [x] Tones from speaker — 440 Hz `tone` and 880 Hz `beep`, user-audible
- [x] Melody (C-major scale) played cleanly without crashes
- [x] Serial-logged evidence for every playback
- [x] Lesson note complete