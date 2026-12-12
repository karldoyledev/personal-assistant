#include "face_preset.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>

// =====================================================================
// face_preset.cpp — pure settings + minimal JSON (de)serialization.
// No Arduino / LVGL / dynamic allocation. Host-testable under `pio test`.
// =====================================================================

namespace FacePreset {

namespace {

// ------------------------------------------------------------------
// Tiny JSON writer — appends into a fixed buffer, never overflows.
// ------------------------------------------------------------------

static int jwPut(char* buf, size_t size, size_t& used, const char* s) {
  size_t n = strlen(s);
  if (used + n + 1 > size) return -1;
  memcpy(buf + used, s, n);
  used += n;
  return (int)n;
}

static int jwPutc(char* buf, size_t size, size_t& used, char c) {
  if (used + 1 >= size) return -1;
  buf[used++] = c;
  return 1;
}

static int jwNum(char* buf, size_t size, size_t& used, double v) {
  char tmp[32];
  int n = snprintf(tmp, sizeof(tmp), "%g", v);
  if (n < 0) return -1;
  if ((size_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
  return jwPut(buf, size, used, tmp);
}

// Escape a C string into JSON (without surrounding quotes).
static int jwStr(char* buf, size_t size, size_t& used, const char* s) {
  if (used + 1 >= size) return -1;
  buf[used++] = '"';
  for (const char* p = s; *p; ++p) {
    char c = *p;
    if (used + 6 >= size) return -1;
    switch (c) {
      case '"':  buf[used++]='\\'; buf[used++]='"';  break;
      case '\\': buf[used++]='\\'; buf[used++]='\\'; break;
      case '\b': buf[used++]='\\'; buf[used++]='b';  break;
      case '\f': buf[used++]='\\'; buf[used++]='f';  break;
      case '\n': buf[used++]='\\'; buf[used++]='n';  break;
      case '\r': buf[used++]='\\'; buf[used++]='r';  break;
      case '\t': buf[used++]='\\'; buf[used++]='t';  break;
      default:
        if ((unsigned char)c < 0x20) {
          int n = snprintf(buf + used, size - used, "\\u%04x", (unsigned)c);
          if (n < 0 || (size_t)n >= size - used) return -1;
          used += (size_t)n;
        } else {
          buf[used++] = c;
        }
        break;
    }
  }
  if (used + 1 >= size) return -1;
  buf[used++] = '"';
  return 0;
}

}  // namespace

// =====================================================================
// Built-in defaults (shipped v1.27.1 kawaii look)
// =====================================================================

const Settings kDefaultSettings = {
  "kawaii",
  // (v1.38.0) kawaii redesign after docs/face_and_mouth.png: tall mint ovals
  // set wide on deep navy, one thick round-capped smile low on the face.
  166, 221, 211,  // eyeR, eyeG, eyeB — mint (#A6DDD3)
  0.10f,          // softRim — crisp flat edge
  0,              // eyeStyle
  0.70f,          // archPeak
  0.42f,          // archThick
  24,             // irisR — eye half-width; calm ky = 24*160% = 38 (48x77 oval) (v1.39.0)
  8, 0, 12, 6, 0, // browLift, browSlant, browCurve, browThick, browEnable (off; ANGRY forces on)
  166, 221, 211,  // mouthR, mouthG, mouthB — same mint as the eyes
  255, 138, 160,  // blushR, blushG, blushB
  0,              // blushOpa  — v1.29.0: no blush in the default kawaii look
  20,             // blushSize
  -10,            // blushDx
  42,             // blushDy
  3500u,          // happyHoldMs
  600u,           // surpriseMs
  20000u,         // sleepyIdleMs (v1.41.0: was 60 s)
  2800u,          // blinkPeriodMs
  180u,           // blinkClosedMs
  // mouths: y = offset from FACE_CY (120). (v1.39.0) the face is pulled into
  // a compact centred square: the calm smile sits just under the eyes
  // (tips y=152, bottom y=166) instead of ~80% down the screen.
  60, 14, 32,          // calm   (stroke chord, depth, top) — small "U"
  66, 22, 30,          // happy  (stroke chord, depth, top) — deeper delighted "U"
  20, 20, 36, 99,      // surprised (bar w,h,y,r) — round "o"
  28, 9, 40, 99,       // alert  (bar w,h,y,r) — small parted pill
  26, 8, 42, 99,       // think  (bar w,h,y,r) — pressed pill
  34, 9, 36, 99, 26,   // talk   (bar w,hBase,y,r,hAmp) — pill opens with the voice
  22, 6, 42, 99,       // sleepy (bar w,h,y,r) — tiny relaxed pill
  50, 12, 38,          // sad    (stroke chord, depth, top) — shallow frown
  12,                  // breathSmileScale
  36,                  // talkAmpScale
  27, 37, 89,          // bgR, bgG, bgB — deep navy (#1B2559)
  116,                 // eyeSep — centres x=102 / x=218 (v1.39.0: closer together)
  100,                 // eyeCy  — eyes y=62..138, face centred on the screen
  8,                   // mouthThick
};

// =====================================================================
// JSON writer
// =====================================================================

int facePresetToJson(const Settings& s, char* buf, size_t size) {
  if (!buf || size == 0) return -1;
  size_t used = 0;
  auto puts = [&](const char* t) -> int { return jwPut(buf, size, used, t); };
  auto pnum = [&](double v) -> int { return jwNum(buf, size, used, v); };
  auto pstr = [&](const char* t) -> int { return jwStr(buf, size, used, t); };

  if (puts("{") < 0) return -1;
  if (puts("\"name\":") < 0) return -1;
  if (pstr(s.name) < 0) return -1;

  if (puts(",\"eye\":[") < 0) return -1;
  if (pnum((double)s.eyeR) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.eyeG) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.eyeB) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"softRim\":") < 0) return -1;
  if (pnum(s.softRim) < 0) return -1;
  if (puts(",\"eyeStyle\":") < 0) return -1;
  if (pnum((double)s.eyeStyle) < 0) return -1;
  if (puts(",\"archPeak\":") < 0) return -1;
  if (pnum(s.archPeak) < 0) return -1;
  if (puts(",\"archThick\":") < 0) return -1;
  if (pnum(s.archThick) < 0) return -1;
  if (puts(",\"irisR\":") < 0) return -1;
  if (pnum((double)s.irisR) < 0) return -1;

  if (puts(",\"brow\":[") < 0) return -1;
  if (pnum((double)s.browLift) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.browSlant) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.browCurve) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.browThick) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum(s.browEnable ? 1.0 : 0.0) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"mouth\":[") < 0) return -1;
  if (pnum((double)s.mouthR) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.mouthG) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.mouthB) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"blush\":[") < 0) return -1;
  if (pnum((double)s.blushR) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.blushG) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.blushB) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.blushOpa) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.blushSize) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.blushDx) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.blushDy) < 0) return -1;
  if (puts("]") < 0) return -1;

  // (v1.38.0) background + layout
  if (puts(",\"bg\":[") < 0) return -1;
  if (pnum((double)s.bgR) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.bgG) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.bgB) < 0) return -1;
  if (puts("],\"layout\":[") < 0) return -1;
  if (pnum((double)s.eyeSep) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.eyeCy) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.mouthThick) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"timing\":{") < 0) return -1;
  if (puts("\"happyHoldMs\":") < 0) return -1;
  if (pnum((double)s.happyHoldMs) < 0) return -1;
  if (puts(",\"surpriseMs\":") < 0) return -1;
  if (pnum((double)s.surpriseMs) < 0) return -1;
  if (puts(",\"sleepyIdleMs\":") < 0) return -1;
  if (pnum((double)s.sleepyIdleMs) < 0) return -1;
  if (puts(",\"blinkPeriodMs\":") < 0) return -1;
  if (pnum((double)s.blinkPeriodMs) < 0) return -1;
  if (puts(",\"blinkClosedMs\":") < 0) return -1;
  if (pnum((double)s.blinkClosedMs) < 0) return -1;
  if (puts("}") < 0) return -1;

  if (puts(",\"mouths\":{") < 0) return -1;
  if (puts("\"calm\":[") < 0) return -1;
  if (pnum((double)s.calmW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.calmH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.calmY) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"happy\":[") < 0) return -1;
  if (pnum((double)s.happyW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.happyH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.happyY) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"surprised\":[") < 0) return -1;
  if (pnum((double)s.surpW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.surpH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.surpY) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.surpR) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"alert\":[") < 0) return -1;
  if (pnum((double)s.alertW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.alertH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.alertY) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.alertR) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"think\":[") < 0) return -1;
  if (pnum((double)s.thinkW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.thinkH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.thinkY) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.thinkR) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"talk\":[") < 0) return -1;
  if (pnum((double)s.talkW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.talkHBase) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.talkY) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.talkR) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.talkHAmp) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"sleepy\":[") < 0) return -1;
  if (pnum((double)s.sleepyW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.sleepyH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.sleepyY) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.sleepyR) < 0) return -1;
  if (puts("]") < 0) return -1;

  if (puts(",\"sad\":[") < 0) return -1;
  if (pnum((double)s.sadW) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.sadH) < 0) return -1;
  if (puts(",") < 0) return -1;
  if (pnum((double)s.sadY) < 0) return -1;
  if (puts("]") < 0) return -1;
  if (puts("}") < 0) return -1;

  if (puts(",\"breathSmileScale\":") < 0) return -1;
  if (pnum((double)s.breathSmileScale) < 0) return -1;
  if (puts(",\"talkAmpScale\":") < 0) return -1;
  if (pnum((double)s.talkAmpScale) < 0) return -1;

  if (puts("}") < 0) return -1;
  if (used >= size) return -1;
  buf[used] = '\0';
  return (int)(used + 1);
}


// =====================================================================
// JSON reader
// =====================================================================

struct JCursor {
  const char* p;
  const char* end;
};

static bool jEof(const JCursor& j)  { return j.p >= j.end; }
static char jPeek(const JCursor& j) { return jEof(j) ? '\0' : *j.p; }
static void jNext(JCursor& j)       { if (!jEof(j)) ++j.p; }
static bool jMatch(JCursor& j, char c) {
  if (jPeek(j) == c) { jNext(j); return true; }
  return false;
}

static void jSkipWs(JCursor& j) {
  while (!jEof(j) && (*j.p == ' ' || *j.p == '\t' || *j.p == '\n' || *j.p == '\r')) jNext(j);
}

static bool jExpect(JCursor& j, char c) {
  jSkipWs(j);
  return jMatch(j, c);
}

static bool jParseString(JCursor& j, char* out, size_t outSize) {
  jSkipWs(j);
  if (!jMatch(j, '"')) return false;
  size_t used = 0;
  while (!jEof(j)) {
    char c = *j.p;
    jNext(j);
    if (c == '"') break;
    if (c == '\\') {
      if (jEof(j)) return false;
      char e = *j.p; jNext(j);
      switch (e) {
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case '/': c = '/'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case 'n': c = '\n'; break;
        case 'r': c = '\r'; break;
        case 't': c = '\t'; break;
        case 'u': {
          for (int i = 0; i < 4 && !jEof(j); ++i) jNext(j);
          c = '?';
          break;
        }
        default: c = e; break;
      }
    }
    if (used + 1 >= outSize) return false;
    out[used++] = c;
  }
  out[used] = '\0';
  return true;
}

static bool jParseNumber(JCursor& j, double& out) {
  jSkipWs(j);
  const char* start = j.p;
  if (jPeek(j) == '-' || jPeek(j) == '+') jNext(j);
  bool hasDigit = false;
  while (!jEof(j) && *j.p >= '0' && *j.p <= '9') { jNext(j); hasDigit = true; }
  if (jPeek(j) == '.') { jNext(j); while (!jEof(j) && *j.p >= '0' && *j.p <= '9') { jNext(j); hasDigit = true; } }
  if (jPeek(j) == 'e' || jPeek(j) == 'E') {
    jNext(j);
    if (jPeek(j) == '-' || jPeek(j) == '+') jNext(j);
    while (!jEof(j) && *j.p >= '0' && *j.p <= '9') { jNext(j); hasDigit = true; }
  }
  if (!hasDigit) return false;
  size_t len = (size_t)(j.p - start);
  if (len >= 64) len = 63;
  char tmp[64];
  memcpy(tmp, start, len);
  tmp[len] = '\0';
  out = strtod(tmp, nullptr);
  return true;
}

static bool jParseLiteral(JCursor& j, const char* lit) {
  jSkipWs(j);
  size_t n = strlen(lit);
  if ((size_t)(j.end - j.p) < n) return false;
  if (memcmp(j.p, lit, n) != 0) return false;
  j.p += n;
  return true;
}

static bool jSkipValue(JCursor& j) {
  jSkipWs(j);
  char c = jPeek(j);
  if (c == '"') {
    jNext(j);
    while (!jEof(j)) {
      char ch = *j.p; jNext(j);
      if (ch == '"') return true;
      if (ch == '\\') { if (!jEof(j)) jNext(j); }
    }
    return false;
  }
  if (c == '{') {
    int depth = 1; jNext(j);
    while (!jEof(j) && depth > 0) {
      char ch = *j.p;
      if (ch == '"') { jNext(j); while (!jEof(j) && *j.p != '"') { if (*j.p == '\\') jNext(j); jNext(j); } if (!jEof(j)) jNext(j); }
      else if (ch == '{') depth++;
      else if (ch == '}') depth--;
      else if (ch == '[') depth++;
      else if (ch == ']') depth--;
      jNext(j);
    }
    return depth == 0;
  }
  if (c == '[') {
    int depth = 1; jNext(j);
    while (!jEof(j) && depth > 0) {
      char ch = *j.p;
      if (ch == '"') { jNext(j); while (!jEof(j) && *j.p != '"') { if (*j.p == '\\') jNext(j); jNext(j); } if (!jEof(j)) jNext(j); }
      else if (ch == '[') depth++;
      else if (ch == ']') depth--;
      else if (ch == '{') depth++;
      else if (ch == '}') depth--;
      jNext(j);
    }
    return depth == 0;
  }
  if (jParseLiteral(j, "true")) return true;
  if (jParseLiteral(j, "false")) return true;
  if (jParseLiteral(j, "null")) return true;
  double dummy;
  return jParseNumber(j, dummy);
}

static bool jParseIntArray(JCursor& j, int* out, int maxCount, int& count) {
  jSkipWs(j);
  if (!jMatch(j, '[')) return false;
  count = 0;
  jSkipWs(j);
  if (jMatch(j, ']')) return true;
  while (!jEof(j)) {
    double v;
    if (!jParseNumber(j, v)) return false;
    if (count < maxCount) out[count] = (int)v;
    ++count;
    jSkipWs(j);
    if (jMatch(j, ']')) return true;
    if (!jMatch(j, ',')) return false;
    jSkipWs(j);
  }
  return false;
}

static bool jParseTiming(JCursor& j, FacePreset::Settings& s) {
  jSkipWs(j);
  if (!jMatch(j, '{')) return false;
  while (!jEof(j)) {
    jSkipWs(j);
    if (jPeek(j) == '}') { jNext(j); return true; }
    char key[64];
    if (!jParseString(j, key, sizeof(key))) return false;
    jSkipWs(j);
    if (!jExpect(j, ':')) return false;
    double v;
    if (!jParseNumber(j, v)) { jSkipValue(j); }
    else {
      if (strcmp(key, "happyHoldMs") == 0)     s.happyHoldMs = (uint32_t)v;
      else if (strcmp(key, "surpriseMs") == 0) s.surpriseMs = (uint32_t)v;
      else if (strcmp(key, "sleepyIdleMs") == 0) s.sleepyIdleMs = (uint32_t)v;
      else if (strcmp(key, "blinkPeriodMs") == 0) s.blinkPeriodMs = (uint32_t)v;
      else if (strcmp(key, "blinkClosedMs") == 0) s.blinkClosedMs = (uint32_t)v;
    }
    jSkipWs(j);
    if (jPeek(j) == ',') { jNext(j); continue; }
    if (jPeek(j) == '}') { jNext(j); return true; }
    return false;
  }
  return false;
}

static bool jParseMouth(JCursor& j, int& w, int& h, int& y, int& r, int& extra) {
  int vals[5];
  int n = 0;
  if (!jParseIntArray(j, vals, 5, n)) return false;
  if (n < 3) return false;
  w = vals[0]; h = vals[1]; y = vals[2];
  r = (n >= 4) ? vals[3] : 0;
  extra = (n >= 5) ? vals[4] : 0;
  return true;
}

static bool jParseMouths(JCursor& j, FacePreset::Settings& s) {
  jSkipWs(j);
  if (!jMatch(j, '{')) return false;
  while (!jEof(j)) {
    jSkipWs(j);
    if (jPeek(j) == '}') { jNext(j); return true; }
    char key[64];
    if (!jParseString(j, key, sizeof(key))) return false;
    jSkipWs(j);
    if (!jExpect(j, ':')) return false;

    int w = 0, h = 0, y = 0, r = 0, extra = 0;
    if (!jParseMouth(j, w, h, y, r, extra)) { jSkipValue(j); }
    else {
      if (strcmp(key, "calm") == 0) { s.calmW = w; s.calmH = h; s.calmY = y; }
      else if (strcmp(key, "happy") == 0) { s.happyW = w; s.happyH = h; s.happyY = y; }
      else if (strcmp(key, "surprised") == 0) { s.surpW = w; s.surpH = h; s.surpY = y; s.surpR = r; }
      else if (strcmp(key, "alert") == 0) { s.alertW = w; s.alertH = h; s.alertY = y; s.alertR = r; }
      else if (strcmp(key, "think") == 0) { s.thinkW = w; s.thinkH = h; s.thinkY = y; s.thinkR = r; }
      else if (strcmp(key, "talk") == 0) { s.talkW = w; s.talkHBase = h; s.talkY = y; s.talkR = r; s.talkHAmp = extra; }
      else if (strcmp(key, "sleepy") == 0) { s.sleepyW = w; s.sleepyH = h; s.sleepyY = y; s.sleepyR = r; }
      else if (strcmp(key, "sad") == 0) { s.sadW = w; s.sadH = h; s.sadY = y; }
    }
    jSkipWs(j);
    if (jPeek(j) == ',') { jNext(j); continue; }
    if (jPeek(j) == '}') { jNext(j); return true; }
    return false;
  }
  return false;
}
// Shared parser: every field missing from `json` keeps its value from `base`.
static int parseOver(const char* json, const Settings& base, Settings& s,
                     char* name_out, size_t name_size) {
  if (!json) return -1;
  JCursor j{json, json + strlen(json)};

  jSkipWs(j);
  if (!jExpect(j, '{')) return -1;

  Settings tmp = base;   // fall back to `base` for any missing field
  char name[32];
  strncpy(name, base.name, sizeof(name) - 1);
  name[sizeof(name) - 1] = '\0';
  bool hasName = false;

  jSkipWs(j);
  if (jPeek(j) == '}') { jNext(j); }  // empty object -> all defaults
  else {
    bool foundClose = false;
    while (!jEof(j)) {
      jSkipWs(j);
      if (jPeek(j) == '}') { jNext(j); foundClose = true; break; }

      char key[64];
      if (!jParseString(j, key, sizeof(key))) { printf("DEBUG: parse key failed at %s\n", j.p); return -1; }
      jSkipWs(j);
      if (!jExpect(j, ':')) { printf("DEBUG: expected colon at %s\n", j.p); return -1; }

      if (strcmp(key, "name") == 0) {
        char tmpName[64];
        if (!jParseString(j, tmpName, sizeof(tmpName))) return -1;
        strncpy(tmp.name, tmpName, sizeof(tmp.name) - 1);
        tmp.name[sizeof(tmp.name) - 1] = '\0';
        strncpy(name, tmpName, sizeof(name) - 1);
        name[sizeof(name) - 1] = '\0';
        hasName = true;
      }
      else if (strcmp(key, "eye") == 0) {
        int vals[3]; int n = 0;
        if (!jParseIntArray(j, vals, 3, n) || n < 3) return -1;
        tmp.eyeR = (uint8_t)vals[0];
        tmp.eyeG = (uint8_t)vals[1];
        tmp.eyeB = (uint8_t)vals[2];
      }
      else if (strcmp(key, "softRim") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.softRim = (float)v;
      }
      else if (strcmp(key, "eyeStyle") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.eyeStyle = (int)v;
      }
      else if (strcmp(key, "archPeak") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.archPeak = (float)v;
      }
      else if (strcmp(key, "archThick") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.archThick = (float)v;
      }
      else if (strcmp(key, "irisR") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.irisR = (int)v;
      }
      else if (strcmp(key, "brow") == 0) {
        int vals[5]; int n = 0;
        if (!jParseIntArray(j, vals, 5, n) || n < 4) return -1;
        tmp.browLift = vals[0];
        tmp.browSlant = vals[1];
        tmp.browCurve = vals[2];
        tmp.browThick = vals[3];
        tmp.browEnable = (n >= 5) ? (vals[4] != 0) : true;
      }
      else if (strcmp(key, "mouth") == 0) {
        int vals[3]; int n = 0;
        if (!jParseIntArray(j, vals, 3, n) || n < 3) return -1;
        tmp.mouthR = (uint8_t)vals[0];
        tmp.mouthG = (uint8_t)vals[1];
        tmp.mouthB = (uint8_t)vals[2];
      }
      else if (strcmp(key, "blush") == 0) {
        int vals[7]; int n = 0;
        if (!jParseIntArray(j, vals, 7, n) || n < 5) return -1;
        tmp.blushR = (uint8_t)vals[0];
        tmp.blushG = (uint8_t)vals[1];
        tmp.blushB = (uint8_t)vals[2];
        tmp.blushOpa = (uint8_t)vals[3];
        tmp.blushSize = vals[4];
        if (n >= 6) tmp.blushDx = vals[5];
        if (n >= 7) tmp.blushDy = vals[6];
      }
      else if (strcmp(key, "bg") == 0) {               // (v1.38.0)
        int vals[3]; int n = 0;
        if (!jParseIntArray(j, vals, 3, n) || n < 3) return -1;
        tmp.bgR = (uint8_t)vals[0];
        tmp.bgG = (uint8_t)vals[1];
        tmp.bgB = (uint8_t)vals[2];
      }
      else if (strcmp(key, "layout") == 0) {           // (v1.38.0) [eyeSep, eyeCy, mouthThick]
        int vals[3]; int n = 0;
        if (!jParseIntArray(j, vals, 3, n) || n < 1) return -1;
        tmp.eyeSep = vals[0];
        if (n >= 2) tmp.eyeCy = vals[1];
        if (n >= 3) tmp.mouthThick = vals[2];
      }
      else if (strcmp(key, "timing") == 0) {
        if (!jParseTiming(j, tmp)) return -1;
      }
      else if (strcmp(key, "mouths") == 0) {
        if (!jParseMouths(j, tmp)) return -1;
      }
      else if (strcmp(key, "breathSmileScale") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.breathSmileScale = (int)v;
      }
      else if (strcmp(key, "talkAmpScale") == 0) {
        double v; if (!jParseNumber(j, v)) return -1; tmp.talkAmpScale = (int)v;
      }
      else {
        if (!jSkipValue(j)) return -1;
      }

      jSkipWs(j);
      if (jPeek(j) == ',') { jNext(j); continue; }
      if (jPeek(j) == '}') { jNext(j); foundClose = true; break; }
      return -1;
    }
    if (!foundClose) return -1;
  }

  s = tmp;
  if (name_out && name_size > 0) {
    strncpy(name_out, hasName ? name : base.name, name_size - 1);
    name_out[name_size - 1] = '\0';
  }
  return 0;
}

int facePresetFromJson(const char* json, Settings& s, char* name_out,
                       size_t name_size) {
  return parseOver(json, kDefaultSettings, s, name_out, name_size);
}

int facePresetMergeJson(const char* json, const Settings& base, Settings& s) {
  return parseOver(json, base, s, nullptr, 0);
}

bool facePresetRoundTripOk(const Settings& s) {
  char buf[1024];
  if (facePresetToJson(s, buf, sizeof(buf)) < 0) return false;
  Settings s2 = kDefaultSettings;
  char name[32];
  if (facePresetFromJson(buf, s2, name, sizeof(name)) != 0) return false;
  return
    strcmp(s.name, s2.name) == 0 &&
    s.eyeR == s2.eyeR && s.eyeG == s2.eyeG && s.eyeB == s2.eyeB &&
    s.softRim == s2.softRim &&
    s.eyeStyle == s2.eyeStyle &&
    s.archPeak == s2.archPeak &&
    s.archThick == s2.archThick &&
    s.irisR == s2.irisR &&
    s.browLift == s2.browLift && s.browSlant == s2.browSlant &&
    s.browCurve == s2.browCurve && s.browThick == s2.browThick &&
    s.browEnable == s2.browEnable &&
    s.mouthR == s2.mouthR && s.mouthG == s2.mouthG && s.mouthB == s2.mouthB &&
    s.blushR == s2.blushR && s.blushG == s2.blushG && s.blushB == s2.blushB &&
    s.blushOpa == s2.blushOpa &&
    s.blushSize == s2.blushSize &&
    s.blushDx == s2.blushDx &&
    s.blushDy == s2.blushDy &&
    s.happyHoldMs == s2.happyHoldMs &&
    s.surpriseMs == s2.surpriseMs &&
    s.sleepyIdleMs == s2.sleepyIdleMs &&
    s.blinkPeriodMs == s2.blinkPeriodMs &&
    s.blinkClosedMs == s2.blinkClosedMs &&
    s.calmW == s2.calmW && s.calmH == s2.calmH && s.calmY == s2.calmY &&
    s.happyW == s2.happyW && s.happyH == s2.happyH && s.happyY == s2.happyY &&
    s.surpW == s2.surpW && s.surpH == s2.surpH && s.surpY == s2.surpY && s.surpR == s2.surpR &&
    s.alertW == s2.alertW && s.alertH == s2.alertH && s.alertY == s2.alertY && s.alertR == s2.alertR &&
    s.thinkW == s2.thinkW && s.thinkH == s2.thinkH && s.thinkY == s2.thinkY && s.thinkR == s2.thinkR &&
    s.talkW == s2.talkW && s.talkHBase == s2.talkHBase && s.talkY == s2.talkY && s.talkR == s2.talkR && s.talkHAmp == s2.talkHAmp &&
    s.sleepyW == s2.sleepyW && s.sleepyH == s2.sleepyH && s.sleepyY == s2.sleepyY && s.sleepyR == s2.sleepyR &&
    s.sadW == s2.sadW && s.sadH == s2.sadH && s.sadY == s2.sadY &&
    s.breathSmileScale == s2.breathSmileScale &&
    s.talkAmpScale == s2.talkAmpScale &&
    s.bgR == s2.bgR && s.bgG == s2.bgG && s.bgB == s2.bgB &&
    s.eyeSep == s2.eyeSep && s.eyeCy == s2.eyeCy && s.mouthThick == s2.mouthThick;
}

}  // namespace FacePreset


