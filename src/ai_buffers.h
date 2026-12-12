#pragma once
// =============================================================================
//  AI BUFFER SIZING — the ONE place to tune the assistant's answers
//  (read this file first; it explains everything in plain language)
// =============================================================================
// Every buffer that carries assistant TEXT or AUDIO is defined here. Change a
// number, rebuild, flash, then type `buffers` at the serial console to see the
// compiled values. Impossible settings are refused AT COMPILE TIME by the
// static_assert checks at the bottom, so tuning can never silently break the
// pipeline — if it would, the build simply does not happen.
//
//  UNITS USED IN THIS FILE
//    chars : one text character (what the assistant "writes")
//    B/KB  : bytes / 1024 bytes (memory; the board has 512 KB internal RAM and
//            8 MB PSRAM)
//    s     : seconds of audio (see "the two kinds of size" below)
//
//  THE TWO KINDS OF SIZE  (why the numbers are linked the way they are)
//  ---------------------------------------------------------------------
//  TEXT stages are linked by JSON escaping. The LLM reply arrives as raw JSON
//  ("the body") and is unpacked into plain text ("the reply"). JSON escaping
//  can DOUBLE the text (`newline` becomes `\n`, a quote becomes `\"`), so the
//  body must always be "(text x 2) + framing". Bigger text => bigger body.
//  That is the only link, and it is encoded below: AI_JSON_CAP is derived
//  from AI_REPLY_LEN, so the chain cannot drift apart.
//
//  VOICE is timed, not counted. The board plays 16 kHz mono audio, which is
//  ~32 KB of WAV per second. The TTS "output" cap is really a SECONDS budget:
//  the 2 MB default below ~= 64 s. A spoken clip longer than that is cut at
//  download and plays truncated. That is why the SPOKEN input (AI_TTS_CHARS)
//  is deliberately modest while the WRITTEN reply (AI_REPLY_LEN) can be a page.
//
//  THE TUNING WORKFLOW  (what the knobs below mean)
//    1. Pick how long the WRITTEN answer may be   -> AI_REPLY_LEN
//    2. Pick how long the SPOKEN answer may be    -> AI_TTS_CHARS
//          (bounded by AI_TTS_WAV_CAP: ~16 s per 512 KB, 64 s at the 2 MB default)
//    3. Want LONGER speech? Raise AI_TTS_WAV_CAP first (e.g. 3072 KB ~= 96 s),
//          then raise AI_TTS_CHARS to match it.
//    4. Everything else either stays tiny or follows automatically.
// =============================================================================

// -----------------------------------------------------------------------------
//  WHAT YOU SAID (STT) — keep tiny
// -----------------------------------------------------------------------------
// The transcript of your spoken question. A spoken question is one sentence, so
// 112 chars is generous. Only raise this if the "U:" line on the screen ever
// shows a clipped question.
#define AI_TEXT_LEN   112

// -----------------------------------------------------------------------------
//  THE WRITTEN ANSWER — the master knob for "how long can it reply?"
// -----------------------------------------------------------------------------
// The FULL assistant answer is kept here after the LLM hop; the on-screen
// transcript and the `chat` command read from it. A longer answer is not lost —
// it is clipped to this size and logged ("LLM reply clipped to N chars").
//   8,000 chars is about a page of text.
// Cost: this array is a static global in internal RAM. 8 KB is ~1.5 % of the
// board's 512 KB internal RAM — cheap, but not free.
#define AI_REPLY_LEN  8192

// -----------------------------------------------------------------------------
//  THE SPOKEN ANSWER — how much of the reply is read out loud
// -----------------------------------------------------------------------------
// Only the first N chars of the answer are sent to the TTS provider.
// Bounded by the VOICE budget below (AI_TTS_WAV_CAP 2 MB ~= 64 s at the board's
// 32 KB/s — or ~43 s if a provider ignores 16 kHz and returns 24 kHz, which is
// what makes 600 chars the safe length under BOTH cases). Anything longer is
// shown in the transcript but NOT spoken.
// To speak longer: raise AI_TTS_WAV_CAP first, then raise this number.
#define AI_TTS_CHARS  600

// -----------------------------------------------------------------------------
//  THE VOICE OUTPUT — how big the downloaded TTS audio may be (a SECONDS budget)
// -----------------------------------------------------------------------------
// The largest downloaded WAV the board will keep. PSRAM-backed, so large caps
// are cheap (the board has 8 MB and ~7.99 MB free at boot). At 32 KB per second
// of 16 kHz mono audio:
//     512 KB = 16 s    (the old default)
//    1024 KB = 32 s
//    2048 KB = 64 s    (DEFAULT - peak PSRAM ~4 MB of 8 MB, ~50% headroom)
//    3072 KB = 96 s    (max recommended - peak ~5.6 MB)
// A bigger download simply plays longer; playback streams from this one buffer,
// so there is NO extra memory cost while playing.
// (v1.40.0) Characters of reply text per TTS request. Groq Orpheus allows 200
// per request (incl. the "[fast] " cadence tag) and silently drops the end of a
// longer input, so long answers are spoken as chunks of up to this many chars,
// cut at sentence / clause breaks (src/tts_chunk.h).
#define AI_TTS_CHUNK  180

#define AI_TTS_WAV_CAP (2UL * 1024UL * 1024UL)

// ====== PART 2 FOLLOWS (JSON body cap + compile-time safety checks) ======

// -----------------------------------------------------------------------------
//  THE JSON BODY — DERIVED from AI_REPLY_LEN, normally do not touch
// -----------------------------------------------------------------------------
// The raw LLM reply body. Must be "the reply, escaped (up to x2), plus JSON
// framing". Kept in step with AI_REPLY_LEN so the text chain stays consistent;
// only override it if YOUR provider adds an unusual amount of framing.
#define AI_JSON_CAP    (AI_REPLY_LEN * 2 + 4096)

// -----------------------------------------------------------------------------
//  SAFETY — these run on EVERY build (device + host tests) and REFUSE to
//  compile an impossible setup. Each message says exactly what is wrong and
//  what to change.
// -----------------------------------------------------------------------------
static_assert(AI_TEXT_LEN > 0,
    "AI_TEXT_LEN: must be at least 1 char.");

static_assert(AI_REPLY_LEN >= AI_TEXT_LEN,
    "AI_REPLY_LEN: must be at least AI_TEXT_LEN "
    "(the answer can't be shorter than the question you asked).");

static_assert(AI_TTS_CHUNK > 0 && AI_TTS_CHUNK <= AI_TTS_CHARS,
              "AI_TTS_CHUNK must be positive and no larger than AI_TTS_CHARS.");
static_assert(AI_TTS_CHARS > 0 && AI_TTS_CHARS <= AI_REPLY_LEN,
    "AI_TTS_CHARS: must be between 1 and AI_REPLY_LEN "
    "(you can't speak more than has been written).");

static_assert(AI_TTS_WAV_CAP >= (64 * 1024UL),
    "AI_TTS_WAV_CAP: too small to hold even a short WAV (needs at least 64 KB).");

static_assert(AI_JSON_CAP >= (AI_REPLY_LEN * 2) + 1024,
    "AI_JSON_CAP: must be >= 2x AI_REPLY_LEN + framing, "
    "or a full-length reply arrives as truncated JSON and fails to parse.");