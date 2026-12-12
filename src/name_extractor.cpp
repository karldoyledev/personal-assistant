#include "name_extractor.h"
#include "model_registry.h"

namespace {

void nxCopyStr(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  size_t i = 0;
  while (src && src[i] != '\0' && i + 1 < cap) {
    dst[i] = src[i];
    i++;
  }
  dst[i] = '\0';
}

bool isSpace(char c)     { return c == ' ' || c == '\t'; }
bool isNameEnd(char c)   { return isSpace(c) || c == ',' || c == ':'; }

}  // namespace

bool extractName(const char* text, char* name, size_t nameCap,
                 char* prompt, size_t promptCap) {
  if (name && nameCap) name[0] = '\0';
  if (prompt && promptCap) prompt[0] = '\0';
  if (!text || !text[0]) return false;

  // Skip leading whitespace, then grab the leading token (up to a space,
  // comma or colon).
  const char* p = text;
  while (*p && isSpace(*p)) p++;
  const char* tokStart = p;
  while (*p && !isNameEnd(*p)) p++;
  const size_t tokLen = (size_t)(p - tokStart);

  const char* rest = p;
  // Skip whitespace, then at most one comma/colon, then more whitespace.
  while (*rest && isSpace(*rest)) rest++;
  if (*rest == ',' || *rest == ':') {
    rest++;
    while (*rest && isSpace(*rest)) rest++;
  }

  if (tokLen == 0) {                       // nothing but whitespace
    nxCopyStr(prompt, promptCap, tokStart);
    return false;
  }

  char tok[16];
  if (tokLen >= sizeof(tok)) {             // too long to be a model alias
    nxCopyStr(prompt, promptCap, tokStart);
    return false;
  }
  for (size_t i = 0; i < tokLen; i++) tok[i] = tokStart[i];
  tok[tokLen] = '\0';

  if (!modelIsKnown(tok)) {                // not a registered name -> whole text
    nxCopyStr(prompt, promptCap, tokStart);
    return false;
  }

  const ModelEntry e = modelByName(tok);   // canonical lower-case alias
  nxCopyStr(name, nameCap, e.name);
  nxCopyStr(prompt, promptCap, rest);
  return true;
}