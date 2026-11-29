#include "model_registry.h"
#include "secrets.h"
#include <cctype>

// ---------------------------------------------------------------------------
// The registry (ROADMAP-models.md §5.2 — canonical tier table, 2026-11-28).
// Each row mirrors the §5.2 table: name -> tier -> primary provider + IDs.
// Backups for STT/TTS (`groq->azure->gcp`, identical for every row) and the
// HARD-LLM `:free` rotation live in Data/ai-chain.json — update THAT file,
// not this table, when the chains change.
//
// Primary STT/TTS for every row run on Groq (whisper + orpheus at 16 kHz); only
// the LLM step changes provider between tiers (Groq for LOW/MEDIUM, OpenRouter
// `:free` for HARD). The device applies this per-step with one base+key each.
// ---------------------------------------------------------------------------

namespace {

const ModelEntry kRegistry[] = {
  {
    "echo", Tier::TIER_LOW,    Provider::GROQ,
    /* llm */ "openai/gpt-oss-20b",
    /* stt */ "whisper-large-v3-turbo",
    /* tts */ "canopylabs/orpheus-v1-english",
    /* voice */ "troy",
  },
  {
    "atlas", Tier::TIER_MEDIUM, Provider::GROQ,
    /* llm */ "openai/gpt-oss-120b",
    /* stt */ "whisper-large-v3-turbo",
    /* tts */ "canopylabs/orpheus-v1-english",
    /* voice */ "troy",
  },
  {
    "oracle", Tier::TIER_HARD, Provider::OPENROUTER,
    /* llm */ "nvidia/nemotron-3-ultra-550b-a55b:free",  // :free rotation primary (ai-chain.json re-drives it)
    /* stt */ "whisper-large-v3-turbo",
    /* tts */ "canopylabs/orpheus-v1-english",
    /* voice */ "troy",
  },
};
const size_t kRegCount = sizeof(kRegistry) / sizeof(kRegistry[0]);

bool nameEqCi(const char* a, const char* b) {
  if (!a || !b) return false;
  for (size_t i = 0; a[i] != '\0' && b[i] != '\0'; i++) {
    if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) {
      return false;
    }
  }
  return true;
}

}  // namespace

ModelEntry modelDefault() {
  return kRegistry[0];
}

ModelEntry modelByName(const char* name) {
  if (name) {
    for (size_t i = 0; i < kRegCount; i++) {
      if (nameEqCi(name, kRegistry[i].name)) return kRegistry[i];
    }
  }
  return modelDefault();
}

bool modelIsKnown(const char* name) {
  if (!name || name[0] == '\0') return false;
  for (size_t i = 0; i < kRegCount; i++) {
    if (nameEqCi(name, kRegistry[i].name)) return true;
  }
  return false;
}

const char* tierName(Tier t) {
  switch (t) {
    case Tier::TIER_LOW:    return "LOW";
    case Tier::TIER_MEDIUM: return "MEDIUM";
    case Tier::TIER_HARD:   return "HARD";
  }
  return "?";
}

const char* providerName(Provider p) {
  switch (p) {
    case Provider::GROQ:      return "groq";
    case Provider::OPENROUTER: return "openrouter";
    case Provider::GEMINI:    return "gemini";
  }
  return "?";
}

const char* providerBaseUrl(Provider p) {
  switch (p) {
    case Provider::GROQ:      return "https://api.groq.com/openai/v1";
    case Provider::OPENROUTER: return "https://openrouter.ai/api/v1";
    case Provider::GEMINI:
      // Gemini adapter slot (reserved): OpenAI-compatible chat path used by S6.
      return "https://generativelanguage.googleapis.com/v1beta/openai/";
  }
  return "";
}

const char* providerApiKey(Provider p) {
  switch (p) {
    case Provider::GROQ:      return MODEL_KEY_GROQ;
    case Provider::OPENROUTER: return MODEL_KEY_OPENROUTER;
    case Provider::GEMINI:    return MODEL_KEY_GEMINI;
  }
  return "";
}