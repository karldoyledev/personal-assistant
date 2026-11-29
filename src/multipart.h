#pragma once
#include <cstdint>

// multipart/form-data helpers for a single binary-file part — the S3 network
// module's STT-upload body. Pure + host-testable; the ESP32 glue generates a
// boundary, computes the layout, writes the fixed prefix/suffix and streams
// the WAV bytes in between (no full-body copy needed).
//
//  Body layout:
//    --<boundary>\r\n
//    Content-Disposition: form-data; name="<field>"; filename="<filename>"\r\n
//    Content-Type: <contentType>\r\n
//    \r\n
//    <file bytes>                  (caller-written between prefix and suffix)
//    \r\n--<boundary>--\r\n

constexpr uint16_t kMultipartBoundaryMax = 80;   // boundary chars (no NUL)

struct MultipartFileLayout {
  uint32_t prefixLen;   // fixed bytes before the file data
  uint32_t fileLen;     // file data byte count (as supplied by the caller)
  uint32_t suffixLen;   // fixed bytes after the file data
  uint32_t totalLen;    // prefixLen + fileLen + suffixLen
};

// Validate + lay out one file part. Returns false (leaving out untouched)
// when any value would corrupt the framing: a bad boundary, or a field/
// filename/contentType containing a CR/LF/quote/control byte.
bool multipartLayout(const char* boundary, const char* field,
                     const char* filename, const char* contentType,
                     uint32_t fileLen, MultipartFileLayout& out);

// Write the fixed prefix (boundary + part headers + blank line) into buf,
// which must hold at least out.prefixLen bytes (call multipartLayout first so
// the values are validated and the length is known).
void multipartWritePrefix(char* buf, const char* boundary, const char* field,
                          const char* filename, const char* contentType);

// Write the fixed suffix ("\r\n--<boundary>--\r\n") into buf, which must hold
// at least out.suffixLen bytes.
void multipartWriteSuffix(char* buf, const char* boundary);

// True when the boundary string is usable (non-empty, within the length cap,
// no CR/LF/quote/space/control bytes).
bool multipartBoundaryOk(const char* boundary);
