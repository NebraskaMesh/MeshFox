// Unity tests for src/core/tz: zone map, DST dates, offsets, parsing, blob.
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "core/tz.h"

using namespace cm::tz;

void setUp(void) {}
void tearDown(void) {}

static int32_t e6(double d) { return (int32_t)(d * 1e6 + (d < 0 ? -0.5 : 0.5)); }

struct City { const char* name; double lat, lon; const char* zone; int16_t off; };

static const City kCities[] = {
  {"Lincoln NE", 40.81, -96.70, "Central", -360},
  {"North Platte", 41.12, -100.77, "Central", -360},
  {"Ogallala", 41.13, -101.72, "Mountain", -420},
  {"Scottsbluff", 41.87, -103.66, "Mountain", -420},
  {"Valentine", 42.87, -100.55, "Central", -360},
  {"Chicago", 41.88, -87.63, "Central", -360},
  {"Gary", 41.60, -87.34, "Central", -360},
  {"South Bend", 41.68, -86.25, "Eastern", -300},
  {"Indianapolis", 39.77, -86.16, "Eastern", -300},
  {"Evansville", 37.97, -87.57, "Central", -360},
  {"Vincennes", 38.68, -87.53, "Eastern", -300},
  {"Louisville", 38.25, -85.76, "Eastern", -300},
  {"Bowling Green", 36.99, -86.44, "Central", -360},
  {"Nashville", 36.16, -86.78, "Central", -360},
  {"Chattanooga", 35.05, -85.31, "Eastern", -300},
  {"Atlanta", 33.75, -84.39, "Eastern", -300},
  {"Panama City", 30.16, -85.66, "Central", -360},
  {"Tallahassee", 30.44, -84.28, "Eastern", -300},
  {"Detroit", 42.33, -83.05, "Eastern", -300},
  {"Iron Mountain", 45.82, -88.07, "Central", -360},
  {"Marquette", 46.54, -87.40, "Eastern", -300},
  {"Ironwood", 46.45, -90.17, "Central", -360},
  {"Thunder Bay", 48.38, -89.25, "Eastern", -300},
  {"Winnipeg", 49.90, -97.14, "Central", -360},
  {"Regina", 50.45, -104.61, "Saskatchewan", -360},
  {"Calgary", 51.05, -114.07, "Mountain", -420},
  {"Vancouver", 49.28, -123.12, "Pacific", -480},
  {"Pierre", 44.37, -100.35, "Central", -360},
  {"Rapid City", 44.08, -103.23, "Mountain", -420},
  {"Bismarck", 46.81, -100.78, "Central", -360},
  {"Dickinson", 46.88, -102.79, "Mountain", -420},
  {"Dodge City", 37.75, -100.02, "Central", -360},
  {"Amarillo", 35.22, -101.83, "Central", -360},
  {"El Paso", 31.76, -106.49, "Mountain", -420},
  {"Denver", 39.74, -104.99, "Mountain", -420},
  {"Phoenix", 33.45, -112.07, "Arizona", -420},
  {"Las Vegas", 36.17, -115.14, "Pacific", -480},
  {"Salt Lake City", 40.76, -111.89, "Mountain", -420},
  {"Boise", 43.62, -116.20, "Mountain", -420},
  {"Coeur d'Alene", 47.68, -116.78, "Pacific", -480},
  {"Missoula", 46.87, -113.99, "Mountain", -420},
  {"Ontario OR", 44.03, -116.96, "Mountain", -420},
  {"Portland", 45.52, -122.68, "Pacific", -480},
  {"Brownsville", 25.90, -97.50, "Central", -360},
  {"Monterrey", 25.69, -100.32, "Mexico", -360},
  {"Tijuana", 32.51, -117.04, "Pacific", -480},
  {"Halifax", 44.65, -63.58, "Atlantic", -240},
  {"Bangor ME", 44.80, -68.77, "Eastern", -300},
  {"St. John's", 47.56, -52.71, "Newfoundland", -210},
  {"Anchorage", 61.22, -149.90, "Alaska", -540},
  {"Juneau", 58.30, -134.42, "Alaska", -540},
  {"Whitehorse", 60.72, -135.06, "Yukon", -420},
  {"Honolulu", 21.31, -157.86, "Hawaii", -600},
  {"Miami", 25.76, -80.19, "Eastern", -300},
};

void test_zone_map_cities(void) {
  char msg[64];
  for (const City& c : kCities) {
    Zone z = zoneFor(e6(c.lat), e6(c.lon));
    snprintf(msg, sizeof(msg), "%s -> %s", c.name, z.name);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(c.zone, z.name, msg);
    TEST_ASSERT_EQUAL_INT16_MESSAGE(c.off, z.std_offset_min, msg);
  }
}

void test_zone_dst_rules(void) {
  TEST_ASSERT_EQUAL(DstNorthAmerica, zoneFor(e6(40.81), e6(-96.70)).dst);
  TEST_ASSERT_EQUAL(DstNone, zoneFor(e6(33.45), e6(-112.07)).dst);   // Arizona
  TEST_ASSERT_EQUAL(DstNone, zoneFor(e6(50.45), e6(-104.61)).dst);   // Saskatchewan
  TEST_ASSERT_EQUAL(DstNone, zoneFor(e6(21.31), e6(-157.86)).dst);   // Hawaii
}

void test_zone_outside_north_america(void) {
  Zone z = zoneFor(e6(51.5), e6(-0.12));  // London: nominal 0
  TEST_ASSERT_EQUAL_STRING("UTC", z.name);
  TEST_ASSERT_EQUAL_INT16(0, z.std_offset_min);
  z = zoneFor(e6(35.68), e6(139.69));     // Tokyo: +9
  TEST_ASSERT_EQUAL_INT16(540, z.std_offset_min);
  TEST_ASSERT_EQUAL(DstNone, z.dst);
}

// Unix seconds for a UTC date-time.
static uint32_t U(int y, unsigned mo, unsigned d, int h, int mi) {
  return (uint32_t)(daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60);
}

void test_dst_edges_central_2026(void) {
  // 2026: DST starts Sun Mar 8 02:00 CST (08:00 UTC), ends Sun Nov 1 02:00 CDT (07:00 UTC).
  TEST_ASSERT_FALSE(northAmericaDst(U(2026, 3, 8, 7, 59), -360));
  TEST_ASSERT_TRUE(northAmericaDst(U(2026, 3, 8, 8, 0), -360));
  TEST_ASSERT_TRUE(northAmericaDst(U(2026, 11, 1, 6, 59), -360));
  TEST_ASSERT_FALSE(northAmericaDst(U(2026, 11, 1, 7, 0), -360));
  TEST_ASSERT_FALSE(northAmericaDst(U(2026, 12, 14, 6, 0), -360));
  TEST_ASSERT_TRUE(northAmericaDst(U(2027, 7, 4, 12, 0), -360));
  // 2027: Mar 14 and Nov 7.
  TEST_ASSERT_FALSE(northAmericaDst(U(2027, 3, 14, 7, 59), -360));
  TEST_ASSERT_TRUE(northAmericaDst(U(2027, 3, 14, 8, 0), -360));
  TEST_ASSERT_FALSE(northAmericaDst(U(2027, 11, 7, 7, 0), -360));
}

void test_local_offset_modes(void) {
  TimeSettings t = defaults();
  const uint32_t winter = U(2026, 12, 14, 6, 8), summer = U(2026, 7, 1, 12, 0);
  TEST_ASSERT_EQUAL_INT32(0, localOffsetSec(t, winter));  // no zone yet: UTC
  TEST_ASSERT_TRUE(setAutoZone(t, zoneFor(e6(39.10), e6(-94.58))));
  TEST_ASSERT_FALSE(setAutoZone(t, zoneFor(e6(39.00), e6(-94.70))));  // same zone: no save
  TEST_ASSERT_EQUAL_STRING("Central", zoneLabel(t));
  TEST_ASSERT_EQUAL_INT32(-6 * 3600, localOffsetSec(t, winter));
  TEST_ASSERT_EQUAL_INT32(-5 * 3600, localOffsetSec(t, summer));
  t.dst = DstOff;
  TEST_ASSERT_EQUAL_INT32(-6 * 3600, localOffsetSec(t, summer));
  t.dst = DstOn;
  TEST_ASSERT_EQUAL_INT32(-5 * 3600, localOffsetSec(t, winter));
  // Arizona in Auto: never DST.
  t.dst = DstAuto;
  setAutoZone(t, zoneFor(e6(33.45), e6(-112.07)));
  TEST_ASSERT_EQUAL_INT32(-7 * 3600, localOffsetSec(t, summer));
  // Manual zone.
  t.zone_auto = false;
  t.manual_offset_min = 330;
  t.dst = DstOff;
  TEST_ASSERT_EQUAL_INT32(330 * 60, localOffsetSec(t, summer));
  TEST_ASSERT_EQUAL_STRING("UTC+5:30", zoneLabel(t));
}

void test_parse_offset(void) {
  int16_t m = 1;
  TEST_ASSERT_TRUE(parseOffset("-6", m)); TEST_ASSERT_EQUAL_INT16(-360, m);
  TEST_ASSERT_TRUE(parseOffset("+5.5", m)); TEST_ASSERT_EQUAL_INT16(330, m);
  TEST_ASSERT_TRUE(parseOffset("5:45", m)); TEST_ASSERT_EQUAL_INT16(345, m);
  TEST_ASSERT_TRUE(parseOffset("0", m)); TEST_ASSERT_EQUAL_INT16(0, m);
  TEST_ASSERT_TRUE(parseOffset("-3.5", m)); TEST_ASSERT_EQUAL_INT16(-210, m);
  TEST_ASSERT_FALSE(parseOffset("", m));
  TEST_ASSERT_FALSE(parseOffset("abc", m));
  TEST_ASSERT_FALSE(parseOffset("-13", m));
  TEST_ASSERT_FALSE(parseOffset("15", m));
  TEST_ASSERT_FALSE(parseOffset("5:20", m));
}

void test_parse_local_datetime(void) {
  uint32_t u = 0;
  TEST_ASSERT_TRUE(parseLocalDateTime("2026-12-14 00:08", -6 * 3600, u));
  TEST_ASSERT_EQUAL_UINT32(U(2026, 12, 14, 6, 8), u);
  TEST_ASSERT_TRUE(parseLocalDateTime("2028-02-29 23:59", 0, u));
  TEST_ASSERT_FALSE(parseLocalDateTime("2027-02-29 10:00", 0, u));
  TEST_ASSERT_FALSE(parseLocalDateTime("2026-13-01 10:00", 0, u));
  TEST_ASSERT_FALSE(parseLocalDateTime("2026-12-14 24:00", 0, u));
  TEST_ASSERT_FALSE(parseLocalDateTime("2026-12-14", 0, u));
  TEST_ASSERT_FALSE(parseLocalDateTime("2020-01-01 00:00", 0, u));
}

void test_blob_roundtrip_and_reject(void) {
  TimeSettings t = defaults();
  t.source = ClockManual; t.zone_auto = false; t.manual_offset_min = -210;
  t.dst = DstOn; t.hour24 = true;
  setAutoZone(t, zoneFor(e6(40.81), e6(-96.70)));
  uint8_t b[32];
  size_t n = serialize(t, b, sizeof(b));
  TEST_ASSERT_EQUAL_UINT(17, n);
  TimeSettings r = defaults();
  TEST_ASSERT_TRUE(deserialize(b, n, r));
  TEST_ASSERT_EQUAL_UINT8(ClockManual, r.source);
  TEST_ASSERT_FALSE(r.zone_auto);
  TEST_ASSERT_EQUAL_INT16(-210, r.manual_offset_min);
  TEST_ASSERT_EQUAL_UINT8(DstOn, r.dst);
  TEST_ASSERT_TRUE(r.hour24);
  TEST_ASSERT_TRUE(r.auto_valid);
  TEST_ASSERT_EQUAL_INT16(-360, r.auto_offset_min);
  b[7] ^= 1;
  TEST_ASSERT_FALSE(deserialize(b, n, r));
  TEST_ASSERT_FALSE(deserialize(b, n - 1, r));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_zone_map_cities);
  RUN_TEST(test_zone_dst_rules);
  RUN_TEST(test_zone_outside_north_america);
  RUN_TEST(test_dst_edges_central_2026);
  RUN_TEST(test_local_offset_modes);
  RUN_TEST(test_parse_offset);
  RUN_TEST(test_parse_local_datetime);
  RUN_TEST(test_blob_roundtrip_and_reject);
  return UNITY_END();
}
