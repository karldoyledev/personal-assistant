// Host unit tests for src/cli.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include "../../src/cli.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_lowercase_commands(void) {
  TEST_ASSERT_EQUAL(CMD_IDLE, cliParse("idle"));
  TEST_ASSERT_EQUAL(CMD_LISTEN, cliParse("listen"));
  TEST_ASSERT_EQUAL(CMD_THINK, cliParse("think"));
  TEST_ASSERT_EQUAL(CMD_SPEAK, cliParse("speak"));
  TEST_ASSERT_EQUAL(CMD_STATE, cliParse("state"));
  TEST_ASSERT_EQUAL(CMD_BATT, cliParse("batt"));
  TEST_ASSERT_EQUAL(CMD_INFO, cliParse("info"));
  TEST_ASSERT_EQUAL(CMD_VERSION, cliParse("version"));
  TEST_ASSERT_EQUAL(CMD_BUFFERS, cliParse("buffers"));
  TEST_ASSERT_EQUAL(CMD_HELP, cliParse("help"));
  TEST_ASSERT_EQUAL(CMD_RECORD, cliParse("record"));
  TEST_ASSERT_EQUAL(CMD_PLAY, cliParse("play"));
  TEST_ASSERT_EQUAL(CMD_VU, cliParse("vu"));
  TEST_ASSERT_EQUAL(CMD_AUDIO, cliParse("audio"));
  TEST_ASSERT_EQUAL(CMD_WIFI, cliParse("wifi"));
  TEST_ASSERT_EQUAL(CMD_IP, cliParse("ip"));
  TEST_ASSERT_EQUAL(CMD_HTTP, cliParse("http"));
  TEST_ASSERT_EQUAL(CMD_PING, cliParse("ping"));
  TEST_ASSERT_EQUAL(CMD_POST, cliParse("post"));
  TEST_ASSERT_EQUAL(CMD_NET, cliParse("net"));
  TEST_ASSERT_EQUAL(CMD_SM, cliParse("sm"));
  TEST_ASSERT_EQUAL(CMD_API, cliParse("api"));
  TEST_ASSERT_EQUAL(CMD_KEY, cliParse("key"));
  TEST_ASSERT_EQUAL(CMD_APISTT, cliParse("apistt"));
  TEST_ASSERT_EQUAL(CMD_APICHAT, cliParse("apichat"));
  TEST_ASSERT_EQUAL(CMD_APITTS, cliParse("apitts"));
  TEST_ASSERT_EQUAL(CMD_CHATMODEL, cliParse("chatmodel"));
  TEST_ASSERT_EQUAL(CMD_STTMODEL, cliParse("sttmodel"));
  TEST_ASSERT_EQUAL(CMD_TTSMODEL, cliParse("ttsmodel"));
  TEST_ASSERT_EQUAL(CMD_VOICE, cliParse("voice"));
  TEST_ASSERT_EQUAL(CMD_CHAT, cliParse("chat"));
}

void test_case_is_normalised(void) {
  TEST_ASSERT_EQUAL(CMD_LISTEN, cliParse("LISTEN"));
  TEST_ASSERT_EQUAL(CMD_THINK, cliParse("Think"));
  TEST_ASSERT_EQUAL(CMD_HELP, cliParse("HeLp"));
}

void test_unknown_and_empty(void) {
  TEST_ASSERT_EQUAL(CMD_UNKNOWN, cliParse("bogus"));
  TEST_ASSERT_EQUAL(CMD_UNKNOWN, cliParse(""));
}

void test_argument_commands_parse_by_first_token(void) {
  TEST_ASSERT_EQUAL(CMD_HTTP, cliParse("http example.com"));
  TEST_ASSERT_EQUAL(CMD_HTTP, cliParse("http https://example.com/a"));
  TEST_ASSERT_EQUAL(CMD_POST, cliParse("post http://192.168.1.10:8000/upload"));
  TEST_ASSERT_EQUAL(CMD_HTTP, cliParse("http\twith-tab"));
  TEST_ASSERT_EQUAL(CMD_API, cliParse("api http://192.168.1.14:8000"));
  TEST_ASSERT_EQUAL(CMD_KEY, cliParse("key sk-0123456789abcdef"));
  TEST_ASSERT_EQUAL(CMD_APICHAT, cliParse("apichat https://generativelanguage.googleapis.com/v1beta/openai/"));
  TEST_ASSERT_EQUAL(CMD_CHAT, cliParse("chat what is 2+2"));
  TEST_ASSERT_EQUAL(CMD_CHATMODEL, cliParse("chatmodel gemini-3.8-flash"));
  TEST_ASSERT_EQUAL(CMD_STTMODEL, cliParse("sttmodel whisper-large-v3-turbo"));
  TEST_ASSERT_EQUAL(CMD_STTPROV, cliParse("sttprov azure"));
  TEST_ASSERT_EQUAL(CMD_STTREGION, cliParse("sttregion westus"));
  TEST_ASSERT_EQUAL(CMD_TTSMODEL, cliParse("ttsmodel canopylabs/orpheus-v1-english"));
  TEST_ASSERT_EQUAL(CMD_VOICE, cliParse("voice troy"));
  TEST_ASSERT_EQUAL(CMD_TTSHINT, cliParse("ttshint cheerful"));   // v1.14.0
  TEST_ASSERT_EQUAL(CMD_TTSHINT, cliParse("ttshint none"));
  TEST_ASSERT_EQUAL(CMD_VOLUME, cliParse("volume 70"));           // v1.14.0
  TEST_ASSERT_EQUAL(CMD_VOLUME, cliParse("volume"));
  TEST_ASSERT_EQUAL(CMD_MODEL, cliParse("model"));
  TEST_ASSERT_EQUAL(CMD_MODEL, cliParse("MODEL oracle"));
  TEST_ASSERT_EQUAL(CMD_ASK, cliParse("ask atlas what is 2+2"));
  TEST_ASSERT_EQUAL(CMD_FACE, cliParse("face"));               // v1.21.0
  TEST_ASSERT_EQUAL(CMD_FACE, cliParse("FACE eyes"));
  TEST_ASSERT_EQUAL(CMD_LOG, cliParse("log"));
}

void test_null_pointer(void) {
  TEST_ASSERT_EQUAL(CMD_NONE, cliParse(NULL));
}

// Boundary (ROADMAP-hardening B3): the command word is copied into a 24-byte
// array; a longer word must be cut, not written past it (ASan guards the array).
void test_overlong_word_is_cut(void) {
  for (size_t n = 20; n <= 300; n++)
    TEST_ASSERT_EQUAL(CMD_UNKNOWN, cliParse(std::string(n, 'a').c_str()));
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_lowercase_commands);
  RUN_TEST(test_case_is_normalised);
  RUN_TEST(test_unknown_and_empty);
  RUN_TEST(test_argument_commands_parse_by_first_token);
  RUN_TEST(test_null_pointer);
  RUN_TEST(test_overlong_word_is_cut);
  return UNITY_END();
}
