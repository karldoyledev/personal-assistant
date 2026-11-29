#include "ai_transport.h"
#include <Arduino.h>
#include <esp_heap_caps.h>   // heap_caps_malloc / MALLOC_CAP_SPIRAM
#include <esp_random.h>      // esp_random()
#include "net_http.h"

// Augment: real device platform + transport for the AI pipeline.

namespace {

uint32_t devNowMs() { return (uint32_t)millis(); }

void* devAlloc(size_t n) {
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
  return p ? p : malloc(n);          // fallback: internal heap
}

uint32_t devRand() { return esp_random(); }

int devHeapIntegrity() {
  // 0 = heaps intact; -1 = a heap walk found corruption (missing task/header
  // counts). Cheap-ish but the definitive "is the heap corrupt?" answer.
  return heap_caps_check_integrity_all(true) ? 0 : -1;
}

int devPost(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
            const char* authKey, uint32_t cap, uint8_t** out, uint32_t& outLen) {
  return ngPost(url, body, bodyLen, ctype, authKey, cap, out, outLen);
}

int devPostHdr(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
               const char* hdrName, const char* hdrValue, uint32_t cap,
               uint8_t** out, uint32_t& outLen) {
  return ngPostHdr(url, body, bodyLen, ctype, hdrName, hdrValue, cap, out, outLen);
}

}  // namespace

const AiPlat& aiPlatDevice() {
  static const AiPlat p = { devNowMs, devAlloc, devRand, devHeapIntegrity };
  return p;
}

const AiHttp& aiHttpDevice() {
  static const AiHttp h = { devPost, devPostHdr };
  return h;
}
