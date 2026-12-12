// Host unit tests for src/wav.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../../src/wav.cpp"

static uint32_t le32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t le16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

void setUp(void) {}
void tearDown(void) {}

void test_build_header_canonical(void) {
  uint8_t h[kWavHeaderSize];
  wavBuildHeader(h, 16000, 1, 16, 96000);

  TEST_ASSERT_EQUAL_MEMORY("RIFF", h, 4);
  TEST_ASSERT_EQUAL_UINT32(36 + 96000, le32(h + 4));
  TEST_ASSERT_EQUAL_MEMORY("WAVE", h + 8, 4);
  TEST_ASSERT_EQUAL_MEMORY("fmt ", h + 12, 4);
  TEST_ASSERT_EQUAL_UINT32(16, le32(h + 16));          // fmt size (PCM)
  TEST_ASSERT_EQUAL_UINT16(1, le16(h + 20));           // audio format = PCM
  TEST_ASSERT_EQUAL_UINT16(1, le16(h + 22));           // channels = mono
  TEST_ASSERT_EQUAL_UINT32(16000, le32(h + 24));       // sample rate
  TEST_ASSERT_EQUAL_UINT32(32000, le32(h + 28));       // byte rate
  TEST_ASSERT_EQUAL_UINT16(2, le16(h + 32));           // block align
  TEST_ASSERT_EQUAL_UINT16(16, le16(h + 34));          // bits per sample
  TEST_ASSERT_EQUAL_MEMORY("data", h + 36, 4);
  TEST_ASSERT_EQUAL_UINT32(96000, le32(h + 40));       // data size
}

void test_parse_own_header(void) {
  uint8_t h[kWavHeaderSize];
  wavBuildHeader(h, 16000, 1, 16, 96000);

  WavInfo info;
  TEST_ASSERT_TRUE(wavParse(h, kWavHeaderSize + 96000, info));
  TEST_ASSERT_EQUAL_UINT32(16000, info.sampleRate);
  TEST_ASSERT_EQUAL_UINT16(1, info.channels);
  TEST_ASSERT_EQUAL_UINT16(16, info.bitsPerSample);
  TEST_ASSERT_EQUAL_UINT32(kWavHeaderSize, info.dataOffset);
  TEST_ASSERT_EQUAL_UINT32(96000, info.dataSize);
}

void test_parse_extra_chunks_before_data(void) {
  // Build a header with a JUNK chunk between fmt and data (like many TTS WAVs).
  // Sized so the declared 51200-byte data chunk really fits (no clamping).
  static uint8_t buf[51256];
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  // fmt fields: size=16, format=1, ch=1, rate=24000, byteRate, align, bits=16
  buf[16] = 16;                      // fmt chunk size
  buf[20] = 1;                       // PCM
  buf[22] = 1;                       // channels
  buf[24] = 0xC0; buf[25] = 0x5D;    // 24000 = 0x5DC0 (little-endian)
  buf[26] = 0x00; buf[27] = 0x00;
  buf[32] = 2;                       // block align
  buf[34] = 16;                      // bits per sample
  // JUNK chunk with a 4-byte payload
  std::memcpy(buf + 36, "JUNK", 4);
  buf[40] = 4;                       // JUNK chunk size
  std::memcpy(buf + 44, "ABCD", 4);  // JUNK payload
  // data chunk after the JUNK
  std::memcpy(buf + 48, "data", 4);
  buf[52] = 0x00; buf[53] = 0xC8;    // data size 0xC800 = 51200
  buf[54] = 0x01; buf[55] = 0x00;

  WavInfo info;
  TEST_ASSERT_TRUE(wavParse(buf, sizeof(buf), info));
  TEST_ASSERT_EQUAL_UINT32(24000, info.sampleRate);
  TEST_ASSERT_EQUAL_UINT16(1, info.channels);
  TEST_ASSERT_EQUAL_UINT16(16, info.bitsPerSample);
  TEST_ASSERT_EQUAL_UINT32(56, info.dataOffset);       // after JUNK
  TEST_ASSERT_EQUAL_UINT32(51200, info.dataSize);
}

void test_parse_clamps_data_size_to_buffer(void) {
  uint8_t h[kWavHeaderSize];
  wavBuildHeader(h, 16000, 1, 16, 96000);

  WavInfo info;
  // Only 100 bytes of data actually present; parse clamps dataSize to 100.
  TEST_ASSERT_TRUE(wavParse(h, kWavHeaderSize + 100, info));
  TEST_ASSERT_EQUAL_UINT32(100, info.dataSize);
}

void test_parse_rejects_garbage(void) {
  WavInfo info;
  TEST_ASSERT_FALSE(wavParse(NULL, 0, info));           // null
  const uint8_t tiny[4] = { 'R', 'I', 'F', 'F' };
  TEST_ASSERT_FALSE(wavParse(tiny, 4, info));           // too short
  uint8_t noWave[16];
  std::memset(noWave, 0, sizeof(noWave));
  std::memcpy(noWave, "RIFF", 4);
  TEST_ASSERT_FALSE(wavParse(noWave, sizeof(noWave), info));   // no "WAVE"
}

void test_parse_rejects_non_pcm(void) {
  // fmt with audio format = 6 (ALAW): not PCM -> rejected.
  uint8_t buf[48];
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  buf[20] = 6;                       // ALAW
  buf[22] = 1;
  std::memcpy(buf + 36, "data", 4);

  WavInfo info;
  TEST_ASSERT_FALSE(wavParse(buf, sizeof(buf), info));
}

// Groq's Orpheus TTS returns a data-chunk size of 0xFFFFFFFF ("unknown length").
void test_parse_unknown_length_data(void) {
  static uint8_t buf[44 + 300];
  std::memset(buf, 0, sizeof(buf));
  wavBuildHeader(buf, 16000, 1, 16, 96000);
  // Stamp the data size as unknown; only 300 bytes are actually present.
  buf[40] = 0xFF; buf[41] = 0xFF; buf[42] = 0xFF; buf[43] = 0xFF;   // 0xFFFFFFFF

  WavInfo info;
  TEST_ASSERT_TRUE(wavParse(buf, sizeof(buf), info));
  TEST_ASSERT_EQUAL_UINT32(44, info.dataOffset);      // canonical header
  TEST_ASSERT_EQUAL_UINT32(300, info.dataSize);       // clamped, no 0xFFFFFFFF wrap
}

// Groq Orpheus may also encode them as WAVE_FORMAT_EXTENSIBLE (0xFFFE) with a PCM
// SubFormat GUID. Old code (audioFormat == 1 only) rejected these -> no audio.
void test_parse_wave_format_extensible(void) {
  static uint8_t buf[68];
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  // fmt chunk size 40 (extensible)
  buf[16] = 40;
  uint16_t fe = 0xFFFE;              // WAVE_FORMAT_EXTENSIBLE
  buf[20] = (uint8_t)(fe & 0xFF); buf[21] = (uint8_t)(fe >> 8);
  buf[22] = 1;                       // mono
  buf[24] = 0x80; buf[25] = 0x3E;    // 16000 Hz = 0x3E80
  buf[26] = 0;    buf[27] = 0;
  buf[30] = 0;                       // byteRate (unused here)
  buf[32] = 2;                       // block align (fmt_data+12)
  buf[34] = 16;                      // bits per sample (fmt_data+14)
  buf[36] = 22;                      // cbSize (extensible) (fmt_data+16)
  // SubFormat GUID.Data1 = 1 (PCM) at fmt_data+24 == buf+20+24 == buf+44
  buf[44] = 1;
  // data chunk after fmt (fmt chunk 8+40 = 48 bytes from chunk start at 12)
  std::memcpy(buf + 60, "data", 4);
  buf[64] = 8;                       // data size 8

  WavInfo info;
  TEST_ASSERT_TRUE(wavParse(buf, sizeof(buf), info));   // must NOT reject extensible
  TEST_ASSERT_EQUAL_UINT32(16000, info.sampleRate);
  TEST_ASSERT_EQUAL_UINT16(1, info.channels);
  TEST_ASSERT_EQUAL_UINT16(16, info.bitsPerSample);
}

void test_parse_rejects_extensible_non_pcm(void) {
  static uint8_t buf[68];
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  buf[16] = 40;
  uint16_t fe = 0xFFFE;
  buf[20] = (uint8_t)(fe & 0xFF); buf[21] = (uint8_t)(fe >> 8);
  buf[22] = 1;
  buf[32] = 2;                       // block align
  buf[34] = 16;                      // bits
  buf[36] = 22;                      // cbSize
  buf[44] = 3;                       // SubFormat = float, not PCM -> reject
  std::memcpy(buf + 60, "data", 4);
  buf[64] = 8;

  WavInfo info;
  TEST_ASSERT_FALSE(wavParse(buf, sizeof(buf), info));
}

// A non-fmt, non-data chunk (JUNK) with an unknown-length 0xFFFFFFFF size must NOT
// wrap the scan cursor and walk garbage: it stops scanning (safe) and reports no data.
void test_parse_junk_unknown_length_safe(void) {
  static uint8_t buf[120];
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  buf[16] = 16;                        // fmt chunk size (PCM)
  buf[20] = 1;                         // PCM
  buf[22] = 1;                         // channels
  buf[24] = 0x80; buf[25] = 0x3E;      // 16000 Hz
  buf[32] = 2;                         // block align
  buf[34] = 16;                        // bits
  // fmt chunk is 12+8+16 = 36 bytes; next chunk header at buf[36].
  std::memcpy(buf + 36, "JUNK", 4);
  buf[40] = 0xFF; buf[41] = 0xFF; buf[42] = 0xFF; buf[43] = 0xFF;   // 0xFFFFFFFF
  std::memcpy(buf + 44, "data", 4);
  buf[48] = 4;                                                       // data size 4
  WavInfo info;
  // Cannot safely know where data starts -> must not wrap or crash; returns false.
  TEST_ASSERT_FALSE(wavParse(buf, sizeof(buf), info));
}

// A JUNK chunk whose declared size overruns the buffer must also stop (no wrap).
void test_parse_junk_oversized_safe(void) {
  static uint8_t buf[52];
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  buf[16] = 16;
  buf[20] = 1; buf[22] = 1;
  buf[24] = 0x80; buf[25] = 0x3E;
  buf[32] = 2; buf[34] = 16;
  // fmt = 36 bytes; JUNK at 36 whose size overruns the 52-byte buffer (not 0xFF..FF).
  std::memcpy(buf + 36, "JUNK", 4);
  buf[40] = 0xFF; buf[41] = 0xFF; buf[42] = 0xFF; buf[43] = 0xFE;   // huge but not -1
  WavInfo info;
  TEST_ASSERT_FALSE(wavParse(buf, sizeof(buf), info));
}

// The EXACT shape of a real Groq Orpheus TTS reply (captured live 2026-12-05):
// RIFF size = 0xFFFFFFFF, canonical 16-byte PCM fmt (mono 16-bit @ 16 kHz), a
// LIST/INFO chunk (FFmpeg "Lavf" encoder) BEFORE data, and a data chunk with
// size 0xFFFFFFFF. The parser must walk the LIST chunk and clamp data to the
// bytes actually present.
void test_parse_real_groq_orpheus_shape(void) {
  static uint8_t buf[64 + 2000];           // fmt + LIST(26) + data region
  std::memset(buf, 0, sizeof(buf));
  std::memcpy(buf, "RIFF", 4);
  for (int i = 4; i < 8; i++) buf[i] = 0xFF;       // RIFF size = unknown
  std::memcpy(buf + 8, "WAVE", 4);
  std::memcpy(buf + 12, "fmt ", 4);
  buf[16] = 16;                            // fmt size (PCM)
  buf[20] = 1;                             // PCM
  buf[22] = 1;                             // mono
  buf[24] = 0x80; buf[25] = 0x3E;          // 16000 Hz
  buf[28] = 0x00; buf[29] = 0x7D;          // byteRate 32000
  buf[32] = 2;                             // block align
  buf[34] = 16;                            // bits
  std::memcpy(buf + 36, "LIST", 4);        // LIST chunk before data
  buf[40] = 26;                            // LIST payload size (like the real reply)
  std::memcpy(buf + 44, "INFO", 4);
  std::memcpy(buf + 48, "ISFT", 4);        // "ISFT" encoder tag
  buf[52] = 13;                            // its size
  std::memcpy(buf + 56, "Lavf61.7", 8);    // FFmpeg version string
  // LIST chunk = 8 header + 26 = 34 bytes -> data chunk at 36 + 34 = 70.
  std::memcpy(buf + 70, "data", 4);
  for (int i = 74; i < 78; i++) buf[i] = 0xFF;   // data size = unknown
  for (int i = 78; i < 78 + 1600; i++) buf[i] = (uint8_t)(i & 0xFF);

  WavInfo info;
  TEST_ASSERT_TRUE(wavParse(buf, sizeof(buf), info));
  TEST_ASSERT_EQUAL_UINT32(16000, info.sampleRate);
  TEST_ASSERT_EQUAL_UINT16(1, info.channels);
  TEST_ASSERT_EQUAL_UINT16(16, info.bitsPerSample);
  TEST_ASSERT_EQUAL_UINT32(78, info.dataOffset);   // after the LIST chunk
  TEST_ASSERT_EQUAL_UINT32(sizeof(buf) - 78, info.dataSize);  // clamped from 0xFFFFFFFF
}

// Canary (ROADMAP-hardening B3): exactly kWavHeaderSize bytes, at the value extremes.
void test_canary_build_header(void) {
  const uint32_t sizes[] = { 0, 96000, 0xFFFFFFFFu };
  for (uint32_t s : sizes) {
    CanaryBuf b(kWavHeaderSize);
    wavBuildHeader(b.bytes(), 0xFFFFFFFFu, 0xFFFF, 0xFFFF, s);
    TEST_ASSERT_TRUE(b.intact());
    TEST_ASSERT_EQUAL_UINT32(s, le32(b.bytes() + 40));
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_build_header_canonical);
  RUN_TEST(test_parse_own_header);
  RUN_TEST(test_parse_extra_chunks_before_data);
  RUN_TEST(test_parse_clamps_data_size_to_buffer);
  RUN_TEST(test_parse_rejects_garbage);
  RUN_TEST(test_parse_rejects_non_pcm);
  RUN_TEST(test_parse_unknown_length_data);
  RUN_TEST(test_parse_wave_format_extensible);
  RUN_TEST(test_parse_rejects_extensible_non_pcm);
  RUN_TEST(test_parse_junk_unknown_length_safe);
  RUN_TEST(test_parse_junk_oversized_safe);
  RUN_TEST(test_parse_real_groq_orpheus_shape);
  RUN_TEST(test_canary_build_header);
  return UNITY_END();
}
