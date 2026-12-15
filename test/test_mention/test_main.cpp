#include <unity.h>
#include <string.h>
#include "core/mention.h"
using namespace cm::mention;
void setUp(void) {}
void tearDown(void) {}

void test_bracket_form(void) {
  TEST_ASSERT_TRUE(mentions("hey @[Carol Node] you there?", "Carol Node"));
  TEST_ASSERT_TRUE(mentions("@[carol node]", "Carol Node"));      // case-insensitive
  TEST_ASSERT_FALSE(mentions("@[Carol Node2] hi", "Carol Node"));  // different name
  TEST_ASSERT_FALSE(mentions("@[Carol", "Carol"));                 // unterminated
}

void test_bare_form(void) {
  TEST_ASSERT_TRUE(mentions("@Alice ping", "Alice"));
  TEST_ASSERT_TRUE(mentions("ping @alice!", "Alice"));
  TEST_ASSERT_TRUE(mentions("ping @Alice", "Alice"));
  TEST_ASSERT_FALSE(mentions("@Alicea ping", "Alice"));
  TEST_ASSERT_FALSE(mentions("email alice@example", "example2"));
  TEST_ASSERT_FALSE(mentions("Alice without at", "Alice"));
  // Names ending in an emoji: the next byte doesn't matter.
  TEST_ASSERT_TRUE(mentions("@Fox\xF0\x9F\xA6\x8A hi", "Fox\xF0\x9F\xA6\x8A"));
}

void test_edges(void) {
  TEST_ASSERT_FALSE(mentions("@", "A"));
  TEST_ASSERT_FALSE(mentions("hi", ""));
  TEST_ASSERT_FALSE(mentions(nullptr, "A"));
  TEST_ASSERT_TRUE(mentions("@x @[Bob]", "Bob"));  // second @ matches
}

void test_format(void) {
  char b[16];
  TEST_ASSERT_EQUAL_UINT(9, format("Alice", b, sizeof(b)));
  TEST_ASSERT_EQUAL_STRING("@[Alice] ", b);
  TEST_ASSERT_EQUAL_UINT(0, format("A very long name indeed", b, sizeof(b)));
  TEST_ASSERT_EQUAL_STRING("", b);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_bracket_form);
  RUN_TEST(test_bare_form);
  RUN_TEST(test_edges);
  RUN_TEST(test_format);
  return UNITY_END();
}
