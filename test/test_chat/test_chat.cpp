// Host unit tests for src/chat.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include "../../src/chat.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_null_and_empty_are_system(void) {
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify(NULL));
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify(""));
}

void test_system_status_lines(void) {
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify("recording... speak now"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify("record done - 98348 bytes"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify("playback done"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify("cancelled"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify("recording too short"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_SYSTEM, chatClassify("thinking (network)..."));
}

void test_assistant_content_heuristics(void) {
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("reply: server audio (S3)"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("server WAV 98348 B (3.07 s) -> SPEAK"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("REPLY: hello"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("Server says hi"));
}

void test_explicit_user_tags(void) {
  TEST_ASSERT_EQUAL(CHAT_ROLE_USER, chatClassify("U: what is the weather?"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_USER, chatClassify("u: hello"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_USER, chatClassify("user: tell me a joke"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_USER, chatClassify("USER: hi"));
}

void test_explicit_assistant_tags(void) {
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("A: it is sunny today"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("a: sure thing"));
  TEST_ASSERT_EQUAL(CHAT_ROLE_ASSISTANT, chatClassify("assistant: hello there"));
}

void test_role_names(void) {
  TEST_ASSERT_EQUAL_STRING("system", chatRoleName(CHAT_ROLE_SYSTEM));
  TEST_ASSERT_EQUAL_STRING("user", chatRoleName(CHAT_ROLE_USER));
  TEST_ASSERT_EQUAL_STRING("assistant", chatRoleName(CHAT_ROLE_ASSISTANT));
  TEST_ASSERT_EQUAL_STRING("system", chatRoleName((ChatRole)99));
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_null_and_empty_are_system);
  RUN_TEST(test_system_status_lines);
  RUN_TEST(test_assistant_content_heuristics);
  RUN_TEST(test_explicit_user_tags);
  RUN_TEST(test_explicit_assistant_tags);
  RUN_TEST(test_role_names);
  return UNITY_END();
}
