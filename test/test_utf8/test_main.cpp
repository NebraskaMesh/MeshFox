// Unity tests for src/core/utf8 (UTF-8 decoding + emoji clusters).
// Byte strings are written with \x escapes; "" "" splits stop an escape from
// swallowing the next hex digit.
#include <unity.h>
#include <string.h>
#include "core/utf8.h"

using namespace cm::utf8;

void setUp(void) {}
void tearDown(void) {}

#define GRIN "\xF0\x9F\x98\x80"                        // U+1F600
#define THUMB_SKIN "\xF0\x9F\x91\x8D" "\xF0\x9F\x8F\xBD"  // U+1F44D U+1F3FD
#define FAMILY "\xF0\x9F\x91\xA8" "\xE2\x80\x8D" "\xF0\x9F\x91\xA9" "\xE2\x80\x8D" "\xF0\x9F\x91\xA7"
#define FLAG_US "\xF0\x9F\x87\xBA" "\xF0\x9F\x87\xB8"   // U+1F1FA U+1F1F8
#define HEART_VS "\xE2\x9D\xA4" "\xEF\xB8\x8F"           // U+2764 U+FE0F

void test_next_valid(void) {
  const char* s = "A" "\xC3\xA9" "\xE2\x82\xAC" GRIN;
  const char* p = s;
  TEST_ASSERT_EQUAL_HEX32('A', next(p));
  TEST_ASSERT_EQUAL_INT(1, (int)(p - s));
  TEST_ASSERT_EQUAL_HEX32(0xE9, next(p));
  TEST_ASSERT_EQUAL_INT(3, (int)(p - s));
  TEST_ASSERT_EQUAL_HEX32(0x20AC, next(p));
  TEST_ASSERT_EQUAL_INT(6, (int)(p - s));
  TEST_ASSERT_EQUAL_HEX32(0x1F600, next(p));
  TEST_ASSERT_EQUAL_INT(10, (int)(p - s));
  TEST_ASSERT_EQUAL_HEX32(0, next(p));  // NUL: stays put
  TEST_ASSERT_EQUAL_INT(10, (int)(p - s));
}

static void expectBad(const char* s) {
  const char* p = s;
  TEST_ASSERT_EQUAL_HEX32(0xFFFD, next(p));
  TEST_ASSERT_EQUAL_INT(1, (int)(p - s));
}

void test_next_invalid(void) {
  expectBad("\x80");              // stray continuation
  expectBad("\xC0\xAF");          // overlong '/'
  expectBad("\xE0\x80\xAF");      // overlong 3-byte
  expectBad("\xED\xA0\x80");      // surrogate D800
  expectBad("\xF4\x90\x80\x80");  // above 10FFFF
  expectBad("\xF5\x80\x80\x80");  // bad lead
  expectBad("\xE2\x28\xA1");      // bad continuation
  expectBad("\xE2\x82");          // truncated by NUL
  const char* s = "A\xFF" "B";
  const char* p = s;
  TEST_ASSERT_EQUAL_HEX32('A', next(p));
  TEST_ASSERT_EQUAL_HEX32(0xFFFD, next(p));
  TEST_ASSERT_EQUAL_HEX32('B', next(p));
}

void test_encode_roundtrip(void) {
  const uint32_t cps[] = {0x41, 0xE9, 0x7FF, 0x800, 0x20AC, 0xFFFF, 0x10000, 0x1F600, 0x10FFFF};
  for (uint32_t cp : cps) {
    char buf[8] = {};
    size_t n = encode(cp, buf);
    TEST_ASSERT_TRUE(n >= 1 && n <= 4);
    const char* p = buf;
    TEST_ASSERT_EQUAL_HEX32(cp, next(p));
    TEST_ASSERT_EQUAL_INT((int)n, (int)(p - buf));
  }
}

void test_classes(void) {
  TEST_ASSERT_TRUE(isEmojiBase(0x1F600));
  TEST_ASSERT_TRUE(isEmojiBase(0x2764));
  TEST_ASSERT_TRUE(isEmojiBase(0x1F1FA));
  TEST_ASSERT_FALSE(isEmojiBase('1'));
  TEST_ASSERT_FALSE(isEmojiBase(0xE9));
  TEST_ASSERT_TRUE(isClusterTail(0xFE0F));
  TEST_ASSERT_TRUE(isClusterTail(0x1F3FD));
  TEST_ASSERT_TRUE(isClusterTail(0x20E3));
  TEST_ASSERT_FALSE(isClusterTail(0x200D));  // ZWJ is handled by skipClusterTail
}

static size_t clusterLen(const char* s) {
  const char* p = s;
  uint32_t cp = next(p);
  skipClusterTail(p, cp);
  return (size_t)(p - s);
}

void test_skip_cluster(void) {
  TEST_ASSERT_EQUAL_UINT(strlen(GRIN), clusterLen(GRIN "x"));
  TEST_ASSERT_EQUAL_UINT(strlen(THUMB_SKIN), clusterLen(THUMB_SKIN "x"));
  TEST_ASSERT_EQUAL_UINT(strlen(FAMILY), clusterLen(FAMILY "x"));
  TEST_ASSERT_EQUAL_UINT(strlen(FLAG_US), clusterLen(FLAG_US FLAG_US));  // one flag at a time
  TEST_ASSERT_EQUAL_UINT(strlen(HEART_VS), clusterLen(HEART_VS "x"));
  // A dangling ZWJ at the end is not swallowed past the NUL.
  TEST_ASSERT_TRUE(clusterLen("\xF0\x9F\x91\xA8" "\xE2\x80\x8D") <= 7);
}

void test_prev_boundary(void) {
  TEST_ASSERT_EQUAL_UINT(0, prevBoundary("", 0));
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("hi", 2));
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("h\xC3\xA9", 3));
  TEST_ASSERT_EQUAL_UINT(2, prevBoundary("ab" GRIN, 6));
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("a" THUMB_SKIN, 1 + strlen(THUMB_SKIN)));
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("a" FAMILY, 1 + strlen(FAMILY)));
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("a" FLAG_US, 1 + strlen(FLAG_US)));
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("a" HEART_VS, 1 + strlen(HEART_VS)));
  // Only the first len bytes count.
  TEST_ASSERT_EQUAL_UINT(1, prevBoundary("ab" GRIN, 2));
}

void test_fit_bytes(void) {
  TEST_ASSERT_EQUAL_UINT(0, fitBytes("hi", 0));
  TEST_ASSERT_EQUAL_UINT(1, fitBytes("hi", 1));
  TEST_ASSERT_EQUAL_UINT(2, fitBytes("hi", 5));
  TEST_ASSERT_EQUAL_UINT(1, fitBytes("h\xC3\xA9", 2));  // would cut the é
  TEST_ASSERT_EQUAL_UINT(0, fitBytes(GRIN, 3));
  TEST_ASSERT_EQUAL_UINT(1, fitBytes("a" THUMB_SKIN, 5));  // base without its skin tone: no
  TEST_ASSERT_EQUAL_UINT(1 + strlen(THUMB_SKIN), fitBytes("a" THUMB_SKIN, 20));
  TEST_ASSERT_EQUAL_UINT(1, fitBytes("a" FAMILY, strlen(FAMILY)));
}

void test_count_chars(void) {
  TEST_ASSERT_EQUAL_UINT(0, countChars(""));
  TEST_ASSERT_EQUAL_UINT(3, countChars("abc"));
  TEST_ASSERT_EQUAL_UINT(2, countChars("h\xC3\xA9"));
  TEST_ASSERT_EQUAL_UINT(1, countChars(THUMB_SKIN));
  TEST_ASSERT_EQUAL_UINT(1, countChars(FAMILY));
  TEST_ASSERT_EQUAL_UINT(2, countChars(FLAG_US FLAG_US));
  TEST_ASSERT_EQUAL_UINT(3, countChars("a" HEART_VS "b"));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_next_valid);
  RUN_TEST(test_next_invalid);
  RUN_TEST(test_encode_roundtrip);
  RUN_TEST(test_classes);
  RUN_TEST(test_skip_cluster);
  RUN_TEST(test_prev_boundary);
  RUN_TEST(test_fit_bytes);
  RUN_TEST(test_count_chars);
  return UNITY_END();
}
