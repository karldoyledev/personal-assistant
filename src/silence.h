#pragma once
#include <cstdint>

// Windowed silence trimmer for 16-bit mono PCM — pure, Arduino-free,
// host-tested.
//
// Why this exists: the primary TTS provider (Groq, Orpheus) pads every reply
// with ~0.7 s of leading and ~0.5 s of trailing near-silence (verified live
// 2026-12-05: a 4.56 s reply was ~3.4 s of speech). The board plays the reply
// sample-rate-correct at its fixed 16 kHz, so the padding is NOT the old
// "1.5x slow" problem — but a ~0.7 s dead gap before every reply reads as
// "the assistant sounds slow". These helpers locate the actual speech region
// so the player can skip the padding (audio_io.cpp does that zero-copy by
// moving the parsed data window).
//
// "Silence" = a 10 ms analysis window whose PEAK amplitude stays below
// `thresh` (raw 16-bit samples; 120 ≈ -48 dBFS). The measured Orpheus padding
// noise floor is ≤ 36 and a real speech onset is ≥ 500, so 120 is a wide,
// safe margin in both directions.

// Number of leading samples to REMOVE (0 = nothing). Only trims when at least
// `minTrimMs` would be cut, and never leaves the clip shorter than
// `minKeepMs` (an all-silence clip keeps `minKeepMs` instead of collapsing).
uint32_t silenceLeadingSkip(const int16_t* pcm, uint32_t n, uint32_t rate,
                            int16_t thresh, uint32_t minTrimMs,
                            uint32_t minKeepMs);

// Number of samples to KEEP at the tail (<= n). Trailing silence beyond the
// last loud window is cut, but `keepTailMs` of audio is always preserved after
// the last speech window so a breath/release is not clipped.
uint32_t silenceTrailingKeep(const int16_t* pcm, uint32_t n, uint32_t rate,
                             int16_t thresh, uint32_t keepTailMs);
