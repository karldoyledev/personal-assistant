#pragma once
#include <cstddef>
#include <cstdint>
#include "wav.h"   // WavInfo

// Hardware audio glue (extracted from main.cpp 2026-11-29): ES8311 + I2S
// bring-up, mic capture into a growable PSRAM buffer, WAV playback streaming
// and the 1 s VU meter window. This module OWNS the WAV/capture/playback
// buffers; main.cpp keeps the machine + UI and only talks to the module through
// accessors. Pure machine/UI decisions stay out of here.
//
// The capture pump takes a "listening" bool (true while the machine is in
// ST_LISTEN) and returns true when the max-length cap was reached so the caller
// can finish the session through the state machine (same-loop behaviour as the
// old inline pumpCapture()).

// Facts shared with main.cpp's boot banner (the pin/mode constants themselves
// are private to audio_io.cpp).
#define AUDIO_CODEC_ADDR  0x18   // ES8311 on I2C
#define AUDIO_SAMPLE_RATE 16000  // 16 kHz mono, 16-bit
#define AUDIO_MIC_GPIO    6
#define AUDIO_SPK_GPIO    8

using AudioLogFn = void (*)(const char* tag, const char* msg);

void audioSetLog(AudioLogFn fn);          // wire to main.cpp's logLine

// --- bring-up ---
bool audioInit();                          // ES8311 + I2S 16k mono; false = unavailable
bool audioReady();
// (v1.14.0) Live codec output DAC volume 0..100 (clamped). Safe to call any
// time after boot — re-creates a short-lived ES8311 handle (same pattern as
// the mic-gain setup in audioInit). Used by the `volume` serial command so the
// speaker level can be A/B'd on hardware without a rebuild.
void audioSetVolume(int vol);

// --- capture ---
void audioCaptureStart();
bool audioCapturePump(bool listening);     // true = max-length cap hit
void audioCaptureStop();                   // finalize WAV (or discard too-short)

// --- the playable WAV (capture result or AI-TTS injected via audioSetWav) ---
const uint8_t* audioWav();
uint32_t       audioWavLen();
const WavInfo& audioWavInfo();
void audioSetWav(const uint8_t* data, uint32_t len);  // TAKES ownership (AI TTS WAV)

// --- playback ---
uint32_t audioPlayStart();                 // ms duration (0 = nothing playable)
bool     audioPlayPump();                  // false if not finished; true when emptied
void     audioPlayStop();                   // cancel + free the recording
// (v1.15.0, Avatar) Live playback amplitude 0..100 (peak % of full-scale over a
// short 16-bit PCM window around the current cursor). 0 while not playing / no
// WAV / non-16-bit-mono. Drives the face mouth while SPEAK sits in the loop.
int      audioPlayAmpPct();

// --- VU meter ---
void audioVuArm();                          // reset + arm the 1 s window (logs at end)
void audioVuStop();                          // cancel any open VU window (recording takes over)
void audioVuPump();                         // sample the mic while the window is open
