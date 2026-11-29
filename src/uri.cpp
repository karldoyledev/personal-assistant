#include "uri.h"
#include <cstring>
#include <cctype>

static bool schemeIs(const char* p, size_t n, const char* word) {
  size_t wl = strlen(word);
  if (n != wl) return false;
  for (size_t i = 0; i < n; i++) {
    if (tolower((unsigned char)p[i]) != word[i]) return false;
  }
  return true;
}

bool uriParse(const char* url, Uri& out) {
  out.valid = false;
  out.tls   = false;
  out.port  = 0;
  out.host[0] = '\0';
  out.path[0] = '\0';
  if (!url || !url[0]) return false;

  const char* schemeEnd = strstr(url, "://");
  if (!schemeEnd) return false;
  const size_t sl = (size_t)(schemeEnd - url);
  if (sl < 2 || sl > 6) return false;

  if      (schemeIs(url, sl, "http"))  { out.tls = false; out.port = 80; }
  else if (schemeIs(url, sl, "https")) { out.tls = true;  out.port = 443; }
  else return false;                       // only http/https supported

  const char* p = schemeEnd + 3;           // authority starts after "://"
  const char* pathPtr = strchr(p, '/');
  const char* authEnd = pathPtr ? pathPtr : p + strlen(p);
  const size_t authLen = (size_t)(authEnd - p);
  if (authLen == 0) return false;

  // Reject bytes that would break the request or are oddly shaped: userinfo,
  // fragments, whitespace/control chars (the latter also covers CR/LF in the
  // authority so a malicious host string cannot inject headers).
  for (const char* q = p; *q; q++) {
    const unsigned char c = (unsigned char)*q;
    if (c == '@' || c == '#' || c == ' ' || c == '\t' || c < 0x21 || c == 0x7f) {
      return false;
    }
  }

  const char* colon = (const char*)memchr(p, ':', authLen);
  if (colon) {
    if (memchr(p, '[', (size_t)(colon - p)) ||
        memchr(colon + 1, ':', (size_t)(authEnd - (colon + 1)))) return false;  // IPv6 / extra ports
    const size_t pn = (size_t)(authEnd - (colon + 1));
    if (pn == 0 || pn > 5) return false;    // empty or > 65535
    int port = 0;
    for (size_t i = 0; i < pn; i++) {
      const unsigned char c = (unsigned char)colon[1 + i];
      if (!isdigit(c)) return false;
      port = port * 10 + (c - '0');
    }
    if (port < 1 || port > 65535) return false;
    out.port = (uint16_t)port;
    const size_t hl = (size_t)(colon - p);
    if (hl == 0 || hl >= kUriHostMax) return false;
    memcpy(out.host, p, hl);
    out.host[hl] = '\0';
  } else {
    if (authLen >= kUriHostMax) return false;
    memcpy(out.host, p, authLen);
    out.host[authLen] = '\0';
  }

  for (const char* q = out.host; *q; q++) {
    const unsigned char c = (unsigned char)*q;
    if (!(isalnum(c) || c == '.' || c == '-' || c == '_')) return false;
  }

  if (pathPtr) {
    const size_t pl = strlen(pathPtr);
    if (pl >= kUriPathMax) return false;
    strcpy(out.path, pathPtr);
  } else {
    strcpy(out.path, "/");
  }

  out.valid = true;
  return true;
}
