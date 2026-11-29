#pragma once
#include "ai_pipe.h"

// Device wiring for the injectable pipeline platform + transport.
//
// ai_pipe.cpp is Arduino-free; these bridge it to the board:
//   - aiPlatDevice(): millis() clock, PSRAM-capable alloc (heap_caps w/ malloc
//     fallback) and esp_random() entropy
//   - aiHttpDevice(): the real net_http transport (ngPost / ngPostHdr)
// Host tests (test/test_ai_pipe) provide their own fake clock + mock HTTP
// responder instead, which is what proves the pipeline logic on the PC.
const AiPlat& aiPlatDevice();
const AiHttp& aiHttpDevice();
