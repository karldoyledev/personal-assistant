#include "audio_level.h"
#include <cmath>

void LevelAccum::reset() {
  n_ = 0;
  peakAbs_ = 0;
  sumSq_ = 0;
  sumAbs_ = 0;
}

void LevelAccum::add(int16_t v) {
  const int64_t av = (v < 0) ? -(int64_t)v : (int64_t)v;
  n_++;
  if (av > peakAbs_) peakAbs_ = av;
  sumSq_ += av * av;
  sumAbs_ += av;
}

LevelStats LevelAccum::stats() const {
  LevelStats s;
  s.n    = n_;
  s.peak = (int32_t)peakAbs_;
  s.rms  = (n_ > 0) ? std::sqrt((double)sumSq_ / (double)n_) : 0.0;
  s.avg  = (n_ > 0) ? (double)sumAbs_ / (double)n_ : 0.0;
  return s;
}

LevelStats levelStats(const int16_t* samples, uint32_t n) {
  LevelAccum acc;
  if (samples) {
    for (uint32_t i = 0; i < n; i++) acc.add(samples[i]);
  }
  return acc.stats();
}
