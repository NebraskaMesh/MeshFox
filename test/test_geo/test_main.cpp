// Unity tests for src/core/geo (radar math).
#include <unity.h>
#include "core/geo.h"

using namespace cm::geo;

void setUp(void) {}
void tearDown(void) {}

static int32_t e6(double d) { return (int32_t)(d * 1e6 + (d < 0 ? -0.5 : 0.5)); }

void test_distance_and_bearing(void) {
  // Lincoln -> Omaha: ~81.1 km, bearing ~52 deg (NE).
  float d = distanceM(e6(40.8136), e6(-96.7026), e6(41.2565), e6(-95.9345));
  TEST_ASSERT_FLOAT_WITHIN(50.0f, 81091.5f, d);
  float b = bearingDeg(e6(40.8136), e6(-96.7026), e6(41.2565), e6(-95.9345));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 52.35f, b);
  TEST_ASSERT_EQUAL_STRING("NE", compass16(b));
  // Short hop due west: ~842 m, 270 deg.
  TEST_ASSERT_FLOAT_WITHIN(2.0f, 841.6f, distanceM(e6(40.8136), e6(-96.7026), e6(40.8136), e6(-96.7126)));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 270.0f, bearingDeg(e6(40.8136), e6(-96.7026), e6(40.8136), e6(-96.7126)));
  // Lincoln -> Kansas City: ~263 km, SE.
  TEST_ASSERT_FLOAT_WITHIN(200.0f, 262840.8f, distanceM(e6(40.8136), e6(-96.7026), e6(39.0997), e6(-94.5786)));
  TEST_ASSERT_EQUAL_STRING("SE", compass16(bearingDeg(e6(40.8136), e6(-96.7026), e6(39.0997), e6(-94.5786))));
  // Same point.
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, distanceM(e6(40.8), e6(-96.7), e6(40.8), e6(-96.7)));
}

void test_compass(void) {
  TEST_ASSERT_EQUAL_STRING("N", compass16(0));
  TEST_ASSERT_EQUAL_STRING("N", compass16(359));
  TEST_ASSERT_EQUAL_STRING("NNE", compass16(22.5f));
  TEST_ASSERT_EQUAL_STRING("S", compass16(180));
  TEST_ASSERT_EQUAL_STRING("WNW", compass16(292));
}

void test_ranges(void) {
  const float mi = 1609.344f;
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.1f * mi, niceRange(10, false));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1.0f * mi, niceRange(0.6f * mi, false));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 5.0f * mi, niceRange(2.01f * mi, false));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 100000.0f, niceRange(81091.5f, true));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 2.0f * mi, rangeStep(1.0f * mi, false, +1));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.5f * mi, rangeStep(1.0f * mi, false, -1));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.1f * mi, rangeStep(0.1f * mi, false, -1));  // clamps
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 2000000.0f, rangeStep(2000000.0f, true, +1));
}

void test_format(void) {
  char b[16];
  formatDistance(100.0f, false, b, sizeof(b));  TEST_ASSERT_EQUAL_STRING("328 ft", b);
  formatDistance(643.7f, false, b, sizeof(b));  TEST_ASSERT_EQUAL_STRING("0.4 mi", b);
  formatDistance(81091.5f, false, b, sizeof(b)); TEST_ASSERT_EQUAL_STRING("50 mi", b);
  formatDistance(450.2f, true, b, sizeof(b));   TEST_ASSERT_EQUAL_STRING("450 m", b);
  formatDistance(1234.0f, true, b, sizeof(b));  TEST_ASSERT_EQUAL_STRING("1.2 km", b);
  formatDistance(81091.5f, true, b, sizeof(b)); TEST_ASSERT_EQUAL_STRING("81 km", b);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_distance_and_bearing);
  RUN_TEST(test_compass);
  RUN_TEST(test_ranges);
  RUN_TEST(test_format);
  return UNITY_END();
}
