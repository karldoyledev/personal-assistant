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

// TTS reply content-anomaly rules (v1.12.0 pipeline retry). Groq Orpheus
// sometimes returns a ~2x-length, pause-packed render of the SAME text
// (verified live 2026-12-05: "2 plus 2 equals 4." = 5.28 s / ~27% quiet on a
// normal draw, ~10.8 s / ~55% quiet on the bad draw; the very next draw was
// normal again). A clip whose CONTENT looks broken is worth ONE re-request
// because it costs ~1 s and the next draw is usually fine:
//   - shorter than 40 ms (garbage / failed speech),
//   - >= 250 ms that is >= 90% near-silence (D/TMF-failure style),
//   - >= 2 s that is both >= 45% near-silence AND far longer than the normal
//     per-character cadence (>= WAV_ANOMALY_MS_PER_CHAR per input char).
//     (v1.14.1 fix: the pre-1.14.1 rule tripped on QUIET% ALONE, which is
//     voice-dependent — hannah legitimately renders ~46-54% quiet (measured
//     live), so EVERY hannah draw was re-requested, the second draw was
//     byte-identical, and the hop took 9.5 s instead of 4.4 s. The 2x-length
//     signature is UNMISTAKABLE only with the duration bound: normal voices
//     pace at ~3-4 chars/s (~270 ms/char); the bad 2x draw was ~1.6 chars/s
//     (~630 ms/char). 550 ms/char (~1.8 chars/s) is the cutoff.)
// Numbers chosen vs the measured shapes above. Pure + host-tested.
enum {
  WAV_ANOMALY_SHORT_MS      = 40,
  WAV_ANOMALY_SILENT_MIN_MS = 250,
  WAV_ANOMALY_SILENT_PCT    = 90,
  WAV_ANOMALY_MIN_MS        = 2000,
  WAV_ANOMALY_QUIET_PCT     = 45,
  WAV_ANOMALY_MS_PER_CHAR   = 550   // ~2x the normal ~270 ms/char cadence
};
// `inputChars` must be the number of text chars the provider was asked to
// speak (for the per-char cadence bound; 0 = skip that rule).
bool wavAnomalous(const WavStats& st, uint32_t rate, uint32_t inputChars);
