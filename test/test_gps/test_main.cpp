// Unity tests for the pure C++ NMEA parser (src/gps/nmea). No hardware:
// sentences are fed byte by byte; 2026 sentences are built with a small XOR
// checksum helper so the tests do not depend on precomputed checksums.
#include <unity.h>
#include <stdio.h>
#include <string.h>

#include "gps/cas.h"
#include "gps/nmea.h"

using cm::gps::Fix;
using cm::gps::NmeaParser;

// ---------------------------------------------------------------------------
// Harness: one parser per test, helpers to feed lines and build sentences.
// ---------------------------------------------------------------------------

static NmeaParser g_parser;

void setUp(void) { g_parser = NmeaParser(); }
void tearDown(void) {}

// Feed one complete line (without the trailing newline) plus the newline.
static void feedLine(const char* line) {
  for (const char* s = line; *s; s++) g_parser.feed(*s);
  g_parser.feed('\n');
}

static char hexUpper(uint8_t v) { return "0123456789ABCDEF"[v & 15]; }

// Feed a sentence given as its body between $ and *XX: the XOR checksum is
// computed here and appended, then the line is ended with \n.
static void feedSentence(const char* body) {
  uint8_t sum = 0;
  for (const char* s = body; *s; s++) sum ^= static_cast<uint8_t>(*s);
  g_parser.feed('$');
  for (const char* s = body; *s; s++) g_parser.feed(*s);
  g_parser.feed('*');
  g_parser.feed(hexUpper(sum >> 4));
  g_parser.feed(hexUpper(sum & 15));
  g_parser.feed('\n');
}

// lat/lon conversions may differ by one unit in the last place; allow +-1.
static void assertWithin1(int32_t got, int32_t want) {
  TEST_ASSERT_TRUE_MESSAGE(got >= want - 1 && got <= want + 1, "value off by more than 1");
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

// The classic NMEA example (1994): parses, but year 1994 is outside the
// 2000-2099 window, so unix_time stays 0 while the fix is still valid.
void test_wikipedia_rmc_1994(void) {
  feedLine("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A");
  const Fix& f = g_parser.fix();
  TEST_ASSERT_TRUE(f.valid);
  assertWithin1(f.lat_e6, 48117300);
  assertWithin1(f.lon_e6, 11516666);
  TEST_ASSERT_EQUAL_UINT(0u, f.unix_time);
  TEST_ASSERT_EQUAL_UINT(1u, g_parser.sentences());
  TEST_ASSERT_EQUAL_UINT(0u, g_parser.badChecksums());
}

// RMC date 141226 (2026-12-14), time 053000 -> unix 1797226200.
void test_rmc_2026_unix_time(void) {
  feedSentence("GPRMC,053000,A,4807.038,N,01131.000,E,022.4,084.4,141226,003.1,W");
  const Fix& f = g_parser.fix();
  TEST_ASSERT_TRUE(f.valid);
  TEST_ASSERT_EQUAL_UINT(1797226200u, f.unix_time);
  TEST_ASSERT_EQUAL_UINT(1u, g_parser.sentences());
}

// Other talkers are handled the same way.
void test_gn_talker_accepted(void) {
  feedSentence("GNRMC,053000,A,4807.038,N,01131.000,E,022.4,084.4,141226,003.1,W");
  TEST_ASSERT_TRUE(g_parser.fix().valid);
  TEST_ASSERT_EQUAL_UINT(1u, g_parser.sentences());
}

// Southern and western hemispheres give negative coordinates.
void test_south_west_are_negative(void) {
  feedSentence("GPRMC,053000,A,4807.038,S,01131.000,W,022.4,084.4,141226,003.1,W");
  const Fix& f = g_parser.fix();
  TEST_ASSERT_TRUE(f.valid);
  assertWithin1(f.lat_e6, -48117300);
  assertWithin1(f.lon_e6, -11516666);
}

// GGA fills sats, hdop (x10) and altitude (decimeters) but not valid.
void test_gga_fields(void) {
  feedSentence("GPGGA,053000,4807.038,N,01131.000,E,1,09,0.9,345.6,M,47.0,M,,");
  const Fix& f = g_parser.fix();
  TEST_ASSERT_FALSE(f.valid);
  TEST_ASSERT_EQUAL_INT(9, f.sats);
  TEST_ASSERT_EQUAL_UINT(9u, f.hdop_x10);
  TEST_ASSERT_EQUAL_INT(3456, f.alt_dm);
}

// A GGA after a valid RMC keeps the fix valid and adds the altitude info.
void test_gga_merges_with_rmc(void) {
  feedSentence("GPRMC,053000,A,4807.038,N,01131.000,E,022.4,084.4,141226,003.1,W");
  feedSentence("GPGGA,053000,4807.038,N,01131.000,E,1,09,0.9,345.6,M,47.0,M,,");
  const Fix& f = g_parser.fix();
  TEST_ASSERT_TRUE(f.valid);
  TEST_ASSERT_EQUAL_UINT(1797226200u, f.unix_time);
  TEST_ASSERT_EQUAL_INT(9, f.sats);
  TEST_ASSERT_EQUAL_INT(3456, f.alt_dm);
  TEST_ASSERT_EQUAL_UINT(2u, g_parser.sentences());
}

// A wrong *XX is counted and the sentence ignored.
void test_bad_checksum_counted_and_ignored(void) {
  feedLine("$GPRMC,053000,A,4807.038,N,01131.000,E,022.4,084.4,141226,003.1,W*FF");
  TEST_ASSERT_FALSE(g_parser.fix().valid);
  TEST_ASSERT_EQUAL_UINT(0u, g_parser.sentences());
  TEST_ASSERT_EQUAL_UINT(1u, g_parser.badChecksums());
}

// Status V means no fix.
void test_rmc_status_v_invalid(void) {
  feedSentence("GPRMC,053000,A,4807.038,N,01131.000,E,022.4,084.4,141226,003.1,W");
  TEST_ASSERT_TRUE(g_parser.fix().valid);
  feedSentence("GPRMC,053001,V,,,,,0.0,000.0,,003.1,W");
  TEST_ASSERT_FALSE(g_parser.fix().valid);
}

// A line longer than 100 chars is dropped even with a correct checksum.
void test_long_line_dropped(void) {
  char body[128];
  snprintf(body, sizeof body, "GPRMC,053000,A,4807.038,N,01131.000,E,%060d,003.1,W", 0);
  TEST_ASSERT_TRUE(strlen(body) + 4 > 100);  // with $ and *XX it is over the limit
  feedSentence(body);
  TEST_ASSERT_FALSE(g_parser.fix().valid);
  TEST_ASSERT_EQUAL_UINT(0u, g_parser.sentences());
  TEST_ASSERT_EQUAL_UINT(0u, g_parser.badChecksums());
}

// ---------------------------------------------------------------------------
// CASIC $PCAS command support (src/gps/cas)
// ---------------------------------------------------------------------------

// The checksum from the CASIC spec example: $PCAS02,1000*2E (1 fix per s).
void test_cas_checksum_doc_example(void) {
  TEST_ASSERT_EQUAL_HEX8(0x2E, cm::gps::sentenceChecksum("PCAS02,1000"));
}

// buildSentence produces the full spec sentence, '$' and NUL included.
void test_cas_build_sentence_doc_example(void) {
  char out[32];
  TEST_ASSERT_TRUE(cm::gps::buildSentence("PCAS02,1000", out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("$PCAS02,1000*2E", out);
}

// The standby command used by power save: 840 s (14 min) between fixes.
void test_cas_build_sentence_standby(void) {
  char out[32];
  TEST_ASSERT_TRUE(cm::gps::buildSentence("PCAS12,840", out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("$PCAS12,840*12", out);
}

// A buffer too small for the sentence plus NUL: false, out untouched.
void test_cas_build_sentence_too_small(void) {
  char out[10] = "untouche";
  TEST_ASSERT_FALSE(cm::gps::buildSentence("PCAS02,1000", out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("untouche", out);
  // Exactly big enough works: 11-char body -> 11 + 5 = 16 bytes.
  char tight[16];
  TEST_ASSERT_TRUE(cm::gps::buildSentence("PCAS02,1000", tight, sizeof tight));
  TEST_ASSERT_EQUAL_STRING("$PCAS02,1000*2E", tight);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_wikipedia_rmc_1994);
  RUN_TEST(test_rmc_2026_unix_time);
  RUN_TEST(test_gn_talker_accepted);
  RUN_TEST(test_south_west_are_negative);
  RUN_TEST(test_gga_fields);
  RUN_TEST(test_gga_merges_with_rmc);
  RUN_TEST(test_bad_checksum_counted_and_ignored);
  RUN_TEST(test_rmc_status_v_invalid);
  RUN_TEST(test_long_line_dropped);
  RUN_TEST(test_cas_checksum_doc_example);
  RUN_TEST(test_cas_build_sentence_doc_example);
  RUN_TEST(test_cas_build_sentence_standby);
  RUN_TEST(test_cas_build_sentence_too_small);
  return UNITY_END();
}