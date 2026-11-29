#pragma once
#include <cstdint>

// PCM level metering — pure, Arduino-free, host-testable. Used by the S2 `vu`
// serial command and later by the Phase 2 face (the mouth tracks playback
// amplitude). Both a batch helper and a streaming accumulator are provided.

struct LevelStats {
  uint32_t n;      // samples counted
  int32_t  peak;   // maximum absolute sample value
  double   rms;    // root-mean-square
  double   avg;    // mean absolute sample value
};

// Batch statistics over a buffer of 16-bit samples.
LevelStats levelStats(const int16_t* samples, uint32_t n);

// Streaming accumulator (sample-by-sample) for live VU metering.
class LevelAccum {
public:
  LevelAccum() { reset(); }

  void reset();
  void add(int16_t v);
  uint32_t count() const { return n_; }
  int32_t peak() const   { return (int32_t)peakAbs_; }
  LevelStats stats() const;

private:
  uint32_t n_;
  int64_t  peakAbs_;
  int64_t  sumSq_;
  int64_t  sumAbs_;
};
