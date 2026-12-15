// Unity tests for src/core/contact_link (meshcore://contact/add links).
#include <unity.h>
#include <string.h>
#include "core/contact_link.h"

using namespace cm::contact_link;

void setUp(void) {}
void tearDown(void) {}

static const char* kDocs =
    "meshcore://contact/add?name=Example+Contact&public_key=9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1&type=1";
static const uint8_t kDocsKey[32] = {0x9c, 0xd8, 0xfc, 0xf2, 0x2a, 0x47, 0x33, 0x3b, 0x59, 0x1d, 0x96,
                                     0xa2, 0xb8, 0x48, 0xb7, 0x3f, 0x45, 0x7b, 0x1b, 0xb1, 0xa3, 0xea,
                                     0x24, 0x53, 0xa8, 0x85, 0xf9, 0xe5, 0x78, 0x77, 0x65, 0xb1};

void test_parse_docs_example(void) {
  Link l;
  TEST_ASSERT_TRUE(parse(kDocs, l));
  TEST_ASSERT_EQUAL_STRING("Example Contact", l.name);
  TEST_ASSERT_EQUAL_MEMORY(kDocsKey, l.pub, 32);
  TEST_ASSERT_EQUAL_UINT8(1, l.type);
}

void test_format_docs_example(void) {
  char out[220];
  TEST_ASSERT_EQUAL_UINT(strlen(kDocs), format("Example Contact", kDocsKey, 1, out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING(kDocs, out);
  TEST_ASSERT_EQUAL_UINT(0, format("Example Contact", kDocsKey, 1, out, 50));  // too small
}

void test_parse_variants(void) {
  Link l;
  // Reordered, %20, uppercase hex key, type 2, unknown param ignored.
  TEST_ASSERT_TRUE(parse("meshcore://contact/add?type=2&public_key="
                         "9CD8FCF22A47333B591D96A2B848B73F457B1BB1A3EA2453A885F9E5787765B1&x=y&name=Hill%20Top", l));
  TEST_ASSERT_EQUAL_STRING("Hill Top", l.name);
  TEST_ASSERT_EQUAL_UINT8(2, l.type);
  TEST_ASSERT_EQUAL_MEMORY(kDocsKey, l.pub, 32);
  // No type: defaults to 1. UTF-8 in the name (check mark).
  TEST_ASSERT_TRUE(parse("meshcore://contact/add?name=OK%E2%9C%93&public_key="
                         "9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1", l));
  TEST_ASSERT_EQUAL_STRING("OK\xE2\x9C\x93", l.name);
  TEST_ASSERT_EQUAL_UINT8(1, l.type);
}

void test_parse_rejects(void) {
  Link l;
  TEST_ASSERT_FALSE(parse("meshcore://channel/add?name=x&secret=00", l));
  TEST_ASSERT_FALSE(parse("hello", l));
  TEST_ASSERT_FALSE(parse(nullptr, l));
  TEST_ASSERT_FALSE(parse("meshcore://contact/add?name=A&public_key=9cd8", l));  // short key
  TEST_ASSERT_FALSE(parse("meshcore://contact/add?name=A&public_key="
                          "zcd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1", l));  // bad hex
  TEST_ASSERT_FALSE(parse("meshcore://contact/add?public_key="
                          "9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1", l));  // no name
  TEST_ASSERT_FALSE(parse("meshcore://contact/add?name=A&type=5&public_key="
                          "9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1", l));  // bad type
  TEST_ASSERT_FALSE(parse("meshcore://contact/add?name=%ZZ&public_key="
                          "9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1", l));  // bad escape
  TEST_ASSERT_FALSE(parse("meshcore://contact/add?name=0123456789012345678901234567890123&public_key="
                          "9cd8fcf22a47333b591d96a2b848b73f457b1bb1a3ea2453a885f9e5787765b1", l));  // > 32 bytes
}

void test_round_trip_special_names(void) {
  const char* names[] = {"Fox \xF0\x9F\xA6\x8A", "a&b=c+d%", "N0CALL-7", "Tom's \"node\""};
  for (const char* n : names) {
    char url[220];
    TEST_ASSERT_TRUE(format(n, kDocsKey, 3, url, sizeof(url)) > 0);
    Link l;
    TEST_ASSERT_TRUE(parse(url, l));
    TEST_ASSERT_EQUAL_STRING(n, l.name);
    TEST_ASSERT_EQUAL_UINT8(3, l.type);
    TEST_ASSERT_EQUAL_MEMORY(kDocsKey, l.pub, 32);
  }
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_docs_example);
  RUN_TEST(test_format_docs_example);
  RUN_TEST(test_parse_variants);
  RUN_TEST(test_parse_rejects);
  RUN_TEST(test_round_trip_special_names);
  return UNITY_END();
}
