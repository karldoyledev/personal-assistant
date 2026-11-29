#pragma once
#include <cstddef>
#include <cstdint>

// HTTP/1.1 chunked transfer-encoding decoder — pure, Arduino-free, host-testable.
//
// Extracted from net_http.cpp's readReply() (2026-11-29 v1.5.4, ROADMAP-hardening
// item B1): Groq/OpenAI return the TTS WAV as chunked, and the old code
// truncated the body at a fixed silence window — the terminating 0-length
// chunk was the missing stop rule. This module OWNS that framing parse; the
// transport (readReply) feeds it bytes from the socket, and host tests feed it
// bytes from a memory array, so the exact de-chunk logic that fixed the Groq/
// Grok TTS truncation bug is exercised on the PC.
//
// Wire format parsed:
//   <hex-size>[;<extension>]\r\n <data> \r\n ... 0\r\n [<trailer CRLF>]
// The decoder consumes framing; every byte between the size line and its CRLF
// is DATA (a WAV may contain 0x0D/0x0A). Terminal 0-length chunk = body end.
//
// Tolerances (match the live-verified reader): an optional '\r' before the
// line '\n' (CRLF or bare LF accepted); a ';' chunk extension is skipped up to
// its newline; after each chunk's data a CRLF (or bare LF) is required.
// Values stricter than the old reader (safer, and why tests exist):
// a chunk-size line longer than 8 hex digits is MALFORMED (a 9+ digit value
// cannot fit a uint32 — no silent wrap), and a missing data-CRLF is MALFORMED.

enum DechunkResult {
  DE_NEED_MORE   = 0,  // byte consumed; feed the next byte
  DE_OK          = 1,  // terminating 0-length chunk reached — body complete
  DE_OUT_FULL    = 2,  // output buffer filled to cap while data remains
  DE_MALFORMED   = 3,  // a byte violated the chunked framing / bad arguments
  DE_TRUNCATED   = 4,  // (dechunkBody only) input ended before the 0-chunk
};

struct Dechunker {
  uint8_t* out;          // decoded output buffer
  size_t   cap;          // out capacity in bytes
  size_t   len;          // decoded bytes written so far
  uint8_t  expect;       // 0 = chunk-size line | 1 = chunk data | 2 = data CRLF
  uint32_t dataLeft;     // bytes of the current chunk not yet emitted
  uint32_t sizeVal;      // accumulated chunk size (hex digits, 0..8)
  uint8_t  sizeDigits;   // hex digit count in the current size line
  uint8_t  inExt;        // 1 = skipping a ';' extension up to its newline
  uint8_t  crlfGot;      // 0..1: saw the optional '\r' of the data CRLF
  uint8_t  ended;        // 1 once the terminating 0-chunk was seen
};

// Point the decoder at the output buffer (bytes written go to out[0..len)).
void dechunkInit(Dechunker& d, uint8_t* out, size_t cap);

// Feed one input byte. Returns:
//   DE_OK         — terminating 0-length chunk completed (stop feeding)
//   DE_MALFORMED  — framing violation (stop)
//   DE_OUT_FULL   — out buffer full while more data remains (stop)
//   DE_NEED_MORE  — consumed; keep feeding
DechunkResult dechunkFeed(Dechunker& d, uint8_t c);

// Convenience: decode a fully-buffered chunked body (e.g. host tests, or a
// captured body). Sets *outLen to decoded bytes and returns DE_OK / DE_OUT_FULL
// / DE_MALFORMED / DE_TRUNCATED. Trailer bytes after the 0-chunk are ignored
// (not read). Returns DE_MALFORMED for null arguments.
DechunkResult dechunkBody(const uint8_t* src, size_t srcLen,
                          uint8_t* out, size_t cap, size_t* outLen);