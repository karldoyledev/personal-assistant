#include "audio_io.h"
#include <Arduino.h>
#include <ESP_I2S.h>
#include "driver/i2c.h"                  // legacy IDF I2C driver used by es8311
#include "esp_heap_caps.h"               // heap_caps_malloc / MALLOC_CAP_SPIRAM
#include "es8311.h"
#include "audio_level.h"                 // LevelAccum / LevelStats
#include "resample.h"                    // mono-16 resampler (TTS WAV rate normalization)
#include "silence.h"                     // TTS reply padding trim (leading/trailing dead air)
#include "wavstats.h"                    // TTS anomaly tripwire (per-reply stats line)
#include <cstring>
#include <cstdio>
#include <cmath>

// Hardware audio glue (extracted from main.cpp 2026-11-29). Owns the I2S stream,
// the capture buffer and the playable-WAV buffer; logs through the callback set
// with audioSetLog() so entries land in the same serial + on-board ring.

// --- board pins (FNK0104AB, L5/L6) ---
#define PIN_AP_ENABLE 1
#define PIN_I2S_MCK   4
#define PIN_I2S_BCK   5
#define PIN_I2S_DIN   6     // microphone data
#define PIN_I2S_DOUT  8     // speaker data
#define PIN_I2S_WS    7
#define PIN_I2C_SDA   16
#define PIN_I2C_SCL   15
#define I2C_SPEED     400000UL

#define SAMPLE_RATE      16000   // 16 kHz mono, 16-bit (L6 pattern)
#define MAX_RECORD_SEC   15      // hard cap for push-to-talk recording
#define MIN_RECORD_BYTES 3200    // ~100 ms of 16k mono; shorter = discarded
#define CAPTURE_INIT     16384   // initial PSRAM capture buffer size
#define PUMP_CHUNK       2048    // bytes per record/play pump (~64 ms @16k)
#define VU_WINDOW_MS     1000    // `vu` command sampling window

// TTS reply padding trim (v1.11.1). Verified live 2026-12-05: the primary
// provider (Groq Orpheus) pads every reply with ~0.7 s leading + ~0.5 s
// trailing near-silence (measured noise floor <= 36 out of 32767; a real
// speech onset is >= 500). Threshold 120 (~ -48 dBFS) is a wide, safe margin
// in both directions, so it cuts only true dead air - never a soft onset.
#define TTS_TRIM_THRESH   120
#define TTS_TRIM_MIN_MS   50      // don't trim a lead-in gap shorter than this
#define TTS_TRIM_KEEP_MS  100     // all-silence clips keep at least this much
#define TTS_TRIM_TAIL_MS  60      // preserve this much after the last speech

// ESP_I2S TX DMA ring: 6 descriptors x 240 frames, 16-bit mono = 2 B/frame.
// When audioPlayPump() has handed the whole WAV to the DMA, up to this much
// audio is still physically playing (~90 ms @16 kHz). audioPlayStop() waits
// this out before freeing the WAV so a cancelled playback is never freed while
// the DMA is still reading it.
#define I2S_TX_RING_BYTES 2880

static I2SClass sI2S;
static bool        sOK       = false;
static uint8_t*    sWav      = nullptr;    // finalized WAV (capture or AI-TTS), PSRAM
static uint32_t    sWavLen   = 0;
static WavInfo     sInfo     = {};
static uint8_t*    sCapture  = nullptr;    // growable raw-PCM capture buffer, PSRAM
static uint32_t    sCapCap   = 0;
static uint32_t    sCapLen   = 0;
static uint32_t    sPlayPos  = 0;          // playback cursor into sInfo.data
static uint32_t    sPlayT0   = 0;          // playback wall-clock start (ms)
static uint32_t    sPlayMs   = 0;          // expected audio duration (ms)
static uint32_t    sShortWr  = 0;          // I2S writes that returned short this clip
static bool        sShortLog = false;      // logged the first short write already
static uint32_t    sVuUntil  = 0;         // VU window end (0 = off)
static LevelAccum  sVuAcc;
static AudioLogFn  sLog      = nullptr;

static const uint32_t kMaxRecordBytes = (uint32_t)MAX_RECORD_SEC * SAMPLE_RATE * 2;

static void aLog(const char* tag, const char* msg) { if (sLog) sLog(tag, msg); }

void audioSetLog(AudioLogFn fn) { sLog = fn; }

// ROADMAP-hardening A3 / FOUNDATION §1.6: surface heap corruption the moment a
// large PSRAM buffer changes hands instead of at the next free()'s heap walk
// (the v1.5.2 whole-board freeze was exactly such a silent scribble that only
// blew up at free()). Runs a full integrity walk + logs; cheap at these
// infrequent swap/stop/start points.
static void checkHeapIntegrity(const char* where) {
  const bool ok = heap_caps_check_integrity_all(true);
  char m[64];
  snprintf(m, sizeof(m), "heap integrity after %s: %s", where, ok ? "OK" : "CORRUPT");
  aLog("AUDIO", m);
}

bool audioReady() { return sOK; }

bool audioInit(void) {
  pinMode(PIN_AP_ENABLE, OUTPUT);
  digitalWrite(PIN_AP_ENABLE, LOW);   // amp enable

  // es8311 driver uses the *legacy* IDF I2C API on I2C_NUM_0 - install it
  // directly (Wire.begin() would install the new driver -> conflict/abort).
  i2c_config_t conf;
  conf.mode = I2C_MODE_MASTER;
  conf.sda_io_num = PIN_I2C_SDA;
  conf.scl_io_num = PIN_I2C_SCL;
  conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
  conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
  conf.clk_flags = 0;
  conf.master.clk_speed = I2C_SPEED;
  i2c_param_config(I2C_NUM_0, &conf);
  i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0);

  sI2S.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN, PIN_I2S_MCK);
  if (!sI2S.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                  I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    aLog("AUDIO", "I2S begin FAILED");
    return false;
  }
  if (es8311_codec_init() != ESP_OK) {
    aLog("AUDIO", "ES8311 codec init FAILED");
    return false;
  }
  // Boost the mic: the driver's codec_init enables the analog mic but leaves
  // the +24 dB gain stage off (commented in Freenove's copy) - the onboard
  // MEMS mic needs it or levels sit near zero (L6 fix).
  es8311_handle_t mic = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
  if (mic) {
    es8311_microphone_config(mic, false);        // analog mic + PGA
    es8311_microphone_gain_set(mic, ES8311_MIC_GAIN_24DB);
    es8311_voice_volume_set(mic, 90, NULL);
    es8311_delete(mic);
    aLog("AUDIO", "mic gain = +24 dB, output volume = 90");
  }
  aLog("AUDIO", "ES8311 + I2S ready (16 kHz mono, mic DIN6, speaker DOUT8)");
  sOK = true;
  return true;
}

// (v1.14.0) Live codec output volume (the `volume` serial command). The codec
// register write needs an ES8311 handle; create/use/drop it here (same cheap
// pattern as the mic-gain step in audioInit — es8311_create is a tiny calloc,
// the I2C driver is already installed). Safe before/after sOK.
void audioSetVolume(int vol) {
  if (vol < 0) vol = 0;
  if (vol > 100) vol = 100;
  es8311_handle_t h = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
  if (h) {
    es8311_voice_volume_set(h, vol, NULL);
    es8311_delete(h);
  }
  char m[48];
  snprintf(m, sizeof(m), "output volume = %d", vol);
  aLog("AUDIO", m);
}

// ---------------------------------------------------------------------------
// capture: growable PSRAM buffer, streaming read while the caller says we are
// listening (machine state stays in main.cpp).
// ---------------------------------------------------------------------------

// Grow the capture buffer to hold `need` bytes. Returns true when the capacity
// is guaranteed (already enough, or the grow succeeded). On allocation failure
// the old buffer is KEPT untouched and false is returned so the caller must
// NOT write; a partial capture is better than a heap overrun past sCapCap
// (FOUNDATION §1.6 - the caller's buffer size is sCapCap, not kMaxRecordBytes).
static bool ensureCaptureCapacity(uint32_t need) {
  if (need <= sCapCap) return true;
  uint32_t newCap = sCapCap ? sCapCap : CAPTURE_INIT;
  while (newCap < need) newCap <<= 1;
  if (newCap > kMaxRecordBytes) newCap = kMaxRecordBytes;
  uint8_t* nb = (uint8_t*)heap_caps_malloc(newCap, MALLOC_CAP_SPIRAM);
  if (!nb) nb = (uint8_t*)malloc(newCap);       // fallback: internal heap
  if (!nb) { aLog("AUDIO", "capture alloc failed"); return false; }
  if (sCapture) { memcpy(nb, sCapture, sCapLen); free(sCapture); }
  sCapture = nb;
  sCapCap  = newCap;
  return true;
}

void audioCaptureStart(void) {
  if (sWav) { free(sWav); sWav = nullptr; sWavLen = 0; sInfo = WavInfo(); }  // drop old
  if (sCapture) free(sCapture);
  sCapture = nullptr;
  sCapCap = 0;
  sCapLen = 0;
  (void)ensureCaptureCapacity(CAPTURE_INIT);
  checkHeapIntegrity("capture start");
}

bool audioCapturePump(bool listening) {
  if (!listening || !sCapture) return false;
  if (sCapLen >= kMaxRecordBytes) return true;
  static uint8_t chunk[PUMP_CHUNK];
  size_t want = sizeof(chunk);
  if (kMaxRecordBytes - sCapLen < want) want = kMaxRecordBytes - sCapLen;
  size_t got = sI2S.readBytes((char*)chunk, want);
  if (got == 0) return false;                    // timeout guard; retry next tick
  // Only copy when the buffer actually grew to fit sCapLen+got; if the alloc
  // failed, skip the write (memcpy past the last good sCapCap would overflow).
  if (!ensureCaptureCapacity(sCapLen + (uint32_t)got)) return false;
  memcpy(sCapture + sCapLen, chunk, got); sCapLen += (uint32_t)got;
  return sCapLen >= kMaxRecordBytes;
}

// Finalize the raw capture into a WAV (44-byte header + PCM) in PSRAM. Frees any
// previous WAV (e.g. a stale AI-TTS take) so the new recording owns the buffer.
void audioCaptureStop(void) {
  if (!sCapture) return;
  if (sCapLen >= MIN_RECORD_BYTES) {
    const uint32_t total = kWavHeaderSize + sCapLen;
    uint8_t* w = (uint8_t*)heap_caps_malloc(total, MALLOC_CAP_SPIRAM);
    if (!w) w = (uint8_t*)malloc(total);
    if (w) {
      wavBuildHeader(w, SAMPLE_RATE, 1, 16, sCapLen);
      memcpy(w + kWavHeaderSize, sCapture, sCapLen);
      if (sWav) { free(sWav); sWav = nullptr; }
      sWav = w;
      sWavLen = total;
      wavParse(sWav, sWavLen, sInfo);
    } else {
      aLog("AUDIO", "WAV alloc failed");
    }
  } else {
    aLog("AUDIO", "capture too short - discarded");
  }
  free(sCapture);
  sCapture = nullptr;
  sCapCap = 0;
  sCapLen = 0;
}

const uint8_t* audioWav()        { return sWav; }
uint32_t       audioWavLen()     { return sWavLen; }
const WavInfo& audioWavInfo()    { return sInfo; }

// AI-TTS reply -> playable WAV. TAKES OWNERSHIP of `data` (the worker's reply
// buffer); the module frees it on the next capture/stop, like the old g_wav.
void audioSetWav(const uint8_t* data, uint32_t len) {
  if (sWav) { free(sWav); sWav = nullptr; }
  sWav = const_cast<uint8_t*>(data);
  sWavLen = len;
  sInfo = WavInfo();
  if (sWav) wavParse(sWav, sWavLen, sInfo);

  // Normalize to the board's FIXED 16 kHz mono I2S rate before playback. The
  // TTS request asks the provider for 16 kHz (apiBuildTts sends
  // sample_rate:16000) but a provider may ignore it / return a different native
  // rate (Groq/OpenAI default 24 kHz, Gemini 24 kHz, OpenRouter per-model).
  // Playing a 24 kHz WAV on the fixed 16 kHz I2S would be 1.5x slow and
  // wrong-pitched — the "assistant sound is slow / not correct" symptom. If the
  // WAV isn't already mono 16-bit at 16 kHz, downmix (if stereo) + resample so
  // speed/pitch are correct regardless of what the server actually sent.
  // (src/resample.h). We ALWAYS log the parsed format so a wrong-rate/odd-shape
  // reply is diagnosable instead of just sounding broken.
  if (sWav && sInfo.sampleRate != 0) {
    const uint32_t srcRate  = sInfo.sampleRate;
    const uint16_t ch       = sInfo.channels;
    const uint16_t bits     = sInfo.bitsPerSample;
    // Number of interleaved frames in the PCM data (16-bit => 2 bytes/sample).
    const uint32_t srcFrames = (ch && bits) ? sInfo.dataSize / ((bits / 8) * ch) : 0;
    if ((ch == 1 || ch == 2) && bits == 16 && srcFrames > 0) {
      if (ch == 1 && srcRate == SAMPLE_RATE) {
        char m[72];
        snprintf(m, sizeof(m), "TTS WAV: %lu Hz mono, 16-bit (already board rate)",
                 (unsigned long)srcRate);
        aLog("AUDIO", m);
      } else {
        // Need downmix (stereo->mono) and/or resample -> normalized mono 16-bit.
        const uint32_t outSamples =
          resampleToMonoCount(srcFrames, ch, srcRate, SAMPLE_RATE);
        const uint32_t newLen = kWavHeaderSize + outSamples * 2;
        uint8_t* nb = (uint8_t*)heap_caps_malloc(newLen, MALLOC_CAP_SPIRAM);
        if (!nb) nb = (uint8_t*)malloc(newLen);       // fallback: internal heap
        if (nb) {
          wavBuildHeader(nb, SAMPLE_RATE, 1, 16, outSamples * 2);
          resampleToMono16((const int16_t*)(sWav + sInfo.dataOffset), srcFrames,
                           ch, srcRate, SAMPLE_RATE,
                           (int16_t*)(nb + kWavHeaderSize));
          free(sWav);                                 // drop the original (we own it)
          sWav = nb;
          sWavLen = newLen;
          sInfo = WavInfo();
          wavParse(sWav, sWavLen, sInfo);
          char m[88];
          snprintf(m, sizeof(m),
                   "TTS WAV normalized %lu Hz x%u ch (%u bit) -> 16 kHz mono (%u B)",
                   (unsigned long)srcRate, (unsigned)ch, (unsigned)bits,
                   (unsigned)newLen);
          aLog("AUDIO", m);
        } else {
          aLog("AUDIO", "resample alloc failed - playing at native rate");
        }
      }
    } else {
      // Not PCM 16-bit mono/stereo: can't normalize; log so the wrong-speed
      // cause is diagnosable instead of just sounding broken.
      char m[64];
      snprintf(m, sizeof(m), "TTS WAV unsupported format (%u ch, %u bit, %lu Hz)",
               (unsigned)ch, (unsigned)bits, (unsigned long)srcRate);
      aLog("AUDIO", m);
    }
  }

  // (v1.11.1) Trim the provider's dead padding. The WAV is 16 kHz mono 16-bit
  // here (native, or normalized above), so this is zero-copy: move the parse
  // window (dataOffset/dataSize) past the leading silence and drop the trailing
  // silence. This is NOT a sample-rate fix - the reply already plays at the
  // correct speed - it removes the ~0.7 s dead gap before every reply (Groq
  // Orpheus) that reads as "the assistant sounds slow".
  if (sWav && sInfo.sampleRate == SAMPLE_RATE && sInfo.channels == 1 &&
      sInfo.bitsPerSample == 16 && sInfo.dataSize > 0) {
    const int16_t* pcm = (const int16_t*)(sWav + sInfo.dataOffset);
    const uint32_t n = sInfo.dataSize / 2;
    const uint32_t skip = silenceLeadingSkip(pcm, n, SAMPLE_RATE, TTS_TRIM_THRESH,
                                             TTS_TRIM_MIN_MS, TTS_TRIM_KEEP_MS);
    const uint32_t rest = n - skip;
    const uint32_t keep = silenceTrailingKeep(pcm + skip, rest, SAMPLE_RATE,
                                              TTS_TRIM_THRESH, TTS_TRIM_TAIL_MS);
    const uint32_t leadMs = skip * 1000 / SAMPLE_RATE;
    const uint32_t tailMs = (rest - keep) * 1000 / SAMPLE_RATE;
    if (leadMs > 0 || tailMs > 0) {
      sInfo.dataOffset += skip * 2;
      sInfo.dataSize = keep * 2;
      char m[96];
      snprintf(m, sizeof(m), "TTS WAV trimmed %u ms lead / %u ms trail silence",
               (unsigned)leadMs, (unsigned)tailMs);
      aLog("AUDIO", m);
    }
  }
  // (v1.11.2) TTS anomaly tripwire. Every AI reply now logs a per-turn stats
  // line computed on the FINAL playable window (post-normalize + post-trim),
  // i.e. exactly what the ear hears: `[AUDIO] TTS stats: <ms> ms, peak <x.x>
  // dBFS, <p>% near-full, <q>% quiet`. Verified live 2026-12-05 against a PC
  // reproduction of the same provider call: the board's numbers matched the
  // host analysis sample-for-sample (raw 5279.8 ms / lead 510 ms / speech
  // 4.53 s / peak -3.6 dBFS, 0% near-full) — the "slow and distorted"
  // complaints were the provider's render, not the board. A future report is
  // now checkable from the log instead of by ear.
  if (sWav && sInfo.sampleRate == SAMPLE_RATE && sInfo.channels == 1 &&
      sInfo.bitsPerSample == 16 && sInfo.dataSize > 0) {
    const int16_t* pcm = (const int16_t*)(sWav + sInfo.dataOffset);
    const uint32_t n = sInfo.dataSize / 2;
    WavStats st;
    wavStats16(pcm, n, SAMPLE_RATE, st);
    const double dbFs = (st.peakAbs > 0)
      ? 20.0 * std::log10((double)st.peakAbs / 32768.0) : -100.0;
    char m[128];
    snprintf(m, sizeof(m),
             "TTS stats: %lu ms, peak %.1f dBFS, %.2f%% near-full, %.1f%% quiet",
             (unsigned long)st.ms, dbFs,
             100.0 * (double)st.nearFull / (double)(st.n ? st.n : 1),
             100.0 * (double)st.quiet / (double)(st.n ? st.n : 1));
    aLog("AUDIO", m);
    // Clipping signature: >= 5% of the window within 0.5 dB of full scale.
    if (st.n >= 100 && st.nearFull * 100 >= st.n * 5)
      aLog("AUDIO", "WARNING: TTS clip may be clipping (>=5% near full scale)");
    // Dead-air signature: > 60% of a >= 1 s window is near-silence.
    if (st.ms >= 1000 && st.quiet * 100 >= st.n * 60)
      aLog("AUDIO", "WARNING: TTS reply is mostly silence (provider failure?)");
    // Absurdly short playable speech after trim (< 50 ms).
    if (st.n > 0 && st.n < SAMPLE_RATE / 20)
      aLog("AUDIO", "WARNING: TTS reply suspiciously short after trim");
  }
  sPlayPos = 0;
  checkHeapIntegrity("TTS wav swap");
}

// ---------------------------------------------------------------------------
// playback: stream the WAV to I2S in small chunks so LVGL, the button and the
// serial console keep working during SPEAK.
// ---------------------------------------------------------------------------

// How long the I2S TX DMA ring holds (ms) at the WAV's byte rate — the tail of
// audio still physically playing after the last write().
static uint32_t playDrainMs(void) {
  const uint64_t bytesPerSec = (uint64_t)sInfo.sampleRate * sInfo.channels *
                               (sInfo.bitsPerSample / 8);
  if (bytesPerSec == 0) return 100;
  return (uint32_t)((uint64_t)I2S_TX_RING_BYTES * 1000 / bytesPerSec) + 1;
}

// One-line pacing report at the end of playback: expected audio duration vs
// wall-clock. wall >> ms + short I2S writes = the DMA is being starved (the
// only thing that can stretch a 16 kHz clip beyond its real duration).
static void reportPlaybackDone(void) {
  if (sPlayT0 == 0) return;
  const uint32_t wall = millis() - sPlayT0;
  char m[96];
  if (sShortWr)
    snprintf(m, sizeof(m),
             "playback done: %lu ms audio in %lu ms wall (%lu short I2S writes)",
             (unsigned long)sPlayMs, (unsigned long)wall, (unsigned long)sShortWr);
  else
    snprintf(m, sizeof(m), "playback done: %lu ms audio in %lu ms wall",
             (unsigned long)sPlayMs, (unsigned long)wall);
  aLog("AUDIO", m);
  sPlayT0 = 0;
}

// Prepare playback; returns the expected duration in ms (0 = nothing playable).
// The SPEAK state itself is decided by the machine (S5), not here.
uint32_t audioPlayStart(void) {
  if (!sWav || sInfo.dataSize == 0) return 0;
  sPlayPos = 0;
  sShortWr = 0;
  sShortLog = false;
  sPlayT0 = millis();
  uint64_t bytesPerSec = (uint64_t)sInfo.sampleRate * sInfo.channels *
                         (sInfo.bitsPerSample / 8);
  sPlayMs = bytesPerSec
    ? (uint32_t)((uint64_t)sInfo.dataSize * 1000 / bytesPerSec) : 0;
  return sPlayMs;
}

bool audioPlayPump(void) {
  if (!sWav) return false;
  const uint32_t avail = sInfo.dataSize - sPlayPos;
  if (avail == 0) {                       // already drained
    reportPlaybackDone();
    return true;
  }
  const size_t chunk = (avail < PUMP_CHUNK) ? avail : PUMP_CHUNK;
  size_t written = sI2S.write(sWav + sInfo.dataOffset + sPlayPos, chunk);
  if (written < chunk) {                  // I2S write timeout/error: starved DMA
    sShortWr++;
    if (!sShortLog) {
      sShortLog = true;
      aLog("AUDIO", "playback: I2S write returned short (DMA starved?)");
    }
  }
  sPlayPos += (uint32_t)written;
  if (sPlayPos >= sInfo.dataSize) {
    reportPlaybackDone();
    return true;
  }
  return false;
}

// (v1.15.0, Avatar) Live playback amplitude 0..100 for the face mouth. Samples
// a short mono-16 PCM window straddling the current cursor and returns its peak
// as a percent of full-scale — so the mouth opens/closed with the *speech energy*
// the ear is about to hear, not just with wall-clock progress. 0 when nothing is
// playing or the WAV isn't a metered shape (the Trim/normalize path guarantees
// 16 kHz mono 16-bit, so this is the normal case during AI playback).
int audioPlayAmpPct(void) {
  if (!sWav || sInfo.dataSize == 0 || sPlayT0 == 0 || sPlayPos >= sInfo.dataSize)
    return 0;                                     // nothing playing / already drained
  if (sInfo.bitsPerSample != 16 || sInfo.channels != 1)
    return 0;                                     // only the mono-16 path is metered
  const int16_t* pcm = (const int16_t*)(sWav + sInfo.dataOffset);
  const uint32_t n   = sInfo.dataSize / 2;        // mono 16-bit frames
  if (n == 0) return 0;

  // A short window (~25 ms @ 16 kHz) around the cursor; clamp to buffer bounds.
  const uint32_t kWin = 800;                      // frames (~50 ms)
  const uint32_t c    = (sPlayPos / 2) + (kWin / 4);   // a little ahead of the DMA
  const uint32_t i0   = (c > kWin) ? c - kWin / 4 : 0;
  uint32_t       i1   = c + kWin - kWin / 4;
  if (i1 > n) i1 = n;
  if (i1 <= i0) return 0;

  int32_t peak = 0;
  for (uint32_t i = i0; i < i1; ++i) {
    int32_t v = pcm[i];
    if (v < 0) v = -v;
    if (v > peak) peak = v;
  }
  int pct = (int)((peak * 100) / 32767);
  return (pct > 100) ? 100 : (pct < 0 ? 0 : pct);
}

void audioPlayStop(void) {          // cancel path: free the recording
  // If a playback was mid-flight, up to a full I2S TX DMA ring (~90 ms) of it
  // is still physically playing from sWav. Wait for it to drain BEFORE the
  // free below so the DMA never reads a freed PSRAM buffer (v1.11.1). The
  // normal end-of-clip path is fine: sPlayT0 is cleared when the pump drains,
  // and the ring tail plays out during the idle gap before any free.
  if (sPlayT0) delay(playDrainMs());
  if (sWav) { free(sWav); sWav = nullptr; }
  sWavLen = 0;
  sInfo = WavInfo();
  sPlayPos = 0;
  sPlayT0 = 0;
  sPlayMs = 0;
  checkHeapIntegrity("playback stop");
}

// ---------------------------------------------------------------------------
// VU meter: `vu` command (+ loop pump). Samples raw 16-bit mono for 1 s.
// ---------------------------------------------------------------------------

void audioVuArm(void) {
  sVuAcc.reset();
  sVuUntil = millis() + VU_WINDOW_MS;
}

void audioVuStop(void) {
  if (sVuUntil != 0) { sVuUntil = 0; sVuAcc.reset(); }
}

void audioVuPump(void) {
  if (sVuUntil == 0) return;
  if (millis() >= sVuUntil) {
    sVuUntil = 0;
    LevelStats st = sVuAcc.stats();
    char msg[64];
    snprintf(msg, sizeof(msg), "vu: %u samples, peak %ld, rms %.0f, avg %.0f",
             (unsigned)st.n, (long)st.peak, st.rms, st.avg);
    aLog("AUDIO", msg);
    return;
  }
  static uint8_t vubuf[512];
  size_t got = sI2S.readBytes((char*)vubuf, sizeof(vubuf));
  if (got == 0) { sVuUntil = 0; return; }   // timeout guard
  for (size_t i = 0; i + 1 < got; i += 2) {
    int16_t s = (int16_t)((uint16_t)vubuf[i] | ((uint16_t)vubuf[i + 1] << 8));
    sVuAcc.add(s);
  }
}
