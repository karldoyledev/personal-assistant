#include <Arduino.h>
#include <TFT_eSPI.h>
#include <lvgl.h>
#include <ESP_I2S.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <time.h>
#include <Preferences.h>        // S6: persist api/key/model config in NVS
#include <freertos/FreeRTOS.h>  // UUID for persistent network-worker task (static create + semaphore)
#include <freertos/task.h>
#include <freertos/semphr.h>
#include "Freenove_WS2812_Lib_for_ESP32.h"

#include "driver/i2c.h"        // legacy IDF I2C driver used by the es8311 driver
#include "driver/gpio.h"
#include "esp_heap_caps.h"     // heap_caps_malloc / MALLOC_CAP_SPIRAM
#include "esp_random.h"        // esp_random() -> multipart boundary
#include "esp_system.h"        // esp_reset_reason() — why the board last rebooted
#include "esp_attr.h"          // RTC_NOINIT_ATTR crash sentinel (survives reboot)
#include "es8311.h"
#include "secrets.h"            // git-ignored per-provider API keys (never committed)

// Reusable, host-testable logic modules (see docs/ROADMAP "Development rules").
#include "api.h"                // S6: OpenAI-compatible AI bodies + JSON parsing
#include "audio_level.h"
#include "battery.h"
#include "button.h"
#include "chat.h"               // S4: chat-line role classification for the UI
#include "cli.h"
#include "logbuf.h"             // on-board serial log ring (`log` command)
#include "model_registry.h"     // Phase 2 Models: named tier registry (echo/atlas/oracle)
#include "name_extractor.h"     // Phase 2 Models: leading spoken-name parse from STT
#include "ai_client.h"          // Phase 2 Models: multi-provider adapter over api.*
#include "multipart.h"         // S3: multipart/form-data upload body layout
#include "state_machine.h"
#include "face.h"               // Phase 2 Avatar: pure FaceParams -> LVGL widget
#include "face_sprite.h"        // v1.25.0: pure EYES sprite art + renderer (glossy eyes)
#include "face_preset.h"        // v1.28.0: savable/loadable face + mood design presets (JSON)
#include "transcript.h"
#include "uri.h"               // S3: request-target splitter (TLS vs plain)
#include "wav.h"
#include "audio_io.h"          // audio hardware glue (capture/playback/VU)
#include "net_http.h"          // low-level HTTP(S) transport
#include "ai_pipe.h"
#include "tts_chunk.h"           // S6 STT->LLM->TTS pipeline (config snapshot)
#include "ai_transport.h"      // device plat+http wiring for aiPipeRun
#include "version.h"           // dev rule 4: semantic version (single source of truth)
#include "version_build.h"     // dev rule 4: auto-generated build #/time (tools/version_gate.py)

// =================================================================
//  S5 ASSISTANT STATE MACHINE  (Track B - doing)  —  main.cpp = glue
//
//  Thin application layer over the pure modules in src/:
//    - battery.h/.cpp        battery percent map (pure, tested)
//    - button.h/.cpp         debounced BOOT edges (pure, tested)
//    - cli.h/.cpp            serial command parser (pure, tested)
//    - state_machine.h/.cpp  the assistant automaton: state + phase +
//      effects, network-job & playback coordination (pure, tested) [S5]
//    - transcript.h/.cpp     ring of last N lines (pure, tested)
//    - wav.h/.cpp            WAV header build/parse (pure, tested) [S2]
//    - audio_level.h/.cpp    PCM level metering (pure, tested) [S2]
//    - uri.h/.cpp            request-target splitter (pure, tested) [S3]
//    - multipart.h/.cpp      multipart/form-data body layout (pure, tested) [S3]
//
//  Hardware-only work stays here: TFT/LVGL init, WS2812 writes, ADC reads,
//  ES8311/I2S bring-up, the real record/play streaming pumps, and the S3
//  network module (WiFi join + NTP, TLS HTTP client in an async task). THINK
//  now uploads the recorded WAV (multipart) to a configurable endpoint and
//  SPEAK plays back whatever WAV the server replies with; offline it falls
//  back to the S2 echo. S6 swaps the endpoint for the real AI pipeline.
// =================================================================

TFT_eSPI tft = TFT_eSPI();

#define HOME_ROTATION 1
#define TFT_W 320
#define TFT_H 240

#define BTN_PIN      0     // BOOT button, INPUT_PULLUP, press = LOW (L3)
#define LED_PIN      42    // WS2812 (L4)
#define LED_COUNT    1
#define CHANNEL      0
#define BAT_ADC_PIN  9     // battery ADC (Ch.5): Vbatt/2 into this pin

// Audio pins/constants, the I2S stream, the capture/playback/VU buffers and the
// WAV/capture state moved to src/audio_io.{h,cpp} (2026-11-29 cleanup) - main.cpp
// talks to that module through audioInit()/audioCapture*()/audioPlay*()/audioVu*().
#define THINK_STUB_MS    1500   // stub: simulated "sending to API" delay (offline fallback)
#define RECORD_CMD_MS    3000   // `record` command auto-stop after 3 s

// --- S4 UI shell: single BOOT button has two jobs ---
#define PTT_HOLD_MS      600    // hold BOOT this long (IDLE) to start push-to-talk
#define CHAT_SCROLL_PX   120    // chat panel scroll per tap (page ~6 lines)
#define WARN_FLASH_MS    4000   // S6: how long an AI-error warning stays on the TFT
#define WARN_BLINK_MS    1500   // S6: blink the warning this long before it goes solid

// --- S3 network (Track B): WiFi + TLS HTTP client (L7 recipe) ---
#define WIFI_SSID        "Watashi-wa-WaiFai-desu"
#define WIFI_PASS        "HighPressureWashingMachine1!"
#define WIFI_TIMEOUT_MS  20000UL   // max wait to join the network at boot
#define WIFI_RETRY_MS   10000UL    // reconnect pause while idle + offline
#define AI_PROBE_TIMEOUT_MS  3000UL  // pre-flight TCP probe to the AI base host (dead-WAN fast-fail)
#define NTP_SYNC_MS       8000UL
#define TZ_OFFSET_SEC    (9 * 3600)  // local time = UTC + TZ_OFFSET_SEC (edit to taste; no DST)
#define THINK_TIMEOUT_MS 40000UL   // overall backstop for the 3-hop pipeline. Each hop fails in ~10 s,
                                   // so a working pipeline is fast and a hung one errors by ~30 s; 40 s is the fail-fast ceiling.
#define NET_PING_URL     "http://example.com/"

// HTTP hop timeout, browser UA, reply caps and multipart field names moved to
// src/net_http.{h,cpp} (2026-11-29 cleanup); POST target stays configurable here.

// Baked-in POST target for the THINK upload; overridable at runtime with
// `post <url>`. Dev default: a LAN echo server (tools/echo_server.py).
// S6 replaces it with the OpenAI-compatible STT/LLM/TTS pipeline. To bake a
// URL at compile time add: -DNET_POST_URL='"http://192.168.1.50:8000/upload"'
#ifndef NET_POST_URL
#define NET_POST_URL ""
#endif

// --- S6 AI pipeline (OpenAI-compatible STT -> LLM -> TTS) ---
// The board needs an endpoint (`api <url>`) and, for a cloud provider, a key
// (`key <k>`). With no endpoint configured, PTT/record fall back to the local
// echo (stub). The LAN companion (tools/echo_server.py) serves the three paths
// below so the whole pipeline can be tested without a cloud key.
// AI buffer-size and endpoint-path constants moved to src/ai_pipe.h (2026-11-29).
#define AI_STT_MODEL  "whisper-large-v3-turbo"
#define AI_CHAT_MODEL "openai/gpt-oss-120b"
#define AI_TTS_MODEL  "canopylabs/orpheus-v1-english"
#define AI_TTS_VOICE  "troy"
// (v1.14.0) Default Orpheus delivery direction for TTS. Verifiable live the
// session it was chosen (2026-12-05): the same text renders 5.28 s plain vs
// 3.12 s with "[fast] " (-41%). The runtime `ttshint` command overrides this
// and persists to NVS. Empty = use the provider's default cadence.
#define AI_TTS_SPEED_HINT "[fast] "
// Native STT fallback providers (Azure/GCP are NOT OpenAI-compatible, so the
// pipeline needs real adapters — see src/api.h). `sttprov ""` (default) keeps
// the OpenAI multipart path (Groq or whatever `apistt` points at, incl. the
// LAN echo_server); `sttprov azure|gcp` uses the native adapter below. Azure
// needs the region baked/runtime-set here (SECRETS: northeurope).
#define AI_STT_REGION    "northeurope"
// STT primary = Groq ("" = OpenAI multipart => Groq Whisper). The readReply fix
// removed the ~10 s body-read stall that made Groq look slow, so the free Groq
// primary is back; Azure is one `sttprov azure` away. This survives reboot (the
// earlier `sttprov ''` was session-only and reverted to Azure on a reset).
#define AI_STT_PROV      ""
// Azure Speech key — NO baked-in secret: the git-ignored src/secrets.h supplies
// this machine's key via MODEL_KEY_AZURE ("" = no Azure on this build). Used
// when no per-step `sttkey` override is set; the OpenAI/Groq path ignores it
// (it keeps using g_apiKey). Compile-time override still works:
// -D AI_STT_AZURE_KEY='...'.
#ifndef AI_STT_AZURE_KEY
#define AI_STT_AZURE_KEY MODEL_KEY_AZURE
#endif
#define AI_SYS_PROMPT "You are a friendly voice assistant on a small device; your replies are spoken aloud. Keep everyday answers short, but when the user asks for detail, an explanation, a story or a list, give the full answer. Use plain sentences, no markdown."
// C1 failover policy (ROADMAP-voice §5, `allowPaid=false`): never auto-spend.
// The failover loops skip PAID fallbacks when false. Today's three tier
// primaries are all free (groq + the openrouter `:free` rotation), so this is
// the safety gate for the future paid backup (ROADMAP-hardening C3).
#define AI_ALLOW_PAID 0
// Baked-in Groq endpoint (public URL). The dev key comes from the git-ignored
// src/secrets.h (MODEL_KEY_GROQ) — no real key is ever committed. The runtime
// `api`/`key` serial commands override these and persist to NVS, so the defaults
// only apply until you change them. Compile-time override still works:
// -D AI_API_BASE='...' / -D AI_API_KEY='...'.
#ifndef AI_API_BASE
#define AI_API_BASE "https://api.groq.com/openai/v1"
#endif
#ifndef AI_API_KEY
#define AI_API_KEY MODEL_KEY_GROQ
#endif

Freenove_ESP32_WS2812 strip(LED_COUNT, LED_PIN, CHANNEL, TYPE_GRB);

// --- S5 runtime state: the pure automaton owns state/phase/deadlines ---
static const SmConfig kSmCfg = { PTT_HOLD_MS, THINK_STUB_MS, THINK_TIMEOUT_MS };
static SmMachine g_sm;                        // S5: the formal assistant machine
static AssistantState g_lastApplied = ST_COUNT;  // last state pushed to LED/UI/log
static ButtonDebouncer button(30);
static Transcript transcript(8);    // S4: chat panel shows more of the conversation
static LogBuf g_logBuf;             // on-board serial log ring backed by `log`

// --- audio runtime state (the WAV/capture/playback buffers live in audio_io) ---
static bool       g_audioOk    = false;  // ES8311+I2S init result

// --- S3 network runtime state (glue; the pure pieces are uri.h + multipart.h) ---
static bool   g_netOk          = false;  // WiFi has connected at least once
static bool   g_timeSynced     = false;  // NTP epoch is sane
static bool   g_wifiConnecting = false;
static char   g_postUrl[160]   = "";     // runtime POST target (default: NET_POST_URL)
static char   g_jobUrl[256]    = "";     // last job target (for status/logs)

// --- S6 AI pipeline: config + per-job text results ---
static char   g_apiBase[AI_BASE_LEN] = AI_API_BASE;   // pipeline endpoint (http(s) base)
static char   g_apiKey[AI_KEY_LEN]   = AI_API_KEY;    // Bearer token ("" = no auth header)
static char   g_jobUserText[AI_TEXT_LEN]  = "";       // STT output (worker -> loop)
static char   g_jobReplyText[AI_REPLY_LEN] = "";       // LLM output (worker -> loop)
// (v1.40.0) Long answers are spoken in chunks (Groq TTS takes <= 200 chars per
// request). The pipeline speaks chunk 1; while it plays, an NJ_TTS job fetches
// the next chunk, and each finished chunk hands straight over to the next.
static char*    g_speakText    = nullptr;   // the whole reply (PSRAM, AI_REPLY_LEN)
static uint32_t g_speakLen     = 0;
static uint32_t g_speakPos     = 0;         // start of the next chunk to fetch
static uint32_t g_speakNextLen = 0;         // length of the chunk being fetched
static bool     g_speakMore    = false;     // chunks left to play
static bool     g_speakPending = false;     // an NJ_TTS job owns the worker slot
static bool     g_speakWaiting = false;     // a chunk ended, next not ready yet
static uint16_t g_speakPart    = 0;         // 1-based part number now playing
static char     g_speakTier[16] = "";       // tier that answered (C2 spoken tier)
#define SPEAK_GAP_MAX_MS  20000             // give up if a chunk takes longer than this
static void speakStop();                    // defined with the speak logic below

// S6 provider-flex: per-step base overrides ("" = use g_apiBase) + model names.
static char   g_apiStt[AI_BASE_LEN]  = "";            // e.g. Groq (free whisper)
static char   g_apiChat[AI_BASE_LEN] = "";            // e.g. Gemini / OpenRouter
static char   g_apiTts[AI_BASE_LEN]  = "";            // e.g. OpenAI
static char   g_sttModel[64]  = AI_STT_MODEL;
static char   g_chatModel[64] = AI_CHAT_MODEL;
static char   g_ttsModel[64]  = AI_TTS_MODEL;
static char   g_ttsVoice[16]  = AI_TTS_VOICE;
static char   g_ttsHint[24]   = AI_TTS_SPEED_HINT;   // (v1.14.0) Orpheus direction, `ttshint` cmd, NVS
static int    g_spkVolume     = 90;                  // (v1.14.0) codec output 0..100, `volume` cmd, NVS
// Native STT provider switch ("" = OpenAI multipart = Groq primary; "azure"/"gcp" = native).
static char   g_sttProv[12]   = AI_STT_PROV;
static char   g_sttRegion[32] = AI_STT_REGION;
// Phase 2 Models: per-step Bearer keys ("" = use g_apiKey) + selected tier name.
static char   g_sttKey[AI_KEY_LEN]  = "";   // STT/TTS backbone is always Groq (§5.2)
static char   g_chatKey[AI_KEY_LEN] = "";   // e.g. OpenRouter for the HARD tier
static char   g_ttsKey[AI_KEY_LEN]  = "";
static char   g_modelName[16]       = "";   // selected tier; "" = default LOW (echo)
static char   g_jobModel[16]        = "";   // C2: tier the LAST pipeline job answered with ("" = default)
static volatile const char* g_aiHop = "";   // worker diagnostics: STT/LLM/TTS currently in flight
static volatile uint32_t g_jobStackHw = 0;  // worker stack high-water mark (last job)

// C3 mid-pipeline failover policy (ROADMAP-hardening Track C): per-provider
// cooldown windows are SESSION-scoped — they survive job boundaries, so a
// provider that 429'd/refused on the LAST question (PTT or `chat`) is genuinely
// skipped by the NEXT one within the 10 s backoff, and is cleared the moment it
// answers OK (aiPipeRun mutates these through the cfg pointers below).
static AiCooldowns    g_llmCds = {};
static AiTtsCooldowns g_ttsCds = {};
static AiSttCooldowns g_sttCds = {};

// Crash sentinel in RTC backup RAM: it SURVIVES a panic/reboot (the log ring does
// not). Set "in job" before the network task starts, cleared when it finishes; the
// next boot reports "previous boot crashed mid-<hop>" — the definitive answer to
// "did the board die inside the AI pipeline, and where?" even with no live monitor.
RTC_NOINIT_ATTR static uint32_t g_rtcMagic;                 // sanity word
RTC_NOINIT_ATTR static uint32_t g_rtcInJob;                 // 1 = reset while job ran
RTC_NOINIT_ATTR static char     g_rtcHope[4];               // "STT"/"LLM"/"TTS"/"-"
static const uint32_t kRtcMagic = 0xA1D00D01UL;
static char g_bootCrashMsg[48] = "";   // set at boot; shown on the TFT after LVGL init
static volatile bool  g_jobBusy      = false;  // async job task in flight
static volatile bool  g_jobDone      = false;  // job task finished (result ready)
static volatile int   g_jobCode      = 0;      // HTTP status or negative error
static volatile uint8_t* g_jobReply  = nullptr; // owned by the task until claimed
static volatile uint32_t g_jobReplyLen = 0;
static bool   g_netWaitCmd   = false;   // a serial `http`/`post` awaits the result
static bool   g_stubReplay   = false;   // THINK-stub is a `play` replay (true) vs a failure warning (false)

// Forward declaration: full definition below (serial helper shared by every module).
// Needed because allocLvDrawBuf() (the LVGL PSRAM framebuffer helper) calls it.
void logLine(const char* tag, const char* msg);

// Phase 2 Avatar (ROADMAP-face.md): the LVGL face widget is created at the end
// of createUi() and refreshed by the faceCb lv_timer — forward-declared because
// createUi() is defined before createFace()/faceCb() appear below. (v1.16.0)
// faceCycleSkin is likewise called from onButtonRelease (defined earlier).
void faceCycleSkin();
void createFace(void);
void faceCb(lv_timer_t* t);

// v1.28.0 face preset helpers (defined later in this file)
static bool facePresetLoadNVS(const char* name, FacePreset::Settings& s);
static void applyPresetSettings(void);

// --- LVGL display driver state ---
static lv_disp_draw_buf_t draw_buf;
// The partial-flush framebuffer is PURE pixel memory (my_disp_flush just pushes
// it out over SPI) — it has NO DMA-contiguity or stack requirement, so it must
// NOT occupy precious internal SRAM. Allocate PSRAM-first with an internal-heap
// fallback (and a tiny static array as the last resort) so the 25 KB stays out
// of the ~51 KB free internal heap that mbedTLS needs for a TLS session
// (verified 2026-11-29: every HTTPS call failed MBEDTLS_ERR_SSL_ALLOC_FAILED
// until this buffer moved to PSRAM — see ROADMAP-models §5.9 #7).
static lv_color_t* g_lvBuf      = nullptr;  // owned for the session, never freed
static lv_color_t  g_lvBufSmall[64];        // last-resort fallback (degraded UI)
static uint32_t    g_lvBufPx    = TFT_W * 40u;   // px count actually handed to LVGL

// Allocate the LVGL partial-flush draw buffer: PSRAM first, then internal heap,
// then the static small array. Returns the pointer (never null) and sets the
// px count that the caller must pass to lv_disp_draw_buf_init (it must not
// exceed the buffer's real capacity — a 64-px fallback cannot take 12,800).
static lv_color_t* allocLvDrawBuf(void) {
  static const uint32_t kPx = TFT_W * 40u;          // 12,800 px @ 16 bpp = 25 KB
  void* p = heap_caps_malloc(kPx * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  if (!p) p = heap_caps_malloc(kPx * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) {
    g_lvBufPx = (uint32_t)(sizeof(g_lvBufSmall) / sizeof(g_lvBufSmall[0]));
    logLine("LVGL", "draw buf: PSRAM+internal full - using tiny fallback");
    return g_lvBufSmall;
  }
  g_lvBufPx = kPx;
  const bool inPsram = ((uintptr_t)p >= 0x3C000000u && (uintptr_t)p < 0x3E000000u);
  char m[72];
  snprintf(m, sizeof(m), "draw buf: %u KB %s", (unsigned)(kPx * sizeof(lv_color_t) / 1024),
           inPsram ? "PSRAM" : "internal (fallback)");
  logLine("LVGL", m);
  return (lv_color_t*)p;
}

// --- UI objects ---
// (v1.16.0) FULL-SCREEN FACE MODE: the dashboard chrome (title/clock/battery/
// status/chat) is deliberately NO LONGER CREATED — the screen is a single black
// background + the face, plus the AI-error banner. These globals stay NULL by
// design; every mutation path already guards with `if (label)`.
static lv_obj_t* scr         = NULL;
static lv_obj_t* clockLabel  = NULL;   // face mode: not created
static lv_obj_t* dayLabel    = NULL;   // face mode: not created
static lv_obj_t* battLabel   = NULL;   // face mode: not created
static lv_obj_t* statusLabel = NULL;   // face mode: not created
static lv_obj_t* chatCont    = NULL;   // face mode: not created (transcript ring still works)
static lv_obj_t* chatLabel   = NULL;   // face mode: not created
static lv_obj_t* netSubLabel = NULL;   // face mode: not created
static lv_obj_t* warnLabel   = NULL;   // S6: AI-error warning banner (flashes, auto-hides)

// Phase 2 Avatar (ROADMAP-face.md) — v1.25.0: EYES = a smooth, glossy sprite
// face (per the v1.25.0 user feedback that the v1.24.0 flat neon discs "look
// terrible" and "feel far away from ... sprite level animation"; the user
// chose the Anki/Vector style: proper characters with defined pupils,
// shading and per-mood frames that animate).
//
// EYES = one pure `FaceSprite` renderer (src/face_sprite.{h,cpp}) painting
// two glossy eyes into a PSRAM `lv_canvas` (radial-gradient iris, a defined
// dark pupil tracking gaze, a white glint, and an eyelid that blinks /
// squints / droops). The FRAME picker is `FaceSprite::poseFor()`; the canvas
// is repainted only when the pose key changes (blink ~2.8 s, gaze ~800 ms,
// idle breathing always-keyed lighter) and otherwise gently bobs in place.
// The old 20x20 pixel art (blocky 8x upscale) and the flat discs are gone.
//
// Shared around the eyes: the mouth (a small rounded bar that animates in
// every mood — breathing in idle, opening wide with the voice — in a soft
// white, NOT the green tier accent; the v1.24.0 smile `lv_arc` and its blue
// knob were removed), the LISTEN orbit dots and the THINK sweeping ring
// (both keep the tier accent). `face` / a BOOT tap shows the skin
// (persisted in NVS key "fc"); faceCb (~40 ms) updates the face.
static int g_faceSkin = FACE_SKIN_EYES;  // default: the face (user's pick)
// --- EYES: the flat glow-disc sprite canvas (v1.26.0) ---
// (v1.38.0) the canvas is now the FULL screen: the wide-set eyes of
// docs/face_and_mouth.png sit near the screen edges, outside the old
// 240x176 box. Canvas px == screen px. 320*240*2 = 150 KB in PSRAM.
#define FACE_CANVAS_W 320
#define FACE_CANVAS_H 240
#define FACE_CANVAS_X 0
#define FACE_CANVAS_Y 0
// (v1.38.0) the LISTEN orbit dots + THINK ring (tier accent) overlap the new
// wide-set eyes and clutter the minimal kawaii look, so they are off.
#define FACE_ACCENT_WIDGETS 0
#define EYE_IRIS_R    36
// Mouth / shared-widget colour (v1.26.0): the SAME flat cyan as the eye
// discs — the reference look of docs/face.png (a little cyan bar under the
// eyes). NOT the tier accent (v1.24's complaint). The tier accent still
// tints the LISTEN orbit dots + THINK ring.
// v1.28.0: runtime value from the loaded face preset (default kMouthColDef).
static lv_color_t kMouthCol = lv_color_make(166, 221, 211);
// (v1.27.0) kawaii blush: a soft warm pink cheek glow, shown in the
// contented moods (CALM / HAPPY / SURPRISED / ALERT).
// v1.28.0: runtime value from the loaded face preset (default kBlushColDef).
static lv_color_t kBlushCol = lv_color_make(255, 138, 160);
// v1.28.0: runtime face + mood design settings loaded from / saved to JSON.
// Defaults match the shipped v1.27.1 kawaii look.
static FacePreset::Settings g_faceSettings = FacePreset::kDefaultSettings;
static char g_facePresetName[32] = "kawaii";   // current preset name
// (v1.37.0) `face mood <name>` preview pin; -1 = follow the state machine.
static int g_faceMoodPin = -1;
static lv_obj_t*  faceSprite     = NULL;        // the LVGL canvas showing the eyes
static uint16_t*  faceSpriteBuf  = NULL;        // its pixel buffer (PSRAM)
static uint32_t   faceSpriteKey  = 0xFFFFFFFFu; // last-painted pose key (forces first paint)
// --- SHARED widgets (every skin) ---
static lv_obj_t* faceMouthArcObj   = NULL;    // smile / frown arc
static lv_obj_t* faceMouthBar   = NULL;    // flat / open mouth bar (TALK)
static lv_obj_t* faceEarDots[6] = { NULL };// LISTEN orbit dots
static lv_obj_t* faceThink      = NULL;    // THINK: sweeping ring (lv_arc spinner)
static lv_obj_t* faceBlush[2]   = { NULL, NULL };  // (v1.27.0) kawaii cheek blush
static lv_obj_t* faceZzz[kFaceZzzCount] = { NULL };  // (v1.41.0) floating Zs while asleep
static FaceColor g_faceAccent  = { 90, 220, 120 };  // last-applied accent (for blending)
static uint32_t  g_faceStateAt = 0;    // millis() when the current state began (sinceMs)
static AssistantState g_facePrev = ST_IDLE;
static uint32_t  g_faceHappyUntil = 0; // (v1.27.0) millis() the face stays HAPPY (^^) until

static uint32_t  uptimeSec   = 0;
static uint32_t  g_warnUntil = 0;      // S6: millis() until the warning banner hides

// --- battery state (sampled here; mapped by battery.h) ---
static uint32_t lastAdc  = 0;
static float    lastVolt = 0.0f;
static int      lastPct  = 0;

// ------------------------------------------------------------------
// firmware version (dev rule 4): every build is uniquely tagged.
// The SEMANTIC part comes from src/version.h; the auto-generated build
// number + timestamp come from src/version_build.h (tools/version_gate.py).
// ------------------------------------------------------------------
static const char* fwVersionLine() {
  static char v[96];
  snprintf(v, sizeof(v), "%s v%d.%d.%d (build %d, %s)",
           FW_NAME, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH,
           FW_VERSION_BUILD, FW_VERSION_TIME);
  return v;
}
static const char* fwVersionShort() {
  static char v[40];
  snprintf(v, sizeof(v), "v%d.%d.%d b%d",
           FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH, FW_VERSION_BUILD);
  return v;
}

// ------------------------------------------------------------------
// serial helper (reused from L1-L9)
// ------------------------------------------------------------------

void logLine(const char* tag, const char* msg) {
  // Live serial stays byte-identical to before; the SAME line is also pushed
  // into the on-board ring so `log` can dump it later (nobody has to watch the
  // monitor: reproduce -> wait -> type `log` -> paste).
  char line[LogBuf::kLineLen];
  const int n = snprintf(line, sizeof(line), "[%6lu ms] [%s] %s",
                         (unsigned long)millis(), tag, msg);
  // snprintf returns the FULL intended length even when it truncates. Clamp to
  // what it actually wrote (sizeof(line)-1 chars + NUL) so Serial.write never
  // reads past the end of the stack buffer. Before this, a long message (e.g. a
  // full Azure STT URL, ~110 B vs the 96 B buffer) printed stack garbage after
  // the truncated line.
  size_t outLen = (n < 0) ? 0u : (size_t)n;
  if (outLen >= sizeof(line)) outLen = sizeof(line) - 1;
  Serial.write((const uint8_t*)line, outLen);
  Serial.write('\n');
  g_logBuf.push(line);
}

// ------------------------------------------------------------------
// LVGL -> TFT flush (L8, Tutorial Ch.11/12)
// ------------------------------------------------------------------

#if LV_USE_LOG != 0
void my_print(const char* buf) {
  Serial.printf("%s", buf);
  Serial.flush();
}
#endif

void my_disp_flush(lv_disp_drv_t* disp, const lv_area_t* area, lv_color_t* color_p) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;

  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors((uint16_t*)&color_p->full, w * h, true);
  tft.endWrite();

  lv_disp_flush_ready(disp);
}

// ------------------------------------------------------------------
// battery reading (L9 / Ch.5): ADC mV * 2 -> volts; map via battery.h
// ------------------------------------------------------------------

void readBattery(void) {
  lastAdc  = (uint32_t)analogRead(BAT_ADC_PIN);
  lastVolt = analogReadMilliVolts(BAT_ADC_PIN) * 2.0f / 1000.0f;
  lastPct  = batteryPercent(lastVolt);
}

void printBattery(void) {
  Serial.printf("ADC %lu | V = %.3f V (x2) | battery %d %%\n",
                lastAdc, lastVolt, lastPct);
  logLine("BATT", "read done");
}

// ------------------------------------------------------------------
// transcript wiring: push into the ring, mirror onto the TFT label
// ------------------------------------------------------------------

// LVGL's Montserrat_14 glyph table only covers printable ASCII; AI text can
// contain non-ASCII Unicode (e.g. Groq renders "2 + 2 = 4" with U+202F narrow
// no-break spaces). LVGL then warns per glyph per frame and floods the serial
// log (observed live during a `chat` smoke test), so map every byte outside
// printable ASCII to '?' before it reaches the label / transcript ring.
static void sanitizeAscii(char* s) {
  for (unsigned char* p = (unsigned char*)s; p && *p; p++)
    if (*p < 0x20 || *p > 0x7E) *p = '?';
}

void appendTranscript(const char* line) {
  char clean[Transcript::kLineLen];
  strncpy(clean, line ? line : "", sizeof(clean) - 1);
  clean[sizeof(clean) - 1] = '\0';
  sanitizeAscii(clean);
  transcript.push(clean);
  if (chatLabel) {
    lv_label_set_text(chatLabel, transcript.text());
    lv_obj_scroll_to_y(chatCont, LV_COORD_MAX, LV_ANIM_ON);   // v8: clamp to bottom
    // Cheap whole-panel tint by the latest line's role (no per-line styling).
    switch (chatClassify(clean)) {
      case CHAT_ROLE_ASSISTANT:
        lv_obj_set_style_text_color(chatLabel, lv_color_make(140, 255, 160), 0);
        break;
      case CHAT_ROLE_USER:
        lv_obj_set_style_text_color(chatLabel, lv_color_make(120, 200, 255), 0);
        break;
      default:
        lv_obj_set_style_text_color(chatLabel, lv_color_make(200, 200, 200), 0);
        break;
    }
  }
  logLine("TXT", clean);
}

// S4: BOOT tap while idle scrolls the chat panel up (read older lines).
void chatPageUp() {
  if (!chatCont) return;
  lv_obj_scroll_by(chatCont, 0, -CHAT_SCROLL_PX, LV_ANIM_ON);
  logLine("UI", "tap - chat scroll up");
}

// ------------------------------------------------------------------
// state machine wiring: set + LED colour (state_machine.h) + UI line
// ------------------------------------------------------------------

// Push the machine's state to the LED/status/log. Called whenever the machine
// transitions — S5 keeps the decision in the machine; this only renders it.
void applyState(const char* why) {
  uint8_t r, g, b;
  stateRgb(g_sm.state, r, g, b);
  strip.setLedColorData(0, r, g, b);
  strip.show();
  // dev rule 4: keep the flashed version visible on the TFT (in the status row,
  // which is rewritten on every state change but always leaves room before the clock).
  if (statusLabel) lv_label_set_text_fmt(statusLabel, "state: %s | %s",
                                         stateName(g_sm.state), fwVersionShort());
  char msg[48];
  snprintf(msg, sizeof(msg), "state = %s (%s)", stateName(g_sm.state), why);
  logLine("LED", msg);
  g_lastApplied = g_sm.state;   // a handled transition; applyStateIfChanged skips it
}

// applyState() only when the machine actually moved to a new state (catches
// silent drops such as a forced `speak` command with no audio present).
void applyStateIfChanged(const char* why) {
  if (g_sm.state != g_lastApplied) {
    g_lastApplied = g_sm.state;
    applyState(why);
  }
}

// ------------------------------------------------------------------
// audio bring-up (L6 recipe: legacy I2C driver + ES8311 + I2S 16k mono)
// ------------------------------------------------------------------
// audioInit()/capture/playback/VU and their buffers now live in the audio_io
// module (src/audio_io.{h,cpp}); main.cpp only drives the machine + UI.

SmEffect finishRecordingFromMachine(const char* why, uint32_t now);  // S5 machine section
// =================================================================
//  S3 NETWORK MODULE  (Track B - doing)
//
//  WiFi + TLS HTTP(S) client that replaces the S2 THINK stub whenever the
//  network is up and a POST target is configured:
//    - WiFi STA join at boot (L7 recipe) + NTP time sync (clock/date live).
//    - `http` / `ping` serial commands for GET checks (plain + TLS).
//    - push-to-talk now uploads the recording (multipart/form-data from the
//      pure `multipart` module) and SPEAK plays back the WAV the server replies
//      with; offline/error it falls back to the S2 echo. S6 swaps the target
//      for the real OpenAI-compatible STT/LLM/TTS pipeline.
//    - All requests run in a FreeRTOS task so a slow HTTP/TLS exchange never
//      freezes LVGL, the BOOT poll or the serial console. One job at a time.
//  Pure pieces: `uri` (request-target splitter) + `multipart` (upload body
//  layout) - both host-tested. Everything here is hardware/OS glue.
// =================================================================

enum NetJobKind { NJ_NONE, NJ_GET, NJ_POST_WAV, NJ_PIPELINE, NJ_TTS };  // (v1.40.0) NJ_TTS = speak the next chunk

// Why the board is booting right now — printed on every boot so a crash-reboot
// (auto-restart after a panic) is self-evident instead of just a "USB reset"
// sound. The value survives the reboot (RTC backup RAM).
static const char* resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "PANIC (crash: exception / possible stack overflow)";
    case ESP_RST_INT_WDT:   return "interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "task watchdog timeout";
    case ESP_RST_WDT:       return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep exit";
    case ESP_RST_BROWNOUT:  return "brownout / power glitch";
    case ESP_RST_USB:       return "USB peripheral reset";
    case ESP_RST_JTAG:      return "JTAG reset";
    default:                return "unknown/other";
  }
}

// --- WiFi (STA client, L7 pattern + serial-diagnosable refuses) ---

static const char* wlText(wl_status_t s) {
  switch (s) {
    case WL_IDLE_STATUS:     return "idle";
    case WL_NO_SSID_AVAIL:   return "no-ssid";
    case WL_CONNECTED:       return "connected";
    case WL_CONNECT_FAILED:  return "connect-failed";
    case WL_CONNECTION_LOST: return "connection-lost";
    case WL_DISCONNECTED:    return "disconnected";
    default:                 return "?";
  }
}

static const char* wifiReasonText(uint8_t reason) {
  switch (reason) {
    case 1:  return "unspecified";
    case 2:  return "auth expired";
    case 3:  return "auth leave";
    case 4:  return "assoc expired";
    case 5:  return "assoc too many";
    case 6:  return "not authed";
    case 7:  return "not assoced";
    case 8:  return "assoc leave";
    case 15: return "4-way handshake timeout (bad password / wrong auth)";
    case 16: return "IE in 4-way differs";
    case 18: return "group key timeout";
    case 24: return "EAPOL failed";
    case 25: return "SAE wrong key (password?)";
    case 26: return "cipher suite rejected";
    case 200: return "MIC failure -> wrong password!";
    case 201: return "AP not found / no ssid";
    case 202: return "auth fail";
    case 203: return "assoc fail";
    default:  return "?";
  }
}

static void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
    logLine("WIFI", "event: STA connected to AP");
  } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    uint8_t r = info.wifi_sta_disconnected.reason;
    char msg[64];
    snprintf(msg, sizeof(msg), "event: STA disconnected, reason %u (%s)", r, wifiReasonText(r));
    logLine("WIFI", msg);
  } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    logLine("WIFI", "event: got IP from AP");
    g_netOk = true;
  }
}

// --- UI subtitle: WiFi/IP/clock state (cheap; only when it changes) ---

static char g_lastSub[64] = "";
static void refreshNetSub() {
  char s[64];
  if (WiFi.status() == WL_CONNECTED) {
    snprintf(s, sizeof(s), "S6 AI | %s%s",
             WiFi.localIP().toString().c_str(), g_timeSynced ? " | clock" : "");
  } else {
    snprintf(s, sizeof(s), "S6 AI | no wifi");
  }
  if (strcmp(s, g_lastSub) != 0) {
    strlcpy(g_lastSub, s, sizeof(g_lastSub));
    if (netSubLabel) lv_label_set_text(netSubLabel, s);
  }
}

// --- NTP: real clock + date once WiFi is up (configTime from Arduino.h) ---

static bool epochSane(time_t t) { return t > 1000000000L; }  // after 2001

static void ntpSync() {
  configTime(TZ_OFFSET_SEC, 0, "pool.ntp.org", "time.nist.gov");
  uint32_t t0 = millis();
  while (millis() - t0 < NTP_SYNC_MS) {
    if (epochSane(time(nullptr))) break;
    delay(200);
  }
  g_timeSynced = epochSane(time(nullptr));
  logLine("NTP", g_timeSynced ? "time sync OK - local clock live"
                              : "time sync FAILED - using uptime clock");
  refreshNetSub();
}

// Join the network (bounded, blocking - boot and manual `wifi` only).
static void wifiConnect() {
  if (g_wifiConnecting) return;
  g_wifiConnecting = true;
  char msg[64];
  snprintf(msg, sizeof(msg), "connecting to %s", WIFI_SSID);
  logLine("WIFI", msg);
  WiFi.setSleep(false);   // no modem sleep: steadier current draw -> fewer power dips
                          // (board is USB-powered; TLS at startup = the biggest spike)
  WiFi.disconnect(true, true);          // clean slate (L7)
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < WIFI_TIMEOUT_MS) {
    delay(200);
  }
  g_wifiConnecting = false;
  if (WiFi.status() == WL_CONNECTED) {
    g_netOk = true;
    snprintf(msg, sizeof(msg), "connected - IP %s (rssi %d dBm)",
             WiFi.localIP().toString().c_str(), WiFi.RSSI());
    logLine("WIFI", msg);
    if (!g_timeSynced) ntpSync();       // boot + after long offline gaps
  } else {
    g_netOk = false;
    logLine("WIFI", "connect FAILED - type 'wifi' to retry");
  }
  refreshNetSub();
}

// Passive reconnect while idle: never inside a session (state != IDLE).
static void wifiMaintain() {
  if (g_wifiConnecting || WiFi.status() == WL_CONNECTED) return;
  if (g_sm.state != ST_IDLE) return;
  static uint32_t lastTry = 0;
  if (millis() - lastTry >= WIFI_RETRY_MS) {
    lastTry = millis();
    wifiConnect();
  }
}

// Fast "can we actually route to the AI host?" probe — a bounded TCP connect to
// the base host:port. This is the missing check for the classic "WiFi says
// connected but there's no internet": association is fine (WL_CONNECTED) yet
// every pipeline hop stalls on a connect timeout (30 s each) and the THINK
// deadline fires as a misleading "AI timeout". Fail here in ~3 s instead.
static bool aiHostReachable(const char* base) {
  Uri u;
  if (!base || !base[0] || !uriParse(base, u) || !u.host[0]) return false;
  NetworkClient c;
  c.setTimeout(AI_PROBE_TIMEOUT_MS);
  const uint16_t port = u.port ? u.port : (uint16_t)(u.tls ? 443 : 80);
  const bool ok = c.connect(u.host, port);
  c.stop();
  if (ok) logLine("NET", "AI host reachable (tcp ok)");
  return ok;
}

// --- status print (`ip` / `net`) ---

static void printNetInfo() {
  wl_status_t s = WiFi.status();
  Serial.printf("WiFi status : %s (%d)\n", wlText(s), (int)s);
  if (s == WL_CONNECTED) {
    Serial.printf("  SSID     : %s\n", WiFi.SSID().c_str());
    Serial.printf("  IP       : %s\n", WiFi.localIP().toString().c_str());
    Serial.printf("  Gateway  : %s\n", WiFi.gatewayIP().toString().c_str());
    Serial.printf("  RSSI     : %d dBm\n", WiFi.RSSI());
  }
  Serial.printf("NTP        : %s\n", g_timeSynced ? "synced" : "not synced");
  Serial.printf("Post URL   : %s\n", g_postUrl[0] ? g_postUrl : "(none)");
  Serial.printf("Last job   : %s\n", g_jobUrl[0] ? g_jobUrl : "-");
  Serial.printf("Net job    : %s\n", g_jobBusy ? "busy" : "idle");
  Serial.printf("AI base    : %s\n", g_apiBase[0] ? g_apiBase : "(none - use 'api <url>')");
  Serial.printf("  stt : %s\n", g_apiStt[0] ? g_apiStt : "(= base)");
  Serial.printf("  chat: %s\n", g_apiChat[0] ? g_apiChat : "(= base)");
  Serial.printf("  tts : %s\n", g_apiTts[0] ? g_apiTts : "(= base)");
  Serial.printf("AI key     : %s\n", g_apiKey[0] ? "<set>" : "(none - use 'key <k>')");
  Serial.printf("AI models  : stt=%s chat=%s tts=%s voice=%s\n",
                g_sttModel, g_chatModel, g_ttsModel, g_ttsVoice);
  Serial.printf("STT prov   : %s%s%s%s\n",
                g_sttProv[0] ? g_sttProv : "openai-multipart",
                g_sttProv[0] ? " (region " : "",
                g_sttProv[0] ? g_sttRegion : "",
                g_sttProv[0] ? ")" : "");
  Serial.printf("AI reach   : %s\n",
                !g_apiBase[0] ? "- (no base set)" :
                (aiHostReachable(g_apiStt[0] ? g_apiStt : g_apiBase)
                   ? "yes (tcp connect ok)" : "NO - check router / internet"));
}

// 32 KB (32768), INTERNAL DRAM: the S6 pipeline's STT hop stacks aiPipeRun's
// url[208] on top of ngPostHdr's Uri + HTTPClient + NetworkClientSecure
// (mbedTLS), plus the ~100 KB multipart body upload and readReply's stream read.
// The stack MUST live in internal RAM: on this build a plain malloc() of a large
// NET_JOB_STACK lands in PSRAM, and a FreeRTOS task running on a PSRAM stack
// (without CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY) wedges the whole board
// during the STT hop's heavy PSRAM/TLS traffic - reproduced live in v1.5.2 build
// 7 (64 KB stack in PSRAM froze right after the STT reply, then PANIC: "prev
// boot CRASHED in AI job (hop STT)"). Measured stack use is only ~2-4 KB even on
// a TLS GET, so 32 KB internal is a huge margin and leaves ~70 KB internal free.
// Runs on CORE 1: core 0 is WiFi/lwIP + the task-watchdog idle check
// (CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0), so a long TLS hold on core 0
// could trip the WDT panic+reboot. Core 1 avoids that entirely.
#define NET_JOB_STACK 32768UL

// --- async job task: one HTTP request at a time on a worker (core 1) ---
//
// The loop never blocks on the network: it snapshots the job into a heap
// struct (NetJobIn), spawns a task which owns everything it allocates, and
// polls the volatile g_jobBusy/g_jobDone flags. The reply buffer is owned by
// the task until the loop claims it (netJobTakeReply) or discards it
// (netJobDiscardResult) once the task has finished.

struct NetJobIn {
  NetJobKind kind;
  char       url[256];
  uint8_t*   wav;        // owned: copy of the recording for NJ_POST_WAV
  uint32_t   wavLen;
  const char* text;      // (v1.40.0) NJ_TTS: chunk of g_speakText (not owned)
  uint32_t   textLen;
};

// HTTP transport (readReply + GET/POST implementation) moved to the net_http
// module (src/net_http.{h,cpp}): ngHttpGet()/ngPostWav()/ngPostHdr()/ngPost().

// Transport + auth helpers moved to src/net_http.{h,cpp} (ngPostHdr / ngPost).

// The STT -> LLM -> TTS pipeline moved to src/ai_pipe.cpp (aiPipeRun). The async
// worker (netWorker below) snapshots the AI config into an AiPipeCfg and calls
// it: hop timings are now per-hop, and every failure logs the provider plus a
// sanitised server-body snippet (401/403/429 self-explain).

// Persistent network-worker infrastructure (2026-11-29 fix). The 48 KB task
// stack is reserved ONCE (setup) and the task lives forever, so a 48 KB
// internal-RAM stack never has to be (re)allocated per job. The old
// create-a-task-per-job code failed with "xTaskCreatePinnedToCore failed" right
// after a chat/TLS job fragmented internal RAM (observed live: a `ping` GET
// immediately after a `chat` POST did not start). Jobs are handed to the worker
// one at a time through the shared g_netJob slot + the g_jobReady binary
// semaphore; the semaphore give/take also orders the shared-slot access.
static StaticTask_t      g_netTcb;
static uint8_t*          g_netStack    = nullptr;   // NET_JOB_STACK bytes, reserved once
static SemaphoreHandle_t g_jobReady    = nullptr;
static NetJobIn          g_netJob;                  // shared one-job-at-a-time slot
static bool              g_netWorkerUp = false;

// (v1.40.0) The live AI config for one network job, shared by the pipeline
// and the TTS continuation jobs. `sel` must outlive the job (caller's frame).
static void fillPipeCfg(AiPipeCfg& cfg, ModelEntry& sel, const char* tierName) {
  sel = modelByName(tierName ? tierName : "");
  cfg = AiPipeCfg{};
  // C1: resolve the registry tier for this job ("" -> default LOW / echo)
  // and pass the allowPaid policy. `sel` lives on this stack frame and is
  // only dereferenced inside aiPipeRun below, which runs synchronously.
  cfg.entry    = &sel;
  cfg.allowPaid = (AI_ALLOW_PAID != 0);
  cfg.apiBase   = g_apiBase;
  cfg.apiStt    = g_apiStt;
  cfg.apiChat   = g_apiChat;
  cfg.apiTts    = g_apiTts;
  cfg.sttProv   = g_sttProv;
  cfg.sttRegion = g_sttRegion;
  cfg.sttKey    = g_sttKey;
  cfg.chatKey   = g_chatKey;
  cfg.ttsKey    = g_ttsKey;
  cfg.aiKey     = g_apiKey;
  cfg.sttModel  = g_sttModel;
  cfg.chatModel = g_chatModel;
  cfg.ttsModel  = g_ttsModel;
  cfg.ttsVoice  = g_ttsVoice;
  cfg.ttsHint   = g_ttsHint;
  // (v1.39.0) the v1.36.0 TTS provider chain was never wired here, so these
  // were uninitialised -> PANIC in the TTS hop. "" = auto chain; Azure/GCP
  // have no proxy base on the device yet, so the chain lands on Groq.
  cfg.ttsProv     = "";
  cfg.apiTtsAzure = "";
  cfg.apiTtsGcp   = "";
  cfg.sysPrompt = AI_SYS_PROMPT;
  cfg.azureKey  = AI_STT_AZURE_KEY;
  // C3: the pipeline enforces the SAME wall-clock THINK budget the machine
  // uses (40 s), and the cooldown windows are session-owned (survive this
  // job — PTT and `chat` share them).
  cfg.budgetMs  = THINK_TIMEOUT_MS;
  cfg.sttCds    = &g_sttCds;
  cfg.llmCds    = &g_llmCds;
  cfg.ttsCds    = &g_ttsCds;
}

static void netWorker(void* param) {
  for (;;) {
    if (g_jobReady == nullptr ||
        xSemaphoreTake(g_jobReady, portMAX_DELAY) != pdTRUE) {
      vTaskDelay(10);
      continue;
    }
    NetJobIn* in = &g_netJob;   // shared one-job-at-a-time slot
    int code = 0;
    uint8_t* reply = nullptr;
    uint32_t replyLen = 0;
    const uint32_t job0 = millis();
    logLine("NET", "worker: job started");   // first marker from the task itself
    {  // start-of-job stack/heap snapshot (crashes on the first hop lose the end-of-job one)
      char m[72];
      snprintf(m, sizeof(m), "worker stack current %u B, heap %lu B free",
               (unsigned)uxTaskGetStackHighWaterMark(NULL),
               (unsigned long)ESP.getFreeHeap());
      logLine("NET", m);
    }
    if (in->kind == NJ_GET) {
      code = ngHttpGet(in->url, &reply, replyLen);
    } else if (in->kind == NJ_POST_WAV) {
      code = ngPostWav(in->url, in->wav, in->wavLen, &reply, replyLen);
    } else if (in->kind == NJ_PIPELINE) {
      // Snapshot the live AI config for THIS job so the pipeline never races the
      // serial commands (single job at a time means this is a plain copy).
      AiPipeCfg cfg{};   // (v1.39.1) value-init: no field is ever stack garbage
      ModelEntry sel;
      fillPipeCfg(cfg, sel, g_modelName);
      char tierUsed[16];               // C2: receives the per-question spoken tier (if any)
      code = aiPipeRun(cfg, g_aiHop, g_rtcHope, logLine,
                       aiPlatDevice(), aiHttpDevice(),
                       in->wav, in->wavLen,
                       g_jobUserText, sizeof(g_jobUserText),
                       g_jobReplyText, sizeof(g_jobReplyText),
                       &reply, replyLen,
                       tierUsed, sizeof(tierUsed));   // C2: per-question spoken tier
      strlcpy(g_jobModel, tierUsed, sizeof(g_jobModel)); // C2: -> A: (tier) transcript label
    } else if (in->kind == NJ_TTS) {
      // (v1.40.0) speak the next chunk of the reply that is already playing.
      // Same tier as the answer (g_speakTier), same provider chain.
      AiPipeCfg cfg{};
      ModelEntry sel;
      fillPipeCfg(cfg, sel, g_speakTier[0] ? g_speakTier : g_modelName);
      code = aiTtsRun(cfg, g_aiHop, g_rtcHope, logLine,
                      aiPlatDevice(), aiHttpDevice(),
                      in->text, in->textLen, &reply, replyLen);
    }
    if (in->wav) free(in->wav);
    g_jobCode = code;
    g_jobReply = reply;
    g_jobReplyLen = replyLen;
    g_jobDone = true;
    g_jobBusy = false;
    g_jobStackHw = uxTaskGetStackHighWaterMark(NULL);   // headroom proof (sm dump)
    g_rtcInJob = 0;                                     // job finished cleanly -> clear sentinel
    {
      char m[96];   // one greppable summary line per job (pipeline or HTTP)
      snprintf(m, sizeof(m), "job done: code %d | %u B reply | +%lu ms",
               code, (unsigned)(reply ? replyLen : 0), (unsigned long)(millis() - job0));
      logLine("NET", m);
    }
    {
      char hw[72];
      snprintf(hw, sizeof(hw), "worker stack high-water %u B (of %lu)",
               (unsigned)g_jobStackHw, (unsigned long)NET_JOB_STACK);
      logLine("NET", hw);          // lands in the on-board log ring too
    }
  }
}

// --- job lifecycle (loop side) ---

static bool netJobBusy()      { return g_jobBusy; }
static bool netJobHasResult() { return g_jobDone && !g_jobBusy; }

// Free a finished-but-unclaimed reply (cancelled session, finished cmd).
static void netJobDiscardResult() {
  if (g_jobBusy) return;
  g_jobDone = false;
  uint8_t* r = const_cast<uint8_t*>(g_jobReply);
  if (r) free(r);
  g_jobReply = nullptr;
  g_jobReplyLen = 0;
}

// Claim a finished reply; ownership transfers to the caller.
static uint8_t* netJobTakeReply(uint32_t& len) {
  if (g_jobBusy || !g_jobDone) return nullptr;
  g_jobDone = false;
  uint8_t* r = const_cast<uint8_t*>(g_jobReply);
  len = g_jobReplyLen;
  g_jobReply = nullptr;
  g_jobReplyLen = 0;
  return r;
}

// Snapshot + spawn one job. Only returns true when it actually started.
static bool netJobStart(NetJobKind kind, const char* url,
                        const uint8_t* wav, uint32_t wavLen,
                        const char* text = nullptr, uint32_t textLen = 0) {
  // Diagnostic: every earlier failure path returned false SILENTLY, which made a
  // non-starting job (e.g. the `ping`/`http` GET after a chat) indistinguishable
  // from "just didn't run". Log the actual reason so a live capture pins it.
  if (g_jobBusy) { logLine("NET", "netJobStart: job already running - not started"); return false; }
  if (WiFi.status() != WL_CONNECTED) { logLine("NET", "netJobStart: wifi not connected - not started"); return false; }
  if (g_jobDone) netJobDiscardResult();          // free an unconsumed leftover
  NetJobIn* in = &g_netJob;      // shared one-job-at-a-time slot (persistent worker)
  in->kind = kind;
  strlcpy(in->url, url, sizeof(in->url));
  strlcpy(g_jobUrl, url, sizeof(g_jobUrl));
  in->wav = nullptr;
  in->wavLen = wavLen;
  in->text = text;          // (v1.40.0) NJ_TTS chunk (points into g_speakText)
  in->textLen = textLen;
  if (wav && wavLen) {
    in->wav = (uint8_t*)heap_caps_malloc(wavLen, MALLOC_CAP_SPIRAM);
    if (!in->wav) in->wav = (uint8_t*)malloc(wavLen);
    if (!in->wav) { logLine("NET", "netJobStart: malloc wav copy failed"); return false; }
    memcpy(in->wav, wav, wavLen);
  }
  g_jobCode = 0;
  g_jobReply = nullptr;
  g_jobReplyLen = 0;
  g_jobUserText[0] = '\0';          // S6: clear any prior pipeline text
  g_jobReplyText[0] = '\0';
  g_jobModel[0] = '\0';             // C2: no stale per-question tier on the next label
  g_jobDone = false;
  g_jobBusy = true;
  if (!g_netWorkerUp || g_jobReady == nullptr) {
    if (in->wav) free(in->wav);
    g_jobBusy = false;
    logLine("NET", "netJobStart: worker not armed - job not started");
    return false;
  }
  xSemaphoreGive(g_jobReady);       // wake the persistent worker with this job
  return true;
}

// --- S6 AI config persistence (NVS) ---
//
// The api/key/model setup used to be RAM-only: every power-cycle or reflash
// silently dropped the board back to the echo fallback (startThinkJob returns
// false -> PH_THINK_STUB) until the user re-typed `api <url>` / `key <k>`.
// Save the whole AI config to NVS on every change and restore it at boot so
// the pipeline stays armed across reboots.
static void aiConfigLoad() {
  Preferences p;
  if (!p.begin("ai", true)) return;                 // read-only open
  String s;
  s = p.getString("base", String(g_apiBase));  if (s.length()) strlcpy(g_apiBase,  s.c_str(), sizeof(g_apiBase));
  s = p.getString("key",  String(g_apiKey));   if (s.length()) strlcpy(g_apiKey,   s.c_str(), sizeof(g_apiKey));
  s = p.getString("stt",  String(g_apiStt));   if (s.length()) strlcpy(g_apiStt,   s.c_str(), sizeof(g_apiStt));
  s = p.getString("chat", String(g_apiChat));  if (s.length()) strlcpy(g_apiChat,  s.c_str(), sizeof(g_apiChat));
  s = p.getString("tts",  String(g_apiTts));   if (s.length()) strlcpy(g_apiTts,   s.c_str(), sizeof(g_apiTts));
  s = p.getString("sm",   String(g_sttModel)); if (s.length()) strlcpy(g_sttModel, s.c_str(), sizeof(g_sttModel));
  s = p.getString("cm",   String(g_chatModel));if (s.length()) strlcpy(g_chatModel,s.c_str(), sizeof(g_chatModel));
  s = p.getString("tm",   String(g_ttsModel)); if (s.length()) strlcpy(g_ttsModel, s.c_str(), sizeof(g_ttsModel));
  s = p.getString("vo",   String(g_ttsVoice)); if (s.length()) strlcpy(g_ttsVoice, s.c_str(), sizeof(g_ttsVoice));
  s = p.getString("st",   String(g_sttKey));   if (s.length()) strlcpy(g_sttKey,    s.c_str(), sizeof(g_sttKey));
  s = p.getString("ct",   String(g_chatKey));  if (s.length()) strlcpy(g_chatKey,   s.c_str(), sizeof(g_chatKey));
  s = p.getString("tt",   String(g_ttsKey));   if (s.length()) strlcpy(g_ttsKey,    s.c_str(), sizeof(g_ttsKey));
  s = p.getString("mn",   String(g_modelName));if (s.length()) strlcpy(g_modelName, s.c_str(), sizeof(g_modelName));
  s = p.getString("sp",   String(g_sttProv));  if (s.length()) strlcpy(g_sttProv,   s.c_str(), sizeof(g_sttProv));
  s = p.getString("sr",   String(g_sttRegion));if (s.length()) strlcpy(g_sttRegion, s.c_str(), sizeof(g_sttRegion));
  s = p.getString("post", String(g_postUrl));  if (s.length()) strlcpy(g_postUrl,  s.c_str(), sizeof(g_postUrl));
  // (v1.14.0) hint: only restore when the key EXISTS so a stored "" (hint
  // disabled) survives a reboot instead of silently reverting to the default.
  if (p.isKey("dh")) { s = p.getString("dh", ""); strlcpy(g_ttsHint, s.c_str(), sizeof(g_ttsHint)); }
  g_spkVolume = p.getInt("vl", g_spkVolume);   if (g_spkVolume < 0 || g_spkVolume > 100) g_spkVolume = 90;
  // (v1.16.0) persisted face skin ("fc"); invalid stored values fall back.
  // (v1.22.0) EYES is the only skin, so any stored index maps to it.
  g_faceSkin = p.getInt("fc", FACE_SKIN_EYES);
  if (g_faceSkin < 0 || g_faceSkin >= kFaceSkinCount) g_faceSkin = FACE_SKIN_EYES;
  p.end();
}

static void aiConfigSave() {
  Preferences p;
  if (!p.begin("ai", false)) return;                // read-write
  p.putString("base", g_apiBase);
  p.putString("key",  g_apiKey);
  p.putString("stt",  g_apiStt);
  p.putString("chat", g_apiChat);
  p.putString("tts",  g_apiTts);
  p.putString("sm",   g_sttModel);
  p.putString("cm",   g_chatModel);
  p.putString("tm",   g_ttsModel);
  p.putString("vo",   g_ttsVoice);
  p.putString("st",   g_sttKey);
  p.putString("ct",   g_chatKey);
  p.putString("tt",   g_ttsKey);
  p.putString("mn",   g_modelName);
  p.putString("sp",   g_sttProv);
  p.putString("sr",   g_sttRegion);
  p.putString("post", g_postUrl);
  p.putString("dh",   g_ttsHint);
  p.putInt("vl",      g_spkVolume);
  p.putInt("fc",      g_faceSkin);    // (v1.16.0) face skin
  p.end();
}

// --- S6 AI config commands: bases (api/apistt/apichat/apitts), key, chatmodel ---

static void setApiBase(char* dst, size_t cap, const char* url, const char* tag) {
  if (url && url[0]) {
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
      char tmp[AI_BASE_LEN];
      snprintf(tmp, sizeof(tmp), "http://%s", url);   // bare host -> http for LAN test
      strlcpy(dst, tmp, cap);
    } else {
      strlcpy(dst, url, cap);
    }
    char msg[AI_BASE_LEN + 32];
    snprintf(msg, sizeof(msg), "%s base = %s", tag, dst);
    logLine("AI", msg);
  } else {
    dst[0] = '\0';
    char msg[48];
    snprintf(msg, sizeof(msg), "%s base cleared", tag);
    logLine("AI", msg);
  }
  if (dst == g_apiBase) refreshNetSub();
  aiConfigSave();
}

void runApiCmd(const char* url)     { setApiBase(g_apiBase, sizeof(g_apiBase), url, "AI"); }
void runApiSttCmd(const char* url)  { setApiBase(g_apiStt,  sizeof(g_apiStt),  url, "STT"); }
void runApiChatCmd(const char* url) { setApiBase(g_apiChat, sizeof(g_apiChat), url, "CHAT"); }
void runApiTtsCmd(const char* url)  { setApiBase(g_apiTts,  sizeof(g_apiTts),  url, "TTS"); }

void runChatModelCmd(const char* m) {
  strlcpy(g_chatModel, (m && m[0]) ? m : AI_CHAT_MODEL, sizeof(g_chatModel));
  logLine("AI", g_chatModel);
  aiConfigSave();
}

void runSttModelCmd(const char* m) {
  strlcpy(g_sttModel, (m && m[0]) ? m : AI_STT_MODEL, sizeof(g_sttModel));
  logLine("AI", g_sttModel);
  aiConfigSave();
}

void runTtsModelCmd(const char* m) {
  strlcpy(g_ttsModel, (m && m[0]) ? m : AI_TTS_MODEL, sizeof(g_ttsModel));
  logLine("AI", g_ttsModel);
  aiConfigSave();
}

void runVoiceCmd(const char* v) {
  strlcpy(g_ttsVoice, (v && v[0]) ? v : AI_TTS_VOICE, sizeof(g_ttsVoice));
  logLine("AI", g_ttsVoice);
  aiConfigSave();
}

// (v1.14.0) `ttshint [fast|cheerful|excited|whispers|slow|none]` — runtime
// Orpheus delivery direction for the SPOKEN text (the v1.13.0 cadence hint,
// now user-tunable + NVS-persisted so it can be A/B'd on hardware without a
// rebuild). Only the provider's DOCUMENTED bracket tags are accepted (an
// unknown "[x] " would otherwise be spoken literally by the TTS model).
void runTtsHintCmd(const char* v) {
  static const char* const kDirs[] = {
    "fast", "cheerful", "excited", "whispers", "laughs", "sighs",
    "angry", "sad", "yells", "slow"
  };
  if (!v || !v[0] || strcmp(v, "none") == 0 || strcmp(v, "off") == 0) {
    g_ttsHint[0] = '\0';
    logLine("AI", "tts hint = none (provider default cadence)");
    aiConfigSave();
    return;
  }
  for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); i++) {
    if (strcasecmp(v, kDirs[i]) == 0) {
      snprintf(g_ttsHint, sizeof(g_ttsHint), "[%s] ", kDirs[i]);
      logLine("AI", g_ttsHint);
      aiConfigSave();
      return;
    }
  }
  logLine("AI", "unknown tts hint (try fast | cheerful | excited | whispers | slow | none)");
}

// (v1.14.0) `volume [0-100]` — live codec output DAC volume, NVS-persisted.
// The speaker level is the last unverified variable in the "sounds natural
// like the PC" path (the TTS track peaks ~-1.8 dBFS; at volume 90 the codec +
// amp can add grit), so tune it by ear without a rebuild.
void runVolumeCmd(const char* v) {
  if (!v || !v[0]) {
    char m[48];
    snprintf(m, sizeof(m), "output volume = %d", g_spkVolume);
    logLine("AUDIO", m);
    return;
  }
  const int n = atoi(v);
  if (n < 0 || n > 100) { logLine("AUDIO", "volume 0..100"); return; }
  g_spkVolume = n;
  audioSetVolume(g_spkVolume);
  aiConfigSave();
}

void runKeyCmd(const char* key) {
  strlcpy(g_apiKey, key ? key : "", sizeof(g_apiKey));
  logLine("AI", g_apiKey[0] ? "api key set" : "api key cleared");
  aiConfigSave();
}

// Native STT provider switch: "" (OpenAI multipart / echo), "azure" or "gcp".
void runSttProvCmd(const char* v) {
  if (v && v[0] &&
      strcmp(v, "azure") != 0 && strcmp(v, "gcp") != 0 && strcmp(v, "auto") != 0) {
    logLine("AI", "sttprov: use 'azure' | 'gcp' | (empty = OpenAI multipart)");
    return;
  }
  // "" and "auto" both mean the OpenAI-compatible multipart path (Groq / echo).
  strlcpy(g_sttProv, (v && v[0] && strcmp(v, "auto") != 0) ? v : "", sizeof(g_sttProv));
  logLine("AI", g_sttProv[0] ? g_sttProv : "sttprov = OpenAI multipart (groq/echo)");
  aiConfigSave();
}

void runSttRegionCmd(const char* r) {
  strlcpy(g_sttRegion, (r && r[0]) ? r : AI_STT_REGION, sizeof(g_sttRegion));
  logLine("AI", g_sttRegion);
  aiConfigSave();
}

// `chat <text>`: run ONLY the LLM step synchronously and print the reply — the
// quick way to verify a chat provider + key without recording audio.
void runChatCmd(const char* text) {
  if (!text || !text[0]) { logLine("AI", "usage: chat <text>"); return; }
  if (WiFi.status() != WL_CONNECTED) { logLine("AI", "no wifi"); return; }
  const char* base = g_apiChat[0] ? g_apiChat : g_apiBase;
  if (base[0] == '\0') { logLine("AI", "no chat base - set 'api' or 'apichat'"); return; }
  char url[AI_BASE_LEN + 48];
  if (!apiEndpointUrl(base, AI_CHAT_PATH, url, sizeof(url))) { logLine("AI", "bad url"); return; }
#if LOG_HTTP_INFORMATION
  logLine("AI", url);                       // which endpoint we're hitting
#endif
  char body[1024]; size_t bodyLen = 0;
  if (!apiBuildChat(body, sizeof(body), bodyLen, g_chatModel, AI_SYS_PROMPT, text)) {
    logLine("AI", "body build failed");
    return;
  }
  uint8_t* resp = nullptr; uint32_t respLen = 0;
  int code = ngPost(url, (const uint8_t*)body, (uint32_t)bodyLen,
                    "application/json", g_chatKey[0] ? g_chatKey : g_apiKey,
                    AI_JSON_CAP, &resp, respLen);
  // Long replies are clipped to the buffer, not discarded (apiJsonStringSoft):
  // the old `char out[AI_TEXT_LEN]`=112 made any real answer a "no reply".
  char* out = (char*)malloc(AI_REPLY_LEN);
  if (!out) {
    if (resp) free(resp);
    logLine("AI", "chat: out of memory");
    return;
  }
  bool truncated = false;
  bool ok = (code > 0 && code < 400 && resp &&
             apiJsonStringSoft((const char*)resp, respLen, "content",
                               out, AI_REPLY_LEN, &truncated));
  if (!ok) {
    const AiResult cls = aiClassify(code);
    if (aiResultRetryable(cls)) {
      // C1: the motivating live case — Groq refused with HTTP -1 (transport)
      // while the WAN was fine. Never surface that as a bare "AI error": say
      // the class + the fix (wait out the cooldown / insert a key, or a
      // pipeline session will fail over to the next provider automatically).
      if (resp) free(resp);
      char msg[128];
      snprintf(msg, sizeof(msg), "chat failed (code %d, %s) - provider refused; a record/PTT session fails over to the next provider",
               code, aiResultName(cls));
      logLine("AI", msg);
      free(out);
      return;
    }
    // include the server's error body so 400/401/403/404 are self-explanatory
    char msg[128];
    if (resp) {
      char head[80];
      size_t show = respLen < sizeof(head) - 1 ? respLen : sizeof(head) - 1;
      memcpy(head, resp, show);
      head[show] = '\0';
      for (size_t i = 0; i < show; i++) {
        if ((unsigned char)head[i] < 0x20 && head[i] != '\n' && head[i] != '\r' && head[i] != '\t')
          head[i] = '.';
      }
      snprintf(msg, sizeof(msg), "chat failed (code %d) %s", code, head);
    } else {
      snprintf(msg, sizeof(msg), "chat failed (code %d)", code);
    }
    logLine("AI", msg);
    if (resp) free(resp);
    free(out);
    return;
  }
  if (resp) free(resp);
  if (truncated) logLine("AI", "chat reply clipped to buffer");
  logLine("AI", out);
  char a[Transcript::kLineLen + 4];
  snprintf(a, sizeof(a), "A: %s", out);
  appendTranscript(a);
  free(out);
}

// ---------------------------------------------------------------------------
// Phase 2 Models (routing): `model` / `ask` — applies a registry tier to the
// SAME per-step NVS fields the S6 pipeline reads (one config surface, §5.3).
// Groq is the STT/TTS backbone for every tier (§5.2); only the LLM step's
// provider changes (Groq LOW/MEDIUM, OpenRouter HARD, Gemini = future slot).
// ---------------------------------------------------------------------------

// Short, safe status label for a step's *effective* key source (never prints the
// key itself). `bakedDefault` = the step uses a compile-time key when the
// per-step key is empty (e.g. Azure Speech via AI_STT_AZURE_KEY).
static const char* keyLabel(const char* stepKey, bool bakedDefault = false) {
  if (stepKey && stepKey[0]) return "<per-step>";
  if (bakedDefault) return "<baked>";
  return g_apiKey[0] ? "<api-key>" : "(none)";
}

static void applyModel(const ModelEntry& e) {
  const char* groqBase = providerBaseUrl(Provider::GROQ);
  const char* groqKey  = providerApiKey(Provider::GROQ);

  // STT: primary is now Azure (native adapter, AI_STT_AZURE_KEY) — don't force
  // the Groq key into g_sttKey here, or Azure would 401. TTS stays on Groq.
  setApiBase(g_apiStt, sizeof(g_apiStt), groqBase, "STT");
  setApiBase(g_apiTts, sizeof(g_apiTts), groqBase, "TTS");
  strlcpy(g_ttsKey, (groqKey && groqKey[0]) ? groqKey : "", sizeof(g_ttsKey));
  runSttModelCmd(e.stt);
  runTtsModelCmd(e.tts);
  runVoiceCmd(e.voice);

  // LLM step: the tier's own provider (base + model + key).
  if (e.provider == Provider::GROQ) {
    setApiBase(g_apiBase, sizeof(g_apiBase), groqBase, "AI");
    setApiBase(g_apiChat, sizeof(g_apiChat), "", "CHAT");   // whole pipeline on 'api'
    g_chatKey[0] = '\0';                                    // chat falls back to g_apiKey
  } else {
    setApiBase(g_apiChat, sizeof(g_apiChat), providerBaseUrl(e.provider), "CHAT");
    const char* pk = providerApiKey(e.provider);
    strlcpy(g_chatKey, (pk && pk[0]) ? pk : "", sizeof(g_chatKey));
    if (!g_chatKey[0]) logLine("MODEL", "hint: fill src/secrets.h with this provider's key");
  }
  runChatModelCmd(e.llm);

  strlcpy(g_modelName, e.name, sizeof(g_modelName));
  aiConfigSave();
  const bool sttAzure = (strcmp(g_sttProv, "azure") == 0);
  {
    char m[96];
    // All the models/details in use for this tier (effective values — what each
    // hop will actually send). Key status only, never the key material.
    snprintf(m, sizeof(m), "models: llm=%s stt=%s", g_chatModel, g_sttModel);
    logLine("MODEL", m);
    snprintf(m, sizeof(m), "models: tts=%s voice=%s", g_ttsModel, g_ttsVoice);
    logLine("MODEL", m);
  }
  {
    char m[96];
    snprintf(m, sizeof(m), "stt: %s | key=%s | prov=%s%s%s",
             g_apiStt[0] ? g_apiStt : g_apiBase,
             keyLabel(g_sttKey, sttAzure),
             g_sttProv[0] ? g_sttProv : "openai-multipart",
             g_sttProv[0] ? " (region " : "",
             g_sttProv[0] ? g_sttRegion : "");
    logLine("MODEL", m);
    snprintf(m, sizeof(m), "chat: %s | key=%s",
             g_apiChat[0] ? g_apiChat : g_apiBase, keyLabel(g_chatKey));
    logLine("MODEL", m);
    snprintf(m, sizeof(m), "tts: %s | key=%s",
             g_apiTts[0] ? g_apiTts : g_apiBase, keyLabel(g_ttsKey));
    logLine("MODEL", m);
  }
  char msg[64];
  snprintf(msg, sizeof(msg), "tier '%s' [%s / %s] armed", e.name, tierName(e.tier),
           providerName(e.provider));
  logLine("MODEL", msg);
}

void runModelCmd(const char* name) {
  if (!name || !name[0]) {
    const ModelEntry e = modelByName(g_modelName[0] ? g_modelName : "");
    Serial.printf("default model: %s [%s / %s]\n", e.name, tierName(e.tier),
                  providerName(e.provider));
    Serial.printf("  llm=%s stt=%s tts=%s voice=%s\n", e.llm, e.stt, e.tts, e.voice);
    Serial.printf("  steps: chat=%s | stt=%s | tts=%s | key=%s\n",
                  g_apiChat[0] ? g_apiChat : g_apiBase,
                  g_apiStt[0]  ? g_apiStt  : g_apiBase,
                  g_apiTts[0]  ? g_apiTts  : g_apiBase,
                  g_chatKey[0] ? "<chat-key>" : (g_apiKey[0] ? "<api-key>" : "(none)"));
    Serial.println("  try: model echo | model atlas | model oracle");
    return;
  }
  if (!modelIsKnown(name)) {
    char msg[48];
    snprintf(msg, sizeof(msg), "unknown model '%s' (try echo / atlas / oracle)", name);
    logLine("MODEL", msg);
    return;
  }
  applyModel(modelByName(name));
}

// `ask <name> <prompt>` — one-shot LLM question routed through a tier.
void runAskCmd(const char* name, const char* prompt) {
  if (!name || !name[0] || !modelIsKnown(name)) { logLine("MODEL", "usage: ask <echo|atlas|oracle> <prompt>"); return; }
  if (!prompt || !prompt[0]) { logLine("MODEL", "usage: ask <model> <prompt>"); return; }
  applyModel(modelByName(name));
  runChatCmd(prompt);                   // LLM-only call, same as `chat <text>`
}

// --- serial commands: GET test / record POST ---

static void runHttpGetCmd(const char* url) {
  if (netJobBusy()) { logLine("HTTP", "busy - a request is already running"); return; }
  if (WiFi.status() != WL_CONNECTED) { logLine("NET", "no wifi - run 'wifi' first"); return; }
  Uri u;
  if (!uriParse(url, u)) { logLine("NET", "bad URL"); return; }
  if (netJobStart(NJ_GET, url, nullptr, 0)) {
    g_netWaitCmd = true;
#if LOG_HTTP_INFORMATION
    char msg[64];
    snprintf(msg, sizeof(msg), "GET %s", url);
    logLine("HTTP", msg);
#endif
  }
}

static void runPostCmd(const char* url) {
  if (url && url[0]) {
    strlcpy(g_postUrl, url, sizeof(g_postUrl));
    aiConfigSave();
  }
  if (g_postUrl[0] == '\0') {
    logLine("NET", "no post URL - set one with 'post http://host:port/upload'");
    return;
  }
  if (!audioWav()) { logLine("NET", "nothing recorded to post"); return; }
  if (g_sm.state != ST_IDLE) { logLine("NET", "busy (state != IDLE)"); return; }
  if (netJobBusy()) { logLine("NET", "busy - a request is already running"); return; }
  if (WiFi.status() != WL_CONNECTED) { logLine("NET", "no wifi - run 'wifi' first"); return; }
  if (netJobStart(NJ_POST_WAV, g_postUrl, audioWav(), audioWavLen())) {
    g_netWaitCmd = true;
#if LOG_HTTP_INFORMATION
    char msg[96];
    snprintf(msg, sizeof(msg), "POST %u B WAV -> %s", (unsigned)audioWavLen(), g_postUrl);
    logLine("NET", msg);
#endif
  }
}

// Loop-side poll: prints / claims / discards finished jobs. Runs every tick.
static void pollNetJobs() {
  if (g_jobBusy || !g_jobDone) return;
  const int code = g_jobCode;
  // The THINK phase claims the result itself (S5: machineStep does it).
  if (g_sm.state == ST_THINK && g_sm.phase == PH_THINK_NET) return;
  // (v1.40.0) a prefetched answer part belongs to the speak logic: leave it.
  // (This discard swallowed part 2 on the first board test -> 20 s gap timeout.)
  if (g_speakPending) return;
  if (g_netWaitCmd) {
    g_netWaitCmd = false;
    uint32_t len = 0;
    uint8_t* reply = netJobTakeReply(len);
#if LOG_HTTP_INFORMATION
    char msg[120];
    const bool wav = (reply && len > 12 && memcmp(reply, "RIFF", 4) == 0);
    if (code > 0) {
      snprintf(msg, sizeof(msg), "reply %d | %u B%s", code, (unsigned)len, wav ? " (wav)" : "");
      logLine("HTTP", msg);
      if (reply && len > 0 && code < 400) {
        char head[96];
        size_t show = len < sizeof(head) - 1 ? (size_t)len : sizeof(head) - 1;
        memcpy(head, reply, show);
        head[show] = '\0';
        for (size_t i = 0; i < show; i++) {
          if ((unsigned char)head[i] < 0x20 && head[i] != '\n' &&
              head[i] != '\r' && head[i] != '\t') head[i] = '.';
        }
        Serial.printf("[%s] %s\n", wav ? "WAV" : "HTTP", head);
      }
    } else {
      snprintf(msg, sizeof(msg), "request FAILED (code %d)", code);
      logLine("HTTP", msg);
    }
#endif
    if (reply) free(reply);
  } else {
    netJobDiscardResult();          // cancelled session / nobody is waiting
  }
}

// ------------------------------------------------------------------
// S5: the formal assistant state machine. Decisions live in the pure
// module (state_machine.h/.cpp): state, phase (why a deadline is armed),
// tap-vs-hold input model, session cancel, THINK network-vs-stub mode,
// timeouts, playback completion. This glue only EXECUTES the SmEffect
// actions the machine returns and feeds facts back (WAV usability, net
// job start/result, playback duration).
// ------------------------------------------------------------------

// Begin feeding the mic into the growable PSRAM capture buffer.
static void beginListeningFromMachine(const char* why) {
  audioVuStop();                         // a VU window and a recording can't share the mic
  audioCaptureStart();
  appendTranscript("recording... speak now");
  applyState(why);
}

// Kick off the THINK upload when the machine picked PH_THINK_NET. Returns true
// when a job is now in flight; false -> tell the machine to fall back to the
// local stub timer.
static bool startThinkJob() {
  if (g_apiBase[0] == '\0') return false;             // S6: no AI endpoint set
  if (WiFi.status() != WL_CONNECTED) return false;    // offline
  if (netJobBusy()) return false;                     // previous job finishing
  // Pre-flight: WiFi associated is NOT internet. Probe the first hop (STT base)
  // so a dead WAN/router fails fast (and clearly) instead of stalling three
  // HTTPS connect timeouts and then losing to the THINK deadline.
  const char* sttBase = g_apiStt[0] ? g_apiStt : g_apiBase;
  if (!aiHostReachable(sttBase)) {
    // A per-provider TCP/TLS refusal (the live Groq `HTTP -1` on a healthy WAN,
    // 2026-11-29) looks IDENTICAL to a dead WAN at the probe level. Distinguish
    // by probing an independent well-known host: if THAT is reachable the WAN
    // is fine, the refusing provider is the problem, and the STT failover chain
    // should be allowed to start.
    if (!aiHostReachable(NET_PING_URL)) {
      char probe[AI_BASE_LEN + 32];
      snprintf(probe, sizeof(probe), "host unreachable: %s (WAN probe failed too)", sttBase);
      logLine("NET", probe);
      return false;
    }
    char probe[AI_BASE_LEN + 48];
    snprintf(probe, sizeof(probe), "primary STT host refused (%s) but WAN up - STT failover will try next provider", sttBase);
    logLine("NET", probe);
  }
  {  // arm the crash sentinel + record pre-TLS heap so a reset is attributable
    g_rtcInJob = 1;
    g_rtcHope[0] = '-'; g_rtcHope[1] = '\0';
    char hi[64];
    snprintf(hi, sizeof(hi), "heap before AI job: %lu B free",
             (unsigned long)ESP.getFreeHeap());
    logLine("NET", hi);
  }
  speakStop();                       // (v1.40.0) a new question ends any old answer
  g_speakPending = false;            //   (netJobStart frees a leftover part)
  return netJobStart(NJ_PIPELINE, g_apiBase, audioWav(), audioWavLen());  // STT->LLM->TTS
}

// Fail a session with NO audio: flash a red warning with the reason on the TFT
// and return the machine to IDLE. The old S3/S5 fallback echoed the user's own
// recording back whenever the AI pipeline was offline, timed out or errored —
// confusing and unwanted. No beep, no echo; the reason is also kept in the chat.
static void showWarning(const char* text) {
  if (!warnLabel) return;
  lv_label_set_text(warnLabel, text);
  lv_obj_clear_flag(warnLabel, LV_OBJ_FLAG_HIDDEN);
  g_warnUntil = millis() + WARN_FLASH_MS;
}

static void abortSession(const char* reason, uint32_t now) {
  logLine("AI", reason);
  appendTranscript(reason);
  showWarning(reason);
  audioPlayStop();                   // drop the recording; nothing can play it
  speakStop();                       // (v1.40.0) no more parts
  smForceState(g_sm, ST_IDLE, now);
  applyState("AI failed");
}

// Finalize a finished recording and let the machine pick the THINK mode. Called
// for every LISTEN end: PTT release, `record` auto-stop and max-length cap.
SmEffect finishRecordingFromMachine(const char* why, uint32_t now) {
  audioCaptureStop();
  if (audioWav() && audioWavLen() > 0) {
    char msg[48];
    snprintf(msg, sizeof(msg), "record done - %u bytes", (unsigned)audioWavLen());
    appendTranscript(msg);
    logLine("AUDIO", msg);
    g_sm.netReady = (g_apiBase[0] != '\0') &&        // S6: AI endpoint + online
                    (WiFi.status() == WL_CONNECTED);
    SmEffect e = smRecordDone(g_sm, now, true);
    if (e == EF_THINK_NET) {
      if (startThinkJob()) {
        appendTranscript("thinking (network)...");
        applyState(why);
        return EF_NONE;
      }
      // Job couldn't start (offline/busy): no echo, no beep -> warning + IDLE.
      abortSession("AI offline - cannot reach AI", now);
      return EF_NONE;
    }
    // EF_THINK_STUB: offline at record time -> warning + IDLE.
    abortSession("AI offline - no network", now);
    return EF_NONE;
  }
  smRecordDone(g_sm, now, false);    // too short / unusable -> back to IDLE
  audioPlayStop();
  appendTranscript("recording too short");
  applyState("record aborted");
  return EF_NONE;
}

// ---- (v1.40.0) long answers: speak the reply chunk by chunk ----

#define SPEAK_SLACK_MS 1500   // playback deadline slack; the data pump ends a chunk

static void speakStop() {            // session over: no more chunks
  g_speakMore = false;
  g_speakWaiting = false;
}

// Remember the whole reply and where chunk 2 starts. The pipeline spoke chunk 1
// with ttsChunkLen(reply, AI_TTS_CHUNK) - the same call here, so they agree.
static void speakBegin() {
  speakStop();
  g_speakPart = 1;
  strlcpy(g_speakTier, g_jobModel, sizeof(g_speakTier));
  if (!g_speakText) {
    g_speakText = (char*)heap_caps_malloc(AI_REPLY_LEN, MALLOC_CAP_SPIRAM);
    if (!g_speakText) g_speakText = (char*)malloc(AI_REPLY_LEN);
    if (!g_speakText) { logLine("AI", "speak: no buffer - first part only"); return; }
  }
  strlcpy(g_speakText, g_jobReplyText, AI_REPLY_LEN);
  g_speakLen = (uint32_t)strlen(g_speakText);
  g_speakPos = (uint32_t)ttsChunkLen(g_speakText, AI_TTS_CHUNK);
  g_speakPos += (uint32_t)ttsSkipSpace(g_speakText + g_speakPos);
  g_speakMore = g_speakPos < g_speakLen;
  if (g_speakMore) {
    char m[80];
    snprintf(m, sizeof(m), "speak: long answer (%u chars) - playing it in parts",
             (unsigned)g_speakLen);
    logLine("AI", m);
  }
}

// Start fetching the next chunk if the worker is free (runs during playback).
static void speakPrefetch() {
  if (!g_speakMore || g_speakPending || !g_speakText) return;
  if (netJobBusy()) return;
  const uint32_t n = (uint32_t)ttsChunkLen(g_speakText + g_speakPos, AI_TTS_CHUNK);
  if (n == 0) { g_speakMore = false; return; }
  g_rtcInJob = 1;                              // crash sentinel covers this job too
  g_rtcHope[0] = '-'; g_rtcHope[1] = '\0';
  if (netJobStart(NJ_TTS, g_apiBase, nullptr, 0, g_speakText + g_speakPos, n)) {
    g_speakPending = true;
    g_speakNextLen = n;
  } else {
    g_rtcInJob = 0;
  }
}

// A stale continuation result after the session ended (cancel / timeout).
static void speakReap() {
  if (g_speakPending && !g_speakMore && g_sm.state != ST_THINK && netJobHasResult()) {
    netJobDiscardResult();
    g_speakPending = false;
  }
}

static void speakFinished(uint32_t now, const char* why) {
  speakStop();
  if (smPlaybackFinished(g_sm, now) == EF_PLAYBACK_DONE) {
    logLine("AUDIO", why);
    appendTranscript("playback done");
    applyState("playback done");
    g_faceHappyUntil = now + Face::kHappyHoldMs;
  }
}

// While waiting between chunks: take the next chunk's WAV when it lands.
static void speakPoll(uint32_t now) {
  if (!g_speakPending) { speakPrefetch(); if (!g_speakPending) return; }
  if (!netJobHasResult()) return;
  const int code = g_jobCode;
  uint32_t len = 0;
  uint8_t* wav = netJobTakeReply(len);
  g_speakPending = false;
  WavInfo wi;
  const bool ok = (code > 0 && code < 400 && wav && len > kWavHeaderSize + 16 &&
                   wavParse(wav, len, wi) && wi.dataSize > 0);
  if (!ok) {
    if (wav) free(wav);
    char m[80];
    snprintf(m, sizeof(m), "speak: part %u failed (code %d) - stopping",
             (unsigned)(g_speakPart + 1), code);
    logLine("AI", m);
    speakFinished(now, "playback done (rest of answer unavailable)");
    return;
  }
  audioSetWav(wav, len);                       // TAKES ownership
  g_speakPos += g_speakNextLen;
  g_speakPos += (uint32_t)ttsSkipSpace(g_speakText + g_speakPos);
  g_speakMore = g_speakPos < g_speakLen;
  g_speakWaiting = false;
  g_speakPart++;
  const uint32_t durMs = audioPlayStart();
  if (durMs == 0) { speakFinished(now, "playback done (empty part)"); return; }
  smPlaybackStarted(g_sm, durMs + SPEAK_SLACK_MS, now);
  char m[80];
  snprintf(m, sizeof(m), "speak: part %u (%.1f s)%s", (unsigned)g_speakPart,
           durMs / 1000.0, g_speakMore ? "" : " - last part");
  logLine("AI", m);
  speakPrefetch();                             // fetch the one after while this plays
}

// (v1.40.0) `say <text>`: speak arbitrary text through the multi-part TTS path
// (every part is an NJ_TTS job). A bench/smoke check for long answers that
// needs no microphone: `say` a 500-char paragraph and watch "speak: part N".
static void runSayCmd(const char* text) {
  if (!text || !text[0]) { Serial.println("say <text>"); return; }
  if (g_sm.state != ST_IDLE || netJobBusy()) { logLine("AI", "say: busy - try again when idle"); return; }
  if (!g_speakText) {
    g_speakText = (char*)heap_caps_malloc(AI_REPLY_LEN, MALLOC_CAP_SPIRAM);
    if (!g_speakText) g_speakText = (char*)malloc(AI_REPLY_LEN);
    if (!g_speakText) { logLine("AI", "say: no buffer"); return; }
  }
  strlcpy(g_speakText, text, AI_REPLY_LEN);
  g_speakLen = (uint32_t)strlen(g_speakText);
  g_speakPos = (uint32_t)ttsSkipSpace(g_speakText);
  g_speakMore = g_speakPos < g_speakLen;
  g_speakPart = 0;
  g_speakTier[0] = '\0';
  g_speakPending = false;
  char m[64];
  snprintf(m, sizeof(m), "say: %u chars", (unsigned)g_speakLen);
  logLine("AI", m);
  const uint32_t now = millis();
  g_speakWaiting = true;                       // SPEAK, waiting for part 1
  smPlaybackStarted(g_sm, SPEAK_GAP_MAX_MS, now);
  applyState("say");
  speakPoll(now);
}

// A chunk finished playing. true = the continuation took over (stay in SPEAK).
static bool speakChunkEnded(uint32_t now) {
  if (!g_speakMore) return false;
  g_speakWaiting = true;
  smPlaybackStarted(g_sm, SPEAK_GAP_MAX_MS, now);   // bounded wait for the next chunk
  speakPoll(now);
  return true;
}

// SPEAK the currently-buffered WAV (AI TTS reply, or the last WAV for `play`)
// and arm the machine's playback deadline.
static void playFromMachine(uint32_t now) {
  uint32_t durMs = audioPlayStart();
  if (durMs == 0) {                                   // defensive: nothing playable
    appendTranscript("nothing to play");
    smForceState(g_sm, ST_IDLE, now);
    applyState("nothing to play");
    return;
  }
  smPlaybackStarted(g_sm, durMs + SPEAK_SLACK_MS, now);   // (v1.40.0) slack: the pump ends it
  applyState("playback start");
  speakPrefetch();                       // (v1.40.0) long answer: fetch part 2 now
}

// THINK on the network job: when it finishes, swap in the server WAV (ok) or
// flash a warning + return to IDLE (fail). Runs before smTick() so a real
// result always beats the timeout (the old thinkPhase() ordering).
static void pollThinkNetResult() {
  if (g_sm.state != ST_THINK || g_sm.phase != PH_THINK_NET) return;
  if (!netJobHasResult()) return;
  const int code = g_jobCode;
  uint32_t replyLen = 0;
  uint8_t* reply = netJobTakeReply(replyLen);
  WavInfo wi;
  bool ok = (code > 0 && code < 400 && reply &&
             replyLen > kWavHeaderSize + 16 &&
             wavParse(reply, replyLen, wi) && wi.dataSize > 0);
  const uint32_t now = millis();
  if (ok) {
    audioSetWav(reply, replyLen);               // TAKES ownership (frees any old WAV)
    reply = nullptr;                            // owned by audio_io now
    const WavInfo& wif = audioWavInfo();
    char msg[64];
    const uint64_t bps = (uint64_t)wif.sampleRate * wif.channels *
                         (wif.bitsPerSample / 8);
    snprintf(msg, sizeof(msg), "AI TTS WAV %u B (%.2f s) -> SPEAK",
             (unsigned)audioWavLen(),
             bps ? (double)wif.dataSize / (double)bps : 0.0);
    logLine("AI", msg);
    char u[AI_TEXT_LEN + 4], a[Transcript::kLineLen + 32];
    snprintf(u, sizeof(u), "U: %s", g_jobUserText);   // STT transcript (cyan)
    const char* shownTier = g_jobModel[0] ? g_jobModel : g_modelName;  // C2: spoken tier wins, else the armed default
    if (shownTier[0])
      snprintf(a, sizeof(a), "A: (%s) %s", shownTier, g_jobReplyText);
    else
      snprintf(a, sizeof(a), "A: %s", g_jobReplyText);
    appendTranscript(u);
    appendTranscript(a);
    speakBegin();                       // (v1.40.0) long answers continue in parts
  } else {
    if (reply && replyLen > 0) {
      // v1.5.2 diagnostic: dump the returned WAV header as hex so a parse
      // rejection (e.g. Groq Orpheus unknown-length RIFF/data/fmt sizes) is
      // self-explanatory instead of just "AI error (code 200)".
      char m2[200];
      char* h = m2 + snprintf(m2, sizeof(m2), "WAV parse failed - reply %u B, hdr: ", (unsigned)replyLen);
      const size_t n = replyLen < 32 ? replyLen : 32;
      for (size_t k = 0; k < n && h + 3 < m2 + sizeof(m2); k++)
        h += snprintf(h, 3 + 1, "%02x ", reply[k]);
      logLine("AI", m2);
    }
    if (reply) free(reply);
    // C1: keep the failure class in the user-visible message. A TRANSPORT result
    // (e.g. HTTP -1 connection refused after every eligible provider failed) is
    // "unreachable/refused", NOT a cryptic "error" — and with failover wired it
    // only reaches here after the whole chain has genuinely failed.
    char msg[64];
    const AiResult cls = aiClassify(code);
    if (aiResultRetryable(cls))
      snprintf(msg, sizeof(msg), "AI unreachable (code %d, %s) - all providers failed", code, aiResultName(cls));
    else
      snprintf(msg, sizeof(msg), "AI error (code %d) - no reply", code);
    abortSession(msg, now);               // flash warning on the TFT + IDLE
    return;                               // machine already forced to IDLE
  }
  if (smNetResult(g_sm, ok, now) == EF_PLAYBACK_START) playFromMachine(now);
}

// Executes the machine's time-driven checks + effects, the THINK network result
// poll and the playback pump. Called once per loop().
void machineStep() {
  const uint32_t now = millis();

  // 1) A network result beats the timeout race (old thinkPhase() ordering).
  pollThinkNetResult();

  // 1b) WiFi dropped while THINK-NET: the job cannot finish. Don't make the
  // user wait out the whole deadline — abandon now with an accurate message
  // (previously this sat in THINK for up to THINK_TIMEOUT_MS, then reported
  // "AI timeout" when the real cause was the network).
  if (g_sm.state == ST_THINK && g_sm.phase == PH_THINK_NET &&
      WiFi.status() != WL_CONNECTED) {
    logLine("NET", "WiFi dropped during THINK - abandoning job");
    netJobDiscardResult();                // no-op while the worker is still busy
    abortSession("AI offline - network lost", now);
    return;
  }

  // 2) Time-driven machine work.
  const SmPhase phaseBefore = g_sm.phase;
  SmEffect eff = smTick(g_sm, now);
  if (eff == EF_PLAYBACK_START) {
    if (phaseBefore == PH_THINK_NET) {      // hard network deadline hit
      // Say WHICH hop is still waiting (STT/LLM/TTS) — the hop prints tell us
      // whether it was mid-flight or a dead network.
      if (g_aiHop[0]) {
        char m[64];
        snprintf(m, sizeof(m), "deadline while in %s hop (still waiting)", g_aiHop);
        logLine("NET", m);
      }
      logLine("NET", "THINK deadline hit - abandoning job");
      netJobDiscardResult();
      abortSession("AI timeout - no reply", now);   // warning on the TFT + IDLE
    } else if (phaseBefore == PH_THINK_STUB) {
      if (g_stubReplay) {                   // `play` command: intentional replay
        appendTranscript("reply: last WAV (play cmd)");
        playFromMachine(now);
      } else {                              // safety net: warning + IDLE
        abortSession("AI offline - no reply", now);
      }
    }
  } else if (eff == EF_PLAYBACK_DONE) {
    if (g_speakWaiting) {
      logLine("AI", "speak: next part did not arrive in time - stopping");
      speakStop();
    }
    if (!speakChunkEnded(now)) {          // (v1.40.0) more parts -> keep speaking
      logLine("AUDIO", "playback done");
      appendTranscript("playback done");
      applyState("playback done");
      // (v1.27.0) a spoken reply completed -> the face reacts delighted "^^".
      g_faceHappyUntil = now + Face::kHappyHoldMs;
    }
  } else if (eff == EF_START_LISTEN) {
    if (!g_audioOk) {                       // can't record -> recover to IDLE
      appendTranscript("audio unavailable");
      smForceState(g_sm, ST_IDLE, now);
      applyState("no audio");
    } else {
      beginListeningFromMachine("PTT hold");
    }
  } else if (eff == EF_RECORD_DONE) {       // `record` command auto-stop
    finishRecordingFromMachine("record cmd auto-stop", now);
  }

  // 3) Playback pump: stream bytes while SPEAK; end SPEAK by data progress.
  if (g_sm.state == ST_SPEAK && g_speakWaiting) {
    speakPoll(now);                       // (v1.40.0) next part landed yet?
  } else if (g_sm.state == ST_SPEAK && audioWav()) {
    if (audioPlayPump() && !speakChunkEnded(millis())) {
      if (smPlaybackFinished(g_sm, millis()) == EF_PLAYBACK_DONE) {
        logLine("AUDIO", "playback done");
        appendTranscript("playback done");
        applyState("playback done");
        // (v1.27.0) a spoken reply completed -> delighted "^^" face.
        g_faceHappyUntil = now + Face::kHappyHoldMs;
      }
    }
  }

  speakReap();                            // (v1.40.0) drop a stale part after cancel
  // 4) Catch silent machine drops (e.g. a forced `speak` with no audio).
  applyStateIfChanged("no audio");
}

// S5 input model (single BOOT button) — decided by the machine:
//   press in THINK/SPEAK        -> EF_CANCEL (cancel the session)
//   press in IDLE               -> armed; hold = PTT, short release = tap
//   press in LISTEN             -> ignored (keep recording)
void onButtonPress() {
  const uint32_t now = millis();
  if (smPress(g_sm, now) == EF_CANCEL) {
    audioPlayStop();
    speakStop();             // (v1.40.0) cancel stops a multi-part answer too
    netJobDiscardResult();   // free a finished-but-unclaimed reply now (in-flight worker busy -> no-op)
    appendTranscript("cancelled");
    applyState("PTT cancel");
  }
}

void onButtonRelease(uint32_t heldMs) {
  const uint32_t now = millis();
  SmEffect eff = smRelease(g_sm, heldMs, now);
  if (eff == EF_CHAT_SCROLL_UP) {           // short tap in IDLE -> next face skin
    faceCycleSkin();                        // (v1.16.0: tap = A/B the face skins)
  } else if (eff == EF_RECORD_DONE) {       // PTT release -> finish recording
    char msg[48];
    snprintf(msg, sizeof(msg), "released after %lu ms", heldMs);
    logLine("AUDIO", msg);
    finishRecordingFromMachine("PTT release", now);
  }
}

// ------------------------------------------------------------------
// BOOT button: sample level, debounce via button.h, feed the machine
// ------------------------------------------------------------------

void pollButton() {
  bool pressed = (digitalRead(BTN_PIN) == LOW);   // BOOT is active-low
  ButtonDebouncer::Ev ev = button.update(pressed, millis());
  if (ev == ButtonDebouncer::EV_PRESS) {
    onButtonPress();
  } else if (ev == ButtonDebouncer::EV_RELEASE) {
    onButtonRelease(millis() - g_sm.pressAt);
  }
  // The PTT hold threshold crossing is decided by the machine in machineStep().
}

// ------------------------------------------------------------------
// UI: one screen - title, big clock, day, battery, state, transcript
// ------------------------------------------------------------------

void createUi(void) {
  scr = lv_obj_create(NULL);
  // (v1.39.0) the full-screen face canvas bobs +/-2 px, which pushed it past
  // the screen edge, made the screen scrollable and flashed LVGL's scrollbar
  // as a line down the right-hand side. The screen itself never scrolls.
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);

  // (v1.16.0) FULL-SCREEN FACE MODE — the black background + the face is the
  // whole UI (user: "simple entire black background and just a face on the
  // screen"). No title / clock / battery / status / chat chrome is created.
  // Everything the dashboard used to show stays reachable over serial (`info`,
  // `batt`, `log`, the on-board ring) — the chip is now a face, not a screen
  // of widgets.

  // S6: AI-error warning banner — the ONLY non-face element. A red bar across
  // the top that flashes for ~1.5 s then stays solid until WARN_FLASH_MS, and
  // the face itself turns sad while it is visible (faceCb reads g_warnUntil).
  warnLabel = lv_label_create(scr);
  lv_obj_set_size(warnLabel, TFT_W, 26);
  lv_obj_set_style_bg_color(warnLabel, lv_color_make(130, 0, 0), 0);
  lv_obj_set_style_text_color(warnLabel, lv_color_white(), 0);
  lv_obj_set_style_text_font(warnLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_pad_all(warnLabel, 4, 0);
  lv_obj_set_style_border_color(warnLabel, lv_color_make(255, 110, 110), 0);
  lv_obj_set_style_border_width(warnLabel, 1, 0);
  lv_obj_align(warnLabel, LV_ALIGN_TOP_MID, 0, 2);
  lv_label_set_long_mode(warnLabel, LV_LABEL_LONG_DOT);   // clip + "..." if too long
  lv_obj_add_flag(warnLabel, LV_OBJ_FLAG_HIDDEN);          // hidden until an AI error

  // v1.28.0: load the current face preset from NVS (or built-in defaults) and
  // apply it before the face widgets are created, so the shipped look can be
  // retuned without rebuilding.
  {
    FacePreset::Settings loaded;
    if (facePresetLoadNVS("cur", loaded)) {
      g_faceSettings = loaded;
    } else {
      g_faceSettings = FacePreset::kDefaultSettings;
    }
    strncpy(g_facePresetName, "kawaii", sizeof(g_facePresetName) - 1);
    g_facePresetName[sizeof(g_facePresetName) - 1] = '\0';
    // Try to read the saved current preset name from NVS
    Preferences p;
    if (p.begin("face", true)) {
      char curname[32] = {0};
      size_t len = p.getString("cur", curname, sizeof(curname));
      if (len > 0) {
        strncpy(g_facePresetName, curname, sizeof(g_facePresetName) - 1);
        g_facePresetName[sizeof(g_facePresetName) - 1] = '\0';
        // Load that named preset if it exists
        if (strcmp(g_facePresetName, "kawaii") != 0) {
          FacePreset::Settings named;
          if (facePresetLoadNVS(g_facePresetName, named)) {
            g_faceSettings = named;
          }
        }
      }
      p.end();
    }
    applyPresetSettings();
  }

  createFace();
}

// ------------------------------------------------------------------
// Phase 2 Avatar (ROADMAP-face.md) — v1.16.0: THREE skins over ONE pure
// FaceParams. Full-screen black; the face zone is the whole 320x240 panel
// (centred ~160,120). See faceApplySkin()/createFace() below.
// ------------------------------------------------------------------
#define FACE_CX 160
#define FACE_CY 120

static void faceSetColor(lv_obj_t* o, FaceColor c) {
  lv_obj_set_style_bg_color(o, lv_color_make(c.r, c.g, c.b), 0);
  lv_obj_set_style_border_color(o, lv_color_make(c.r, c.g, c.b), 0);
}
// ===FACE_SKINS_INSERT===
static void faceSetHidden(lv_obj_t* o, bool hide) {
  if (!o) return;
  if (hide) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  else      lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// v1.28.0: apply the loaded face preset to the runtime face:
//   * sprite design (eye colour / soft rim / arch peak/thick) -> face_sprite
//   * mood timings (happy/surprise/sleepy/blink) -> face.cpp
//   * mouth & blush colour -> kMouthCol / kBlushCol
//   * LVGL widget styles that already exist (blush opa/size/pos, mouth colour)
// Called at boot (before createFace) and whenever a preset is loaded/switched.
static void applyPresetSettings(void) {
  const FacePreset::Settings& s = g_faceSettings;

  // Sprite design (eyes).
  FaceSprite::Design d;
  d.eyeR   = s.eyeR;  d.eyeG = s.eyeG;  d.eyeB = s.eyeB;
  d.softRim = s.softRim;
  d.archPeak = s.archPeak;
  d.archThick = s.archThick;
  // (v1.29.0) eyebrows — base brow design from the loaded preset.
  d.browLift = s.browLift;  d.browSlant = s.browSlant;  d.browCurve = s.browCurve;
  d.browThick = s.browThick;  d.browEnable = s.browEnable;
  d.bgR = s.bgR;  d.bgG = s.bgG;  d.bgB = s.bgB;   // (v1.38.0) navy background
  FaceSprite::setDesign(d);
  {
    const lv_color_t bg = lv_color_make(s.bgR, s.bgG, s.bgB);
    if (scr) lv_obj_set_style_bg_color(scr, bg, 0);   // shows at the bob's edge
    if (faceSprite) lv_obj_set_style_bg_color(faceSprite, bg, 0);
  }

  // Mood timings.
  Face::kHappyHoldMs   = s.happyHoldMs;
  Face::kSurpriseMs    = s.surpriseMs;
  Face::kSleepyIdleMs  = s.sleepyIdleMs;
  Face::kBlinkPeriodMs = s.blinkPeriodMs;
  Face::kBlinkClosedMs = s.blinkClosedMs;

  // Mouth / blush colours.
  kMouthCol = lv_color_make(s.mouthR, s.mouthG, s.mouthB);
  kBlushCol = lv_color_make(s.blushR, s.blushG, s.blushB);

  // Restyle existing LVGL widgets (if createFace has already run).
  if (faceMouthArcObj) {
    lv_obj_set_style_arc_width(faceMouthArcObj, s.mouthThick, LV_PART_MAIN);
    lv_obj_set_style_arc_width(faceMouthArcObj, s.mouthThick, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(faceMouthArcObj, kMouthCol, LV_PART_MAIN);
    lv_obj_set_style_arc_color(faceMouthArcObj, kMouthCol, LV_PART_INDICATOR);
  }
  if (faceMouthBar) {
    lv_obj_set_style_bg_color(faceMouthBar, kMouthCol, 0);
  }
  for (int i = 0; i < 2; i++) {
    if (!faceBlush[i]) continue;
    lv_obj_set_style_bg_color(faceBlush[i], kBlushCol, 0);
    lv_obj_set_style_bg_opa(faceBlush[i], s.blushOpa, 0);
    const lv_coord_t d = s.blushSize;
    lv_obj_set_size(faceBlush[i], d, d);
    lv_obj_set_style_radius(faceBlush[i], d / 2, 0);
  }
  // Force a full-face repaint so the new eye look appears immediately.
  faceSpriteKey = 0xFFFFFFFFu;
  if (faceSprite) lv_obj_invalidate(faceSprite);
}

// A solid filled circle widget (radius = half the given diameter).
static lv_obj_t* dotCircle(lv_coord_t x, lv_coord_t y, lv_coord_t d, lv_color_t c) {
  lv_obj_t* o = lv_obj_create(scr);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, d, d);
  lv_obj_set_style_radius(o, d / 2, 0);
  lv_obj_set_style_bg_color(o, c, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  return o;
}

// ===CHUNK2===
// EYES is the single face (its own glossy sprite canvas); the sprite skins
// (dot / tamagotchi / retro / ring / anki / bmo / aibo) were all removed.
static void faceApplySkin(int skin) {
  if (skin < 0 || skin >= kFaceSkinCount) skin = FACE_SKIN_EYES;
  g_faceSkin = skin;
  // the glossy sprite canvas is always visible; only the shared mood widgets
  // reset (the updater hides them per mood)
  faceSetHidden(faceMouthArcObj, false);
  faceSetHidden(faceMouthBar, false);
  for (int i = 0; i < 6; i++) faceSetHidden(faceEarDots[i], false);
  faceSetHidden(faceThink, false);
  char m[48];
  snprintf(m, sizeof(m), "face skin = %s", faceSkinName(g_faceSkin));
  logLine("FACE", m);
}

// BOOT tap while IDLE: cycle to the next skin (hardware A/B).
void faceCycleSkin() {
  faceApplySkin(faceSkinNextIndex(g_faceSkin));
  aiConfigSave();                             // remember the choice across reboots
}

// `face` | `face <dot|tamagotchi|eyes>` (v1.21.0) — live skin switch,
// NVS-persisted.
void runFaceCmd(const char* v) {
  if (!v || !v[0]) {
    Serial.printf("face skin: %s (eyes)\n", faceSkinName(g_faceSkin));
    return;
  }
  // (v1.37.0) `face mood <calm|alert|think|talk|sad|happy|surprised|sleepy|angry|auto>`
  // pins a mood on the TFT so a design can be checked without driving the
  // state machine there. Not persisted: a reboot or `face mood auto` clears it.
  if (strncmp(v, "mood", 4) == 0 && (v[4] == '\0' || v[4] == ' ')) {
    char name[16] = {0};
    const char* a = v + 4;
    while (*a == ' ') ++a;
    for (int i = 0; a[i] && i < (int)sizeof(name) - 1; ++i) name[i] = (char)tolower((unsigned char)a[i]);
    if (!name[0]) {
      Serial.printf("face mood: %s\n", g_faceMoodPin < 0 ? "auto" : faceMoodName(g_faceMoodPin));
    } else if (strcmp(name, "auto") == 0) {
      g_faceMoodPin = -1;
      Serial.println("face mood: auto (follows the assistant state)");
    } else {
      const int m = faceMoodFromName(name);
      if (m < 0) { Serial.println("face mood: unknown (calm|alert|think|talk|sad|happy|surprised|sleepy|angry|auto)"); return; }
      g_faceMoodPin = m;
      Serial.printf("face mood: pinned %s\n", faceMoodName(m));
    }
    return;
  }
  const int skin = faceSkinIndexForName(v);
  if (skin < 0) { logLine("FACE", "unknown skin (try eyes)"); return; }
  faceApplySkin(skin);
  aiConfigSave();
}

// v1.28.0: `facepreset <list|load|save|current|delete|apply> [name]` —
// save / load / switch face + mood design presets (JSON in NVS).
void runFacePresetCmd(const char* v);

// Apply the loaded face preset to the runtime face (sprite design, timings, LVGL widgets).
static void applyPresetSettings(void);

// ===CHUNK3===
// LISTEN orbit-dot offsets (hexagon of radius 100 around FACE_CX/FACE_CY).
static const lv_coord_t kDotOrbit[6][2] = {
  { 87, 50 }, { 0, 100 }, { -87, 50 }, { -87, -50 }, { 0, -100 }, { 87, -50 }
};

void createFace(void) {
  // Shared mood widgets around the flat-glow EYES canvas: the mouth (a small
  // rounded breathing bar + a frown arc for SAD), LISTEN orbit dots and the
  // THINK sweeping ring (the canvas carries the flat glow eyes per pose).
  const lv_color_t accCol   = lv_color_make(90, 220, 120);

  // ---- EYES skin (v1.26.0): the flat glow-disc sprite canvas is created
  // FIRST so it forms the black BASE LAYER of the face — every shared mood
  // widget (mouth / blush / orbit dots / THINK ring) is created afterwards
  // and therefore renders on top. (An opaque LVGL canvas would otherwise hide
  // them: it paints its full 240x176 area, and siblings created earlier sit
  // underneath it.)
  faceSprite = lv_canvas_create(scr);
  lv_obj_move_background(faceSprite);   // (v1.38.0) full-screen: keep it UNDER the warn banner
  lv_obj_set_pos(faceSprite, FACE_CANVAS_X, FACE_CANVAS_Y);
  lv_obj_set_style_bg_color(faceSprite,
      lv_color_make(g_faceSettings.bgR, g_faceSettings.bgG, g_faceSettings.bgB), 0);
  lv_obj_set_style_border_width(faceSprite, 0, 0);
  lv_obj_set_style_pad_all(faceSprite, 0, 0);
  lv_obj_set_style_radius(faceSprite, 0, 0);
  faceSpriteBuf = (uint16_t*)heap_caps_malloc(FACE_CANVAS_W * FACE_CANVAS_H * sizeof(uint16_t),
                                               MALLOC_CAP_SPIRAM);
  if (!faceSpriteBuf) faceSpriteBuf = (uint16_t*)malloc(FACE_CANVAS_W * FACE_CANVAS_H * sizeof(uint16_t));
  if (faceSpriteBuf) {
    lv_canvas_set_buffer(faceSprite, faceSpriteBuf, FACE_CANVAS_W, FACE_CANVAS_H, LV_IMG_CF_TRUE_COLOR);
    faceSpriteKey = 0xFFFFFFFFu;       // force the first paint
  }
  const bool inPsram = (faceSpriteBuf &&
                        (uintptr_t)faceSpriteBuf >= 0x3C000000u &&
                        (uintptr_t)faceSpriteBuf < 0x3E000000u);
  char m[72];
  snprintf(m, sizeof(m), "eyes skin: flat glow-disc canvas %dx%d, %s",
           FACE_CANVAS_W, FACE_CANVAS_H,
           faceSpriteBuf ? (inPsram ? "PSRAM" : "internal RAM") : "NO BUFFER");
  logLine("FACE", m);

  // SAD mouth: a frown arc (top half). The LVGL arc knob — a little circle
  // LVGL draws at the arc's value end in its default (blue) theme colour —
  // was the "blue dot at the mouth" the user saw; it is hidden here by
  // making the LV_PART_KNOB fully transparent + zero size.
  faceMouthArcObj = lv_arc_create(scr);
  lv_obj_set_pos(faceMouthArcObj, FACE_CX - 32, FACE_CY + 12);
  lv_obj_set_size(faceMouthArcObj, 64, 64);
  lv_arc_set_bg_angles(faceMouthArcObj, 180, 360);  // frown = the top half (v1.27.0)
  lv_arc_set_value(faceMouthArcObj, 100);
  // (v1.38.0) ONE thick round-capped stroke, like docs/face_and_mouth.png.
  lv_obj_set_style_pad_all(faceMouthArcObj, 0, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(faceMouthArcObj, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_border_width(faceMouthArcObj, 0, LV_PART_MAIN);
  lv_obj_set_style_arc_width(faceMouthArcObj, g_faceSettings.mouthThick, LV_PART_MAIN);
  lv_obj_set_style_arc_width(faceMouthArcObj, g_faceSettings.mouthThick, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(faceMouthArcObj, true, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(faceMouthArcObj, true, LV_PART_INDICATOR);
  lv_obj_clear_flag(faceMouthArcObj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_color(faceMouthArcObj, kMouthCol, LV_PART_MAIN);
  lv_obj_set_style_arc_color(faceMouthArcObj, kMouthCol, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(faceMouthArcObj, LV_OPA_TRANSP, LV_PART_KNOB);        // no blue dot
  lv_obj_set_style_border_opa(faceMouthArcObj, 0, LV_PART_KNOB);
  lv_obj_set_style_transform_width(faceMouthArcObj, 0, LV_PART_KNOB);
  lv_obj_set_style_transform_height(faceMouthArcObj, 0, LV_PART_KNOB);
  // The everyday mouth: a small rounded bar that animates per mood (see
  // faceMoodCommon) — soft white, not green.
  faceMouthBar = lv_obj_create(scr);
  lv_obj_set_pos(faceMouthBar, FACE_CX - 22, FACE_CY + 34);
  lv_obj_set_size(faceMouthBar, 44, 7);
  lv_obj_set_style_radius(faceMouthBar, 4, 0);
  lv_obj_set_style_bg_color(faceMouthBar, kMouthCol, 0);
  lv_obj_set_style_border_width(faceMouthBar, 0, 0);
  lv_obj_set_style_pad_all(faceMouthBar, 0, 0);
  // (v1.27.0) kawaii blush cheeks: two soft pink discs tucked below-outer of
  // each eye (they peek out like warm anime cheeks). Hidden per mood in
  // faceMoodCommon; a gentle breathing pulse is applied there.
  // v1.28.0: position / size / opacity come from the loaded face preset.
  for (int i = 0; i < 2; i++) {
    const lv_coord_t bx = FACE_CX + ((i == 0) ? -82 : 82) + g_faceSettings.blushDx;
    faceBlush[i] = dotCircle(bx, FACE_CY + g_faceSettings.blushDy,
                             g_faceSettings.blushSize, kBlushCol);
    if (faceBlush[i]) {
      lv_obj_set_style_bg_opa(faceBlush[i], g_faceSettings.blushOpa, 0);  // soft, not neon
      faceSetHidden(faceBlush[i], true);
    }
  }
  faceSetHidden(faceMouthArcObj, true);
  faceSetHidden(faceMouthBar, false);

  // (v1.41.0) sleeping Zs: three labels animated in faceMoodCommon.
  for (int i = 0; i < kFaceZzzCount; i++) {
    faceZzz[i] = lv_label_create(scr);
    lv_label_set_text(faceZzz[i], "Z");
    lv_obj_set_style_text_color(faceZzz[i], kMouthCol, 0);
    lv_obj_clear_flag(faceZzz[i], LV_OBJ_FLAG_CLICKABLE);
    faceSetHidden(faceZzz[i], true);
  }

  // LISTEN: six small orbit dots (a soft listening halo, tier accent).
  for (int i = 0; i < 6; i++) {
    const lv_coord_t cx = FACE_CX + kDotOrbit[i][0] - 6;
    const lv_coord_t cy = FACE_CY + kDotOrbit[i][1] - 6;
    faceEarDots[i] = dotCircle(cx, cy, 12, accCol);
    faceSetHidden(faceEarDots[i], true);
  }

  // THINK: a big sweeping ring around the face (accent-coloured).
  faceThink = lv_arc_create(scr);
  lv_obj_set_pos(faceThink, FACE_CX - 115, FACE_CY - 115);
  lv_obj_set_size(faceThink, 230, 230);
  lv_arc_set_bg_angles(faceThink, 0, 360);
  lv_arc_set_value(faceThink, 0);
  lv_obj_set_style_arc_width(faceThink, 4, 0);
  lv_obj_set_style_arc_color(faceThink, accCol, LV_PART_MAIN);
  lv_obj_set_style_arc_color(faceThink, accCol, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(faceThink, true, 0);
  faceSetHidden(faceThink, true);

  // Discreet build-version tag, top-left corner (small + low-contrast grey so
  // it never distracts from the eyes). Uses fwVersionShort() -> "v1.x.y bN".
  lv_obj_t* faceVer = lv_label_create(scr);
  lv_label_set_text(faceVer, fwVersionShort());
  lv_obj_set_style_text_font(faceVer, LV_FONT_DEFAULT, 0);          // montserrat 14 (smallest built-in)
  lv_obj_set_style_text_color(faceVer, lv_color_make(62, 64, 74), 0);  // subtle grey on black
  lv_obj_align(faceVer, LV_ALIGN_TOP_LEFT, 8, 6);
  lv_obj_clear_flag(faceVer, LV_OBJ_FLAG_CLICKABLE);

  faceApplySkin(g_faceSkin);
}

// ------------------------------------------------------------------
// 1 s ticker: NTP clock (or uptime fallback) + day + battery + net subtitle
// ------------------------------------------------------------------

static const char* kDayName[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };

static void showUptimeClock() {
  uint32_t h = uptimeSec / 3600;
  uint32_t m = (uptimeSec % 3600) / 60;
  uint32_t s = uptimeSec % 60;
  if (clockLabel) lv_label_set_text_fmt(clockLabel, "%02lu:%02lu:%02lu", h, m, s);
  if (dayLabel)   lv_label_set_text_fmt(dayLabel, "up day %lu", uptimeSec / 86400);
}

void tickCb(lv_timer_t* t) {
  uptimeSec++;
  readBattery();

  if (g_timeSynced) {
    struct tm ti;
    if (getLocalTime(&ti)) {
      if (clockLabel) lv_label_set_text_fmt(clockLabel, "%02d:%02d:%02d",
                                            ti.tm_hour, ti.tm_min, ti.tm_sec);
      if (dayLabel) lv_label_set_text_fmt(dayLabel, "%s %04d-%02d-%02d",
                                          kDayName[(ti.tm_wday < 0) ? 0 : (ti.tm_wday % 7)],
                                          ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday);
    } else {
      showUptimeClock();                // sync dropped mid-run
    }
  } else {
    showUptimeClock();
  }

  if (battLabel) lv_label_set_text_fmt(battLabel, "batt: %d %%", lastPct);
  refreshNetSub();
}

// Flash the AI-error warning banner: blink for the first WARN_BLINK_MS, stay
// solid until WARN_FLASH_MS, then hide. Registered at 250 ms so the blink is
// smooth (LVGL redraws on flag change).
static void warnBlinkCb(lv_timer_t* t) {
  if (!warnLabel || g_warnUntil == 0) return;
  const uint32_t now = millis();
  if (now >= g_warnUntil) {
    g_warnUntil = 0;
    lv_obj_add_flag(warnLabel, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  if (now < g_warnUntil - WARN_BLINK_MS) {
    if (((now / 400) & 1) == 0) lv_obj_clear_flag(warnLabel, LV_OBJ_FLAG_HIDDEN);
    else                        lv_obj_add_flag(warnLabel, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_clear_flag(warnLabel, LV_OBJ_FLAG_HIDDEN);   // solid until dismiss
  }
}

// ------------------------------------------------------------------
// Phase 2 Avatar: refresh the ACTIVE skin from src/face.h each frame.
// Runs in the loop (via lv_timer_handler), same thread that mutates g_sm, so
// reading g_sm.state here is single-threaded. The accent follows the effective
// tier (spoken `g_jobModel` wins, else the armed `g_modelName`), blended so a
// mid-session tier change fades instead of snapping. An active AI-error banner
// (g_warnUntil) also turns the face sad — the face IS the status display now.
// ------------------------------------------------------------------

// Shared mood widgets (mouth + LISTEN orbit dots + THINK ring) around the
// glossy EYES canvas; faceEyesUpdate calls this every frame.
static void faceMoodCommon(const FaceParams& p) {
  const FaceColor& c = g_faceAccent;
  const FacePreset::Settings& s = g_faceSettings;
  // (v1.27.0) The mouth is now a small set of expressive shapes:
  //   CALM        small breathing SMILE arc (the "always-present smile")
  //   HAPPY       a bigger delighted SMILE
  //   SURPRISED   a round "o"
  //   ALERT/THINK/TALK  the flat rounded BAR (parted / pressed / voice-width)
  //   SLEEPY      a thin relaxed line
  //   SAD         a real FROWN arc (top half; the blue knob stays hidden)
  // LVGL arcs sweep their bg angles clockwise from 0° (3 o'clock, 90° =
  // bottom), so a bottom arc / smile = (0,180) and a top arc / frown =
  // (180,360).
  // (v1.38.0) smile / frown = one round-capped stroke: chord w, depth h,
  // top edge y. faceMouthArc() (pure, shared with the studio) finds the circle.
  auto strokeArc = [&s](lv_coord_t w, lv_coord_t h, lv_coord_t y, bool frown) {
    faceSetHidden(faceMouthArcObj, false);
    faceSetHidden(faceMouthBar, true);
    const FaceArcGeom g = faceMouthArc(FACE_CX, y, w, h, s.mouthThick, frown);
    lv_arc_set_bg_angles(faceMouthArcObj, (uint16_t)g.a0, (uint16_t)g.a1);
    lv_arc_set_angles(faceMouthArcObj, (uint16_t)g.a0, (uint16_t)g.a1);
    lv_obj_set_size(faceMouthArcObj, g.size, g.size);
    lv_obj_set_pos(faceMouthArcObj, g.x, g.y);
  };
  auto smileArc = [&strokeArc](lv_coord_t w, lv_coord_t h, lv_coord_t y) {
    strokeArc(w, h, y, false);
  };
  auto mouthBar = [](lv_coord_t w, lv_coord_t h, lv_coord_t y, int radius,
                     lv_coord_t dx = 0) {
    faceSetHidden(faceMouthArcObj, true);
    faceSetHidden(faceMouthBar, false);
    lv_obj_set_size(faceMouthBar, w, h);
    lv_obj_set_pos(faceMouthBar, FACE_CX - w / 2 + dx, y);
    // (v1.38.0) radius >= 99 = a full pill / circle (the soft kawaii shapes).
    lv_obj_set_style_radius(faceMouthBar, radius >= 99 ? LV_RADIUS_CIRCLE : radius, 0);
  };

  switch (p.mood) {
    case FACE_CALM:                       // gentle breathing smile
      smileArc(s.calmW + (p.breathePct * s.breathSmileScale) / 100,
               s.calmH, FACE_CY + s.calmY);
      break;
    case FACE_HAPPY:                      // delighted "^^" + a warm smile
      smileArc(s.happyW + (p.breathePct * s.breathSmileScale) / 100,
               s.happyH, FACE_CY + s.happyY);
      break;
    case FACE_SURPRISED:                  // a round "o" of surprise
      mouthBar(s.surpW, s.surpH, FACE_CY + s.surpY, s.surpR);
      break;
    case FACE_ALERT:                      // slightly parted, ready to reply
      mouthBar(s.alertW, s.alertH, FACE_CY + s.alertY, s.alertR);
      break;
    case FACE_THINK:                      // (v1.41.1) lopsided "hmm": short, pulled to the gaze side
      mouthBar(s.thinkW * 2 / 3, s.thinkH, FACE_CY + s.thinkY, s.thinkR, p.gazeDx * 5);
      break;
    case FACE_TALK:                       // opens wide with the playback amplitude
      mouthBar(s.talkW, s.talkHBase + (p.mouthOpenPct * s.talkHAmp) / 100,
               FACE_CY + s.talkY, s.talkR);
      break;
    case FACE_SLEEPY:                     // (v1.41.0) asleep: a tiny content smile
      smileArc(s.calmW * 2 / 3, s.calmH * 2 / 3, FACE_CY + s.calmY);
      break;
    case FACE_ANGRY:                      // intense: a tighter frown (brows on the canvas)
      strokeArc(s.sadW * 3 / 4, s.sadH, FACE_CY + s.sadY, true);
      break;
    default:                              // FACE_SAD: a shallow frown stroke
      strokeArc(s.sadW, s.sadH, FACE_CY + s.sadY, true);
      break;
  }

  // (v1.27.0) kawaii blush cheeks: soft pink, shown on the contented moods,
  // gently pulsing with the breathing swell.
  const bool blush = (p.mood == FACE_CALM || p.mood == FACE_HAPPY ||
                      p.mood == FACE_SURPRISED || p.mood == FACE_ALERT);
  for (int i = 0; i < 2; i++) {
    if (!faceBlush[i]) continue;
    faceSetHidden(faceBlush[i], !blush);
    if (blush) {
      // v1.28.0: pulse around the preset blush size.
      const lv_coord_t d = s.blushSize + (p.breathePct * 8) / 100;
      lv_obj_set_size(faceBlush[i], d, d);
      lv_obj_set_style_radius(faceBlush[i], d / 2, 0);
    }
  }

  // LISTEN: orbit dots appear (accent). THINK: the sweeping ring.
  const bool listen = FACE_ACCENT_WIDGETS && (p.mood == FACE_ALERT);
  for (int i = 0; i < 6; i++) {
    faceSetHidden(faceEarDots[i], !listen);
    if (listen) faceSetColor(faceEarDots[i], c);
  }
  // (v1.41.0) asleep: "Z z Z" float up from above the right eye, growing as
  // they rise and fading out at the top (pure path: faceZzzAt in face.cpp).
  static const lv_font_t* const kZzzFont[3] = {
      &lv_font_montserrat_14, &lv_font_montserrat_20, &lv_font_montserrat_28 };
  const bool asleep = (p.mood == FACE_SLEEPY);
  const uint32_t nowMs = millis();
  const lv_coord_t zx = FACE_CX + g_faceSettings.eyeSep / 2 + g_faceSettings.irisR - 6;
  const lv_coord_t zy = g_faceSettings.eyeCy - 40;
  for (int i = 0; i < kFaceZzzCount; i++) {
    if (!faceZzz[i]) continue;
    faceSetHidden(faceZzz[i], !asleep);
    if (!asleep) continue;
    const FaceZzz z = faceZzzAt(nowMs, i);
    lv_obj_set_style_text_font(faceZzz[i], kZzzFont[z.sizeIdx], 0);
    lv_obj_set_style_text_opa(faceZzz[i], (lv_opa_t)z.opa, 0);
    lv_obj_set_pos(faceZzz[i], zx + z.dx, zy + z.dy);
  }

  if (FACE_ACCENT_WIDGETS && p.mood == FACE_THINK) {
    faceSetHidden(faceThink, false);
    lv_arc_set_value(faceThink, (int16_t)p.thinkPct);
    lv_obj_set_style_arc_color(faceThink, lv_color_make(c.r, c.g, c.b), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(faceThink, lv_color_make(c.r, c.g, c.b), LV_PART_MAIN);
  } else {
    faceSetHidden(faceThink, true);
  }
}

// EYES skin (v1.26.0): paint the two flat glow discs into the canvas when
// the pose key changes, and gently bob the canvas every frame. The pose is
// chosen by the pure FaceSprite::poseFor() frame picker (mood width / think
// squint / talk-open / sad droop, smooth lid blink), then
// FaceSprite::render() fills the PSRAM buffer. The canvas is repainted only
// on a pose change (blink ~2.8 s, talk amplitude), never on the ~40 ms
// timer itself.
static void faceEyesUpdate(const FaceParams& p) {
  if (!faceSprite || !faceSpriteBuf) return;

  const FaceSprite::Params pose = FaceSprite::poseFor(
      p,
      // (v1.39.0) compact centred face (preset eyeSep / eyeCy).
      FACE_CX - g_faceSettings.eyeSep / 2 - FACE_CANVAS_X, g_faceSettings.eyeCy - FACE_CANVAS_Y,
      FACE_CX + g_faceSettings.eyeSep / 2 - FACE_CANVAS_X, g_faceSettings.eyeCy - FACE_CANVAS_Y,
      g_faceSettings.irisR);

  // Quantized pose key — collapse continuous params to a bounded bucket set
  // so tiny idle wobbles don't force a full-canvas repaint every tick.
  auto bucket = [](int v, int m) -> uint32_t {
    int x = v / m;
    return (uint32_t)(x < 0 ? 0 : (x & 0x3F));
  };
  const uint32_t key = bucket(pose.openPct, 6)
                     | (bucket(pose.squash, 8)    << 6)
                     | (bucket(pose.pupilPct, 6)  << 12)
                     | (bucket(pose.gazeX, 3)     << 18)
                     | (bucket(pose.gazeY, 3)     << 24)
                     | ((uint32_t)pose.eyeStyle   << 27);   // (v1.27.0) disc vs ^^
  if (key != faceSpriteKey) {
    FaceSprite::render(faceSpriteBuf, FACE_CANVAS_W, FACE_CANVAS_H, pose);
    faceSpriteKey = key;
    lv_obj_invalidate(faceSprite);
  }

  // (v1.41.0) no more breathing bob: the user found the face "jumping up and
  // down". The canvas stays put; the idle smile still breathes subtly.
  lv_obj_set_pos(faceSprite, FACE_CANVAS_X, FACE_CANVAS_Y);

  faceMoodCommon(p);
}

void faceCb(lv_timer_t* t) {
  const uint32_t now = millis();
  if (g_sm.state != g_facePrev) {       // remember the wall-clock the state began
    g_facePrev = g_sm.state;
    g_faceStateAt = now;
  }
  const uint32_t sinceMs = now - g_faceStateAt;

  const char* shown = g_jobModel[0] ? g_jobModel : g_modelName;
  const ModelEntry e = modelByName((shown && shown[0]) ? shown : "");
  const FaceColor target = faceAccentForTier((int)e.tier);
  g_faceAccent = faceAccentBlend(g_faceAccent, target, 12);   // smooth ~5-frame fade

  const int amp = (g_sm.state == ST_SPEAK) ? audioPlayAmpPct() : 0;
  const bool sad = (g_warnUntil != 0);         // AI error banner -> sad face
  // (v1.27.0) delighted "^^" for ~3.5 s after a spoken reply finishes.
  const bool happy = (now < g_faceHappyUntil);
  FaceParams p = faceParamsFor(g_sm.state, now, sinceMs, amp, sad, happy);
  // (v1.37.0) `face mood <name>` pins a mood for live design preview.
  if (g_faceMoodPin >= 0) faceApplyMoodOverride(p, g_faceMoodPin);

  faceEyesUpdate(p);   // the single EYES skin (flat glow discs)
}

// ============================================================================
// v1.28.0: Face preset persistence (NVS) + `facepreset` serial command.
// Presets are stored as JSON strings in the "face" NVS namespace:
//   key "cur"   -> current preset name
//   key <name>  -> JSON settings for that preset
// Built-in defaults (FacePreset::kDefaultSettings) are always available.
// ============================================================================

static bool facePresetSaveNVS(const char* name, const FacePreset::Settings& s) {
  Preferences p;
  if (!p.begin("face", false)) return false;
  char json[1024];
  int n = FacePreset::facePresetToJson(s, json, sizeof(json));
  bool ok = (n > 0) && p.putString(name, json);
  p.end();
  return ok;
}

static bool facePresetLoadNVS(const char* name, FacePreset::Settings& s) {
  Preferences p;
  if (!p.begin("face", true)) return false;
  char json[1024] = {0};
  size_t len = p.getString(name, json, sizeof(json));
  bool ok = false;
  if (len > 0) {
    char nameOut[32];
    ok = (FacePreset::facePresetFromJson(json, s, nameOut, sizeof(nameOut)) == 0);
  }
  p.end();
  return ok;
}

static bool facePresetDeleteNVS(const char* name) {
  Preferences p;
  if (!p.begin("face", false)) return false;
  bool ok = p.remove(name);
  p.end();
  return ok;
}

static int facePresetListSaved(char* out, int maxBytes) {
  Preferences p;
  if (!p.begin("face", true)) return 0;
  char buf[512] = {0};
  size_t len = p.getString("names", buf, sizeof(buf));
  int count = 0;
  if (len > 0) {
    p.end();
    char* saveptr = nullptr;
    char* tok = strtok_r(buf, ",", &saveptr);
    while (tok && count < maxBytes) {
      size_t tlen = strlen(tok);
      if ((size_t)count + tlen + 1 > (size_t)maxBytes) break;
      memcpy(out + count, tok, tlen);
      count += tlen;
      out[count++] = '\0';
      tok = strtok_r(nullptr, ",", &saveptr);
    }
  } else {
    p.end();
  }
  return count;
}

static void facePresetRememberName(const char* name) {
  Preferences p;
  if (!p.begin("face", false)) return;
  char buf[512] = {0};
  size_t len = p.getString("names", buf, sizeof(buf));
  char* saveptr = nullptr;
  for (char* tok = strtok_r(buf, ",", &saveptr); tok; tok = strtok_r(nullptr, ",", &saveptr)) {
    if (strcmp(tok, name) == 0) { p.end(); return; }
  }
  size_t cur = strlen(buf);
  if (cur > 0) buf[cur++] = ',';
  strncpy(buf + cur, name, sizeof(buf) - cur - 1);
  buf[sizeof(buf) - 1] = '\0';
  p.putString("names", buf);
  p.end();
}

// ---------------------------------------------------------------------------
// `facepreset <list|load|save|current|delete|apply> [name]`
// ---------------------------------------------------------------------------
void runFacePresetCmd(const char* v) {
  if (!v || !v[0]) {
    Serial.println("facepreset: usage: facepreset <list|load|save|current|delete|apply> [name] | set <json>");
    Serial.printf("  current: %s\n", g_facePresetName);
    return;
  }

  // (v1.37.0) `facepreset set <json>` — LIVE tuning from the Face Sprite Studio
  // ("Send to device"): merge a (partial) preset JSON onto the current look and
  // apply it immediately. RAM only, so experiments never touch NVS; keep a look
  // with `facepreset save <name>`.
  if (strncmp(v, "set ", 4) == 0) {
    FacePreset::Settings s;
    if (FacePreset::facePresetMergeJson(v + 4, g_faceSettings, s) == 0) {
      g_faceSettings = s;
      applyPresetSettings();
      Serial.println("facepreset: set OK (live, not saved - 'face facepreset save <name>' to keep)");
    } else {
      Serial.printf("facepreset: set FAILED - bad JSON (%u bytes received)\n", (unsigned)strlen(v + 4));
    }
    return;
  }

  // Parse first token
  char cmd[32], arg[32];
  cmd[0] = arg[0] = '\0';
  int sp = -1;
  for (int i = 0; v[i]; ++i) { if (v[i] == ' ') { sp = i; break; } }
  if (sp < 0) { strncpy(cmd, v, sizeof(cmd) - 1); cmd[sizeof(cmd) - 1] = '\0'; }
  else { strncpy(cmd, v, sp); cmd[sp] = '\0'; strncpy(arg, v + sp + 1, sizeof(arg) - 1); arg[sizeof(arg) - 1] = '\0'; }

  if (strcmp(cmd, "list") == 0) {
    Serial.println("facepreset: built-in: kawaii");
    char list[512];
    int n = facePresetListSaved(list, sizeof(list));
    char* saveptr = nullptr;
    for (char* tok = strtok_r(list, "\0", &saveptr); tok; tok = strtok_r(nullptr, "\0", &saveptr)) {
      Serial.printf("  saved: %s\n", tok);
    }
    (void)n;
  }
  else if (strcmp(cmd, "load") == 0) {
    if (!arg[0]) { Serial.println("facepreset: load <name> — missing name"); return; }
    FacePreset::Settings s;
    if (facePresetLoadNVS(arg, s)) {
      g_faceSettings = s;
      strncpy(g_facePresetName, arg, sizeof(g_facePresetName) - 1);
      g_facePresetName[sizeof(g_facePresetName) - 1] = '\0';
      applyPresetSettings();
      Serial.printf("facepreset: loaded '%s'\n", arg);
    } else {
      Serial.printf("facepreset: '%s' not found in NVS\n", arg);
    }
  }
  else if (strcmp(cmd, "save") == 0) {
    const char* name = arg[0] ? arg : g_facePresetName;
    if (!name[0]) { Serial.println("facepreset: save <name> — missing name"); return; }
    if (facePresetSaveNVS(name, g_faceSettings)) {
      facePresetRememberName(name);
      if (strcmp(name, g_facePresetName) != 0) {
        strncpy(g_facePresetName, name, sizeof(g_facePresetName) - 1);
        g_facePresetName[sizeof(g_facePresetName) - 1] = '\0';
      }
      Preferences p;
      if (p.begin("face", false)) { p.putString("cur", name); p.end(); }
      applyPresetSettings();
      Serial.printf("facepreset: saved '%s'\n", name);
    } else {
      Serial.println("facepreset: save failed (NVS error)");
    }
  }
  else if (strcmp(cmd, "current") == 0) {
    if (!arg[0]) {
      Serial.printf("facepreset: current = %s\n", g_facePresetName);
    } else {
      FacePreset::Settings s;
      bool ok = false;
      if (strcmp(arg, "kawaii") == 0) { s = FacePreset::kDefaultSettings; ok = true; }
      else ok = facePresetLoadNVS(arg, s);
      if (ok) {
        g_faceSettings = s;
        strncpy(g_facePresetName, arg, sizeof(g_facePresetName) - 1);
        g_facePresetName[sizeof(g_facePresetName) - 1] = '\0';
        applyPresetSettings();
        Preferences p;
        if (p.begin("face", false)) { p.putString("cur", arg); p.end(); }
        Serial.printf("facepreset: current = %s\n", arg);
      } else {
        Serial.printf("facepreset: '%s' not found\n", arg);
      }
    }
  }
  else if (strcmp(cmd, "delete") == 0) {
    if (!arg[0]) { Serial.println("facepreset: delete <name> — missing name"); return; }
    if (strcmp(arg, "kawaii") == 0) { Serial.println("facepreset: cannot delete built-in 'kawaii'"); return; }
    if (facePresetDeleteNVS(arg)) {
      Serial.printf("facepreset: deleted '%s'\n", arg);
    } else {
      Serial.printf("facepreset: '%s' not found\n", arg);
    }
  }
  else if (strcmp(cmd, "apply") == 0) {
    applyPresetSettings();
    Serial.printf("facepreset: applied '%s'\n", g_facePresetName);
  }
  else {
    Serial.printf("facepreset: unknown command '%s'\n", cmd);
  }
}

// S4: no LVGL button indev — the single BOOT button is handled manually in
// pollButton() (tap = scroll chat, hold = push-to-talk). A BUTTON indev would
// "click" focused widgets, which fights the hold-to-talk model.
// ------------------------------------------------------------------

void lvglInit(void) {
#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print);
#endif
  lv_init();
  g_lvBuf = allocLvDrawBuf();
  lv_disp_draw_buf_init(&draw_buf, g_lvBuf, NULL, g_lvBufPx);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res  = TFT_W;
  disp_drv.ver_res  = TFT_H;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  createUi();

  lv_timer_create(tickCb, 1000, NULL);   // 1 s: clock + battery gauge
  lv_timer_create(warnBlinkCb, 250, NULL);   // S6: AI-error warning flash
  lv_timer_create(faceCb, 40, NULL);         // Avatar: refresh the procedural face
  lv_scr_load(scr);
}

// ------------------------------------------------------------------
// serial console (established L1-L8 pattern; parsing via cli.h)
// ------------------------------------------------------------------

void printBootInfo() {
  Serial.println("==============================");
  Serial.println("ESP32-Display | S6 AI pipeline | boot OK");
  Serial.printf("Firmware   : %s\n", fwVersionLine());   // dev rule 4: exact flashed version
  Serial.printf("Chip       : ESP32-S3 (FNK0104A board)\n");
  Serial.printf("Free heap  : %lu bytes\n", ESP.getFreeHeap());
  Serial.printf("Free PSRAM : %lu bytes\n", ESP.getFreePsram());
  // A8 low-water marks since boot. Same memory pools as the two lines above, so
  // the numbers compare directly. A low mark that keeps falling over repeated
  // question/answer cycles points to a leak; one that settles is the normal peak.
  Serial.printf("Min heap   : %lu bytes (lowest since boot)\n", (unsigned long)ESP.getMinFreeHeap());
  Serial.printf("Min PSRAM  : %lu bytes (lowest since boot)\n", (unsigned long)ESP.getMinFreePsram());
  Serial.printf("Button     : GPIO%d (BOOT), INPUT_PULLUP, press=LOW\n", BTN_PIN);
  Serial.printf("LED        : WS2812 x1 on GPIO%d (L4 state colours)\n", LED_PIN);
  Serial.printf("Battery    : ADC GPIO%d, Vbatt = ADC-mV x2 (Ch.5)\n", BAT_ADC_PIN);
  Serial.printf("Audio      : ES8311 @ 0x%02X + I2S %u Hz mono 16-bit (mic GPIO%d, spk GPIO%d) %s\n",
                AUDIO_CODEC_ADDR, AUDIO_SAMPLE_RATE, AUDIO_MIC_GPIO, AUDIO_SPK_GPIO,
                g_audioOk ? "OK" : "FAILED");
  Serial.printf("WiFi       : %s\n",
                WiFi.status() == WL_CONNECTED
                  ? (String("connected (IP ") + WiFi.localIP().toString() + ")").c_str()
                  : "not connected (type 'wifi')");
  Serial.printf("NTP        : %s\n", g_timeSynced ? "synced - local clock live" : "not synced (uptime clock)");
  Serial.printf("Clock      : %s\n", g_timeSynced ? "NTP + TZ_OFFSET_SEC" : "uptime-based");
  Serial.printf("AI         : tier=%s base=%s key=%s models(stt=%s chat=%s tts=%s voice=%s)\n",
                g_modelName[0] ? g_modelName : "echo (default)",
                g_apiBase[0] ? g_apiBase : "(none - AI calls fail)",
                g_apiKey[0] ? "<set>" : "(none)",
                g_sttModel, g_chatModel, g_ttsModel, g_ttsVoice);
  Serial.printf("Boot time  : %.3f s\n", millis() / 1000.0);
  Serial.printf("Reset      : %s\n", resetReasonText());
  logLine("BOOT", resetReasonText());   // also lands in the on-board ring
  logLine("BOOT", fwVersionLine());     // dev rule 4: flashed version lands in the ring too
  Serial.println("==============================");
}

// `buffers`: report THIS build's AI buffer tuning (src/ai_buffers.h) in plain
// language. Tuning is a compile-time act: edit ai_buffers.h -> rebuild -> flash;
// the compile checks refuse impossible values. This command shows the result so
// you never have to guess what a build is configured with.
void runBuffersCmd() {
  Serial.println("--- AI buffer tuning (compiled in; edit src/ai_buffers.h) ---");
  Serial.printf("what you said - STT text   : %u chars\n", (unsigned)AI_TEXT_LEN);
  Serial.printf("written answer - MAX       : %u chars   <- the master knob\n", (unsigned)AI_REPLY_LEN);
  Serial.printf("LLM JSON reply body        : %u B (derived: reply x2 + framing)\n", (unsigned)AI_JSON_CAP);
  Serial.printf("spoken answer - MAX        : %u chars\n", (unsigned)AI_TTS_CHARS);
  Serial.printf("TTS audio WAV - MAX        : %u B  (~%u s of 16 kHz mono)\n",
                (unsigned)AI_TTS_WAV_CAP, (unsigned)(AI_TTS_WAV_CAP / 32000UL));
  Serial.println("To tune: change a number in src/ai_buffers.h, rebuild, flash.");
  Serial.println("Every setting is checked at compile time - a bad combo won't build.");
}

void printHelp() {
  Serial.println("S6 assistant commands:");
  Serial.println("  wifi     - join Wi-Fi (retry after a drop)");
  Serial.println("  ip       - network + NTP + post-target status");
  Serial.println("  net      - network module status (same as 'ip')");
  Serial.println("  http <u> - GET a URL (http:// or https://; bare 'http' = ping)");
  Serial.println("  ping     - GET the network probe URL");
  Serial.println("  post <u> - set + use the upload URL (recorded WAV, multipart)");
  Serial.println("  api <url> - set the AI pipeline base (persisted in NVS)");
  Serial.println("  apistt/apichat/apitts <url> - per-step AI base (empty=use 'api')");
  Serial.println("  chatmodel <m> - LLM model (gemini-3.8-flash / openai/gpt-oss-20b ...)");
  Serial.println("  sttmodel <m> - STT model (whisper-large-v3-turbo for Groq)");
  Serial.println("  sttprov <p>  - STT provider (default azure): ''/auto=OpenAI-multipart(groq/echo), 'azure', 'gcp'");
  Serial.println("  sttregion <r>- Azure STT region (default northeurope; used only with sttprov azure)");
  Serial.println("  ttsmodel <m> - TTS model (canopylabs/orpheus-v1-english for Groq)");
  Serial.println("  voice <v>    - TTS voice (alloy / troy / hannah ...)");
  Serial.println("  ttshint <d>  - TTS delivery: fast|cheerful|excited|whispers|slow|none (persists)");
  Serial.println("  volume <0-100> - live speaker/codec output gain (persists; 90 default)");
  Serial.println("  chat <text>  - test the LLM step (prints the reply)");
  Serial.println("  model     - show the model tier registry + current tier");
  Serial.println("  model <m> - switch tier: echo | atlas | oracle (writes NVS)");
  Serial.println("  ask <m> <p> - one-shot LLM question via that tier");
  Serial.println("  face     - show the face skin (dot | tamagotchi | eyes; persists)");  // v1.21.0
  Serial.println("  face <s> - switch face skin on the TFT (BOOT tap cycles too)");
  Serial.println("  facepreset <list|load|save|current|delete|apply> [name]  - face+mood design presets (JSON in NVS)");
  Serial.println("  key <k>   - set the AI API key (persists in NVS; empty clears)");
  Serial.println("  record   - record 3 s, then put it through the pipeline");
  Serial.println("  say <t>  - speak text (long text plays in parts, like a long answer)");
  Serial.println("  play     - replay the last WAV (recording or last reply)");
  Serial.println("  vu       - mic level meter for 1 s");
  Serial.println("  audio    - audio status");
  Serial.println("  idle | listen | think | speak - force state (LED colour)");
  Serial.println("  state    - current state + S5 phase");
  Serial.println("  sm       - S5 machine dump (state, phase, deadline, flags)");
  Serial.println("  batt     - read battery once");
  Serial.println("  info     - boot info");
  Serial.println("  version  - firmware version of THIS build (dev rule 4)");
  Serial.println("  buffers  - show AI buffer tuning (written/spoken reply sizes)");
  Serial.println("  log      - dump on-board log ring (last 48 lines, newest first)");
  Serial.println("  help     - this list");
  Serial.println("Also: BOOT tap = next face skin (A/B on the TFT); BOOT hold = push-to-talk");
  Serial.println("  (STT+LLM+TTS via the AI base; a warning flashes on screen if it fails).");
}

// S5: full machine dump for on-hardware verification via the serial monitor.
void printMachineInfo() {
  Serial.printf("state   : %s\n", stateName(g_sm.state));
  Serial.printf("phase   : %s\n", smPhaseName(g_sm.phase));
  Serial.printf("deadline: %lu ms\n", (unsigned long)g_sm.deadline);
  Serial.printf("pttArm  : %s\n", g_sm.pttArmed ? "armed" : "-");
  Serial.printf("netReady: %s | netOk: %s\n",
                g_sm.netReady ? "yes" : "no", g_sm.netOk ? "yes" : "no");
  Serial.printf("netStack: %u B high-water (last net job, task stack %lu)\n",
                (unsigned)g_jobStackHw, (unsigned long)NET_JOB_STACK);
}

// `log`: dump the on-board log ring newest-first. This is the "I wasn't
// watching the serial monitor" diagnostic — reproduce the failure, then dump.
static void printLogCmd() {
  const unsigned n = g_logBuf.count();
  Serial.printf("--- on-board log ring (%u lines, newest first) ---\n", n);
  for (int i = (int)n - 1; i >= 0; i--) Serial.println(g_logBuf.line((unsigned)i));
  Serial.println("--- end ---");
}

void runRecordCmd() {
  if (g_sm.state != ST_IDLE) { logLine("AUDIO", "busy - not recording"); return; }
  if (netJobBusy()) { logLine("AUDIO", "busy - network job in flight"); return; }
  if (g_jobDone) netJobDiscardResult();          // clear any unconsumed leftover reply first
  smStartRecordCmd(g_sm, millis(), RECORD_CMD_MS);   // LISTEN + auto-stop armed
  beginListeningFromMachine("cmd record");
  appendTranscript("recording 3 s (cmd)");
}

void runPlayCmd() {
  if (!audioWav()) { logLine("AUDIO", "nothing recorded to play"); return; }
  if (g_sm.state != ST_IDLE) { logLine("AUDIO", "busy - not playing"); return; }
  g_stubReplay = true;                               // `play` = intentional replay (echo OK)
  smManualPlay(g_sm, millis());                      // THINK-stub -> replay -> SPEAK
  applyState("cmd play");
  appendTranscript("playing last WAV");
}

void runVuCmd() {
  if (g_sm.state != ST_IDLE) { logLine("AUDIO", "busy - not metering"); return; }
  audioVuArm();
  logLine("AUDIO", "vu: sampling mic 1 s (speak near the mic)");
}

// Loop-side VU sampling + stats print (buffers live in audio_io).
void pumpVu() { audioVuPump(); }

void printAudioInfo() {
  const WavInfo& wif = audioWavInfo();
  Serial.println("audio status:");
  Serial.printf("  codec  : %s\n", g_audioOk ? "ES8311 ready (16 kHz mono)" : "NOT INITIALISED");
  Serial.printf("  record : %s (%u bytes",
                audioWav() ? "available" : "none",
                (unsigned)audioWavLen());
  if (audioWav()) {
    uint64_t bps = (uint64_t)wif.sampleRate * wif.channels * (wif.bitsPerSample / 8);
    Serial.printf(", %.2f s @ %lu Hz)\n",
                  (double)wif.dataSize / (double)bps, wif.sampleRate);
  } else {
    Serial.println(")");
  }
  Serial.printf("  state  : %s (phase %s)\n", stateName(g_sm.state), smPhaseName(g_sm.phase));
}

void handleSerial() {
  static String line = "";
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.length() > 0) {
        String raw = line;                 // keep case + URL args for `http`/`post`
        line.toLowerCase();
        logLine("CMD-IN", line.c_str());
        switch (cliParse(line.c_str())) {
          case CMD_IDLE:   smForceState(g_sm, ST_IDLE, millis());   applyState("cmd"); break;
          case CMD_LISTEN: smForceState(g_sm, ST_LISTEN, millis()); applyState("cmd"); break;
          case CMD_THINK:  smForceState(g_sm, ST_THINK, millis());  applyState("cmd"); break;
          case CMD_SPEAK:
            smForceState(g_sm, ST_SPEAK, millis());
            if (audioWav() && audioWavInfo().dataSize > 0) {   // debug replay (like `play`)
              const WavInfo& wif = audioWavInfo();
              const uint64_t bps = (uint64_t)wif.sampleRate * wif.channels *
                                   (wif.bitsPerSample / 8);
              smPlaybackStarted(g_sm, bps ? (uint32_t)((uint64_t)wif.dataSize * 1000 / bps) : 0,
                                millis());
            }
            applyState("cmd");
            break;
          case CMD_STATE: {
            char msg[48];
            snprintf(msg, sizeof(msg), "%s (phase %s)", stateName(g_sm.state), smPhaseName(g_sm.phase));
            logLine("STATE", msg);
            break;
          }
          case CMD_SM:     printMachineInfo(); break;
          case CMD_BATT:   readBattery(); printBattery(); break;
          case CMD_INFO:   printBootInfo(); break;
          case CMD_VERSION: Serial.printf("Firmware version: %s\n", fwVersionLine()); break;
          case CMD_BUFFERS: runBuffersCmd(); break;
          case CMD_LOG:    printLogCmd(); break;
          case CMD_HELP:   printHelp(); break;
          case CMD_RECORD: if (g_audioOk) runRecordCmd(); else logLine("AUDIO", "audio unavailable"); break;
          case CMD_PLAY:   if (g_audioOk) runPlayCmd();   else logLine("AUDIO", "audio unavailable"); break;
          case CMD_VU:     if (g_audioOk) runVuCmd();     else logLine("AUDIO", "audio unavailable"); break;
          case CMD_AUDIO:  printAudioInfo(); break;
          case CMD_WIFI:   wifiConnect(); break;
          case CMD_IP:     printNetInfo(); break;
          case CMD_NET:    printNetInfo(); break;
          case CMD_HTTP: {                       // `http` | `http <url>` | `http://...`
            String rest = raw;
            if (rest.startsWith("http://") || rest.startsWith("https://")) {
              // full URL typed as-is
            } else if (rest.startsWith("http ")) {
              rest = rest.substring(5);
              rest.trim();
              if (rest.isEmpty()) rest = NET_PING_URL;
              else if (!(rest.startsWith("http://") || rest.startsWith("https://"))) {
                rest = String("http://") + rest;
              }
            } else {
              rest = NET_PING_URL;
            }
            runHttpGetCmd(rest.c_str());
            break;
          }
          case CMD_PING:   runHttpGetCmd(NET_PING_URL); break;
          case CMD_POST: {                       // `post` | `post <url>`
            String rest = raw;
            if (rest.startsWith("post ")) { rest = rest.substring(5); rest.trim(); }
            else rest = "";
            runPostCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_API: {                        // `api` | `api <url>`
            String rest = raw;
            if (rest.startsWith("api ")) { rest = rest.substring(4); rest.trim(); }
            else rest = "";
            runApiCmd(rest.isEmpty() ? nullptr : rest.c_str());
            printNetInfo();
            break;
          }
          case CMD_KEY: {                        // `key` (clear) | `key <k>`
            String rest = raw;
            if (rest.startsWith("key ")) { rest = rest.substring(4); rest.trim(); }
            else rest = "";
            runKeyCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_APISTT: {                     // per-step bases
            String rest = raw;
            if (rest.startsWith("apistt ")) { rest = rest.substring(7); rest.trim(); }
            else rest = "";
            runApiSttCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_APICHAT: {
            String rest = raw;
            if (rest.startsWith("apichat ")) { rest = rest.substring(8); rest.trim(); }
            else rest = "";
            runApiChatCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_APITTS: {
            String rest = raw;
            if (rest.startsWith("apitts ")) { rest = rest.substring(7); rest.trim(); }
            else rest = "";
            runApiTtsCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_CHATMODEL: {                  // LLM model name
            String rest = raw;
            if (rest.startsWith("chatmodel ")) { rest = rest.substring(10); rest.trim(); }
            else rest = "";
            runChatModelCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_CHAT: {                       // LLM-only test: `chat <text>`
            String rest = raw;
            if (rest.startsWith("chat ")) rest = rest.substring(5);
            else rest = "";
            rest.trim();
            runChatCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_STTMODEL: {                   // STT model override (e.g. Groq)
            String rest = raw;
            if (rest.startsWith("sttmodel ")) { rest = rest.substring(8); rest.trim(); }
            else rest = "";
            runSttModelCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_TTSMODEL: {                   // TTS model override (e.g. Groq)
            String rest = raw;
            if (rest.startsWith("ttsmodel ")) { rest = rest.substring(8); rest.trim(); }
            else rest = "";
            runTtsModelCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_VOICE: {                      // TTS voice override
            String rest = raw;
            if (rest.startsWith("voice ")) { rest = rest.substring(6); rest.trim(); }
            else rest = "";
            runVoiceCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_TTSHINT: {                    // (v1.14.0) TTS delivery direction
            String rest = raw;
            if (rest.startsWith("ttshint ")) { rest = rest.substring(7); rest.trim(); }
            else rest = "";
            runTtsHintCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_VOLUME: {                     // (v1.14.0) live codec output gain
            String rest = raw;
            if (rest.startsWith("volume ")) { rest = rest.substring(7); rest.trim(); }
            else rest = "";
            runVolumeCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_STTPROV: {                 // native STT provider switch
            String rest = raw;
            if (rest.startsWith("sttprov ")) { rest = rest.substring(8); rest.trim(); }
            else rest = "";
            runSttProvCmd(rest.isEmpty() ? nullptr : rest.c_str());
            printNetInfo();
            break;
          }
          case CMD_STTREGION: {               // Azure STT region
            String rest = raw;
            if (rest.startsWith("sttregion ")) { rest = rest.substring(10); rest.trim(); }
            else rest = "";
            runSttRegionCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_MODEL: {                     // `model` | `model <name>` (tier switch)
            String rest = raw;
            if (rest.startsWith("model ")) { rest = rest.substring(6); rest.trim(); }
            else rest = "";
            runModelCmd(rest.isEmpty() ? nullptr : rest.c_str());
            break;
          }
          case CMD_FACE: {                      // (v1.16.0) face skin switch / v1.28.0 face preset
            String rest = raw;
            if (rest.startsWith("face ")) { rest = rest.substring(5); rest.trim(); }
            else rest = "";
            // v1.28.0: `facepreset <list|load|save|current|delete|apply> [name]`
            if (rest.startsWith("facepreset ")) {
              rest = rest.substring(10); rest.trim();
              runFacePresetCmd(rest.isEmpty() ? nullptr : rest.c_str());
            } else {
              runFaceCmd(rest.isEmpty() ? nullptr : rest.c_str());
            }
            break;
          }
          case CMD_ASK: {                       // `ask <name> <prompt>` (one-shot LLM)
            String rest = raw;
            String askName = "", askPrompt = "";
            if (rest.startsWith("ask ")) {
              rest = rest.substring(4);
              rest.trim();
              int sp = rest.indexOf(' ');
              if (sp < 0) { askName = rest; }
              else {
                askName = rest.substring(0, sp);
                askPrompt = rest.substring(sp + 1);
                askPrompt.trim();
              }
            }
            runAskCmd(askName.isEmpty() ? nullptr : askName.c_str(),
                      askPrompt.isEmpty() ? nullptr : askPrompt.c_str());
            break;
          }
          case CMD_UNKNOWN:
            if (line.startsWith("say ")) {        // (v1.40.0) speak text via the parts path
              runSayCmd(raw.substring(4).c_str());
              break;
            }
            Serial.printf("> unknown: %s (try 'help')\n", line.c_str());
            break;
          default: break;
        }
        line = "";
      }
    } else {
      line += c;
    }
  }
}

// ------------------------------------------------------------------
// setup / loop
// ------------------------------------------------------------------

// Persistent network worker: reserve the task stack ONCE, as the FIRST thing in
// setup() (before TFT/LVGL/audio/WiFi/NVS fragment the heap). A 32 KB
// CONTIGUOUS internal-RAM block is only reliably available at that point - a
// later malloc() (build 7, 64 KB) fell back to PSRAM, and a FreeRTOS task
// running on a PSRAM stack wedges the whole board during the STT hop (v1.5.2
// builds 7.0/7.1: reproduced live, "prev boot CRASHED in AI job (hop STT)").
// It waits for job tickets, so the big stack never has to be (re)allocated per
// job - the old per-job creation failed with "xTaskCreatePinnedToCore failed"
// once TLS churn fragmented internal RAM below a contiguous block.
static void armNetWorker() {
  g_netStack = (uint8_t*)heap_caps_malloc(NET_JOB_STACK,
                                          MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!g_netStack)
    g_netStack = (uint8_t*)heap_caps_malloc(NET_JOB_STACK, MALLOC_CAP_SPIRAM);
  g_jobReady = xSemaphoreCreateBinary();
  if (g_netStack && g_jobReady &&
      xTaskCreateStaticPinnedToCore(netWorker, "netjob", NET_JOB_STACK,
                                    nullptr, 1, g_netStack, &g_netTcb, 1) != nullptr) {
    g_netWorkerUp = true;
    // PSRAM on ESP32-S3 is mapped at 0x3C000000-0x3DFFFFFF; internal DRAM is at
    // 0x3FC88000+ (so a bare >= 0x3C000000 check would ALSO flag internal - bug fixed).
    const bool inPsram = (g_netStack &&
                          (uintptr_t)g_netStack >= 0x3C000000u &&
                          (uintptr_t)g_netStack <  0x3E000000u);
    char m[88];
    snprintf(m, sizeof(m), "worker: armed (%u KB %s stack reserved once)",
             (unsigned)(NET_JOB_STACK / 1024),
             inPsram ? "PSRAM-FALLBACK" : "internal-RAM");
    logLine("NET", m);
    // PSRAM fallback is a LAST resort (task stacks there can wedge the board) -
    // say it loudly so it is never silently armed.
    if (inPsram)
      logLine("NET", "worker: WARNING - stack in PSRAM (internal RAM was full)");
  } else {
    g_netWorkerUp = false;
    logLine("NET", "worker: NOT armed - network jobs disabled");
  }
}

void setup() {
  // (v1.37.0) room for a whole `face facepreset set {json}` line from the studio
  // (the default 256-byte RX buffer could drop the tail of a ~700-byte preset).
  Serial.setRxBufferSize(2048);
  Serial.begin(921600);
  for (int i = 0; i < 20 && !Serial; i++) delay(50);

  // Reserve the network worker's big INTERNAL stack while the heap is still
  // pristine (see armNetWorker) - do this before anything else allocates.
  armNetWorker();

  // Crash sentinel: if the previous boot died inside the network job, say so
  // BEFORE anything else (RTC backup RAM survives the panic/reboot).
  if (g_rtcMagic == kRtcMagic && g_rtcInJob == 1) {
    snprintf(g_bootCrashMsg, sizeof(g_bootCrashMsg),
             "prev boot CRASHED in AI job (hop %s)", g_rtcHope);
    logLine("BOOT", g_bootCrashMsg);
  } else {
    const esp_reset_reason_t r = esp_reset_reason();
    if (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
        r == ESP_RST_WDT || r == ESP_RST_BROWNOUT) {
      snprintf(g_bootCrashMsg, sizeof(g_bootCrashMsg), "prev boot reset: %s",
               resetReasonText());
      logLine("BOOT", g_bootCrashMsg);
    }
  }
  g_rtcMagic = kRtcMagic;
  g_rtcInJob = 0;
  g_rtcHope[0] = '-'; g_rtcHope[1] = '\0';

  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(BAT_ADC_PIN, INPUT);

  smInit(g_sm, kSmCfg, millis());   // S5: the formal assistant machine @ IDLE

  strip.begin();
  strip.setBrightness(40);

  tft.init();
  tft.setRotation(HOME_ROTATION);

  readBattery();               // first reading before the UI starts
  lvglInit();

  // Show a reboot reason / crash report on the TFT (visible even if the serial
  // port re-enumerated on us and we missed the boot banner).
  if (g_bootCrashMsg[0]) showWarning(g_bootCrashMsg);

  // Module log wiring: audio_io + net_http log through the same serial + ring.
  audioSetLog(logLine);
  ngSetLog(logLine);

  g_audioOk = audioInit();
  if (!g_audioOk) logLine("AUDIO", "audio init FAILED - continuing without audio");

  // S3 network: join Wi-Fi at boot (bounded), sync NTP on success. This blocks
  // a few seconds; the board still boots fine offline (type `wifi` later).
  strlcpy(g_postUrl, NET_POST_URL, sizeof(g_postUrl));
  aiConfigLoad();                   // S6: restore persisted api/key/models/post from NVS
  // (v1.14.0) restore the persisted codec output gain (audioInit's built-in 90
  // is the power-on default; a saved `volume` value wins over it).
  if (g_audioOk) audioSetVolume(g_spkVolume);
  WiFi.onEvent(onWiFiEvent);

  wifiConnect();

  applyState("boot");

  printBootInfo();
  printHelp();
  logLine("TRACE", g_apiBase[0]
                     ? "ready - hold BOOT to talk (AI pipeline armed)"
                     : "ready - hold BOOT to talk (no AI base - set 'api <url>' + 'key <k>')");
}

void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    logLine("BEAT", "alive");
  }
  lv_timer_handler();       /* let the GUI do its work */
  handleSerial();
  pollButton();
  machineStep();            /* S5: drive the assistant automaton + audio pumps */
  wifiMaintain();           /* S3: reconnect only while idle */
  pollNetJobs();            /* S3: claim/print/discard finished HTTP jobs */
  if (g_audioOk) {
    if (audioCapturePump(g_sm.state == ST_LISTEN))  // max length hit -> finish via machine
      finishRecordingFromMachine("max length", millis());
    pumpVu();               /* only while the VU window is open */
  }
  delay(5);
}
