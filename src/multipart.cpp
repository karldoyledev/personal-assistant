#include "multipart.h"
#include <cstring>

// The exact literal segments of the part header (kept in one place so the
// length math in multipartLayout can never drift from the writers' output).
static const char kDashes[]       = "--";
static const char kCrLf[]         = "\r\n";
static const char kDispName[]     = "Content-Disposition: form-data; name=\"";
static const char kDispFname[]    = "\"; filename=\"";
static const char kCloseQuote[]   = "\"";
static const char kContentType[]  = "Content-Type: ";
static const char kHeaderBlank[]  = "\r\n\r\n";

static bool headerValueOk(const char* s) {
  if (!s || !s[0]) return false;
  for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
    // Reject control bytes, CR/LF (header injection) and '"' (breaks the
    // quoted value). Spaces are legal inside quoted filenames.
    if (*p < 0x20 || *p == 0x7f || *p == '"' || *p == '\r' || *p == '\n') {
      return false;
    }
  }
  return true;
}

bool multipartBoundaryOk(const char* b) {
  if (!b || !b[0]) return false;
  const size_t n = strlen(b);
  if (n > kMultipartBoundaryMax) return false;
  for (const unsigned char* p = (const unsigned char*)b; *p; p++) {
    if (*p == '\r' || *p == '\n' || *p == '"' || *p == ' ' ||
        *p < 0x21 || *p == 0x7f) return false;
  }
  return true;
}

bool multipartLayout(const char* boundary, const char* field, const char* filename,
                     const char* contentType, uint32_t fileLen,
                     MultipartFileLayout& out) {
  if (!multipartBoundaryOk(boundary)) return false;
  if (!headerValueOk(field) || !headerValueOk(filename) || !headerValueOk(contentType)) {
    return false;
  }
  const size_t bl = strlen(boundary);
  const size_t fl = strlen(field);
  const size_t nl = strlen(filename);
  const size_t tl = strlen(contentType);

  const uint32_t prefixLen = (uint32_t)(
      strlen(kDashes)      + bl + strlen(kCrLf) +
      strlen(kDispName)    + fl + strlen(kDispFname) + nl +
      strlen(kCloseQuote)  + strlen(kCrLf) +
      strlen(kContentType) + tl + strlen(kHeaderBlank));
  const uint32_t suffixLen = (uint32_t)(
      strlen(kCrLf) + strlen(kDashes) + bl + strlen(kDashes) + strlen(kCrLf));

  out.prefixLen = prefixLen;
  out.fileLen   = fileLen;
  out.suffixLen = suffixLen;
  out.totalLen  = prefixLen + fileLen + suffixLen;
  return true;
}

static void appendBytes(char* buf, const char* s, size_t& o) {
  const size_t n = strlen(s);
  memcpy(buf + o, s, n);
  o += n;
}

// Writers emit exactly the layout's byte counts (no NUL terminator): the body
// is binary (WAV bytes follow the prefix) and sliced at prefixLen/suffixLen.
void multipartWritePrefix(char* buf, const char* boundary, const char* field,
                          const char* filename, const char* contentType) {
  size_t o = 0;
  appendBytes(buf, kDashes, o);
  appendBytes(buf, boundary, o);
  appendBytes(buf, kCrLf, o);
  appendBytes(buf, kDispName, o);
  appendBytes(buf, field, o);
  appendBytes(buf, kDispFname, o);
  appendBytes(buf, filename, o);
  appendBytes(buf, kCloseQuote, o);
  appendBytes(buf, kCrLf, o);
  appendBytes(buf, kContentType, o);
  appendBytes(buf, contentType, o);
  appendBytes(buf, kHeaderBlank, o);
}

void multipartWriteSuffix(char* buf, const char* boundary) {
  size_t o = 0;
  appendBytes(buf, kCrLf, o);
  appendBytes(buf, kDashes, o);
  appendBytes(buf, boundary, o);
  appendBytes(buf, kDashes, o);
  appendBytes(buf, kCrLf, o);
}
