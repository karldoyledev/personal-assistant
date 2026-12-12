#pragma once
// tts_chunk - split a long reply into speakable pieces (pure, host-tested).
//
// (v1.40.0) Groq Orpheus accepts at most 200 characters per TTS request and
// silently drops the end of a longer input (measured 2026-12-07: 450 chars came
// back as 20 s of audio instead of ~30 s). Long answers are therefore spoken as
// a sequence of chunks, each ending at a natural break.
#include <stddef.h>

// Length of the next chunk at the start of `s` (no more than maxChars bytes).
// Preference: the last sentence end (. ! ? or a newline) that leaves at least a
// third of the budget used, else the last clause break (, ; :), else the last
// space, else a hard cut that never splits a UTF-8 character. Returns the whole
// remaining length when it already fits. 0 only for an empty/NULL string.
size_t ttsChunkLen(const char* s, size_t maxChars);

// Number of leading spaces / newlines / tabs to skip before the next chunk.
size_t ttsSkipSpace(const char* s);
