#include "silence.h"

namespace {

// 10 ms analysis window (0 when the rate is absurdly low).
uint32_t winSamples(uint32_t rate) { return rate ? rate / 100 : 0; }

// True when any sample in pcm[from, from+win) reaches +thresh or -thresh.
bool windowLoud(const int16_t* pcm, uint32_t n, uint32_t from, uint32_t win,
                int16_t thresh) {
  const uint32_t end = (from + win < n) ? from + win : n;
  for (uint32_t i = from; i < end; i++)
    if (pcm[i] >= thresh || pcm[i] <= -thresh) return true;
  return false;
}

}  // namespace

uint32_t silenceLeadingSkip(const int16_t* pcm, uint32_t n, uint32_t rate,
                            int16_t thresh, uint32_t minTrimMs,
                            uint32_t minKeepMs) {
  if (!pcm || n == 0 || rate == 0) return 0;
  const uint32_t win = winSamples(rate);
  if (win == 0 || n < win) return 0;

  const uint64_t minTrim = (uint64_t)rate * minTrimMs / 1000;
  const uint64_t minKeep = (uint64_t)rate * minKeepMs / 1000;

  // Start of the first loud window (== n when the whole clip is quiet).
  uint32_t firstLoud = n;
  for (uint32_t from = 0; from < n; from += win) {
    if (windowLoud(pcm, n, from, win, thresh)) {
      firstLoud = from;
      break;
    }
  }

  uint32_t skip = firstLoud;
  const uint64_t kept = (uint64_t)n - skip;
  if (kept < minKeep)                       // never collapse the clip to ~0
    skip = (n > minKeep) ? (uint32_t)((uint64_t)n - minKeep) : 0;
  if ((uint64_t)skip < minTrim) return 0;   // too short to bother trimming
  return skip;
}

uint32_t silenceTrailingKeep(const int16_t* pcm, uint32_t n, uint32_t rate,
                             int16_t thresh, uint32_t keepTailMs) {
  if (!pcm || n == 0 || rate == 0) return 0;
  const uint32_t win = winSamples(rate);
  if (win == 0 || n < win) return n;        // too short to analyze: keep all

  const uint64_t keepTail = (uint64_t)rate * keepTailMs / 1000;

  // End of the LAST loud window (0 when the whole clip is quiet).
  uint32_t lastLoudEnd = 0;
  for (uint32_t from = 0; from < n; from += win) {
    if (windowLoud(pcm, n, from, win, thresh)) {
      lastLoudEnd = from + win;
      if (lastLoudEnd > n) lastLoudEnd = n;
    }
  }

  uint64_t keep = (uint64_t)lastLoudEnd + keepTail;
  if (keep > n) keep = n;
  return (uint32_t)keep;
}
