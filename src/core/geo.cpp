#include "core/geo.h"

#include <math.h>
#include <stdio.h>

namespace cm {
namespace geo {

namespace {
constexpr double kEarthR = 6371008.8;  // mean radius, meters
constexpr double kDeg = 3.14159265358979323846 / 180.0;
constexpr float kMile = 1609.344f;
constexpr float kFoot = 0.3048f;
// 1-2-5 series, in miles or km.
const float kSteps[] = {0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000};
constexpr int kNumSteps = sizeof(kSteps) / sizeof(kSteps[0]);

float unitM(bool metric) { return metric ? 1000.0f : kMile; }
}  // namespace

float distanceM(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2) {
  const double p1 = lat1 / 1e6 * kDeg, p2 = lat2 / 1e6 * kDeg;
  const double dp = p2 - p1, dl = (lon2 - lon1) / 1e6 * kDeg;
  const double a = sin(dp / 2) * sin(dp / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  return (float)(2 * kEarthR * atan2(sqrt(a), sqrt(1 - a)));
}

float bearingDeg(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2) {
  const double p1 = lat1 / 1e6 * kDeg, p2 = lat2 / 1e6 * kDeg;
  const double dl = (lon2 - lon1) / 1e6 * kDeg;
  const double y = sin(dl) * cos(p2);
  const double x = cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl);
  double b = atan2(y, x) / kDeg;
  if (b < 0) b += 360.0;
  if (b >= 360.0) b -= 360.0;
  return (float)b;
}

const char* compass16(float deg) {
  static const char* const kNames[16] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                         "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  while (deg < 0) deg += 360.0f;
  int i = (int)((deg + 11.25f) / 22.5f) % 16;
  return kNames[i];
}

float niceRange(float d, bool metric) {
  const float u = unitM(metric);
  for (int i = 0; i < kNumSteps; i++)
    if (kSteps[i] * u >= d) return kSteps[i] * u;
  return kSteps[kNumSteps - 1] * u;
}

float rangeStep(float r, bool metric, int dir) {
  const float u = unitM(metric);
  int cur = 0;
  for (int i = 0; i < kNumSteps; i++)  // nearest step to r
    if (fabsf(kSteps[i] * u - r) < fabsf(kSteps[cur] * u - r)) cur = i;
  int n = cur + (dir > 0 ? 1 : dir < 0 ? -1 : 0);
  if (n < 0) n = 0;
  if (n >= kNumSteps) n = kNumSteps - 1;
  return kSteps[n] * u;
}

void formatDistance(float m, bool metric, char* out, size_t cap) {
  if (m < 0) m = 0;
  if (metric) {
    if (m < 1000.0f) snprintf(out, cap, "%d m", (int)(m + 0.5f));
    else if (m < 10000.0f) snprintf(out, cap, "%.1f km", m / 1000.0f);
    else snprintf(out, cap, "%d km", (int)(m / 1000.0f + 0.5f));
    return;
  }
  const float mi = m / kMile;
  if (mi < 0.1f) snprintf(out, cap, "%d ft", (int)(m / kFoot + 0.5f));
  else if (mi < 10.0f) snprintf(out, cap, "%.1f mi", mi);
  else snprintf(out, cap, "%d mi", (int)(mi + 0.5f));
}

}  // namespace geo
}  // namespace cm
