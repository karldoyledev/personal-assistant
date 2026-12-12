// Host unit tests for src/dechunk.cpp — the pure HTTP/1.1 chunked transfer-
// encoding decoder extracted from net_http.cpp readReply() (ROADMAP-hardening
// item B1). This is the framing logic that fixed the Groq/Grok-TTS truncation
// bug ("AI error (code 200)", WAV header hex 2d34... = raw chunk line); it used
// to live only inside ESP32 glue with ZERO host coverage. readReply feeds this
// decoder socket bytes; these tests feed it memory bytes — identical logic.
#include <unity.h>
#include <new>
#include "../canary.h"
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>
#include "../../src/dechunk.cpp"

static const size_t kBIG = 4096;

struct Outcome {
  DechunkResult result;
  std::string   text;
  bool          canaryOK;   // every byte in [len, cap) untouched (FOUNDATION §1.6)
};

static Outcome parse(const uint8_t* src, size_t n, size_t cap) {
  uint8_t buf[kBIG];
  memset(buf, 0xA5, sizeof(buf));
  size_t outLen = 0;
  const DechunkResult r = dechunkBody(src, n, buf, cap, &outLen);
  Outcome o; o.result = r; o.canaryOK = true;
  o.text.assign((const char*)buf, outLen);
  // The decoder is handed `cap`, so any write past outLen (in particular past
  // cap when the body was truncated there) proves the §1.6 boundary bug class.
  for (size_t i = outLen; i < sizeof(buf); i++)
    if (buf[i] != 0xA5) o.canaryOK = false;
  return o;
}

static Outcome parseStr(const char* chunked, size_t cap = kBIG) {
  return parse((const uint8_t*)chunked, strlen(chunked), cap);
}

// Chunk-encode `data` with the given per-chunk sizes into `enc`.
static void chunkEncode(const uint8_t* data, size_t n,
                        const std::vector<size_t>& sizes, std::string& enc) {
  size_t off = 0;
  for (size_t s : sizes) {
    char head[24];
    snprintf(head, sizeof(head), "%zx\r\n", s);
    enc += head;
    enc.append((const char*)(data + off), s);
    enc += "\r\n";
    off += s;
  }
  enc += "0\r\n\r\n";
  TEST_ASSERT_EQUAL_UINT32((uint32_t)n, (uint32_t)off);
}

void setUp(void) {}
void tearDown(void) {}

void test_single_chunk(void) {
  Outcome o = parseStr("5\r\nHello\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("Hello", o.text.c_str());
  TEST_ASSERT_TRUE(o.canaryOK);
}

void test_multi_chunk(void) {
  Outcome o = parseStr("4\r\nWiki\r\n5\r\npedia\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("Wikipedia", o.text.c_str());
  TEST_ASSERT_TRUE(o.canaryOK);
}

void test_chunk_extension(void) {
  Outcome o = parseStr("5;ext=123\r\nHello\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("Hello", o.text.c_str());
  Outcome o2 = parseStr("5; name=\"v\" ;tail\r\nWorld\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o2.result);
  TEST_ASSERT_EQUAL_STRING("World", o2.text.c_str());
}

void test_lf_only_framing_tolerated(void) {
  // bare-LF framing (no CR) is tolerated exactly like the live reader.
  Outcome o = parseStr("5;foo\nHello\n0\n\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("Hello", o.text.c_str());
}

void test_trailer_after_zero_chunk_ignored(void) {
  Outcome o = parseStr("3\r\nabc\r\n0\r\n\r\nX-Ignore: trailer\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);          // stops at the 0-chunk
  TEST_ASSERT_EQUAL_STRING("abc", o.text.c_str());
}

void test_data_keeps_embedded_crlf(void) {
  // CR/LF inside the DATA must never be mistaken for framing.
  Outcome o = parseStr("4\r\na\r\nb\r\n0\r\n\r\n");  // data = 'a' 0x0D 0x0A 'b'
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("a\r\nb", o.text.c_str());
}

void test_odd_sizes_and_empty_chunks(void) {
  Outcome o = parseStr("1\r\nA\r\n2\r\nBC\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("ABC", o.text.c_str());
}

void test_empty_body(void) {
  Outcome o = parseStr("0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)o.text.size());
}

void test_exact_fit_at_cap(void) {
  // Decoded size == cap must succeed (all bytes stored, then 0-chunk).
  Outcome o = parseStr("5\r\nHello\r\n0\r\n\r\n", 5);
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_STRING("Hello", o.text.c_str());
  TEST_ASSERT_TRUE(o.canaryOK);
}

void test_cap_truncation_mid_chunk_no_overflow(void) {
  // 100-byte chunk into a 50-byte buffer: OUT_FULL, len==cap, canary stays.
  uint8_t data[100];
  for (int i = 0; i < 100; i++) data[i] = (uint8_t)(i & 0xFF);
  std::string enc;
  std::vector<size_t> sizes = { 100 };
  chunkEncode(data, sizeof(data), sizes, enc);
  Outcome o = parse((const uint8_t*)enc.data(), enc.size(), 50);
  TEST_ASSERT_EQUAL(DE_OUT_FULL, o.result);
  TEST_ASSERT_EQUAL_UINT32(50, (uint32_t)o.text.size());
  TEST_ASSERT_EQUAL_MEMORY(data, o.text.data(), 50);
  TEST_ASSERT_TRUE(o.canaryOK);                 // nothing past cap (the §1.6 bug class)
}

void test_bad_hex_digit(void) {
  Outcome o = parseStr("zz\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_MALFORMED, o.result);
}

void test_missing_data_crlf(void) {
  // chunk data "Hello" followed directly by '0' (no CRLF) -> framing broken.
  Outcome o = parseStr("5\r\nHello0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_MALFORMED, o.result);
}

void test_oversized_size_no_wrap(void) {
  // 9 hex digits cannot fit a uint32 -> MALFORMED, never a silent 32-bit wrap.
  Outcome o = parseStr("100000000\r\n....\r\n0\r\n\r\n");
  TEST_ASSERT_EQUAL(DE_MALFORMED, o.result);
}

void test_truncated_mid_data(void) {
  Outcome o = parseStr("5\r\nHel");
  TEST_ASSERT_EQUAL(DE_TRUNCATED, o.result);
  TEST_ASSERT_EQUAL_STRING("Hel", o.text.c_str());
}

void test_truncated_missing_zero_chunk(void) {
  Outcome o = parseStr("3\r\nabc\r\n");
  TEST_ASSERT_EQUAL(DE_TRUNCATED, o.result);
}

void test_null_and_empty_arguments(void) {
  uint8_t buf[16];
  size_t n = 99;
  const uint8_t src[8] = { '0', '\r', '\n', '\r', '\n' };
  TEST_ASSERT_EQUAL(DE_MALFORMED, dechunkBody(NULL, 5, buf, sizeof(buf), &n));
  TEST_ASSERT_EQUAL(DE_MALFORMED, dechunkBody(src, 5, NULL, sizeof(buf), &n));
  TEST_ASSERT_EQUAL(DE_MALFORMED, dechunkBody(src, 5, buf, sizeof(buf), NULL));
  TEST_ASSERT_EQUAL(DE_OK, dechunkBody(src, 5, buf, sizeof(buf), &n));  // "0\r\n\r\n"
  TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)n);
  Dechunker d;
  dechunkInit(d, NULL, 10);
  TEST_ASSERT_EQUAL(DE_MALFORMED, dechunkFeed(d, '5'));  // no output buffer
}

void test_groq_wav_like_chunked_payload(void) {
  // Mimic the real failure: a ~600-byte binary payload (containing 0x00/0x0D/0x0A,
  // like a WAV) sent in a few chunks. Must decode byte-exact in FULL.
  uint8_t data[600];
  for (size_t i = 0; i < sizeof(data); i++) data[i] = (uint8_t)((i * 7u + 3u) & 0xFF);
  std::string enc;
  std::vector<size_t> sizes = { 200, 150, 250 };
  chunkEncode(data, sizeof(data), sizes, enc);
  Outcome o = parse((const uint8_t*)enc.data(), enc.size(), sizeof(data));
  TEST_ASSERT_EQUAL(DE_OK, o.result);
  TEST_ASSERT_EQUAL_UINT32((uint32_t)sizeof(data), (uint32_t)o.text.size());
  TEST_ASSERT_EQUAL_MEMORY(data, o.text.data(), sizeof(data));
  TEST_ASSERT_TRUE(o.canaryOK);
}

void test_streaming_feed_matches_body_decoder(void) {
  // Prove the byte-at-a-time path (what readReply uses) equals dechunkBody.
  const char* enc = "4\r\nWiki\r\n5\r\npedia\r\n0\r\n\r\n";
  uint8_t buf[64];
  memset(buf, 0xA5, sizeof(buf));
  Dechunker d;
  dechunkInit(d, buf, sizeof(buf));
  for (size_t i = 0; enc[i]; i++)
    (void)dechunkFeed(d, (uint8_t)enc[i]);
  TEST_ASSERT_TRUE(d.ended != 0);                       // terminating 0-chunk seen
  TEST_ASSERT_EQUAL_UINT32(9, (uint32_t)d.len);         // "Wikipedia" = 9 bytes
  TEST_ASSERT_EQUAL_MEMORY("Wikipedia", buf, 9);        // exact length (no NUL)
  // dechunkBody agrees byte-for-byte
  size_t len = 0;
  uint8_t b2[64];
  TEST_ASSERT_EQUAL(DE_OK, dechunkBody((const uint8_t*)enc, strlen(enc), b2, sizeof(b2), &len));
  TEST_ASSERT_EQUAL_UINT32((uint32_t)len, (uint32_t)d.len);
  TEST_ASSERT_EQUAL_MEMORY(b2, buf, len);
}

// Canary (ROADMAP-hardening B3): every cap around the 8 decoded bytes.
void test_canary_all_caps(void) {
  const char* src = "5\r\nhello\r\n3\r\nabc\r\n0\r\n\r\n";
  for (size_t cap = 0; cap <= 10; cap++) {
    CanaryBuf b(cap);
    size_t n = 999;
    const DechunkResult r = dechunkBody((const uint8_t*)src, strlen(src), b.bytes(), cap, &n);
    TEST_ASSERT_TRUE(b.intact());
    TEST_ASSERT_EQUAL(cap >= 8 ? DE_OK : DE_OUT_FULL, r);
    TEST_ASSERT_EQUAL(cap >= 8 ? 8 : cap, n);
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_single_chunk);
  RUN_TEST(test_multi_chunk);
  RUN_TEST(test_chunk_extension);
  RUN_TEST(test_lf_only_framing_tolerated);
  RUN_TEST(test_trailer_after_zero_chunk_ignored);
  RUN_TEST(test_data_keeps_embedded_crlf);
  RUN_TEST(test_odd_sizes_and_empty_chunks);
  RUN_TEST(test_empty_body);
  RUN_TEST(test_exact_fit_at_cap);
  RUN_TEST(test_cap_truncation_mid_chunk_no_overflow);
  RUN_TEST(test_bad_hex_digit);
  RUN_TEST(test_missing_data_crlf);
  RUN_TEST(test_oversized_size_no_wrap);
  RUN_TEST(test_truncated_mid_data);
  RUN_TEST(test_truncated_missing_zero_chunk);
  RUN_TEST(test_null_and_empty_arguments);
  RUN_TEST(test_groq_wav_like_chunked_payload);
  RUN_TEST(test_streaming_feed_matches_body_decoder);
  RUN_TEST(test_canary_all_caps);
  return UNITY_END();
}