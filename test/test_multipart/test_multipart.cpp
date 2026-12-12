// Host unit tests for src/multipart.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "../../src/multipart.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_layout_matches_reference_literals(void) {
  const char* boundary = "BOUND";
  const char* field    = "file";
  const char* filename = "speech.wav";
  const char* type     = "audio/wav";
  const uint32_t fileLen = 4;

  MultipartFileLayout lay;
  TEST_ASSERT_TRUE(multipartLayout(boundary, field, filename, type, fileLen, lay));

  const char* prefixL = "--BOUND\r\n"
                        "Content-Disposition: form-data; name=\"file\"; "
                        "filename=\"speech.wav\"\r\n"
                        "Content-Type: audio/wav\r\n\r\n";
  const char* suffixL = "\r\n--BOUND--\r\n";

  TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen(prefixL), lay.prefixLen);
  TEST_ASSERT_EQUAL_UINT32(fileLen, lay.fileLen);
  TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen(suffixL), lay.suffixLen);
  TEST_ASSERT_EQUAL_UINT32(lay.prefixLen + fileLen + lay.suffixLen, lay.totalLen);
}

void test_written_body_matches_reference(void) {
  const char* boundary = "BOUND";
  const char* field    = "file";
  const char* filename = "speech.wav";
  const char* type     = "audio/wav";
  const char  file[4]  = { 'A', 'B', 'C', 'D' };

  MultipartFileLayout lay;
  TEST_ASSERT_TRUE(multipartLayout(boundary, field, filename, type, sizeof(file), lay));

  char* body = (char*)malloc(lay.totalLen);
  TEST_ASSERT_NOT_NULL(body);

  multipartWritePrefix(body, boundary, field, filename, type);
  memcpy(body + lay.prefixLen, file, sizeof(file));
  multipartWriteSuffix(body + lay.prefixLen + sizeof(file), boundary);

  const char* ref = "--BOUND\r\n"
                    "Content-Disposition: form-data; name=\"file\"; "
                    "filename=\"speech.wav\"\r\n"
                    "Content-Type: audio/wav\r\n\r\n"
                    "ABCD\r\n--BOUND--\r\n";
  TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen(ref), lay.totalLen);
  TEST_ASSERT_EQUAL_MEMORY(ref, body, lay.totalLen);

  free(body);
}

void test_prefix_only_has_no_trailing_garbage(void) {
  const char* boundary = "abc123";
  MultipartFileLayout lay;
  TEST_ASSERT_TRUE(multipartLayout(boundary, "file", "a.wav", "audio/wav", 0, lay));
  char buf[512];
  memset(buf, 0xAA, sizeof(buf));
  multipartWritePrefix(buf, boundary, "file", "a.wav", "audio/wav");
  // The prefix ends with the header blank line; everything after must stay
  // untouched so the caller can slice it precisely.
  TEST_ASSERT_EQUAL_UINT8(0xAA, (unsigned char)buf[lay.prefixLen]);
  buf[lay.prefixLen] = '\0';
  TEST_ASSERT_EQUAL_STRING("--abc123\r\n"
                           "Content-Disposition: form-data; name=\"file\"; "
                           "filename=\"a.wav\"\r\n"
                           "Content-Type: audio/wav\r\n\r\n", buf);
}

void test_suffix_writer(void) {
  char buf[32];
  memset(buf, 0, sizeof(buf));
  multipartWriteSuffix(buf, "BOUND");
  TEST_ASSERT_EQUAL_STRING("\r\n--BOUND--\r\n", buf);

  MultipartFileLayout lay;
  TEST_ASSERT_TRUE(multipartLayout("BOUND", "file", "a.wav", "audio/wav", 0, lay));
  TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen("\r\n--BOUND--\r\n"), lay.suffixLen);
}

void test_longer_boundary_and_values(void) {
  const char* boundary = "----S3123456789abcdef0123456789ABCDEF";
  const char* field    = "field0";
  const char* filename = "my recording.wav";     // spaces allowed in filename
  const char* type     = "audio/wav";

  MultipartFileLayout lay;
  TEST_ASSERT_TRUE(multipartLayout(boundary, field, filename, type, 160000, lay));
  TEST_ASSERT_EQUAL_UINT32(160000, lay.fileLen);
  TEST_ASSERT_EQUAL_UINT32(lay.prefixLen + 160000 + lay.suffixLen, lay.totalLen);

  char* body = (char*)malloc(lay.totalLen);
  TEST_ASSERT_NOT_NULL(body);
  multipartWritePrefix(body, boundary, field, filename, type);
  multipartWriteSuffix(body + lay.prefixLen + 160000, boundary);

  // prefix must start with the boundary line and end with the blank line
  char expect[128];
  snprintf(expect, sizeof(expect), "--%s\r\n", boundary);
  TEST_ASSERT_EQUAL_MEMORY(expect, body, strlen(expect));
  // suffix must be at the very end
  snprintf(expect, sizeof(expect), "\r\n--%s--\r\n", boundary);
  TEST_ASSERT_EQUAL_MEMORY(expect, body + lay.totalLen - strlen(expect), strlen(expect));

  free(body);
}

void test_reject_header_injection(void) {
  MultipartFileLayout lay;
  TEST_ASSERT_FALSE(multipartLayout("B", "fi\nle", "a.wav", "audio/wav", 0, lay));
  TEST_ASSERT_FALSE(multipartLayout("B", "file", "a\r\nX: n\r\n", "audio/wav", 0, lay));
  TEST_ASSERT_FALSE(multipartLayout("B", "file", "a.wav", "audio/wav\"", 0, lay));
  TEST_ASSERT_FALSE(multipartLayout("B", "", "a.wav", "audio/wav", 0, lay));
  TEST_ASSERT_FALSE(multipartLayout("B", "file", "", "audio/wav", 0, lay));
  TEST_ASSERT_FALSE(multipartLayout("B", "file", "a.wav", "", 0, lay));
}

void test_reject_bad_boundaries(void) {
  MultipartFileLayout lay;
  TEST_ASSERT_FALSE(multipartBoundaryOk(""));
  TEST_ASSERT_FALSE(multipartBoundaryOk("a\r\nb"));
  TEST_ASSERT_FALSE(multipartBoundaryOk("a b"));
  TEST_ASSERT_FALSE(multipartBoundaryOk("a\"b"));
  TEST_ASSERT_FALSE(multipartBoundaryOk(NULL));

  char tooLong[kMultipartBoundaryMax + 2];
  memset(tooLong, 'x', sizeof(tooLong) - 1);
  tooLong[sizeof(tooLong) - 1] = '\0';
  TEST_ASSERT_FALSE(multipartBoundaryOk(tooLong));

  TEST_ASSERT_TRUE(multipartBoundaryOk("BOUND"));
  TEST_ASSERT_TRUE(multipartBoundaryOk("----S3123_ABC-xyz.456"));
}

// Canary (ROADMAP-hardening B3): both writers get exactly their layout's bytes.
void test_canary_writers_exact_size(void) {
  for (size_t bl = 1; bl <= kMultipartBoundaryMax; bl++) {
    const std::string boundary(bl, 'b');
    MultipartFileLayout lay;
    TEST_ASSERT_TRUE(multipartLayout(boundary.c_str(), "file", "a.wav", "audio/wav", 0, lay));
    CanaryBuf pre(lay.prefixLen), suf(lay.suffixLen);
    multipartWritePrefix(pre.chars(), boundary.c_str(), "file", "a.wav", "audio/wav");
    multipartWriteSuffix(suf.chars(), boundary.c_str());
    TEST_ASSERT_TRUE(pre.intact());
    TEST_ASSERT_TRUE(suf.intact());
    TEST_ASSERT_EQUAL_UINT8('\n', pre.bytes()[lay.prefixLen - 1]);   // filled to the end
    TEST_ASSERT_EQUAL_UINT8('\n', suf.bytes()[lay.suffixLen - 1]);
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_layout_matches_reference_literals);
  RUN_TEST(test_written_body_matches_reference);
  RUN_TEST(test_prefix_only_has_no_trailing_garbage);
  RUN_TEST(test_suffix_writer);
  RUN_TEST(test_longer_boundary_and_values);
  RUN_TEST(test_reject_header_injection);
  RUN_TEST(test_reject_bad_boundaries);
  RUN_TEST(test_canary_writers_exact_size);
  return UNITY_END();
}
