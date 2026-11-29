#pragma once
#include <cstddef>

// Leading spoken-name extraction (ROADMAP-models.md §5.3 step 1).
// After STT, the first word of the transcript may name a model tier:
//   "atlas, how do I..."  -> name="atlas",  prompt="how do I..."
//   "Atlas how do I..."   -> name="atlas",  prompt="how do I..."
//   "what is 2+2?"        -> name="" (none), prompt="what is 2+2?"
// A leading word only counts as a name when it matches a registry entry
// (model_registry::modelIsKnown), so ordinary questions keep their full text.
// No match -> name="" and the caller uses the default LOW entry.
//
// Returns true when a name was found; `name` is the canonical lower-case alias.
// Empty/nearly-empty input returns false with both outputs cleared.
bool extractName(const char* text, char* name, size_t nameCap,
                 char* prompt, size_t promptCap);