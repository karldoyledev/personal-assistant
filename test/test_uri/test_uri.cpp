// Host unit tests for src/uri.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../../src/uri.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_http_defaults(void) {
  Uri u;
  TEST_ASSERT_TRUE(uriParse("http://example.com", u));
  TEST_ASSERT_TRUE(u.valid);
  TEST_ASSERT_FALSE(u.tls);
  TEST_ASSERT_EQUAL_UINT16(80, u.port);
  TEST_ASSERT_EQUAL_STRING("example.com", u.host);
  TEST_ASSERT_EQUAL_STRING("/", u.path);
}

void test_https_full(void) {
  Uri u;
  TEST_ASSERT_TRUE(uriParse("https://example.com:8443/api/v1/stt?wav=true", u));
  TEST_ASSERT_TRUE(u.valid);
  TEST_ASSERT_TRUE(u.tls);
  TEST_ASSERT_EQUAL_UINT16(8443, u.port);
  TEST_ASSERT_EQUAL_STRING("example.com", u.host);
  TEST_ASSERT_EQUAL_STRING("/api/v1/stt?wav=true", u.path);
}

void test_scheme_case_insensitive(void) {
  Uri u;
  TEST_ASSERT_TRUE(uriParse("HTTPS://EXAMPLE.COM/Upload", u));
  TEST_ASSERT_TRUE(u.tls);
  TEST_ASSERT_EQUAL_UINT16(443, u.port);
  TEST_ASSERT_EQUAL_STRING("EXAMPLE.COM", u.host);  // host kept verbatim
  TEST_ASSERT_EQUAL_STRING("/Upload", u.path);
}

void test_trailing_slash_and_default_port(void) {
  Uri u;
  TEST_ASSERT_TRUE(uriParse("http://192.168.1.10:8000/upload", u));
  TEST_ASSERT_EQUAL_UINT16(8000, u.port);
  TEST_ASSERT_EQUAL_STRING("192.168.1.10", u.host);
  TEST_ASSERT_EQUAL_STRING("/upload", u.path);
}

void test_path_kept_verbatim(void) {
  Uri u;
  TEST_ASSERT_TRUE(uriParse("http://host/a/b?x=1&y=2", u));
  TEST_ASSERT_EQUAL_STRING("/a/b?x=1&y=2", u.path);
}

void test_reject_no_scheme(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("example.com/x", u));
  TEST_ASSERT_FALSE(u.valid);
}

void test_reject_unknown_scheme(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("ftp://example.com/x", u));
  TEST_ASSERT_FALSE(u.valid);
}

void test_reject_empty_and_null(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("", u));
  TEST_ASSERT_FALSE(uriParse(nullptr, u));
}

void test_reject_empty_host(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("http:///path", u));
  TEST_ASSERT_FALSE(uriParse("http://", u));
}

void test_reject_bad_ports(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("http://host:0/x", u));
  TEST_ASSERT_FALSE(uriParse("http://host:65536/x", u));
  TEST_ASSERT_FALSE(uriParse("http://host:abc/x", u));
  TEST_ASSERT_FALSE(uriParse("http://host:/x", u));
}

void test_reject_userinfo(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("http://user@host/x", u));
}

void test_reject_spaces_and_fragments(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("http://ho st/x", u));
  TEST_ASSERT_FALSE(uriParse("http://host/x y", u));
  TEST_ASSERT_FALSE(uriParse("http://host/path#frag", u));
}

void test_reject_ipv6(void) {
  Uri u;
  TEST_ASSERT_FALSE(uriParse("http://[::1]:8080/x", u));
}

void test_reject_oversized_host(void) {
  char url[256];
  strcpy(url, "http://");
  for (int i = 0; i < 130; i++) strcat(url, "h");
  strcat(url, "/x");
  Uri u;
  TEST_ASSERT_FALSE(uriParse(url, u));
}

// Canary (ROADMAP-hardening B3): the longest host and path that fit, and one more.
void test_canary_host_and_path_limits(void) {
  for (int extra = 0; extra <= 1; extra++) {
    const std::string host(kUriHostMax - 1 + extra, 'h');
    const std::string path = "/" + std::string(kUriPathMax - 2 + extra, 'p');
    const std::string urls[] = { "http://" + host + "/x", "http://" + host + ":81/x",
                                 "http://h" + path };
    for (const std::string& url : urls) {
      CanaryBuf b(sizeof(Uri));
      Uri* u = new (b.bytes()) Uri;
      TEST_ASSERT_EQUAL(extra == 0, uriParse(url.c_str(), *u));
      TEST_ASSERT_TRUE(b.intact());
      TEST_ASSERT_NOT_NULL(memchr(u->host, 0, sizeof(u->host)));
      TEST_ASSERT_NOT_NULL(memchr(u->path, 0, sizeof(u->path)));
    }
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_http_defaults);
  RUN_TEST(test_https_full);
  RUN_TEST(test_scheme_case_insensitive);
  RUN_TEST(test_trailing_slash_and_default_port);
  RUN_TEST(test_path_kept_verbatim);
  RUN_TEST(test_reject_no_scheme);
  RUN_TEST(test_reject_unknown_scheme);
  RUN_TEST(test_reject_empty_and_null);
  RUN_TEST(test_reject_empty_host);
  RUN_TEST(test_reject_bad_ports);
  RUN_TEST(test_reject_userinfo);
  RUN_TEST(test_reject_spaces_and_fragments);
  RUN_TEST(test_reject_ipv6);
  RUN_TEST(test_reject_oversized_host);
  RUN_TEST(test_canary_host_and_path_limits);
  return UNITY_END();
}
