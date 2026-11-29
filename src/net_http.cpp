#include "net_http.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <esp_heap_caps.h>      // heap_caps_malloc / MALLOC_CAP_SPIRAM
#include <esp_random.h>         // multipart boundary
#include "uri.h"
#include "multipart.h"
#include "dechunk.h"            // pure chunked-TE decoder (ROADMAP-hardening B1)
#include "ai_buffers.h"         // AI_TTS_WAV_CAP — the one tuning surface (voice output cap)
#include <cstring>

// HTTP transport layer moved out of main.cpp (2026-11-29). All timeouts and
// caps live here; callers only supply the URL/body/cap. Protocol decisions are
// kept in api.h / ai_pipe.h.

static NgLogFn sLog = nullptr;

namespace {
const uint32_t kHttpTimeoutMs  = 30000UL;   // read timeout for GET/POST helpers
const uint32_t kAiHopTimeoutMs = 10000UL;   // PER AI HOP budget - FAIL FAST
// Groq's Cloudflare WAF returns 403 error 1010 for non-browser user agents, so
// all calls use a browser-like UA (verified: same key works with it).
const char kUA[] = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"
                   " (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36";
const uint32_t kMaxGetBytes  = 8 * 1024UL;
const uint32_t kMaxRespBytes = AI_TTS_WAV_CAP;   // AI audio (WAV) replies — tuned in ai_buffers.h
const char kField[]  = "file";
const char kFile[]   = "speech.wav";
const char kCtype[]  = "audio/wav";
const size_t kAuthCap = 160;               // bearer header value cap
}

static void nLog(const char* tag, const char* msg) { if (sLog) sLog(tag, msg); }

// Transport-failure forensic (v1.10.2): HTTPClient collapses EVERY connect-stage
// failure to -1 (HTTPC_ERROR_CONNECTION_REFUSED), and the framework suppresses
// the raw mbedTLS error at the default log level — so a network port block and a
// no-cipher negotiation are indistinguishable in the old log. This helper pulls the
// raw code + mbedtls_strerror text out of NetworkClientSecure BEFORE http.end()
// tears the client down. Interpreting the return value once it appears live:
//   err == -1         -> socket connect() failed; TLS never started (a transport/
//                         port-443 block, NOT a cipher problem)
//   err == -0x7200    -> MBEDTLS_ERR_SSL_HANDSHAKE_FAILURE (handshake began)
//   err == -0x7780    -> MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE (server abandoned)
//   err == -0x100     -> MBEDTLS_ERR_SSL_ALLOC_FAILED (out of heap mid-handshake)
static void logTlsFailure(NetworkClientSecure& tls, uint32_t tBegin, const char* stage) {
  char eb[192];
  eb[0] = '\0';
  const int err = tls.lastError(eb, sizeof(eb));   // raw mbedTLS code + strerror text
  eb[sizeof(eb) - 1] = '\0';
  char m[240];
  snprintf(m, sizeof(m), "tls: %s failed: err = %d (%s) after +%lu ms",
           stage, err, eb[0] ? eb : "(no err text)", (unsigned long)(millis() - tBegin));
  nLog("NET", m);
}

// All HTTP traffic logging compiles out when LOG_HTTP_INFORMATION is 0. The
// macro is evaluated at the call site so no snprintf work happens when off.
#if LOG_HTTP_INFORMATION
#define HTTP_INFO(TAG, FMT, ...) \
  do { char _m[96]; snprintf(_m, sizeof(_m), FMT, ##__VA_ARGS__); nLog(TAG, _m); } while (0)
#else
#define HTTP_INFO(TAG, FMT, ...) do { } while (0)
#endif

void ngSetLog(NgLogFn fn) { sLog = fn; }

// Read the HTTP response body into a PSRAM-backed buffer (bounded by cap).
// Handles BOTH Content-Length bodies and HTTP/1.1 chunked transfer-encoding.
//
// Why chunked: Groq/OpenAI return the (up to ~128 KB) TTS WAV as chunked; the
// old loop treated an unknown-length body as "silence after last byte = done"
// and truncated after 250 ms, leaving a raw chunk-header ("2d4e\r\n") + partial
// WAV that wavParse rejected -> "AI error (code 200)". A keep-alive connection
// stays http.connected() == true after the body, so we can't rely on the socket;
// we de-chunk and stop at the terminating 0-length chunk.
//
// The chunked FRAMING lives in the pure src/dechunk.{h,cpp} module (host-tested
// by test/test_dechunk); this function only transports: bulk-reads socket bytes
// into a small staging area and feeds them to the decoder, keeping the idle /
// connection deadlines here (not in the parser) — see ROADMAP-hardening B1.
static void readReply(HTTPClient& http, uint32_t cap, uint8_t** out, uint32_t& outLen,
                      uint32_t idleCapMs) {
  *out = nullptr;
  outLen = 0;
  uint8_t* buf = (uint8_t*)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
  if (!buf) buf = (uint8_t*)malloc(cap);
  if (!buf) return;
  uint32_t got = 0;
  NetworkClient& cl = http.getStream();
  const int32_t knownLen = http.getSize();   // < 0 => chunked / no Content-Length
  uint32_t lastAct = millis();
  bool dead = false;

  if (knownLen >= 0) {
    // Content-Length: exact-length read (fast bulk path).
    const uint32_t wantTotal = (uint32_t)knownLen;
    while (got < cap && got < wantTotal) {
      if (cl.available() > 0) {
        size_t want = (cap - got) < (wantTotal - got) ? (cap - got) : (wantTotal - got);
        want = want < 1024 ? want : 1024;
        const int n = cl.read(buf + got, want);
        if (n > 0) { got += (uint32_t)n; lastAct = millis(); }
        else if (n < 0) break;                        // read error / EOF
      } else if (!http.connected()) {
        break;
      } else if (millis() - lastAct >= idleCapMs) {
        break;                                        // hard safety stop
      } else {
        delay(1);
      }
    }
  } else {
    // Chunked transfer-encoding (Groq TTS): the pure dechunk decoder owns the
    // framing (size lines, extensions, per-chunk CRLF, the terminating 0-chunk)
    // and is host-tested; this branch only transports — bulk-read the socket
    // into a staging area, feed the decoder, and keep the idle/connection
    // deadlines here. The decoder never writes past `cap` (DE_OUT_FULL -> stop)
    // and flags malformed framing (DE_MALFORMED -> stop).
    Dechunker dc;
    dechunkInit(dc, buf, cap);
    bool done = false;
    uint8_t stage[1024];
    while (!done && !dead) {
      if (cl.available() > 0) {
        const int n = cl.read(stage, sizeof(stage));
        if (n > 0) {
          lastAct = millis();
          for (int i = 0; i < n; i++) {
            const DechunkResult r = dechunkFeed(dc, stage[i]);
            if (r == DE_OK) { done = true; break; }             // 0-chunk: body end
            if (r == DE_MALFORMED) { done = true; dead = true; break; }
            if (r == DE_OUT_FULL) { done = true; break; }       // cap reached: stop
          }
        }
      }
      if (done || dead) break;
      if (!http.connected()) { dead = true; break; }
      if (millis() - lastAct >= idleCapMs) { dead = true; break; }
      delay(1);
    }
    got = (uint32_t)dc.len;
  }
  *out = buf;
  outLen = got;
}

int ngHttpGet(const char* url, uint8_t** out, uint32_t& outLen) {
  Uri u;
  if (!uriParse(url, u)) return -901;          // malformed URL
  *out = nullptr; outLen = 0;
  HTTP_INFO("HTTP", "GET %s", url);
  const uint32_t t0 = millis();
  HTTPClient http;
  http.setTimeout(kHttpTimeoutMs);
  http.setUserAgent(kUA);
  NetworkClient plain;
  NetworkClientSecure tls;
  bool ok;
  if (u.tls) { tls.setInsecure(); ok = http.begin(tls, url); }   // accept any cert (MVP)
  else       { ok = http.begin(plain, url); }
  if (!ok) return -902;                        // begin failed
  int code = http.GET();
  if (code < 0 && u.tls) logTlsFailure(tls, t0, "GET");
  if (code > 0) readReply(http, kMaxGetBytes, out, outLen, kHttpTimeoutMs);
  http.end();
  HTTP_INFO("HTTP", "GET %s -> HTTP %d | %u B | +%lu ms",
            url, code, (unsigned)outLen, (unsigned long)(millis() - t0));
  return code;
}

int ngPostWav(const char* url, const uint8_t* wav, uint32_t wavLen,
              uint8_t** out, uint32_t& outLen) {
  Uri u;
  if (!uriParse(url, u)) return -901;
  *out = nullptr; outLen = 0;
  HTTP_INFO("HTTP", "POST (wav) %s | body %u B", url, (unsigned)wavLen);
  const uint32_t t0 = millis();
  char boundary[48];
  snprintf(boundary, sizeof(boundary), "----S3%08lX%08lX",
           (unsigned long)esp_random(), (unsigned long)esp_random());
  MultipartFileLayout lay;
  if (!multipartLayout(boundary, kField, kFile, kCtype, wavLen, lay)) {
    return -903;
  }
  uint8_t* body = (uint8_t*)heap_caps_malloc(lay.totalLen, MALLOC_CAP_SPIRAM);
  if (!body) body = (uint8_t*)malloc(lay.totalLen);
  if (!body) return -904;
  multipartWritePrefix((char*)body, boundary, kField, kFile, kCtype);
  memcpy(body + lay.prefixLen, wav, wavLen);
  multipartWriteSuffix((char*)body + lay.prefixLen + wavLen, boundary);

  HTTPClient http;
  http.setTimeout(kHttpTimeoutMs);
  NetworkClient plain;
  NetworkClientSecure tls;
  bool ok;
  if (u.tls) { tls.setInsecure(); ok = http.begin(tls, url); }
  else       { ok = http.begin(plain, url); }
  if (!ok) { free(body); return -902; }

  http.setUserAgent(kUA);
  char ct[96];
  snprintf(ct, sizeof(ct), "multipart/form-data; boundary=%s", boundary);
  http.addHeader("Content-Type", ct);
  int code = http.sendRequest("POST", body, lay.totalLen);
  free(body);
  if (code < 0 && u.tls) logTlsFailure(tls, t0, "POST(wav)");
  if (code > 0) readReply(http, kMaxRespBytes, out, outLen, kHttpTimeoutMs);
  http.end();
  HTTP_INFO("HTTP", "POST (wav) %s -> HTTP %d | %u B reply | +%lu ms",
            url, code, (unsigned)outLen, (unsigned long)(millis() - t0));
  return code;
}

// Generic JSON/multipart POST with an explicit auth header. Body is owned by
// the caller; the reply (up to `cap`) is heap-allocated and returned to the
// loop. `hdrName`/`hdrValue` may both be "" -> no auth header at all (GCP keys
// ride on the query string, Azure uses a differently-named header).
int ngPostHdr(const char* url, const uint8_t* body, uint32_t bodyLen,
              const char* ctype, const char* hdrName, const char* hdrValue,
              uint32_t cap, uint8_t** out, uint32_t& outLen) {
  Uri u;
  if (!uriParse(url, u)) return -901;
  const uint32_t tBegin = millis();       // per-phase timing (pin where a hang/burst lives)
  HTTP_INFO("HTTP", "POST %s | body %u B", url, (unsigned)bodyLen);
  HTTPClient http;
  HTTP_INFO("NET", "tls: begin");          // phases below pin exactly where a hang lives
  http.setTimeout(kAiHopTimeoutMs);       // FAIL-FAST: bound connect + read to ~10 s
  NetworkClient plain;
  NetworkClientSecure tls;
  bool ok;
  HTTP_INFO("NET", "tls: setInsecure");
  if (u.tls) {
    tls.setInsecure();
    tls.setTimeout(kAiHopTimeoutMs);       // bound the TLS socket connect/handshake/read too
    ok = http.begin(tls, url);             // DNS + client config
  } else {
    ok = http.begin(plain, url);
  }
  if (!ok) { nLog("NET", "tls: begin failed"); return -902; }
  http.setUserAgent(kUA);
  http.addHeader("Content-Type", ctype);
  if (hdrName && hdrValue && hdrName[0] && hdrValue[0])
    http.addHeader(hdrName, hdrValue);    // "Authorization" | "Ocp-Apim-Subscription-Key" | ...
  // Connection: close - do NOT let the provider keep the TLS socket alive.
  // A kept-alive teardown against Groq/Cloudflare reproduced a whole-board
  // freeze in the STT hop right after the reply was read (v1.5.2); closing from
  // our side after the body (server FINs) avoids the close_notify/keep-alive
  // dance that wedges lwIP/TLS.
  http.addHeader("Connection", "close");
  HTTP_INFO("NET", "tls: sendRequest");
  int code = http.sendRequest("POST", const_cast<uint8_t*>(body), bodyLen);
  HTTP_INFO("NET", "HTTP %d after +%lu ms", code, (unsigned long)(millis() - tBegin));
  if (code < 0 && u.tls) logTlsFailure(tls, tBegin, "sendRequest");
  if (code >= 400) {                      // non-2xx providers: always log it loudly
    char m[56];
    snprintf(m, sizeof(m), ">=400: server rejected request (HTTP %d)", code);
    nLog("NET", m);
  }
  HTTP_INFO("NET", "tls: reading reply");
  if (code > 0) readReply(http, cap, out, outLen, kAiHopTimeoutMs);
  HTTP_INFO("NET", "tls: end - %lu B read, +%lu ms",
            (unsigned long)(out ? outLen : 0),
            (unsigned long)(millis() - tBegin));
  http.end();
  // v1.5.2 diagnostic: the live `record` repro froze the board silently right
  // after this hop's reply was read (no "STT ok", no BEATs) - this marker pins
  // whether the freeze is http.end()/TLS close (marker missing) or later in the
  // caller (marker present, next line absent).
  HTTP_INFO("NET", "tls: ended - http client closed");
  return code;
}

int ngPost(const char* url, const uint8_t* body, uint32_t bodyLen,
           const char* ctype, const char* authKey,
           uint32_t cap, uint8_t** out, uint32_t& outLen) {
  char authValue[kAuthCap];
  const char* name = nullptr;
  const char* value = nullptr;
  if (authKey && authKey[0]) {
    name = "Authorization";
    snprintf(authValue, sizeof(authValue), "Bearer %s", authKey);
    value = authValue;
  }
  return ngPostHdr(url, body, bodyLen, ctype, name, value, cap, out, outLen);
}
