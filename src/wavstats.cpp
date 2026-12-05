#include "wavstats.h"

void wavStats16(const int16_t* pcm, uint32_t n, uint32_t rate, WavStats& out) {
  out = WavStats();
  out.n = n;
  out.ms = (rate && n) ? (uint32_t)((uint64_t)n * 1000 / rate) : 0;
  if (!pcm || n == 0) return;

  uint16_t peak = 0;
  uint32_t nearFull = 0;
  uint32_t quiet = 0;
  for (uint32_t i = 0; i < n; i++) {
    const int32_t v = pcm[i];
    const uint32_t av = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
    if (av >= 32750) nearFull++;
    if (av <= 120) quiet++;
    if (av > peak) peak = (uint16_t)av;
  }
  out.peakAbs = peak;
  out.nearFull = nearFull;
  out.quiet = quiet;
}

bool wavAnomalous(const WavStats& st, uint32_t rate, uint32_t inputChars) {
  (void)rate;   // duration is already in st.ms (this call site always has it)
  if (st.n == 0) return false;
  if (st.ms < WAV_ANOMALY_SHORT_MS) return true;    // < 40 ms: garbage
  if (st.ms >= WAV_ANOMALY_SILENT_MIN_MS &&
      st.quiet * 100 >= st.n * WAV_ANOMALY_SILENT_PCT)
    return true;                                    // >= 250 ms, >= 90% silent
  // Pause-packed 2x render (v1.12.0). v1.14.1: ALSO require the per-char
  // cadence bound — quiet% alone misfires on naturally pausy voices (hannah
  // legitimately renders ~46-54% quiet; the retry doubled every hop and the
  // second draw was byte-identical). A "slow" draw is only anomalous when it
  // is far beyond the normal ~270 ms/char pace (>= 550 ms/char), i.e. the
  // documented ~2x-length signature.
  if (inputChars > 0 && st.ms >= WAV_ANOMALY_MIN_MS &&
      st.quiet * 100 >= st.n * WAV_ANOMALY_QUIET_PCT &&
      (uint64_t)st.ms >= (uint64_t)inputChars * WAV_ANOMALY_MS_PER_CHAR)
    return true;
  return false;
}
