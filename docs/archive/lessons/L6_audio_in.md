# L6 — Audio in (mic record → echo playback)

**Status: ✅ done (2026-11-22)** · Reference: `Tutorial_No_Touch` Ch.7.2 (`Sketch_07.2_Echo`) · Files: `code/L6_audio_in/main.cpp`, `lib/es8311` (codec driver — now the Ch.7.2 variant with mic enabled)

## Question
- How do I bring the onboard microphone into the ES8311 ADC and record/play it back (echo)?
- Why was the mic silent at first, and how do I prove the levels?

## Details
- **Built:** port of the Ch.7.2 echo — amp/GPIO1, **legacy I2C** (L5 fix), I2S STD **16 kHz 16-bit MONO** (LEFT slot), `es8311_codec_init()`, then `I2SClass::recordWAV(secs)` → `playWAV(buf, len)`.`echo [3..5]` records then plays; `vu` prints a 1 s mic level (peak/RMS/avg) as evidence.
- **Key API:** `audioI2S.recordWAV(secs, &size)` / `playWAV(buf, size)` / `read()`; driver side `es8311_microphone_config(handle, false)` (analog mic + PGA) and `es8311_microphone_gain_set(handle, ES8311_MIC_GAIN_24DB)`.
- **Pins:** mic data on I2S **DIN 6** (16 kHz mono); I2C SDA 16 / SCL 15 @ 400 kHz; speaker DOUT 8; amp GPIO1.
- **Verified:** echo loop works — record sizes exact (5 s → 160,044 B), playback audible, **user confirmed a clear echo**; mic `vu` peak jumped **17 → 3204** after the gain fix.
- **Gotchas:** (1) the `es8311` driver I first vendored (from the *Ch.7.1* sketch folder) has the mic enable **commented out** → mic reads all zeros; use the **Ch.7.2** driver (calls `es8311_microphone_config`) and add explicit gain. (2) WAV buffer is heap-allocated by `recordWAV` (free it) — do **not** put it on the stack.

## Interface map
| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Mic → codec | I2S DIN 6, 16 kHz mono 16-bit | MEMS analog mic → ES8311 ADC |
| Playback | I2S DOUT 8 (speaker), amp GPIO1 LOW | ES8311 DAC |
| Codec I2C | SDA 16, SCL 15 @ 400 kHz, addr 0x18 | legacy IDF driver, `I2C_NUM_0` |
| Mic gain | `es8311_microphone_config(false)` + gain **+24 dB** | default (Freenove) leaves it ~silent |
| Console | USB CDC COM4/COM5 @ 921600 | `echo [3..5]` `vu` `info home help` |

## Steps taken
1. Vendored `lib/es8311` (initially the **Ch.7.1** copy — later swapped for **Ch.7.2**).
2. Wrote `src/main.cpp` (same init recipe as L5 but MONO 16 kHz), plus `runEcho()` (record→play), `runVU()`, serial console, TFT status; forward-declared `drawStatus`.
3. Built → flashed → boot OK, but **`vu` showed peak 0** (mic dead-silent).
4. Root-caused: the vendored driver was the Ch.7.1 copy whose `es8311_codec_init()` has mic config commented out → swapped in the Ch.7.2 driver (enables analog mic + PGA) → levels appeared but **very faint** (peak 17).
5. Added explicit `es8311_microphone_gain_set(+24 dB)` and volume 90 → re-flashed → **`vu` peak 3204**; `echo 5` played a clear, audible echo (user confirmed).
6. Snapshot: `src/main.cpp` → `docs/lessons/code/L6_audio_in/main.cpp`.

## Findings & evidence

**Mic level before/after the gain fix** (captured via `vu`):
```
before: vu: 9171 samples, peak 17, rms 5, avg 4     ← mic enabled but ~silent
after : vu: 8644 samples, peak 3204, rms 70, avg 13  ← +24 dB gain, claps register
```

**Echo loop** (captured, `echo 5`):
```
[37357 ms] [AUDIO] recording 5 s - speak now...
[42332 ms] [AUDIO] record done - 160044 bytes        ← 5 s × 16 k × 2 B + 44-B header, exact
[47296 ms] [AUDIO] playback done                     ← +5.0 s, correct duration
```

**User confirmed:** clear audible echo of their claps/voice from the speaker.

Observations:
- The 44-byte WAV header is added by `recordWAV`, so byte size = seconds×16000×2+44.
- A 1 s `vu` yields ~8-9 k samples from `read()` in MONO/LEFT mode (not 16000 — reads drop some frames; fine for a level check).
- Mic gain is the make-or-break setting on this board.

## Issues & fixes
| Issue | Fix |
|---|---|
| **Mic read all zeros** (`vu` peak 0) | I had vendored the *Ch.7.1* `es8311.cpp`, whose `codec_init()` leaves `es8311_microphone_config` commented out → use the **Ch.7.2** driver (enables analog mic + PGA) |
| **Still very faint** (peak 17/32768) | Add `es8311_microphone_gain_set(+24 dB)` + output volume 90 → peak 3204, clear echo |
| Legacy-vs-new I2C driver conflict at boot | Legacy `i2c_driver_install` instead of `Wire.begin` (from L5) |
| `drawStatus` used before definition | Forward declaration |
| Re-flash / silent console / port contention | Download-mode dance, power-cycle, kill `device monitor` (standard routine) |

## Code
- `code/L6_audio_in/main.cpp` — the lab sketch (`echo N`, `vu`, serial + TFT).
- `lib/es8311/` — vendored Freenove ES8311 driver, **Ch.7.2 (mic-enabled) variant**.

## Acceptance
- [x] Microphone captured through the ES8311 ADC (16 kHz mono)
- [x] Record → play echo works (`echo 3` / `echo 5`), exact WAV sizes on serial
- [x] 5 s WAV record/playback verified (160,044 B) and user-confirmed audible echo
- [x] Mic level evidence (`vu`): peak 3204 with +24 dB gain
- [x] Lesson note complete