#include "resample.h"

// Duration-preserving count. The `inN` input samples span (inN-1) intervals at
// srcRate; the same duration is (outN-1) intervals at dstRate:
//   (outN-1)/dstRate == (inN-1)/srcRate  =>  outN-1 == (inN-1)*dstRate/srcRate.
// outN = floor((inN-1)*dstRate/srcRate) + 1 (the "+1" is the final sample, whose
// input position can sit exactly on the last input sample — copied, not
// interpolated). Same-rate input therefore returns inN unchanged.
uint32_t resampleOutCount(uint32_t inN, uint32_t srcRate, uint32_t dstRate) {
  if (inN == 0 || srcRate == 0 || dstRate == 0) return 0;
  if (inN == 1) return 1;                       // nothing to interpolate; copy 1
  const uint64_t d = (uint64_t)(inN - 1) * dstRate / srcRate;   // floor
  return (uint32_t)(d + 1);
}

uint32_t resampleMono16(const int16_t* in, uint32_t inN,
                        uint32_t srcRate, uint32_t dstRate, int16_t* out) {
  if (!in || !out || inN == 0 || srcRate == 0 || dstRate == 0) return 0;
  if (srcRate == dstRate) {                     // no-op: copy through
    if (in != out) {
      for (uint32_t i = 0; i < inN; i++) out[i] = in[i];
    }
    return inN;
  }
  if (inN == 1) { out[0] = in[0]; return 1; }

  const uint32_t n = resampleOutCount(inN, srcRate, dstRate);
  // Input position for output k: pos = k * srcRate / dstRate. By construction
  // the last position <= inN-1; when it lands exactly on the last input sample
  // (i0+1 == inN) we copy that sample instead of interpolating, so the reader
  // never accesses past in[inN-1].
  const double step = (double)srcRate / (double)dstRate;
  for (uint32_t k = 0; k < n; k++) {
    const double pos = (double)k * step;
    const uint32_t i0 = (uint32_t)pos;
    const double   frac = pos - (double)i0;
    const int32_t  a = in[i0];
    const int32_t  b = (i0 + 1 < inN) ? in[i0 + 1] : in[i0];   // endpoint: copy a
    int32_t v = a + (int32_t)((double)(b - a) * frac);
    out[k] = (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
  }
  return n;
}

uint32_t resampleToMonoCount(uint32_t frames, uint32_t channels,
                             uint32_t srcRate, uint32_t dstRate) {
  (void)channels;   // downmix keeps the frame count; only the rates change it
  return resampleOutCount(frames, srcRate, dstRate);
}

uint32_t resampleToMono16(const int16_t* in, uint32_t frames, uint32_t channels,
                          uint32_t srcRate, uint32_t dstRate, int16_t* out) {
  if (!in || !out || frames == 0 || srcRate == 0 || dstRate == 0) return 0;
  if (channels == 1)
    return resampleMono16(in, frames, srcRate, dstRate, out);
  if (channels != 2) return 0;                      // unsupported channel count

  if (srcRate == dstRate) {                         // already the right rate: downmix only
    for (uint32_t f = 0; f < frames; f++) {
      int32_t v = ((int32_t)in[2 * f] + (int32_t)in[2 * f + 1]) / 2;
      out[f] = (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
    }
    return frames;
  }

  const uint32_t n = resampleToMonoCount(frames, channels, srcRate, dstRate);
  const double step = (double)srcRate / (double)dstRate;
  for (uint32_t k = 0; k < n; k++) {
    const double pos = (double)k * step;
    const uint32_t i0 = (uint32_t)pos;
    const double   frac = pos - (double)i0;
    const uint32_t i1 = (i0 + 1 < frames) ? i0 + 1 : i0;   // endpoint: copy frame
    // Downmix each neighbouring frame to mono, then interpolate between them.
    const int32_t a = ((int32_t)in[2 * i0] + (int32_t)in[2 * i0 + 1]) / 2;
    const int32_t b = ((int32_t)in[2 * i1] + (int32_t)in[2 * i1 + 1]) / 2;
    int32_t v = a + (int32_t)((double)(b - a) * frac);
    out[k] = (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
  }
  return n;
}