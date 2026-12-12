#include "wav.h"
#include <cstring>

namespace {

uint32_t rdU32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint16_t rdU16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

void wrU32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);        p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)((v >> 24) & 0xFF);
}

void wrU16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}

bool isTag(const uint8_t* p, const char* tag) {
  return p[0] == (uint8_t)tag[0] && p[1] == (uint8_t)tag[1] &&
         p[2] == (uint8_t)tag[2] && p[3] == (uint8_t)tag[3];
}

}  // namespace

bool wavParse(const uint8_t* wav, uint32_t len, WavInfo& info) {
  if (!wav || len < 12) return false;
  if (!isTag(wav, "RIFF") || !isTag(wav + 8, "WAVE")) return false;

  info = WavInfo();
  bool haveFmt  = false;
  bool haveData = false;
  uint32_t pos  = 12;   // first chunk starts after RIFF header (12 bytes)

  while (pos + 8 <= len) {
    const uint8_t* id   = wav + pos;
    uint32_t       size = rdU32(wav + pos + 4);

    if (isTag(id, "fmt ")) {
      // A real fmt chunk is tiny (16 PCM / 18 PCM+cbSize / 40 extensible). An
      // unknown-length 0xFFFFFFFF or an oversized length is not usable - reject
      // rather than walking garbage (returning false is safe; the worker logs the
      // WAV header hex so a provider-specific layout is diagnosable).
      if (size == 0xFFFFFFFFu || pos + 8 + size > len) return false;  // bad/truncated fmt
      if (size < 16) return false;              // need at least the PCM fields
      uint16_t audioFormat = rdU16(wav + pos + 8);
      // Accept plain PCM (1) and WAVE_FORMAT_EXTENSIBLE (0xFFFE) whose SubFormat is
      // PCM. Groq's Orpheus TTS returns the extensible form, which old code (== 1
      // only) rejected -> "AI error (code 200)" even though the TTS HTTP call worked.
      if (audioFormat == 0xFFFE) {
        if (size < 40) return false;            // need the SubFormat GUID too
        const uint32_t sub = rdU32(wav + pos + 32); // GUID.Data1 @ fmt_data+24
        if (sub != 1) return false;             // extensible must still be PCM
      } else if (audioFormat != 1) {
        return false;                           // PCM only
      }
      info.channels      = rdU16(wav + pos + 10);
      info.sampleRate    = rdU32(wav + pos + 12);
      info.bitsPerSample = rdU16(wav + pos + 22);
      haveFmt = true;
      pos += 8 + size + (size & 1);             // chunks are word-aligned
    } else if (isTag(id, "data")) {
      info.dataOffset = pos + 8;
      if (info.dataOffset > len) return false;  // data lies beyond the buffer
      // Groq TTS stamps data/RIFF size as 0xFFFFFFFF ("unknown length"). Clamp to the
      // bytes actually present, and STOP here (data is the terminal chunk): advancing
      // by a 0xFFFFFFFF size would wrap the 32-bit `pos` and re-scan garbage.
      const uint32_t dAvail = len - info.dataOffset;
      info.dataSize = (size == 0xFFFFFFFFu || size > dAvail) ? dAvail : size;
      haveData = true;
      break;
    } else {
      // Skip JUNK/LIST/... but never let an unknown/oversized size wrap `pos` -
      // stop scanning instead of walking garbage.
      const uint64_t step = 8ull + size + (size & 1);
      if (size == 0xFFFFFFFFu || step > (len - pos)) break;
      pos += (uint32_t)step;
    }
  }
  return haveFmt && haveData;
}

void wavBuildHeader(uint8_t out[kWavHeaderSize], uint32_t sampleRate,
                    uint16_t channels, uint16_t bitsPerSample, uint32_t dataBytes) {
  std::memset(out, 0, kWavHeaderSize);
  std::memcpy(out, "RIFF", 4);
  wrU32(out + 4, 36 + dataBytes);
  std::memcpy(out + 8, "WAVE", 4);
  std::memcpy(out + 12, "fmt ", 4);
  wrU32(out + 16, 16);                                            // fmt size (PCM)
  wrU16(out + 20, 1);                                             // audio format = PCM
  wrU16(out + 22, channels);
  wrU32(out + 24, sampleRate);
  wrU32(out + 28, sampleRate * channels * bitsPerSample / 8);     // byte rate
  wrU16(out + 32, (uint16_t)((uint32_t)channels * bitsPerSample / 8));   // block align (unsigned: no int overflow)
  wrU16(out + 34, bitsPerSample);
  std::memcpy(out + 36, "data", 4);
  wrU32(out + 40, dataBytes);
}
