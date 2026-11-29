#pragma once
#include <cstddef>
#include <cstdint>

// Low-level HTTP(S) transport helpers (extracted from main.cpp 2026-11-29).
// Arduino/ESP-IDF glue only: TLS/plain POST|GET with bearer or custom auth, a
// bounded body reader and multipart WAV upload. Pure parsing stays in the
// uri.h / multipart.h / api.h modules.
//
// One caller at a time (the async job engine serialises requests). Transport
// markers ("tls: begin / setInsecure / sendRequest / HTTP %d / tls: end") and
// the GET/POST request+response lines are logged through the ngSetLog()
// callback (wired to main.cpp's logLine) so a hang or burst can be pinned to a
// phase.

// Compile-time switch for ALL detailed HTTP traffic logging (request URL +
// body size, TLS phase markers, HTTP status + timing, reply byte counts).
// ON by default; disable with -DLOG_HTTP_INFORMATION=0 (see platformio.ini).
// High-level error lines (">=400: server rejected") and the AI hop summaries
// in ai_pipe.cpp stay on regardless - only the transport chatter is silenced.
#ifndef LOG_HTTP_INFORMATION
#define LOG_HTTP_INFORMATION 1
#endif

using NgLogFn = void (*)(const char* tag, const char* msg);

void ngSetLog(NgLogFn fn);

// GET a small body; reply capped at MAX_GET_BYTES (8 KB).
int ngHttpGet(const char* url, uint8_t** out, uint32_t& outLen);

// POST a WAV as multipart/form-data (S3 echo path / manual `post` command).
int ngPostWav(const char* url, const uint8_t* wav, uint32_t wavLen,
              uint8_t** out, uint32_t& outLen);

// Generic POST with an explicit auth header; hdrName/hdrValue may both be ""
// to skip auth entirely (GCP keys ride the query string, Azure uses a custom
// header name). Reply capped at `cap`.
int ngPostHdr(const char* url, const uint8_t* body, uint32_t bodyLen,
              const char* ctype, const char* hdrName, const char* hdrValue,
              uint32_t cap, uint8_t** out, uint32_t& outLen);

// OpenAI-compatible POST: adds "Authorization: Bearer <authKey>" when the key
// is non-empty. Reply capped at `cap`.
int ngPost(const char* url, const uint8_t* body, uint32_t bodyLen,
           const char* ctype, const char* authKey,
           uint32_t cap, uint8_t** out, uint32_t& outLen);
