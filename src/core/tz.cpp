#include "core/tz.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace cm {
namespace tz {

namespace {

// Zone names; the index is what TimeSettings::auto_zone_idx stores.
enum ZoneIdx : uint8_t {
  kNewfoundland, kAtlantic, kEastern, kCentral, kSaskatchewan, kMountain, kArizona,
  kPacific, kAlaska, kAleutian, kHawaii, kYukon, kPeaceRiver, kMexico, kSonora,
  kGeneric, kZoneCount
};
const char* const kNames[kZoneCount] = {
    "Newfoundland", "Atlantic", "Eastern", "Central", "Saskatchewan", "Mountain", "Arizona",
    "Pacific", "Alaska", "Aleutian", "Hawaii", "Yukon", "Peace River", "Mexico", "Sonora",
    "UTC"};

struct Pt {
  float lat;
  float lon;
};

// Zone borders as longitude-by-latitude polylines (south to north): a point
// east of the line (larger longitude) is in the eastern zone. Simplified from
// the county/province lines; good away from the border, rough near it.
const Pt kEasternCentral[] = {
    {24.0f, -85.0f},  {32.3f, -85.0f},  {35.0f, -85.6f},  {36.6f, -85.3f},  {37.5f, -86.0f},
    {37.9f, -86.5f},  {38.2f, -86.7f},  {38.25f, -87.1f}, {38.5f, -87.95f}, {39.0f, -87.6f},
    {40.6f, -87.53f}, {40.8f, -87.0f},  {41.3f, -86.5f},  {41.76f, -86.6f}, {42.0f, -87.5f},
    {45.0f, -87.4f},  {46.0f, -88.1f},  {46.4f, -89.0f},  {46.6f, -90.4f},  {48.0f, -90.6f},
    {49.0f, -90.8f},  {51.0f, -90.0f},  {56.0f, -88.0f},  {60.0f, -85.0f},  {84.0f, -85.0f}};

const Pt kCentralMountain[] = {
    {24.0f, -104.95f},  {31.99f, -104.95f}, {32.0f, -103.06f},  {36.5f, -103.0f},
    {37.0f, -102.04f},  {37.7f, -102.04f},  {37.72f, -101.55f}, {39.55f, -101.4f},
    {39.58f, -102.05f}, {39.99f, -102.05f}, {40.0f, -101.33f},  {40.7f, -101.33f},
    {40.71f, -101.25f}, {41.39f, -101.25f}, {41.4f, -101.41f},  {41.73f, -101.41f},
    {41.74f, -100.85f}, {42.08f, -100.85f}, {42.09f, -101.0f},  {43.0f, -101.23f},
    {43.49f, -101.23f}, {43.5f, -101.06f},  {44.75f, -101.05f}, {44.8f, -100.6f},
    {45.94f, -100.45f}, {45.95f, -101.4f},  {46.2f, -101.05f},  {46.66f, -101.05f},
    {46.67f, -102.1f},  {47.33f, -102.15f}, {47.6f, -102.6f},   {47.85f, -103.5f},
    {48.0f, -104.05f},  {49.0f, -104.05f},  {49.01f, -110.0f},  {59.99f, -110.0f},
    {60.0f, -102.0f},   {84.0f, -102.0f}};

const Pt kMountainPacific[] = {
    {24.0f, -114.8f},   {34.0f, -114.45f}, {35.0f, -114.6f},  {36.0f, -114.05f},
    {41.99f, -114.04f}, {42.0f, -118.2f},  {44.4f, -118.2f},  {44.5f, -117.2f},
    {45.35f, -116.6f},  {45.45f, -115.0f}, {45.6f, -114.5f},  {46.65f, -114.6f},
    {47.4f, -115.7f},   {47.98f, -116.05f}, {49.0f, -116.05f}, {49.01f, -116.9f},
    {50.5f, -117.0f},   {51.5f, -117.6f},  {52.5f, -118.4f},  {53.8f, -120.0f},
    {59.99f, -120.0f},  {60.0f, -124.0f},  {84.0f, -124.0f}};

// Atlantic (east) vs Eastern (west), from 40N.
const Pt kAtlanticEastern[] = {
    {40.0f, -66.9f},  {45.0f, -67.1f},  {45.6f, -67.8f},  {47.1f, -67.8f},
    {47.45f, -68.4f}, {48.0f, -66.3f},  {48.05f, -63.5f}, {52.0f, -63.5f},
    {60.0f, -64.5f},  {84.0f, -64.5f}};

// Alaska panhandle: west of this line (south of 60.3N) is Alaska.
const Pt kPanhandle[] = {
    {54.6f, -130.0f}, {56.5f, -130.1f}, {58.0f, -132.5f}, {59.0f, -133.9f},
    {59.8f, -136.0f}, {60.3f, -141.0f}};

// US/Mexico border: south of this latitude-by-longitude line is Mexico.
struct LonLat {
  float lon;
  float lat;
};
const LonLat kMexicoBorder[] = {
    {-117.1f, 32.53f}, {-114.8f, 32.5f},  {-111.07f, 31.33f}, {-108.2f, 31.33f},
    {-108.2f, 31.78f}, {-106.6f, 31.78f}, {-106.4f, 31.7f}, {-104.5f, 29.5f},   {-101.4f, 29.8f},
    {-99.5f, 27.5f},   {-99.1f, 26.4f},   {-98.3f, 26.05f},   {-97.5f, 25.85f},
    {-97.15f, 25.95f}};

template <size_t N>
float borderLon(const Pt (&line)[N], float lat) {
  if (lat <= line[0].lat) return line[0].lon;
  for (size_t i = 1; i < N; i++) {
    if (lat <= line[i].lat) {
      const Pt& a = line[i - 1];
      const Pt& b = line[i];
      float t = (lat - a.lat) / (b.lat - a.lat);
      return a.lon + t * (b.lon - a.lon);
    }
  }
  return line[N - 1].lon;
}

float mexicoBorderLat(float lon) {
  const size_t n = sizeof(kMexicoBorder) / sizeof(kMexicoBorder[0]);
  if (lon <= kMexicoBorder[0].lon) return kMexicoBorder[0].lat;
  for (size_t i = 1; i < n; i++) {
    if (lon <= kMexicoBorder[i].lon) {
      const LonLat& a = kMexicoBorder[i - 1];
      const LonLat& b = kMexicoBorder[i];
      if (b.lon == a.lon) return b.lat;
      float t = (lon - a.lon) / (b.lon - a.lon);
      return a.lat + t * (b.lat - a.lat);
    }
  }
  return kMexicoBorder[n - 1].lat;
}

Zone make(ZoneIdx i, int16_t off, DstRule r) { return Zone{off, r, kNames[i]}; }

uint8_t indexOf(const char* name) {
  for (uint8_t i = 0; i < kZoneCount; i++)
    if (kNames[i] == name) return i;
  return kGeneric;
}

}  // namespace

Zone zoneFor(int32_t lat_e6, int32_t lon_e6) {
  const float lat = (float)lat_e6 / 1e6f;
  const float lon = (float)lon_e6 / 1e6f;

  if (lat >= 18.0f && lat <= 23.0f && lon >= -161.0f && lon <= -154.0f)
    return make(kHawaii, -600, DstNone);
  if (lat >= 51.0f && lon < -169.0f) return make(kAleutian, -600, DstNorthAmerica);
  if (lat >= 51.0f && lon < -141.0f) return make(kAlaska, -540, DstNorthAmerica);
  if (lat >= 54.6f && lat < 60.3f && lon < -130.0f && lon < borderLon(kPanhandle, lat))
    return make(kAlaska, -540, DstNorthAmerica);
  if (lat >= 60.0f && lon >= -141.0f && lon < -124.0f) return make(kYukon, -420, DstNone);

  const bool in_na = lat >= 14.0f && lat <= 84.0f && lon >= -141.0f && lon <= -50.0f;
  if (in_na) {
    if (lon < -86.0f && lat < mexicoBorderLat(lon)) {  // Mexico, simplified
      if (lon < -112.7f && lat > 28.0f) return make(kPacific, -480, DstNorthAmerica);
      if (lon < -108.5f && lat > 26.0f) return make(kSonora, -420, DstNone);
      return make(kMexico, -360, DstNone);
    }
    if (lat >= 46.5f && lat <= 51.8f && lon >= -59.5f && lon <= -52.5f)
      return make(kNewfoundland, -210, DstNorthAmerica);
    if (lat >= 40.0f && lon >= borderLon(kAtlanticEastern, lat))
      return make(kAtlantic, -240, DstNorthAmerica);
    if (lat >= 49.0f && lat < 60.0f && lon >= -110.0f && lon < -101.4f)
      return make(kSaskatchewan, -360, DstNone);
    if (lat >= 31.3f && lat <= 37.0f && lon >= -114.8f && lon <= -109.05f)
      return make(kArizona, -420, DstNone);
    if (lat >= 55.0f && lat < 60.0f && lon >= -123.5f && lon < -120.0f)
      return make(kPeaceRiver, -420, DstNone);
    if (lon >= borderLon(kEasternCentral, lat)) return make(kEastern, -300, DstNorthAmerica);
    if (lon >= borderLon(kCentralMountain, lat)) return make(kCentral, -360, DstNorthAmerica);
    if (lon >= borderLon(kMountainPacific, lat)) return make(kMountain, -420, DstNorthAmerica);
    return make(kPacific, -480, DstNorthAmerica);
  }

  // Elsewhere: nominal zone from the longitude, whole hours, no DST.
  float h = lon / 15.0f;
  int hours = (int)(h < 0 ? h - 0.5f : h + 0.5f);
  return make(kGeneric, (int16_t)(hours * 60), DstNone);
}

int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = (int)(yoe + era * 400) + (m <= 2);
}

// Day number (days since 1970-01-01) of the n-th Sunday of a month.
static int64_t nthSunday(int y, unsigned m, int n) {
  int64_t first = daysFromCivil(y, m, 1);
  int dow = (int)((first + 4) % 7);  // 1970-01-01 was a Thursday (4); 0 = Sunday
  if (dow < 0) dow += 7;
  int64_t first_sun = first + (7 - dow) % 7;
  return first_sun + 7 * (n - 1);
}

bool northAmericaDst(uint32_t utc, int16_t std_offset_min) {
  const int64_t std_local = (int64_t)utc + std_offset_min * 60;
  int y;
  unsigned m, d;
  civilFromDays(std_local >= 0 ? std_local / 86400 : (std_local - 86399) / 86400, y, m, d);
  // Start: 2nd Sunday of March, 02:00 standard. End: 1st Sunday of November,
  // 02:00 daylight = 01:00 standard. Compared in local standard time.
  const int64_t start = nthSunday(y, 3, 2) * 86400 + 2 * 3600;
  const int64_t end = nthSunday(y, 11, 1) * 86400 + 1 * 3600;
  return std_local >= start && std_local < end;
}

TimeSettings defaults() {
  TimeSettings t;
  t.source = ClockGps;
  t.zone_auto = true;
  t.manual_offset_min = 0;
  t.dst = DstAuto;
  t.hour24 = false;
  t.auto_valid = false;
  t.auto_offset_min = 0;
  t.auto_dst = DstNone;
  t.auto_zone_idx = kGeneric;
  return t;
}

int32_t localOffsetSec(const TimeSettings& ts, uint32_t utc) {
  int16_t std_min;
  uint8_t rule;
  if (ts.zone_auto) {
    std_min = ts.auto_valid ? ts.auto_offset_min : 0;
    rule = ts.auto_valid ? ts.auto_dst : (uint8_t)DstNone;
  } else {
    std_min = ts.manual_offset_min;
    rule = DstNorthAmerica;  // a hand-picked zone uses the US/Canada dates in Auto
  }
  int32_t off = (int32_t)std_min * 60;
  bool dst = false;
  if (ts.dst == DstOn) dst = true;
  else if (ts.dst == DstAuto) dst = rule == DstNorthAmerica && utc != 0 && northAmericaDst(utc, std_min);
  return off + (dst ? 3600 : 0);
}

bool setAutoZone(TimeSettings& ts, const Zone& z) {
  uint8_t idx = indexOf(z.name);
  if (ts.auto_valid && ts.auto_offset_min == z.std_offset_min && ts.auto_dst == z.dst &&
      ts.auto_zone_idx == idx)
    return false;
  ts.auto_valid = true;
  ts.auto_offset_min = z.std_offset_min;
  ts.auto_dst = (uint8_t)z.dst;
  ts.auto_zone_idx = idx;
  return true;
}

void formatOffset(int16_t minutes, char* out, size_t cap) {
  if (minutes == 0) {
    snprintf(out, cap, "0");
    return;
  }
  int a = minutes < 0 ? -minutes : minutes;
  if (a % 60)
    snprintf(out, cap, "%c%d:%02d", minutes < 0 ? '-' : '+', a / 60, a % 60);
  else
    snprintf(out, cap, "%c%d", minutes < 0 ? '-' : '+', a / 60);
}

const char* zoneLabel(const TimeSettings& ts) {
  static char buf[24];
  char off[10];
  if (ts.zone_auto) {
    if (!ts.auto_valid) return "no fix yet";
    if (ts.auto_zone_idx < kGeneric) return kNames[ts.auto_zone_idx];
    formatOffset(ts.auto_offset_min, off, sizeof(off));
    snprintf(buf, sizeof(buf), "UTC%s", off);
    return buf;
  }
  formatOffset(ts.manual_offset_min, off, sizeof(off));
  snprintf(buf, sizeof(buf), "UTC%s", off);
  return buf;
}

bool parseOffset(const char* s, int16_t& minutes) {
  while (*s == ' ') s++;
  int sign = 1;
  if (*s == '+') s++;
  else if (*s == '-') { sign = -1; s++; }
  if (*s < '0' || *s > '9') return false;
  int h = 0;
  while (*s >= '0' && *s <= '9') { h = h * 10 + (*s - '0'); s++; if (h > 14) return false; }
  int m = 0;
  if (*s == ':') {
    s++;
    if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return false;
    m = (s[0] - '0') * 10 + (s[1] - '0');
    s += 2;
  } else if (*s == '.') {
    s++;
    if (*s == '5') { m = 30; s++; }
    else if (s[0] == '2' && s[1] == '5') { m = 15; s += 2; }
    else if (s[0] == '7' && s[1] == '5') { m = 45; s += 2; }
    else if (*s == '0') { m = 0; s++; }
    else return false;
  }
  while (*s == ' ') s++;
  if (*s) return false;
  if (m != 0 && m != 15 && m != 30 && m != 45) return false;
  int total = sign * (h * 60 + m);
  if (total < -720 || total > 840) return false;
  minutes = (int16_t)total;
  return true;
}

static bool digits(const char*& s, int n, int& v) {
  v = 0;
  for (int i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + (s[i] - '0');
  }
  s += n;
  return true;
}

bool parseLocalDateTime(const char* s, int32_t offset_sec, uint32_t& utc) {
  while (*s == ' ') s++;
  int y, mo, d, h, mi;
  if (!digits(s, 4, y) || *s++ != '-' || !digits(s, 2, mo) || *s++ != '-' ||
      !digits(s, 2, d))
    return false;
  if (*s != ' ' && *s != 'T') return false;
  s++;
  if (!digits(s, 2, h) || *s++ != ':' || !digits(s, 2, mi)) return false;
  while (*s == ' ') s++;
  if (*s) return false;
  if (y < 2024 || y > 2099 || mo < 1 || mo > 12 || d < 1 || h > 23 || mi > 59) return false;
  static const uint8_t kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int dim = kDays[mo - 1] + ((mo == 2 && (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0))) ? 1 : 0);
  if (d > dim) return false;
  int64_t local = daysFromCivil(y, (unsigned)mo, (unsigned)d) * 86400 + h * 3600 + mi * 60;
  int64_t u = local - offset_sec;
  if (u <= 0 || u > 0xFFFFFFFFLL) return false;
  utc = (uint32_t)u;
  return true;
}

// Blob layout: "CMTZ" ver source zone_auto manual(2,LE) dst hour24 auto_valid
// auto_offset(2,LE) auto_dst auto_zone_idx sum
static constexpr size_t kBlobLen = 17;

size_t serialize(const TimeSettings& t, uint8_t* out, size_t cap) {
  if (cap < kBlobLen) return 0;
  size_t i = 0;
  out[i++] = 'C'; out[i++] = 'M'; out[i++] = 'T'; out[i++] = 'Z';
  out[i++] = 1;
  out[i++] = t.source;
  out[i++] = t.zone_auto ? 1 : 0;
  out[i++] = (uint8_t)((uint16_t)t.manual_offset_min & 0xFF);
  out[i++] = (uint8_t)((uint16_t)t.manual_offset_min >> 8);
  out[i++] = t.dst;
  out[i++] = t.hour24 ? 1 : 0;
  out[i++] = t.auto_valid ? 1 : 0;
  out[i++] = (uint8_t)((uint16_t)t.auto_offset_min & 0xFF);
  out[i++] = (uint8_t)((uint16_t)t.auto_offset_min >> 8);
  out[i++] = t.auto_dst;
  out[i++] = t.auto_zone_idx;
  uint8_t sum = 0;
  for (size_t k = 0; k < i; k++) sum = (uint8_t)(sum + out[k]);
  out[i++] = sum;
  return i;
}

bool deserialize(const uint8_t* b, size_t len, TimeSettings& out) {
  if (len != kBlobLen || memcmp(b, "CMTZ", 4) != 0 || b[4] != 1) return false;
  uint8_t sum = 0;
  for (size_t k = 0; k + 1 < kBlobLen; k++) sum = (uint8_t)(sum + b[k]);
  if (sum != b[kBlobLen - 1]) return false;
  TimeSettings t;
  t.source = b[5] <= ClockManual ? b[5] : (uint8_t)ClockGps;
  t.zone_auto = b[6] != 0;
  t.manual_offset_min = (int16_t)(uint16_t)(b[7] | (b[8] << 8));
  if (t.manual_offset_min < -720 || t.manual_offset_min > 840) t.manual_offset_min = 0;
  t.dst = b[9] <= DstOff ? b[9] : (uint8_t)DstAuto;
  t.hour24 = b[10] != 0;
  t.auto_valid = b[11] != 0;
  t.auto_offset_min = (int16_t)(uint16_t)(b[12] | (b[13] << 8));
  t.auto_dst = b[14] <= DstNorthAmerica ? b[14] : (uint8_t)DstNone;
  t.auto_zone_idx = b[15] < kZoneCount ? b[15] : (uint8_t)kGeneric;
  out = t;
  return true;
}

}  // namespace tz
}  // namespace cm
