// Host unit tests for src/api.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include <cstdio>
#include <string>
#include "../../src/api.cpp"

void setUp(void) {}
void tearDown(void) {}

static bool contains(const char* hay, const char* needle) {
  return strstr(hay, needle) != NULL;
}

// ---------------------------------------------------------------------------
// endpoint composition
// ---------------------------------------------------------------------------

void test_endpoint_slash_handling(void) {
  char url[128];
  TEST_ASSERT_TRUE(apiEndpointUrl("https://api.openai.com/v1", "/audio/transcriptions", url, sizeof(url)));
  TEST_ASSERT_EQUAL_STRING("https://api.openai.com/v1/audio/transcriptions", url);

  TEST_ASSERT_TRUE(apiEndpointUrl("http://192.168.1.14:8000", "/chat/completions", url, sizeof(url)));
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.14:8000/chat/completions", url);

  TEST_ASSERT_TRUE(apiEndpointUrl("http://h:8000/", "/audio/speech", url, sizeof(url)));
  TEST_ASSERT_EQUAL_STRING("http://h:8000/audio/speech", url);

  TEST_ASSERT_TRUE(apiEndpointUrl("http://h:8000/", "audio/speech", url, sizeof(url)));
  TEST_ASSERT_EQUAL_STRING("http://h:8000/audio/speech", url);
}

void test_endpoint_rejects_empty_or_small(void) {
  char url[8];
  TEST_ASSERT_FALSE(apiEndpointUrl("", "/x", url, sizeof(url)));
  TEST_ASSERT_FALSE(apiEndpointUrl("http://x", "", url, sizeof(url)));
  TEST_ASSERT_FALSE(apiEndpointUrl("http://x", "/x", url, sizeof(url)));  // too small
}

// ---------------------------------------------------------------------------
// STT multipart layout + build
// ---------------------------------------------------------------------------

void test_stt_layout_and_build(void) {
  const char* boundary = "----TEST123";
  const char* model = "whisper-1";
  const uint8_t wav[4] = { 'W', 'A', 'V', 'X' };
  ApiSttLayout lay;
  TEST_ASSERT_TRUE(apiSttLayout(boundary, sizeof(wav), model, lay));
  TEST_ASSERT_EQUAL(lay.headLen + lay.wavLen + lay.midLen + lay.modelLen + lay.tailLen,
                    lay.totalLen);
  TEST_ASSERT_EQUAL(4, lay.wavLen);

  uint8_t* buf = new uint8_t[lay.totalLen + 64];   // slack lets us check the boundary
  memset(buf, 0xA5, lay.totalLen + 64);            // canary region
  TEST_ASSERT_TRUE(apiBuildStt(buf, lay, boundary, wav, model));

  // Regression (v1.5.2): the old apiBuildStt snprintf'd the closing boundary
  // INTO the body, so its terminating NUL landed at buf[totalLen] - exactly one
  // byte past an exact-size allocation. On the device that corrupted the next
  // PSRAM heap block's header -> free() hung -> whole-board freeze + PANIC. The
  // body is BINARY (it ships the WAV bytes), so it must never carry a trailing
  // NUL: bytes [totalLen, totalLen+64) must be untouched canary.
  for (uint32_t i = lay.totalLen; i < lay.totalLen + 64; i++) {
    if (buf[i] != 0xA5) {
      TEST_FAIL_MESSAGE("apiBuildStt wrote past totalLen (heap-corruption regression)");
    }
  }

  char* b = (char*)buf;
  TEST_ASSERT_TRUE(contains(b, "--"));                 // opening boundary
  TEST_ASSERT_TRUE(contains(b, boundary));
  TEST_ASSERT_TRUE(contains(b, "name=\"file\"; filename=\"speech.wav\""));
  TEST_ASSERT_TRUE(contains(b, "Content-Type: audio/wav"));
  TEST_ASSERT_TRUE(contains(b, "name=\"model\""));
  TEST_ASSERT_TRUE(contains(b, model));                // model payload
  // WAV bytes landed at exactly lay.headLen:
  TEST_ASSERT_EQUAL_UINT8('W', buf[lay.headLen]);
  TEST_ASSERT_EQUAL_UINT8('X', buf[lay.headLen + 3]);
  delete[] buf;
}

void test_stt_layout_rejects_bad_boundary(void) {
  ApiSttLayout lay;
  TEST_ASSERT_FALSE(apiSttLayout("", 10, "m", lay));
  TEST_ASSERT_FALSE(apiSttLayout("bad\r\ninject", 10, "m", lay));  // CR breaks framing
}

// ---------------------------------------------------------------------------
// JSON bodies
// ---------------------------------------------------------------------------

void test_chat_body(void) {
  char body[1024];
  size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildChat(body, sizeof(body), len, "gpt-x", "Be brief.", "Hello there"));
  TEST_ASSERT(len > 0 && len < sizeof(body));
  TEST_ASSERT_TRUE(contains(body, "\"model\":\"gpt-x\""));
  TEST_ASSERT_TRUE(contains(body, "\"role\":\"system\""));
  TEST_ASSERT_TRUE(contains(body, "\"role\":\"user\""));
  TEST_ASSERT_TRUE(contains(body, "Hello there"));
  TEST_ASSERT_TRUE(contains(body, "Be brief."));
  TEST_ASSERT_TRUE(contains(body, "\"temperature\":0.7"));
}

void test_chat_body_escapes_quotes(void) {
  char body[1024];
  size_t len = 0;
  const char* user = "He said \"hi\" and back\\slash";
  TEST_ASSERT_TRUE(apiBuildChat(body, sizeof(body), len, "m", "s", user));
  TEST_ASSERT_TRUE(contains(body, "He said \\\"hi\\\" and back\\\\slash"));
  TEST_ASSERT_TRUE(!contains(body, "He said \"hi\""));  // raw quote must not appear
}

void test_tts_body(void) {
  char body[1024];
  size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildTts(body, sizeof(body), len, "tts-1", "alloy", "Hello there"));
  TEST_ASSERT_TRUE(contains(body, "\"model\":\"tts-1\""));
  TEST_ASSERT_TRUE(contains(body, "\"input\":\"Hello there\""));
  TEST_ASSERT_TRUE(contains(body, "\"voice\":\"alloy\""));
  TEST_ASSERT_TRUE(contains(body, "\"response_format\":\"wav\""));
  TEST_ASSERT_FALSE(contains(body, "sample_rate"));   // (v1.40.0) Groq relabels 24 kHz data as 16 kHz -> deep/slow
}

// ---------------------------------------------------------------------------
// JSON parser
// ---------------------------------------------------------------------------

void test_json_string_stt(void) {
  const char* j = "{\"text\":\"  Hello world.  \",\"segments\":[]}";
  char out[128];
  TEST_ASSERT_TRUE(apiJsonString(j, strlen(j), "text", out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("Hello world.", out);   // leading+trailing ws trimmed
}

void test_json_string_chat(void) {
  const char* j =
      "{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"Sure, Paris.\"}}]}";
  char out[128];
  TEST_ASSERT_TRUE(apiJsonString(j, strlen(j), "content", out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("Sure, Paris.", out);
}

void test_json_string_escapes(void) {
  // an interior escaped newline is preserved; trailing whitespace is trimmed
  const char* j = "{\"content\":\"line1\\nA \\\"quote\\\" and \\\\ backslash\"}";
  char out[128];
  TEST_ASSERT_TRUE(apiJsonString(j, strlen(j), "content", out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("line1\nA \"quote\" and \\ backslash", out);
}

void test_json_string_missing_key(void) {
  const char* j = "{\"text\":\"x\"}";
  char out[128];
  TEST_ASSERT_FALSE(apiJsonString(j, strlen(j), "bogus", out, sizeof(out)));
  TEST_ASSERT_FALSE(apiJsonString("{}", 2, "text", out, sizeof(out)));
}

void test_json_string_truncated(void) {
  const char* j = "{\"content\":\"unterminated";   // no closing quote
  char out[128];
  TEST_ASSERT_FALSE(apiJsonString(j, strlen(j), "content", out, sizeof(out)));
}

void test_json_string_small_cap(void) {
  const char* j = "{\"content\":\"hello world\"}";
  char out[4];
  TEST_ASSERT_FALSE(apiJsonString(j, strlen(j), "content", out, sizeof(out)));  // too small
}

// v1.6.0: a LONG answer is clipped, never a failure. apiJsonStringSoft keeps the
// strict parse contract (still fails when it does not fit) but adds the lenient
// variant the LLM hop uses so {\"content\": <long text>} cannot produce -933.
void test_json_string_soft_truncates_to_cap(void) {
  const char* j = "{\"content\":\"hello long answer that does not fit\"}";
  char out[8];
  bool t = false;
  TEST_ASSERT_TRUE(apiJsonStringSoft(j, strlen(j), "content", out, sizeof(out), &t));
  TEST_ASSERT_TRUE(t);                                   // clipped
  TEST_ASSERT_EQUAL_STRING("hello l", out);              // cap-1 chars + NUL
  // strict parse of the same input must still fail (contract unchanged)
  TEST_ASSERT_FALSE(apiJsonString(j, strlen(j), "content", out, sizeof(out)));
  // NULL truncated pointer is allowed
  char out2[64];
  TEST_ASSERT_TRUE(apiJsonStringSoft(j, strlen(j), "content", out2, sizeof(out2), nullptr));
  TEST_ASSERT_EQUAL_STRING("hello long answer that does not fit", out2);
}

void test_json_string_soft_unterminated_still_fails(void) {
  // Body itself truncated at the transport cap (no closing quote) is a real
  // failure, not a length clip - the soft variant must not mask it.
  const char* j = "{\"content\":\"unterminated";
  char out[128];
  bool t = false;
  TEST_ASSERT_FALSE(apiJsonStringSoft(j, strlen(j), "content", out, sizeof(out), &t));
  TEST_ASSERT_FALSE(t);
}

// v1.8.1: a value that fills the buffer EXACTLY (cap-1 chars + closing quote) is
// complete, not truncated - apiJsonStringSoft must return true with *truncated
// false, and the strict variant must also accept it.
void test_json_string_exact_fit_is_not_truncated(void) {
  std::string body = "{\"content\":\"";
  for (int i = 0; i < 10; i++) body += 'x';      // 10 chars, buffer cap 11
  body += "\"}";
  char out[11];
  bool t = true;                                 // must be reset by the parse
  TEST_ASSERT_TRUE(apiJsonStringSoft(body.c_str(), body.size(), "content", out, sizeof(out), &t));
  TEST_ASSERT_FALSE(t);                          // complete value, NOT truncated
  TEST_ASSERT_EQUAL_STRING("xxxxxxxxxx", out);
  TEST_ASSERT_TRUE(apiJsonString(body.c_str(), body.size(), "content", out, sizeof(out)));
}

// v1.6.0: apiBuildTts grew an incremental body (no fixed 1 KB escape buffer), so
// a long reply now produces a valid TTS request instead of -941. Canary past the
// nominal cap proves it stays in bounds (FOUNDATION §1.6).
void test_tts_body_long_input(void) {
  std::string text;
  text.reserve(3000);
  for (int i = 0; i < 3000; i++) text += (char)('a' + (i % 26));
  const size_t cap = 6400;
  uint8_t* buf = new uint8_t[cap + 32];
  memset(buf, 0xA5, cap + 32);
  size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildTts((char*)buf, cap, len, "m", "v", text.c_str()));
  TEST_ASSERT(len > 3000 && len < cap);
  for (size_t i = cap; i < cap + 32; i++)
    TEST_ASSERT_EQUAL_UINT8(0xA5, buf[i]);                // canary untouched
  TEST_ASSERT_TRUE(contains((const char*)buf, "\"input\":\""));
  TEST_ASSERT_FALSE(contains((const char*)buf, "sample_rate"));
  delete[] buf;
}

void test_tts_body_tiny_cap_fails_cleanly(void) {
  char out[48];
  size_t len = 0;
  TEST_ASSERT_FALSE(apiBuildTts(out, sizeof(out), len, "m", "v", "hello"));
  TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)len);             // outLen untouched
}

// ---------------------------------------------------------------------------
// escaping
// ---------------------------------------------------------------------------

void test_escape(void) {
  char out[64];
  TEST_ASSERT_EQUAL(4, apiJsonEscape("a\"b", out, sizeof(out)));   // a \ " b
  TEST_ASSERT_EQUAL_STRING("a\\\"b", out);
  size_t n = apiJsonEscape("line1\nline2", out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("line1\\nline2", out);
  TEST_ASSERT_EQUAL(strlen(out), n);
}

// Regression (v1.5.3, FOUNDATION §1.6): apiJsonEscape wrote its terminating NUL
// at dst[o] even when the escaped output exactly filled the buffer (o == cap) —
// a 1-byte write past the caller's buffer, the same class of heap corruption as
// the v1.5.2 apiBuildStt PSRAM-block-header overrun. When it does not fit the
// NUL must be OMITTED and `cap` returned.
void test_escape_small_cap_canary(void) {
  // cap == 2, input "\"" needs 2 escape bytes + NUL -> does NOT fit.
  char buf[2 + 8];
  memset(buf, 0xA5, sizeof(buf));
  const size_t n = apiJsonEscape("\"", buf, 2);
  TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)n);          // "did not fit" = cap
  TEST_ASSERT_EQUAL_UINT8(0x5C, (unsigned char)buf[0]);   // '\\'
  TEST_ASSERT_EQUAL_UINT8(0x22, (unsigned char)buf[1]);   // '"'
  for (size_t i = 2; i < sizeof(buf); i++)
    TEST_ASSERT_EQUAL_UINT8(0xA5, (unsigned char)buf[i]); // canary past cap untouched

  // cap == 3: 2 escape bytes + NUL fit EXACTLY -> NUL inside the buffer.
  char fit[3 + 8];
  memset(fit, 0xA5, sizeof(fit));
  const size_t m = apiJsonEscape("\"", fit, 3);
  TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)m);
  TEST_ASSERT_EQUAL_UINT8(0x00, (unsigned char)fit[2]);   // NUL inside cap
  TEST_ASSERT_EQUAL_UINT8(0xA5, (unsigned char)fit[3]);   // canary beyond cap
}

// ---------------------------------------------------------------------------
// native STT adapters (Azure / GCP)
// ---------------------------------------------------------------------------

void test_base64(void) {
  char out[64];
  TEST_ASSERT_EQUAL(0, apiBase64Encode((const uint8_t*)"", 0, out, sizeof(out)));
  TEST_ASSERT_EQUAL(4, apiBase64Encode((const uint8_t*)"M", 1, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("TQ==", out);
  TEST_ASSERT_EQUAL(4, apiBase64Encode((const uint8_t*)"Ma", 2, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("TWE=", out);
  TEST_ASSERT_EQUAL(4, apiBase64Encode((const uint8_t*)"Man", 3, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("TWFu", out);
  TEST_ASSERT_EQUAL(0, apiBase64Encode((const uint8_t*)"abc", 3, out, 4));  // cap too small for NUL
}

void test_azure_stt_url(void) {
  char u[256];
  TEST_ASSERT_TRUE(apiAzureSttUrl("northeurope", "en-US", u, sizeof(u)));
  TEST_ASSERT_TRUE(contains(u, "https://northeurope.stt.speech.microsoft.com/speech/recognition/conversation/cognitiveservices/v1"));
  TEST_ASSERT_TRUE(contains(u, "?language=en-US&format=simple"));
  TEST_ASSERT_TRUE(apiAzureSttUrl("westus", "", u, sizeof(u)));   // default en-US
  TEST_ASSERT_TRUE(contains(u, "language=en-US"));
  TEST_ASSERT_FALSE(apiAzureSttUrl("", "en", u, sizeof(u)));
}

void test_gcp_stt_url(void) {
  char u[256];
  TEST_ASSERT_TRUE(apiGcpSttUrl("AIzaKEY", u, sizeof(u)));
  TEST_ASSERT_EQUAL_STRING("https://speech.googleapis.com/v1/speech:recognize?key=AIzaKEY", u);
  TEST_ASSERT_FALSE(apiGcpSttUrl("", u, sizeof(u)));
}

void test_gcp_stt_body(void) {
  char out[512]; size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildGcpStt(out, sizeof(out), len, 16000, "en-US", "TWFu"));
  TEST_ASSERT_EQUAL(strlen(out), len);
  TEST_ASSERT_TRUE(contains(out, "\"encoding\":\"LINEAR16\""));
  TEST_ASSERT_TRUE(contains(out, "\"sampleRateHertz\":16000"));
  TEST_ASSERT_TRUE(contains(out, "\"languageCode\":\"en-US\""));
  TEST_ASSERT_TRUE(contains(out, "\"content\":\"TWFu\""));
  char small[8];
  TEST_ASSERT_FALSE(apiBuildGcpStt(small, sizeof(small), len, 16000, "en-US", "TWFu"));
}

void test_gcp_stt_json_parse(void) {
  // pipeline extracts the first "transcript" string (equivalent to apiJsonString)
  const char* j = "{\"results\":[{\"alternatives\":[{\"transcript\":\"hello world\",\"confidence\":0.9}]}]}";
  char out[128];
  TEST_ASSERT_TRUE(apiJsonString(j, strlen(j), "transcript", out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("hello world", out);
}

void test_azure_stt_json_parse(void) {
  const char* j = "{\"RecognitionStatus\":\"Success\",\"DisplayText\":\"What time is it?\",\"Offset\":0}";
  char out[128];
  TEST_ASSERT_TRUE(apiJsonString(j, strlen(j), "DisplayText", out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("What time is it?", out);
}

// ---------------------------------------------------------------------------
// canary sweeps (ROADMAP-hardening B3): every cap from 0 to past the exact fit
// ---------------------------------------------------------------------------

void test_canary_chat_body(void) {
  char big[512]; size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildChat(big, sizeof(big), len, "m", "sys \"q\"", "hi\nyou"));
  TEST_ASSERT_EQUAL_INT(-1, canarySweep(len + 1, [](char* out, size_t cap) {
    size_t n = 0;
    return apiBuildChat(out, cap, n, "m", "sys \"q\"", "hi\nyou");
  }));
}

void test_canary_tts_body(void) {
  // The escaped text meets the cap at every possible offset, also mid-escape.
  char big[512]; size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildTts(big, sizeof(big), len, "m", "v", "a\"b\\c\nd"));
  TEST_ASSERT_EQUAL_INT(-1, canarySweep(len + 1, [](char* out, size_t cap) {
    size_t n = 0;
    return apiBuildTts(out, cap, n, "m", "v", "a\"b\\c\nd");
  }));
}

void test_canary_escape_sweep(void) {
  // Returns the length when it fits, or cap when it does not; never past cap.
  const char* src = "a\"\\\n\r\tz";                    // 12 escaped chars
  for (size_t cap = 0; cap <= 16; cap++) {
    CanaryBuf b(cap);
    const size_t n = apiJsonEscape(src, b.chars(), cap);
    TEST_ASSERT_TRUE(b.intact());
    TEST_ASSERT_TRUE(n <= cap);
    if (cap >= 13) { TEST_ASSERT_EQUAL(12, n); TEST_ASSERT_TRUE(b.terminated()); }
  }
}

void test_canary_provider_urls(void) {
  char big[256];
  TEST_ASSERT_TRUE(apiAzureSttUrl("westus", "en-US", big, sizeof(big)));
  TEST_ASSERT_EQUAL_INT(-1, canarySweep(strlen(big) + 1, [](char* out, size_t cap) {
    return apiAzureSttUrl("westus", "en-US", out, cap);
  }));
  TEST_ASSERT_TRUE(apiGcpSttUrl("KEY123", big, sizeof(big)));
  TEST_ASSERT_EQUAL_INT(-1, canarySweep(strlen(big) + 1, [](char* out, size_t cap) {
    return apiGcpSttUrl("KEY123", out, cap);
  }));
}

void test_canary_endpoint_url(void) {
  // Asks for one spare byte over the joined URL + NUL, for every slash mix.
  const char* bases[] = { "http://h/v1", "http://h/v1/" };
  const char* paths[] = { "/chat", "chat" };
  for (const char* base : bases)
    for (const char* path : paths)
      TEST_ASSERT_EQUAL_INT(-1, canarySweep(strlen(base) + strlen(path) + 3,
          [=](char* out, size_t cap) { return apiEndpointUrl(base, path, out, cap); }));
}

void test_canary_base64(void) {
  const uint8_t src[6] = { 0, 1, 2, 253, 254, 255 };
  for (size_t n = 1; n <= sizeof(src); n++)            // both padded tails + no tail
    TEST_ASSERT_EQUAL_INT(-1, canarySweep((n + 2) / 3 * 4 + 1,
        [&](char* out, size_t cap) { return apiBase64Encode(src, n, out, cap) != 0; }));
}

void test_canary_gcp_body(void) {
  char big[512]; size_t len = 0;
  TEST_ASSERT_TRUE(apiBuildGcpStt(big, sizeof(big), len, 16000, "en-US", "QUJD"));
  TEST_ASSERT_EQUAL_INT(-1, canarySweep(len + 1, [](char* out, size_t cap) {
    size_t n = 0;
    return apiBuildGcpStt(out, cap, n, 16000, "en-US", "QUJD");
  }));
}

// Regression (v1.42.1): a language code too long for the internal 160-byte
// prefix was copied with the length snprintf WANTED, reading past the stack array.
void test_gcp_body_rejects_oversized_language(void) {
  const std::string lang(120, 'x');
  CanaryBuf b(1024);
  size_t len = 0;
  TEST_ASSERT_FALSE(apiBuildGcpStt(b.chars(), b.cap(), len, 16000, lang.c_str(), "QUJD"));
  TEST_ASSERT_EQUAL(0, len);                           // outLen untouched
  TEST_ASSERT_TRUE(b.intact());
}

// Regression (v1.42.1): the closing part went through a 64-byte temp, so a
// boundary of 56+ chars read past it and shipped stack bytes in the body.
void test_stt_body_every_boundary_length(void) {
  const uint8_t wav[5] = { 1, 2, 3, 4, 5 };
  for (size_t bl = 1; bl <= 100; bl++) {
    const std::string boundary(bl, 'b');
    ApiSttLayout lay;
    TEST_ASSERT_TRUE(apiSttLayout(boundary.c_str(), sizeof(wav), "model", lay));
    CanaryBuf b(lay.totalLen);
    TEST_ASSERT_TRUE(apiBuildStt(b.bytes(), lay, boundary.c_str(), wav, "model"));
    TEST_ASSERT_TRUE(b.intact());
    const std::string tail = "\r\n--" + boundary + "--\r\n";
    TEST_ASSERT_EQUAL(tail.size(), lay.tailLen);
    TEST_ASSERT_EQUAL_MEMORY(tail.data(), b.bytes() + lay.totalLen - lay.tailLen, lay.tailLen);
  }
}

void test_canary_json_string(void) {
  const char* j = "{\"text\":\"a\\\"b\\nc  \"}";       // value: a"b<LF>c + 2 spaces
  for (size_t cap = 0; cap <= 12; cap++) {
    CanaryBuf hard(cap), soft(cap);
    bool trunc = false;
    const bool okHard = apiJsonString(j, strlen(j), "text", hard.chars(), cap);
    const bool okSoft = apiJsonStringSoft(j, strlen(j), "text", soft.chars(), cap, &trunc);
    TEST_ASSERT_TRUE(hard.intact());
    TEST_ASSERT_TRUE(soft.intact());
    TEST_ASSERT_EQUAL(cap >= 8, okHard);               // 7 raw chars + NUL
    TEST_ASSERT_EQUAL(cap >= 1, okSoft);
    if (cap) { TEST_ASSERT_TRUE(soft.terminated()); TEST_ASSERT_EQUAL(cap < 8, trunc); }
  }
}

// Regression (v1.42.1): a body cut off mid-string left `out` without a NUL.
void test_json_string_unterminated_leaves_terminated_out(void) {
  const char* j = "{\"text\":\"cut he";
  for (size_t cap = 1; cap <= 12; cap++) {
    CanaryBuf b(cap);
    apiJsonString(j, strlen(j), "text", b.chars(), cap);
    TEST_ASSERT_TRUE(b.intact());
    TEST_ASSERT_TRUE(b.terminated());
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_endpoint_slash_handling);
  RUN_TEST(test_endpoint_rejects_empty_or_small);
  RUN_TEST(test_stt_layout_and_build);
  RUN_TEST(test_stt_layout_rejects_bad_boundary);
  RUN_TEST(test_chat_body);
  RUN_TEST(test_chat_body_escapes_quotes);
  RUN_TEST(test_tts_body);
  RUN_TEST(test_json_string_stt);
  RUN_TEST(test_json_string_chat);
  RUN_TEST(test_json_string_escapes);
  RUN_TEST(test_json_string_missing_key);
  RUN_TEST(test_json_string_truncated);
  RUN_TEST(test_json_string_small_cap);
  RUN_TEST(test_json_string_soft_truncates_to_cap);
  RUN_TEST(test_json_string_soft_unterminated_still_fails);
  RUN_TEST(test_json_string_exact_fit_is_not_truncated);
  RUN_TEST(test_escape);
  RUN_TEST(test_escape_small_cap_canary);
  RUN_TEST(test_tts_body_long_input);
  RUN_TEST(test_tts_body_tiny_cap_fails_cleanly);
  RUN_TEST(test_base64);
  RUN_TEST(test_azure_stt_url);
  RUN_TEST(test_gcp_stt_url);
  RUN_TEST(test_gcp_stt_body);
  RUN_TEST(test_gcp_stt_json_parse);
  RUN_TEST(test_azure_stt_json_parse);
  RUN_TEST(test_canary_chat_body);
  RUN_TEST(test_canary_tts_body);
  RUN_TEST(test_canary_escape_sweep);
  RUN_TEST(test_canary_provider_urls);
  RUN_TEST(test_canary_endpoint_url);
  RUN_TEST(test_canary_base64);
  RUN_TEST(test_canary_gcp_body);
  RUN_TEST(test_gcp_body_rejects_oversized_language);
  RUN_TEST(test_stt_body_every_boundary_length);
  RUN_TEST(test_canary_json_string);
  RUN_TEST(test_json_string_unterminated_leaves_terminated_out);
  return UNITY_END();
}