#include "api.h"
#include <cstring>
#include <cctype>
#include <cstdio>

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------

namespace {

// true when any byte in s breaks a multipart header or a JSON string framing.
bool hasFramingByte(const char* s) {
  if (!s) return false;
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c < 0x20 || c == '"' || c == '\\' || c == 0x7F) return true;
  }
  return false;
}

// Value of a JSON string already past the opening quote (json[i] == first char
// after '"'). Reads a possibly-escaped string into out. Returns the index just
// past the closing quote on success; SIZE_MAX when the value is longer than
// `cap` (out holds a NUL-terminated clip, *truncated = true); or 0 when the
// input ended before the closing quote (unterminated body - a hard failure).
size_t readJsonStringValueEx(const char* json, size_t len, size_t i,
                             char* out, size_t cap, bool& truncated) {
  size_t o = 0;
  bool inEsc = false;
  while (i < len) {
    if (o + 1 >= cap) {
      // Buffer full. If the value ends RIGHT HERE (this char is a non-escaped
      // closing quote), it is an EXACT fit - complete, NOT truncated. Only when
      // more value content follows do we clip and report JG_TRUNCATED (v1.8.1:
      // an exactly-fitting reply must not be logged as "clipped").
      if (!inEsc && json[i] == '"') {
        out[o] = '\0';
        return i + 1;                          // index just past the closing quote
      }
      out[o] = '\0';
      truncated = true;
      return SIZE_MAX;
    }
    char c = json[i++];
    if (inEsc) {
      switch (c) {
        case '"':  out[o++] = '"';  break;
        case '\\': out[o++] = '\\'; break;
        case 'n':  out[o++] = '\n'; break;
        case 't':  out[o++] = '\t'; break;
        case 'r':  out[o++] = '\r'; break;
        default:   out[o++] = c;    break;
      }
      inEsc = false;
    } else if (c == '\\') {
      inEsc = true;
    } else if (c == '"') {
      while (o > 0 && isspace((unsigned char)out[o - 1])) o--;  // trim trailing ws
      out[o] = '\0';
      return i;
    } else if ((unsigned char)c >= 0x20) {
      out[o++] = c;
    }
  }
  out[o] = '\0';  // callers may still look at `out`: never leave it without a NUL
  return 0;       // unterminated (input exhausted before the closing quote)
}

enum JsonGet { JG_NONE = 0, JG_OK = 1, JG_TRUNCATED = 2 };

// Locate the first `"key":` and copy its string value into out. JG_TRUNCATED
// means the value was longer than cap (out has a clip sized to fit).
JsonGet jsonGetString(const char* json, size_t len, const char* key,
                      char* out, size_t cap) {
  if (!json || !key || !out || cap == 0) return JG_NONE;
  size_t klen = strlen(key);
  if (klen == 0 || len == 0) return JG_NONE;

  size_t i = 0;
  while (i + klen + 2 <= len) {
    if (json[i] == '"' && memcmp(json + i + 1, key, klen) == 0 &&
        json[i + 1 + klen] == '"') {
      i += klen + 2;                              // past "key"
      while (i < len && isspace((unsigned char)json[i])) i++;
      if (i < len && json[i] == ':') i++;
      while (i < len && isspace((unsigned char)json[i])) i++;
      if (i < len && json[i] == '"') {
        i++;                                       // opening quote
        bool truncated = false;
        const size_t end = readJsonStringValueEx(json, len, i, out, cap, truncated);
        if (end == SIZE_MAX) return JG_TRUNCATED;  // value longer than cap (clip kept)
        if (end != 0) {
          char* s = out;
          while (*s && isspace((unsigned char)*s)) s++;   // trim leading ws too
          if (s != out) memmove(out, s, strlen(s) + 1);
          return JG_OK;
        }
      }
      return JG_NONE;  // key present but not a usable string value
    }
    i++;
  }
  return JG_NONE;
}

}  // namespace

// ---------------------------------------------------------------------------
// STT multipart
// ---------------------------------------------------------------------------

static const char kSttHeadFmt[] =
    "--%s\r\n"
    "Content-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\n"
    "Content-Type: audio/wav\r\n"
    "\r\n";
static const char kSttMidFmt[] =
    "\r\n--%s\r\n"
    "Content-Disposition: form-data; name=\"model\"\r\n"
    "\r\n";
static const char kSttTailFmt[] = "\r\n--%s--\r\n";

bool apiSttLayout(const char* boundary, uint32_t wavLen, const char* model,
                  ApiSttLayout& out) {
  if (!boundary || !model || boundary[0] == '\0' || hasFramingByte(boundary) ||
      hasFramingByte(model)) {
    return false;
  }
  const size_t bl = strlen(boundary);
  // Each fmt is "prefix-with-%s" + fixed remainder. Output length:
  //   strlen(prefix-with-%s) == prefixLen + 2, so output == prefixLen + bl
  //   where prefixLen == (strlen(fmt) - 2) for the 2-char "%s".
  out.headLen   = (uint32_t)(strlen(kSttHeadFmt) - 2 + bl);
  out.wavLen    = wavLen;
  out.midLen    = (uint32_t)(strlen(kSttMidFmt) - 2 + bl);
  out.modelLen  = (uint32_t)strlen(model);
  out.tailLen   = (uint32_t)(strlen(kSttTailFmt) - 2 + bl);
  out.totalLen  = out.headLen + out.wavLen + out.midLen + out.modelLen + out.tailLen;
  return true;
}

bool apiBuildStt(uint8_t* out, const ApiSttLayout& lay, const char* boundary,
                 const uint8_t* wav, const char* model) {
  if (!out || !boundary || !wav || !model) return false;
  char* b = (char*)out;

  int n = snprintf(b, lay.headLen + 1, kSttHeadFmt, boundary);
  if (n < 0 || (size_t)n != lay.headLen) return false;
  memcpy(b + lay.headLen, wav, lay.wavLen);                    // WAV bytes

  char* mid = b + lay.headLen + lay.wavLen;                    // model part
  n = snprintf(mid, lay.midLen + 1, kSttMidFmt, boundary);
  if (n < 0 || (size_t)n != lay.midLen) return false;
  memcpy(mid + lay.midLen, model, lay.modelLen);

  // Closing boundary part. Written BINARY-EXACT (tailLen bytes, copied) so no NUL
  // terminator ever lands past totalLen. The old version snprintf'd straight into
  // the body: snprintf's terminating NUL went to tail[tailLen] == out[totalLen], a
  // 1-byte heap overrun when the caller allocates exactly totalLen -> corrupted the
  // next PSRAM block's header -> free() looped forever -> whole-board freeze + PANIC
  // (v1.5.2: "heap integrity before body free: CORRUPT"). The head/mid snprintf NULs
  // are harmless: they sit inside the body at headLen / (headLen+wavLen+midLen) and
  // are overwritten by the following memcpy. The tail is the LAST part, nothing
  // follows it, so it must not carry a trailing NUL into the body.
  // (v1.42.1) Copied piece by piece: it used to go through a 64-byte temp, and a
  // boundary of 56+ chars read past that temp.
  char* tail = mid + lay.midLen + lay.modelLen;                // closing boundary
  const size_t bl = strlen(boundary);
  if (bl + 8 != lay.tailLen) return false;                     // 8 = the two 4-byte ends
  memcpy(tail, "\r\n--", 4);
  memcpy(tail + 4, boundary, bl);
  memcpy(tail + 4 + bl, "--\r\n", 4);
  return true;
}

// ---------------------------------------------------------------------------
// LLM + TTS JSON bodies
// ---------------------------------------------------------------------------

bool apiBuildChat(char* out, size_t cap, size_t& outLen,
                  const char* model, const char* system, const char* user) {
  if (!out || !model || !user) return false;
  char sysEsc[512] = "";
  char usrEsc[512] = "";
  if (apiJsonEscape(system ? system : "", sysEsc, sizeof(sysEsc)) >= sizeof(sysEsc) - 1) return false;
  if (apiJsonEscape(user, usrEsc, sizeof(usrEsc)) >= sizeof(usrEsc) - 1) return false;
  int n = snprintf(out, cap,
                   "{\"model\":\"%s\",\"messages\":["
                   "{\"role\":\"system\",\"content\":\"%s\"},"
                   "{\"role\":\"user\",\"content\":\"%s\"}],"
                   "\"temperature\":0.7}",
                   model, sysEsc, usrEsc);
  if (n < 0 || (size_t)n >= cap) return false;
  outLen = (size_t)n;
  return true;
}

bool apiBuildTts(char* out, size_t cap, size_t& outLen,
                 const char* model, const char* voice, const char* text) {
  if (!out || !model || !voice || !text) return false;
  // Built INCREMENTALLY (no fixed 1 KB intermediate escape buffer): the body
  // grows with the text, so the caller can synthesize long replies up to its
  // own buffer cap (ai_pipe.cpp builds the TTS body in PSRAM). The old fixed
  // txtEsc[1024] capped the spoken text at ~900 chars and returned -941 above.
  // (v1.40.0) NO sample_rate. Groq's Orpheus ignores it for the audio and only
  // RELABELS its native 24 kHz samples with whatever rate was asked for: with
  // "sample_rate":16000 the WAV header said 16 kHz over 24 kHz data, so the
  // board played every reply at 2/3 speed - the long-standing "deep, slow,
  // distorted" troy voice. Measured 2026-12-07: the same text came back as the
  // same 184312 data bytes with and without the field, headers 16000 vs 24000.
  // Without it the header is truthful (24 kHz) and audio_io resamples to 16 kHz.
  int n = snprintf(out, cap, "{\"model\":\"%s\",\"input\":\"", model);
  if (n < 0 || (size_t)n >= cap) return false;
  size_t o = (size_t)n;
  const size_t escCap = cap - o;
  const size_t escLen = apiJsonEscape(text, out + o, escCap);
  if (escLen >= escCap) return false;             // escaped text (or its NUL) didn't fit
  o += escLen;                                    // apiJsonEscape NUL-terminates inside
  n = snprintf(out + o, cap - o,
               "\",\"voice\":\"%s\",\"response_format\":\"wav\"}",
               voice);
  if (n < 0 || (size_t)n >= cap - o) return false;
  o += (size_t)n;
  outLen = o;
  return true;
}

// ---------------------------------------------------------------------------
// minimal JSON reader
// ---------------------------------------------------------------------------

bool apiJsonString(const char* json, size_t len, const char* key,
                   char* out, size_t cap) {
  return jsonGetString(json, len, key, out, cap) == JG_OK;
}

bool apiJsonStringSoft(const char* json, size_t len, const char* key,
                       char* out, size_t cap, bool* truncated) {
  const JsonGet g = jsonGetString(json, len, key, out, cap);
  if (truncated) *truncated = (g == JG_TRUNCATED);
  return g == JG_OK || g == JG_TRUNCATED;
}

// ---------------------------------------------------------------------------
// endpoint composition
// ---------------------------------------------------------------------------

bool apiEndpointUrl(const char* base, const char* path, char* out, size_t cap) {
  if (!base || !path || !out || cap == 0) return false;
  size_t bl = strlen(base);
  size_t pl = strlen(path);
  if (bl == 0 || pl == 0 || bl + pl + 2 >= cap) return false;  // + '/' + NUL
  memcpy(out, base, bl);
  size_t o = bl;
  bool baseSlash = (base[bl - 1] == '/');
  bool pathSlash = (path[0] == '/');
  size_t ps = 0;                          // index into `path` to start copying
  if (baseSlash && pathSlash) {
    ps = 1;                               // collapse the duplicate '/'
  } else if (!baseSlash && !pathSlash) {
    out[o++] = '/';
  }
  memcpy(out + o, path + ps, pl - ps);
  o += pl - ps;
  out[o] = '\0';
  return true;
}

// ---------------------------------------------------------------------------
// JSON escaping
// ---------------------------------------------------------------------------

size_t apiJsonEscape(const char* src, char* dst, size_t cap) {
  if (!src || !dst || cap == 0) return 0;
  size_t o = 0;
  for (const unsigned char* p = (const unsigned char*)src; *p && o + 1 < cap; p++) {
    unsigned char c = *p;
    switch (c) {
      case '"':  dst[o++] = '\\'; if (o < cap) dst[o++] = '"'; break;
      case '\\': dst[o++] = '\\'; if (o < cap) dst[o++] = '\\'; break;
      case '\n': dst[o++] = '\\'; if (o < cap) dst[o++] = 'n'; break;
      case '\r': dst[o++] = '\\'; if (o < cap) dst[o++] = 'r'; break;
      case '\t': dst[o++] = '\\'; if (o < cap) dst[o++] = 't'; break;
      default:
        if (c >= 0x20 && c != 0x7F) dst[o++] = (char)c;
        break;
    }
  }
  // Boundary contract (FOUNDATION §1.6): the caller's buffer is exactly `cap`
  // bytes. The NUL goes INSIDE it (at o < cap); when the escaped output exactly
  // filled the buffer (o == cap) the terminator is OMITTED and `cap` returned
  // ("did not fit") — writing buf[cap] would be a 1-byte overrun, the same
  // class of heap corruption fixed in v1.5.2/#1.6 (apiBuildStt). The old code
  // always wrote dst[o]='\0', overflowing by one byte when o == cap.
  if (o < cap) dst[o] = '\0';
  return o;
}

// ---------------------------------------------------------------------------
// native STT provider adapters (Azure / GCP) — see api.h for the wire format
// ---------------------------------------------------------------------------

bool apiAzureSttUrl(const char* region, const char* language, char* out, size_t cap) {
  if (!region || !region[0] || !out || cap == 0) return false;
  const char* lang = (language && language[0]) ? language : "en-US";
  int n = snprintf(out, cap,
                   "https://%s.stt.speech.microsoft.com/speech/recognition/"
                   "conversation/cognitiveservices/v1?language=%s&format=simple",
                   region, lang);
  if (n < 0 || (size_t)n >= cap) return false;
  return true;
}

bool apiGcpSttUrl(const char* key, char* out, size_t cap) {
  if (!key || !key[0] || !out || cap == 0) return false;
  int n = snprintf(out, cap, "https://speech.googleapis.com/v1/speech:recognize?key=%s", key);
  if (n < 0 || (size_t)n >= cap) return false;
  return true;
}

size_t apiBase64Encode(const uint8_t* src, size_t n, char* dst, size_t cap) {
  static const char kAlphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  if (!src || !dst || cap == 0) return 0;
  size_t need = ((n + 2) / 3) * 4;             // with '=' padding
  if (need + 1 > cap) return 0;                // need room for the NUL too
  size_t o = 0;
  size_t i = 0;
  while (i + 3 <= n) {
    uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | src[i + 2];
    dst[o++] = kAlphabet[(v >> 18) & 0x3F];
    dst[o++] = kAlphabet[(v >> 12) & 0x3F];
    dst[o++] = kAlphabet[(v >> 6) & 0x3F];
    dst[o++] = kAlphabet[v & 0x3F];
    i += 3;
  }
  const size_t rem = n - i;
  if (rem == 1) {
    uint32_t v = (uint32_t)src[i] << 16;
    dst[o++] = kAlphabet[(v >> 18) & 0x3F];
    dst[o++] = kAlphabet[(v >> 12) & 0x3F];
    dst[o++] = '=';
    dst[o++] = '=';
  } else if (rem == 2) {
    uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8);
    dst[o++] = kAlphabet[(v >> 18) & 0x3F];
    dst[o++] = kAlphabet[(v >> 12) & 0x3F];
    dst[o++] = kAlphabet[(v >> 6) & 0x3F];
    dst[o++] = '=';
  }
  dst[o] = '\0';
  return o;
}

bool apiBuildGcpStt(char* out, size_t cap, size_t& outLen,
                    int sampleRateHertz, const char* languageCode,
                    const char* b64pcm) {
  if (!out || !b64pcm || cap == 0) return false;
  const char* lang = (languageCode && languageCode[0]) ? languageCode : "en-US";
  const int sr = sampleRateHertz > 0 ? sampleRateHertz : 16000;

  // {"config":{"encoding":"LINEAR16","sampleRateHertz":<sr>,
  //   "languageCode":"<lang>"},"audio":{"content":"<b64>"}}
  char prefix[160];
  int pn = snprintf(prefix, sizeof(prefix),
                    "{\"config\":{\"encoding\":\"LINEAR16\","
                    "\"sampleRateHertz\":%d,\"languageCode\":\"%s\"},"
                    "\"audio\":{\"content\":\"",
                    sr, lang);
  if (pn < 0 || (size_t)pn >= sizeof(prefix)) return false;   // language code too long
  size_t plen = (size_t)pn;
  static const char kSuffix[] = "\"}}";
  const size_t slen = sizeof(kSuffix) - 1;
  size_t blen = strlen(b64pcm);
  size_t total = plen + blen + slen;
  if (total + 1 > cap) return false;           // + NUL

  memcpy(out, prefix, plen);
  memcpy(out + plen, b64pcm, blen);
  memcpy(out + plen + blen, kSuffix, slen);
  out[total] = '\0';
  outLen = total;
  return true;
}