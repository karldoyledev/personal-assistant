#include "tts_chunk.h"

static bool ttsIsSpace(char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
static bool ttsIsCont(unsigned char c) { return (c & 0xC0) == 0x80; }   // UTF-8 continuation byte

size_t ttsSkipSpace(const char* s) {
  if (!s) return 0;
  size_t i = 0;
  while (s[i] && ttsIsSpace(s[i])) i++;
  return i;
}

size_t ttsChunkLen(const char* s, size_t maxChars) {
  if (!s || !s[0]) return 0;
  if (maxChars == 0) maxChars = 1;
  // Bounded length scan: we only need to know whether it fits.
  size_t n = 0;
  while (s[n] && n <= maxChars) n++;
  if (n <= maxChars) return n;                     // the rest fits in one chunk

  const size_t minUse = maxChars / 3;              // don't emit tiny fragments
  size_t sentence = 0, clause = 0, space = 0;
  for (size_t i = 0; i < maxChars; i++) {
    const char c = s[i];
    const char next = s[i + 1];                    // i + 1 <= maxChars < n: in bounds
    const bool brk = ttsIsSpace(next) || next == '"' || next == '\'' || next == ')';
    if ((c == '.' || c == '!' || c == '?') && brk) sentence = i + 1;
    else if (c == '\n') sentence = i + 1;
    else if ((c == ',' || c == ';' || c == ':') && brk) clause = i + 1;
    else if (ttsIsSpace(c)) space = i;
  }
  if (sentence >= minUse && sentence > 0) return sentence;
  if (clause >= minUse && clause > 0) return clause;
  if (space > 0) return space;
  size_t cut = maxChars;                           // one huge "word": hard cut
  while (cut > 1 && ttsIsCont((unsigned char)s[cut])) cut--;   // keep UTF-8 intact
  return cut;
}
