#pragma once
#include <cstdint>

// WAV (RIFF/WAVE PCM) header helpers — pure, Arduino-free, host-testable.
// S2 builds the recorded 16 kHz mono WAV header here; S6 parses the WAV the
// TTS API returns (which may contain extra chunks like LIST/JUNK) with the
// same parser.

constexpr uint32_t kWavHeaderSize = 44;   // canonical PCM header size

struct WavInfo {
  uint32_t sampleRate;     // Hz (e.g. 16000)
  uint16_t channels;       // 1 = mono, 2 = stereo
  uint16_t bitsPerSample;  // e.g. 16
  uint32_t dataOffset;     // byte offset of the first PCM sample
  uint32_t dataSize;       // bytes of PCM
};

// Parse a RIFF/WAVE buffer. Returns false when the buffer is not a parseable
// PCM WAV (missing RIFF/WAVE/fmt/data, unsupported audio format, truncated).
// The data chunk is located by walking chunks, so extra chunks (LIST, JUNK,
// ...) before "data" are handled.
bool wavParse(const uint8_t* wav, uint32_t len, WavInfo& info);

// Build a canonical 44-byte little-endian PCM WAV header into out.
void wavBuildHeader(uint8_t out[kWavHeaderSize], uint32_t sampleRate,
                    uint16_t channels, uint16_t bitsPerSample, uint32_t dataBytes);
