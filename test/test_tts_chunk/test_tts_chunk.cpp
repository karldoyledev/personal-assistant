// Host unit tests for src/tts_chunk.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <cstring>
#include <string>
#include "../../src/tts_chunk.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_empty_and_null(void) {
  TEST_ASSERT_EQUAL_UINT32(0, ttsChunkLen(nullptr, 180));
  TEST_ASSERT_EQUAL_UINT32(0, ttsChunkLen("", 180));
  TEST_ASSERT_EQUAL_UINT32(0, ttsSkipSpace(nullptr));
}

void test_short_text_is_one_chunk(void) {
  const char* s = "Sure thing! How can I help you today?";
  TEST_ASSERT_EQUAL_UINT32(strlen(s), ttsChunkLen(s, 180));
}

void test_exact_fit_is_one_chunk(void) {
  std::string s(180, 'a');
  TEST_ASSERT_EQUAL_UINT32(180, ttsChunkLen(s.c_str(), 180));
}

void test_cuts_at_last_sentence_end(void) {
  const char* s = "First sentence here. Second one is a bit longer! Third keeps going and going past the limit";
  const size_t n = ttsChunkLen(s, 60);
  TEST_ASSERT_EQUAL_STRING_LEN("First sentence here. Second one is a bit longer!", s, n);
  TEST_ASSERT_EQUAL_UINT32(strlen("First sentence here. Second one is a bit longer!"), n);
}

void test_decimal_point_is_not_a_sentence_end(void) {
  // "3.5" must not split: '.' is followed by a digit, not a space.
  const char* s = "Pi is about 3.14159 and e is about 2.71828, both are irrational numbers that go on";
  const size_t n = ttsChunkLen(s, 50);
  TEST_ASSERT_TRUE(n <= 50);
  TEST_ASSERT_NOT_EQUAL('.', s[n - 1]);
  TEST_ASSERT_EQUAL_STRING_LEN("Pi is about 3.14159 and e is about 2.71828,", s, n);
}

void test_falls_back_to_space(void) {
  const char* s = "one two three four five six seven eight nine ten eleven twelve";
  const size_t n = ttsChunkLen(s, 20);
  TEST_ASSERT_TRUE(n <= 20);
  TEST_ASSERT_EQUAL_CHAR(' ', s[n]);               // ends right before a space
}

void test_tiny_sentence_fragment_is_skipped(void) {
  // A sentence end at 3 chars (< a third of 60) is ignored in favour of a
  // later clause break, so we never speak "Hi." alone and then a long tail.
  const char* s = "Hi. this sentence goes on for quite a while, then it keeps going even further on";
  const size_t n = ttsChunkLen(s, 60);
  TEST_ASSERT_TRUE(n > 3);
  TEST_ASSERT_EQUAL_CHAR(',', s[n - 1]);
}

void test_hard_cut_keeps_utf8_whole(void) {
  // 10 x "é" (2 bytes each) with no spaces: a cut at 7 bytes would split one.
  std::string s;
  for (int i = 0; i < 10; i++) s += "\xC3\xA9";
  const size_t n = ttsChunkLen(s.c_str(), 7);
  TEST_ASSERT_EQUAL_UINT32(6, n);                  // backs off to a char boundary
}

void test_skip_space(void) {
  TEST_ASSERT_EQUAL_UINT32(3, ttsSkipSpace(" \n\tNext"));
  TEST_ASSERT_EQUAL_UINT32(0, ttsSkipSpace("Next"));
}

// Walk a long reply chunk by chunk, as main.cpp does: every chunk fits, no text
// is lost or duplicated, and the loop always makes progress.
void test_walk_covers_whole_text(void) {
  std::string reply;
  for (int i = 0; i < 40; i++)
    reply += "This is sentence number " + std::to_string(i) + ", and it has a clause. ";
  std::string rebuilt;
  size_t pos = ttsSkipSpace(reply.c_str()), chunks = 0;
  while (pos < reply.size()) {
    const size_t n = ttsChunkLen(reply.c_str() + pos, 180);
    TEST_ASSERT_TRUE(n > 0 && n <= 180);
    rebuilt += reply.substr(pos, n) + " ";
    pos += n;
    pos += ttsSkipSpace(reply.c_str() + pos);
    TEST_ASSERT_TRUE(++chunks < 1000);
  }
  // Same words in the same order (whitespace normalised).
  auto squash = [](const std::string& s) {
    std::string o; bool sp = false;
    for (char c : s) { if (c == ' ') { if (!sp && !o.empty()) o += ' '; sp = true; } else { o += c; sp = false; } }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
  };
  TEST_ASSERT_EQUAL_STRING(squash(reply).c_str(), squash(rebuilt).c_str());
  TEST_ASSERT_TRUE(chunks > 10);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_empty_and_null);
  RUN_TEST(test_short_text_is_one_chunk);
  RUN_TEST(test_exact_fit_is_one_chunk);
  RUN_TEST(test_cuts_at_last_sentence_end);
  RUN_TEST(test_decimal_point_is_not_a_sentence_end);
  RUN_TEST(test_falls_back_to_space);
  RUN_TEST(test_tiny_sentence_fragment_is_skipped);
  RUN_TEST(test_hard_cut_keeps_utf8_whole);
  RUN_TEST(test_skip_space);
  RUN_TEST(test_walk_covers_whole_text);
  return UNITY_END();
}
