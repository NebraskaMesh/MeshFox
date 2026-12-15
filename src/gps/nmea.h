// Pure C++17 NMEA 0183 parser for $GP/$GN/$GL sentences (RMC + GGA).
// No Arduino, no heap: feed() one received byte at a time and read fix().
#pragma once

#include <cstdint>

namespace cm::gps {

struct Fix {
  bool valid = false;       // true when the latest RMC status is 'A'
  int32_t lat_e6 = 0;       // latitude, degrees * 1e6, negative = south
  int32_t lon_e6 = 0;       // longitude, degrees * 1e6, negative = west
  int32_t alt_dm = 0;       // altitude above mean sea level in decimeters
  uint8_t sats = 0;         // satellites used in the fix
  uint16_t hdop_x10 = 0;    // HDOP * 10 (0.9 -> 9)
  uint32_t unix_time = 0;   // 0 until a valid 2000-2099 RMC date and time are known
};

class NmeaParser {
 public:
  void feed(char c);  // call per received byte; lines end with \n (\r ignored)
  const Fix& fix() const { return fix_; }
  uint32_t sentences() const { return sentences_; }       // $GP/$GN/$GL lines with a good checksum
  uint32_t badChecksums() const { return bad_checksums_; }  // lines whose *XX did not match

 private:
  static constexpr int kMaxLine = 100;  // longer lines are dropped

  char buf_[kMaxLine];
  int len_ = 0;
  bool overflow_ = false;
  Fix fix_;
  uint32_t sentences_ = 0;
  uint32_t bad_checksums_ = 0;

  void handleLine(const char* s, int len);
};

}  // namespace cm::gps