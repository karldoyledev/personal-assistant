#include "chat.h"
#include <cctype>
#include <cstddef>

namespace {

bool startsWithCi(const char* s, const char* pre) {
  if (!s || !pre) return false;
  for (size_t i = 0; pre[i] != '\0'; i++) {
    if (std::tolower((unsigned char)s[i]) != std::tolower((unsigned char)pre[i])) {
      return false;
    }
  }
  return true;
}

}  // namespace

ChatRole chatClassify(const char* line) {
  if (!line || line[0] == '\0') return CHAT_ROLE_SYSTEM;

  // Explicit role tags (future S6 uses these for STT/LLM text).
  if (startsWithCi(line, "U:") || startsWithCi(line, "user:")) return CHAT_ROLE_USER;
  if (startsWithCi(line, "A:") || startsWithCi(line, "assistant:")) return CHAT_ROLE_ASSISTANT;

  // Content heuristics for the S2/S3 lines already in the ring.
  if (startsWithCi(line, "reply") || startsWithCi(line, "server")) {
    return CHAT_ROLE_ASSISTANT;
  }

  return CHAT_ROLE_SYSTEM;
}

const char* chatRoleName(ChatRole role) {
  switch (role) {
    case CHAT_ROLE_USER:      return "user";
    case CHAT_ROLE_ASSISTANT: return "assistant";
    default:                  return "system";
  }
}
