#include "dechunk.h"

// Pure HTTP/1.1 chunked-transfer decoder (see dechunk.h for the contract; the
// framing rules were lifted 1:1 from net_http.cpp readReply's chunked branch,
// which is the code that fixed the Groq/Grok-TTS "AI error (code 200)"
// truncation bug in v1.5.2).

namespace {

inline int hexVal(uint8_t c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// A chunk-size line ended ("\n" after digits, or after a ';' extension).
// size==0 is the terminating chunk -> DE_OK; otherwise enter the data phase.
DechunkResult sizeLineEnd(Dechunker& d) {
  d.sizeDigits = 0;
  if (d.sizeVal == 0u) { d.ended = 1; return DE_OK; }
  d.dataLeft = d.sizeVal;
  d.expect = 1;                       // read the chunk's data next
  return DE_NEED_MORE;
}

}  // namespace

void dechunkInit(Dechunker& d, uint8_t* out, size_t cap) {
  d.out  = out;
  d.cap  = cap;
  d.len  = 0;
  d.expect = 0;                       // start on a chunk-size line
  d.dataLeft = 0;
  d.sizeVal = 0;
  d.sizeDigits = 0;
  d.inExt = 0;
  d.crlfGot = 0;
  d.ended = 0;
}

DechunkResult dechunkFeed(Dechunker& d, uint8_t c) {
  if (!d.out) return DE_MALFORMED;    // never deref a missing output buffer
  if (d.ended) return DE_OK;          // idempotent once the 0-chunk was seen

  if (d.expect == 0) {                // ---- chunk-size line "hex[;ext]\r\n" ----
    if (d.inExt) {                    // inside a ';' extension: skip to its LF
      if (c == '\n') { d.inExt = 0; return sizeLineEnd(d); }
      return DE_NEED_MORE;
    }
    if (c == '\r') return DE_NEED_MORE;      // tolerate CR before LF
    if (c == '\n') return sizeLineEnd(d);    // bare-LF size line
    if (c == ';')  { d.inExt = 1; return DE_NEED_MORE; }
    const int v = hexVal(c);
    if (v < 0) return DE_MALFORMED;          // not [0-9a-fA-F]
    if (d.sizeDigits >= 8) return DE_MALFORMED;  // >8 hex digits: no uint32 wrap
    d.sizeVal = (d.sizeVal << 4) | (uint32_t)v;
    d.sizeDigits++;
    return DE_NEED_MORE;
  }

  if (d.expect == 1) {                // ---- chunk data (raw bytes) ----
    if (d.len == d.cap) return DE_OUT_FULL;   // output full; caller decides
    d.out[d.len++] = c;
    if (--d.dataLeft == 0) d.expect = 2;      // now expect the data CRLF
    return DE_NEED_MORE;
  }

  // ---- expect == 2: CRLF after the chunk data (CRLF, or bare LF) ----
  if (c == '\r' && d.crlfGot == 0) { d.crlfGot = 1; return DE_NEED_MORE; }
  if (c == '\n' && d.crlfGot <= 1) {
    d.crlfGot = 0;
    d.expect = 0;                     // back to a chunk-size line
    d.sizeVal = 0;
    return DE_NEED_MORE;
  }
  return DE_MALFORMED;
}

DechunkResult dechunkBody(const uint8_t* src, size_t srcLen,
                          uint8_t* out, size_t cap, size_t* outLen) {
  if (!src || !out || !outLen) return DE_MALFORMED;
  Dechunker d;
  dechunkInit(d, out, cap);
  for (size_t i = 0; i < srcLen; i++) {
    const DechunkResult r = dechunkFeed(d, src[i]);
    if (r == DE_OK || r == DE_MALFORMED || r == DE_OUT_FULL) {
      *outLen = d.len;
      return r;
    }
  }
  *outLen = d.len;                    // src consumed; not (yet) terminated
  return d.ended ? DE_OK : DE_TRUNCATED;
}