#pragma once
#include <cstddef>

// Named model routing (Phase 2 "Models" element — ROADMAP-models.md §5).
// A small name -> model table: the user refers to a model by name and the
// registry resolves it to a provider + per-step model ids. Unknown or empty
// name -> the default LOW entry ("echo"). Pure, Arduino-free, host-testable.
//
// Backups / rotation chains (STT/TTS `groq->azure->gcp`, the HARD LLM `:free`
// rotation) intentionally live in Data/ai-chain.json (one chain config, not a
// copy here); this table carries the primary provider + model id per tier.

// Values are prefixed TIER_ because the Arduino framework #defines LOW/HIGH
// as macros in esp32-hal-gpio.h — platform-independent names keep this header
// buildable on both host (pio test -e native) and device (pio run).
enum class Tier { TIER_LOW, TIER_MEDIUM, TIER_HARD };
enum class Provider { GROQ, OPENROUTER, GEMINI };  // GEMINI = future adapter slot

struct ModelEntry {
  const char* name;     // canonical lower-case name ("echo" / "atlas" / "oracle")
  Tier        tier;
  Provider    provider;    // primary provider for this tier's LLM step
  const char* llm;     // OpenAI-compatible LLM model id on that provider
  const char* stt;     // primary STT model id (backups: ai-chain.json)
  const char* tts;     // primary TTS model id (backups: ai-chain.json)
  const char* voice;   // TTS voice for this tier
};

// Always succeeds: unknown/empty name -> the default (echo / LOW) entry.
ModelEntry modelByName(const char* name);

// The default entry used when no name is given (echo / LOW).
ModelEntry modelDefault();

// Case-insensitive membership test — is this a *registered model alias*?
// (Used by name_extractor to decide if a leading spoken word is a name.)
bool modelIsKnown(const char* name);

// Human labels.
const char* tierName(Tier t);
const char* providerName(Provider p);

// OpenAI-compatible default base URL for a provider (public, not a secret).
const char* providerBaseUrl(Provider p);

// Provider API key from src/secrets.h ("" when not set on this machine).
const char* providerApiKey(Provider p);