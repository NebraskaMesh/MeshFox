// Geometry for the radar: great-circle distance, bearing, nice range steps
// and human-readable distances. Pure C++, tested natively.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace geo {

// A position in microdegrees counts as known when it is not exactly 0,0
// (MeshCore sends 0,0 for "no location").
inline bool known(int32_t lat_e6, int32_t lon_e6) { return lat_e6 != 0 || lon_e6 != 0; }

// Great-circle distance in meters (haversine, mean Earth radius).
float distanceM(int32_t lat1_e6, int32_t lon1_e6, int32_t lat2_e6, int32_t lon2_e6);

// Initial bearing from point 1 to point 2, degrees 0..360 (0 = north, 90 = east).
float bearingDeg(int32_t lat1_e6, int32_t lon1_e6, int32_t lat2_e6, int32_t lon2_e6);

// "N", "NE", ... for a bearing (16 points: "NNE" etc.).
const char* compass16(float deg);

// Smallest "nice" radar range (meters) that is >= d: steps of 1-2-5 in the
// unit system in use (feet/miles or meters/km), at least 0.1 mi / 100 m.
float niceRange(float d, bool metric);

// One step bigger / smaller than r in the same 1-2-5 series.
float rangeStep(float r, bool metric, int dir);

// "850 ft", "0.4 mi", "12 mi", "450 m", "1.2 km", "35 km".
void formatDistance(float m, bool metric, char* out, size_t cap);

}  // namespace geo
}  // namespace cm
