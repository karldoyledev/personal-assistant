#pragma once
#include <cstdint>
#include <cstddef>

// S6: OpenAI-compatible AI request builders + tiny JSON response parsers.
// Pure, Arduino-free, host-testable. The glue (src/main.cpp) owns the HTTP
// transport; this module only lays out / parses the STT -> LLM -> TTS bodies:
//
//   STT  POST <base>/audio/transcriptions   multipart(file + model) -> {"text": ...}
//   LLM  POST <base>/chat/completions       JSON {"messages": [...]}  -> {"choices":[{"message":{"content": ...}}]}
//   TTS  POST <base>/audio/speech           JSON {"input": ...}        -> audio/wav bytes
//
// Endpoints and auth (base URL, Bearer key, TLS-vs-plain) are handled by the
// glue; this module is only about correct byte layout and minimal parsing.

// ---- STT multipart: one file part + one "model" text part ----
// Layout (offsets into a caller-allocated buffer):
//   [0 .. headLen)                      --boundary + file headers + blank line
//   [headLen .. +wavLen)                the raw WAV bytes
//   [+ .. midLen)                       --boundary + model headers + blank line
//   [+ .. modelLen)                     the model name
//   [+ .. tailLen)                      --boundary--
struct ApiSttLayout {
  uint32_t headLen;
  uint32_t wavLen;      // caller-supplied
  uint32_t midLen;
  uint32_t modelLen;
  uint32_t tailLen;
  uint32_t totalLen;    // headLen + wavLen + midLen + modelLen + tailLen
};

// Validate + lay out the STT body. Returns false on a boundary/model that would
// break the framing (CR/LF/quote/control bytes).
bool apiSttLayout(const char* boundary, uint32_t wavLen, const char* model,
                  ApiSttLayout& out);

// Fill `out` (must be >= lay.totalLen) and copy the WAV into it.
bool apiBuildStt(uint8_t* out, const ApiSttLayout& lay, const char* boundary,
                 const uint8_t* wav, const char* model);

// ---- LLM + TTS JSON bodies ----
bool apiBuildChat(char* out, size_t cap, size_t& outLen,
                  const char* model, const char* system, const char* user);
bool apiBuildTts(char* out, size_t cap, size_t& outLen,
                 const char* model, const char* voice, const char* text);

// ---- minimal JSON reader: value of the first `"key":` JSON string ----
// Copies (and unescapes) that string into `out` (NUL-terminated, trailing
// whitespace trimmed). Returns false if the key or a well-formed value is
// missing/truncated.
bool apiJsonString(const char* json, size_t len, const char* key,
                   char* out, size_t cap);

// Lenient variant for the LLM reply: if the value is LONGER than `cap` it is
// clipped to cap-1 chars (NUL-terminated) and STILL succeeds; *truncated (may
// be null) reports the clip. Fails only when the key is missing or the value
// is not a well-formed/terminated string (e.g. the body itself was truncated
// at the transport cap) - it never fails just because the answer was long.
bool apiJsonStringSoft(const char* json, size_t len, const char* key,
                       char* out, size_t cap, bool* truncated);

// ---- endpoint composition: base + path, tolerant of / slashes ----
bool apiEndpointUrl(const char* base, const char* path, char* out, size_t cap);

// ---- JSON escaping (for embedding values into request bodies) ----
// Escapes `"`, `\` and control chars. Returns the number of chars written
// (excluding the NUL) — or cap if it did not fit.
size_t apiJsonEscape(const char* src, char* dst, size_t cap);

// ---- native STT provider adapters (Azure / GCP) ----
// Azure & GCP STT are NOT OpenAI-compatible (see docs/CHANGELOG), so the
// pipeline cannot point Groq's `/audio/transcriptions` at them. These builders
// produce the wire formats the C# Persona Lab already uses (TtsProxy.cs):
//   Azure  POST https://{region}.stt.speech.microsoft.com/speech/recognition/
//                conversation/cognitiveservices/v1?language=..&format=simple
//          header Ocp-Apim-Subscription-Key; body = the raw WAV bytes
//          -> {"RecognitionStatus":"Success","DisplayText":...}
//   GCP    POST https://speech.googleapis.com/v1/speech:recognize?key=..
//          JSON {config, audio:{content:<base64 of RAW PCM (header stripped)>}}
//          -> {"results":[{"alternatives":[{"transcript":...}]}]}

// Build the full Azure STT recognizer URL. `language` may be "" -> "en-US".
bool apiAzureSttUrl(const char* region, const char* language, char* out, size_t cap);
// Build the full GCP STT URL (API key rides on the query string).
bool apiGcpSttUrl(const char* key, char* out, size_t cap);

// Standard base64 (RFC 4648, with '=' padding) into dst. Returns the number of
// chars written excluding the NUL, or 0 if it did not fit.
size_t apiBase64Encode(const uint8_t* src, size_t n, char* dst, size_t cap);

// Build the GCP STT JSON body for a raw-PCM (LINEAR16) buffer already encoded
// as base64 in b64pcm. Sets outLen on success.
bool apiBuildGcpStt(char* out, size_t cap, size_t& outLen,
                    int sampleRateHertz, const char* languageCode,
                    const char* b64pcm);