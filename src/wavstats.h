#pragma once
#include <cstdint>

// One-pass statistics for a window of 16-bit mono PCM — pure, Arduino-free,
// host-tested. Used by the TTS anomaly tripwire (audio_io.cpp audioSetWav):
// after the rate-normalize + silence-trim, every AI reply gets a
// `[AUDIO] TTS stats:` line so a "still sounds slow / wrong" report can be
// compared numerically against what the provider returned instead of by ear
// (2026-12-05: the whole "slow and distorted" saga turned out to be exactly
// this — 4.5 s of legitimately slow Orpheus speech, byte-identical on the
// board; the tripwire makes the next report self-checking).
//
// Metrics:
//   - "quiet" uses |v| <= 120, the SAME noise-floor threshold silence.h uses,
//     so a reply that is mostly padding/DTMF-failure is caught with no new
//     magic numbers.
//   - "nearFull" uses |v| >= 32750 (within ~0.5 dB of full scale): speech that
//     spends a large fraction there is audibly distorted (clipping).
struct WavStats {
  uint32_t n;          // samples analyzed
  uint32_t ms;         // duration of the window (n*1000/rate; 0 if rate==0)
  uint16_t peakAbs;    // max |sample| (0 for empty)
  uint32_t nearFull;   // samples with |v| >= 32750
  uint32_t quiet;      // samples with |v| <= 120
};

// Analyze `n` samples of 16-bit mono PCM in ONE pass. Only reads pcm[0, n);
// a null/zero `n` yields an all-zero WavStats. `rate` is used only for ms.
void wavStats16(const int16_t* pcm, uint32_t n, uint32_t rate, WavStats& out);
