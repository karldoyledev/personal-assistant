#pragma once
#include <cstdint>
#include <cstddef>

// Linear-interpolation resampler for 16-bit mono PCM. Pure, Arduino-free,
// host-testable.
//
// Why this exists: the board's I2S plays at a FIXED 16 kHz (src/audio_io.cpp,
// SAMPLE_RATE). The AI TTS request asks the provider for 16 kHz
// (apiBuildTts sends "sample_rate":16000), but a provider may ignore that and
// return a different native rate (Groq/OpenAI default 24 kHz, Gemini 24 kHz,
// OpenRouter per-model). Playing a 24 kHz WAV on the fixed 16 kHz I2S makes it
// ~1.5x slow and wrong-pitched — the "sound coming back from the assistant is
// slow and not correct" symptom. This module normalises mono 16-bit PCM to the
// board rate so playback speed is correct regardless of what the server sends.

// Number of output samples produced when resampling `inN` samples from srcRate
// to dstRate Hz. Use this to size the output buffer EXACTLY (FOUNDATION §1.6 —
// the writer must only touch [0, n)). Returns 0 on invalid inputs
// (inN==0, srcRate==0, dstRate==0) and 1 when inN==1 (a single sample is copied).
uint32_t resampleOutCount(uint32_t inN, uint32_t srcRate, uint32_t dstRate);

// Resample `inN` 16-bit mono samples from srcRate Hz to dstRate Hz into `out`
// (which must hold at least resampleOutCount(...) samples). Uses linear
// interpolation. Returns the number of samples written. If srcRate == dstRate
// the input is copied unchanged.
//
// The output is guaranteed to land at resampleOutCount(inN, srcRate, dstRate)
// samples and never reads past `in`[inN-1] — the last input sample is the
// highest ever interpolated to. Callers should still pad + canary to catch a
// sizing mistake (see test/test_resample).
uint32_t resampleMono16(const int16_t* in, uint32_t inN,
                        uint32_t srcRate, uint32_t dstRate, int16_t* out);

// --- stereo-aware normalizer (downmix + resample in one pass) ---
// `frames` is the number of interleaved sample frames; `channels` must be 1
// (mono) or 2 (stereo). This is the single entry point the audio path uses to
// bring ANY 16-bit PCM WAV to the board's fixed-rate mono output: stereo is
// downmixed ((L+R)/2) and the result resampled srcRate -> dstRate. Returns the
// number of mono output samples (size `out` with resampleToMonoCount(...)).
uint32_t resampleToMono16(const int16_t* in, uint32_t frames, uint32_t channels,
                          uint32_t srcRate, uint32_t dstRate, int16_t* out);

// Output count for the stereo-aware normalizer (depends on frame count + rates,
// not on channel count — downmix preserves the frame count before resampling).
uint32_t resampleToMonoCount(uint32_t frames, uint32_t channels,
                             uint32_t srcRate, uint32_t dstRate);