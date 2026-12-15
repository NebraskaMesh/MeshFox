// Time zones and local time for CardMesh: a coarse North America zone map
// from a GPS position, North American DST rules, and the saved time settings.
// Pure C++ (no Arduino), tested natively.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace tz {

enum DstRule : uint8_t { DstNone = 0, DstNorthAmerica = 1 };

struct Zone {
  int16_t std_offset_min;  // standard time offset from UTC, minutes (-360 = UTC-6)
  DstRule dst;             // which DST rule applies in Auto mode
  const char* name;        // short label: "Central", "Arizona", "UTC-5"...
};

// Zone for a position (microdegrees). North America (US, Canada) uses a
// simplified map of the zone borders: right away from a border, approximate
// within a few km of one. Elsewhere: whole hours from the longitude, no DST.
Zone zoneFor(int32_t lat_e6, int32_t lon_e6);

// US/Canada rule: DST from the 2nd Sunday of March 02:00 local standard time
// to the 1st Sunday of November 02:00 local daylight time.
bool northAmericaDst(uint32_t utc, int16_t std_offset_min);

// Saved time settings.
enum ClockSource : uint8_t { ClockGps = 0, ClockManual = 1 };
enum DstMode : uint8_t { DstAuto = 0, DstOn = 1, DstOff = 2 };

struct TimeSettings {
  uint8_t source;          // ClockSource
  bool zone_auto;          // true: zone from GPS position (last known kept)
  int16_t manual_offset_min;  // used when !zone_auto; -720..840
  uint8_t dst;             // DstMode
  bool hour24;             // true: 13:05, false: 1:05p
  // Last zone found from GPS, kept so Auto works after a reboot without a fix.
  bool auto_valid;
  int16_t auto_offset_min;
  uint8_t auto_dst;        // DstRule
  uint8_t auto_zone_idx;   // index into zone names (zoneName())
};

TimeSettings defaults();

// Offset from UTC in seconds for this moment, including DST.
int32_t localOffsetSec(const TimeSettings& ts, uint32_t utc);

// Records a zone found from GPS. Returns true when it differs from the saved
// one (the caller saves the settings then).
bool setAutoZone(TimeSettings& ts, const Zone& z);

// Label for the zone in use: "Central", "UTC-6"... (static storage).
const char* zoneLabel(const TimeSettings& ts);

// "-6", "+5:30", "0" for an offset in minutes.
void formatOffset(int16_t minutes, char* out, size_t cap);

// Parses "-6", "+5.5", "5:30", "0" into minutes; false when not valid.
bool parseOffset(const char* text, int16_t& minutes);

// Parses "YYYY-MM-DD HH:MM" in local time (offset_sec from UTC) into UTC.
bool parseLocalDateTime(const char* text, int32_t offset_sec, uint32_t& utc);

// Civil date helpers (proleptic Gregorian, 1970..2099 used here).
int64_t daysFromCivil(int y, unsigned m, unsigned d);
void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d);

// Blob for NVS: "CMTZ", version, fields, checksum.
size_t serialize(const TimeSettings& ts, uint8_t* out, size_t cap);
bool deserialize(const uint8_t* data, size_t len, TimeSettings& out);

}  // namespace tz
}  // namespace cm
