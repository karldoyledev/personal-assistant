#pragma once
#include <cstdint>

// Request-target splitter for the network module (S3). Pure + host-testable:
// parses  scheme://host[:port][/path]  for http/https and the ESP32 glue uses
// it to pick TLS (https) vs plain HTTP, validate the endpoint, and report it
// in logs. No Arduino dependencies. IPv6 literals and userinfo (@...) are
// intentionally not supported.

constexpr uint16_t kUriHostMax = 128;   // host chars incl. NUL
constexpr uint16_t kUriPathMax = 512;   // path chars incl. NUL

struct Uri {
  bool     valid = false;   // parse succeeded
  bool     tls   = false;   // scheme == "https"
  uint16_t port  = 0;       // scheme default (80/443) or the explicit :port
  char     host[kUriHostMax];
  char     path[kUriPathMax];   // always starts with '/'
};

// Parse a URL. Returns false (leaving out.invalid) for anything that is not a
// well-formed http:// or https:// URL: missing scheme, unknown scheme, empty
// or oversized host, userinfo, spaces/controls, '#', IPv6, or an out-of-range
// port. The path (or "/") is preserved verbatim including a query string.
bool uriParse(const char* url, Uri& out);
