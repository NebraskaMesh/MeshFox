#include "gps/nmea.h"

namespace cm::gps {
namespace {

// Days since 1970-01-01 for a civil date (Howard Hinnant's days_from_civil).
int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153u * static_cast<unsigned>(m + (m > 2 ? -3 : 9)) + 2u) / 5u +
                       static_cast<unsigned>(d) - 1u;
  const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}

bool hexVal(char c, int& v) {
  if (c >= '0' && c <= '9') v = c - '0';
  else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
  else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
  else return false;
  return true;
}

// Non-negative decimal "ddd[.dddddd]" -> whole + frac (frac_digits decimal
// digits kept, at most 6; extra digits ignored). Integer math only.
bool parseDecimal(const char* s, int len, int64_t& whole, int64_t& frac, int& frac_digits) {
  whole = 0;
  frac = 0;
  frac_digits = 0;
  bool dot = false;
  bool any = false;
  for (int i = 0; i < len; i++) {
    const char c = s[i];
    if (c == '.') {
      if (dot) return false;
      dot = true;
      continue;
    }
    if (c < '0' || c > '9') return false;
    any = true;
    if (!dot) {
      whole = whole * 10 + (c - '0');
      if (whole > 1000000) return false;  // sanity bound
    } else if (frac_digits < 6) {
      frac = frac * 10 + (c - '0');
      frac_digits++;
    }
  }
  return any;  // empty fields are not numbers
}

// "ddmm.mmmm" / "dddmm.mmmm" -> degrees * 1e6, rounded, integer math only.
bool degMinToE6(const char* s, int len, int32_t& out) {
  int64_t whole, frac;
  int fd = 0;
  if (!parseDecimal(s, len, whole, frac, fd)) return false;
  int64_t pow10 = 1;
  for (int i = 0; i < fd; i++) pow10 *= 10;
  const int32_t deg = static_cast<int32_t>(whole / 100);
  const int32_t min_int = static_cast<int32_t>(whole % 100);
  // minutes = min_int + frac / pow10  ->  minutes * 1e6 / 60, rounded
  const int64_t num = (static_cast<int64_t>(min_int) * pow10 + frac) * 1000000;
  const int64_t den = 60 * pow10;
  const int64_t min_e6 = (num + den / 2) / den;
  out = deg * 1000000 + static_cast<int32_t>(min_e6);
  return true;
}

// "hhmmss[.ss]" -> split into h/m/s. Fractional seconds are ignored.
bool parseTime(const char* s, int len, int& hh, int& mm, int& ss) {
  if (len < 6) return false;
  for (int i = 0; i < 6; i++)
    if (s[i] < '0' || s[i] > '9') return false;
  hh = (s[0] - '0') * 10 + (s[1] - '0');
  mm = (s[2] - '0') * 10 + (s[3] - '0');
  ss = (s[4] - '0') * 10 + (s[5] - '0');
  return hh < 24 && mm < 60 && ss < 60;
}

// "ddmmyy" -> split into d/m/y (yy is the two-digit year as sent).
bool parseDate(const char* s, int len, int& dd, int& mm, int& yy) {
  if (len < 6) return false;
  for (int i = 0; i < 6; i++)
    if (s[i] < '0' || s[i] > '9') return false;
  dd = (s[0] - '0') * 10 + (s[1] - '0');
  mm = (s[2] - '0') * 10 + (s[3] - '0');
  yy = (s[4] - '0') * 10 + (s[5] - '0');
  return dd >= 1 && dd <= 31 && mm >= 1 && mm <= 12;
}

// Plain non-negative integer ("09" -> 9), bounded to avoid overflow.
bool parseUint(const char* s, int len, uint32_t& out) {
  if (len <= 0 || len > 6) return false;
  uint32_t v = 0;
  for (int i = 0; i < len; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + static_cast<uint32_t>(s[i] - '0');
    if (v > 1000000) return false;
  }
  out = v;
  return true;
}

// Optional sign + "ddd[.d]" -> tenths (whole * 10 + first decimal digit).
bool parseTenths(const char* s, int len, int32_t& out) {
  int i = 0;
  bool neg = false;
  if (i < len && (s[i] == '-' || s[i] == '+')) {
    neg = s[i] == '-';
    i++;
  }
  int64_t whole = 0;
  int frac10 = 0;
  bool dot = false, got_frac = false, any = false;
  for (; i < len; i++) {
    const char c = s[i];
    if (c == '.') {
      if (dot) return false;
      dot = true;
      continue;
    }
    if (c < '0' || c > '9') return false;
    any = true;
    if (!dot) {
      whole = whole * 10 + (c - '0');
      if (whole > 1000000) return false;  // sanity bound
    } else if (!got_frac) {
      frac10 = c - '0';
      got_frac = true;
    }
  }
  if (!any) return false;
  const int32_t v = static_cast<int32_t>(whole * 10 + frac10);
  out = neg ? -v : v;
  return true;
}

}  // namespace

void NmeaParser::feed(char c) {
  if (c == '\n') {
    if (len_ > 0 && !overflow_) handleLine(buf_, len_);
    len_ = 0;
    overflow_ = false;
    return;
  }
  if (c == '\r') return;  // \r\n line endings: the \n ends the line
  if (len_ < kMaxLine) {
    buf_[len_++] = c;
  } else {
    overflow_ = true;  // line longer than kMaxLine: dropped at the newline
  }
}

void NmeaParser::handleLine(const char* s, int len) {
  if (len < 4 || s[0] != '$') return;

  // Checksum: XOR of the chars between '$' and '*', compared with *XX.
  const char* star = nullptr;
  for (int i = 1; i < len; i++)
    if (s[i] == '*') { star = s + i; break; }
  if (!star) return;  // nothing to verify against
  uint8_t sum = 0;
  for (int i = 1; i < static_cast<int>(star - s); i++) sum ^= static_cast<uint8_t>(s[i]);
  int c1 = 0, c2 = 0;
  if (!hexVal(star[1], c1) || !hexVal(star[2], c2) ||
      sum != static_cast<uint8_t>(c1 * 16 + c2)) {
    bad_checksums_++;
    return;
  }

  // Only the GP/GN/GL talkers are handled.
  if (!(s[1] == 'G' && (s[2] == 'P' || s[2] == 'N' || s[2] == 'L'))) return;
  sentences_++;

  // Split on commas (empty fields allowed), at most 20 fields.
  const char* f[20];
  int flen[20];
  int nf = 0;
  // Fields run from just after '$' to just before '*' (the checksum is not a field).
  const char* p = s + 1;
  const char* const end = star;
  while (nf < 20) {
    const char* comma = p;
    while (comma < end && *comma != ',') comma++;
    f[nf] = p;
    flen[nf] = static_cast<int>(comma - p);
    nf++;
    if (comma >= end) break;
    p = comma + 1;
  }
  if (nf < 1 || flen[0] != 5) return;
  const char* type = f[0] + 2;  // sentence id is TTLLC: talker + 3-letter type
  const bool is_rmc = type[0] == 'R' && type[1] == 'M' && type[2] == 'C';
  const bool is_gga = type[0] == 'G' && type[1] == 'G' && type[2] == 'A';
  if (!is_rmc && !is_gga) return;

  if (is_rmc && nf >= 10) {
    // time, status, lat, N/S, lon, E/W, speed, course, date, magvar...
    fix_.valid = flen[2] == 1 && f[2][0] == 'A';

    int32_t lat = 0, lon = 0;
    if (degMinToE6(f[3], flen[3], lat)) {
      if (flen[4] == 1 && (f[4][0] == 'S' || f[4][0] == 's')) lat = -lat;
      fix_.lat_e6 = lat;
    }
    if (degMinToE6(f[5], flen[5], lon)) {
      if (flen[6] == 1 && (f[6][0] == 'W' || f[6][0] == 'w')) lon = -lon;
      fix_.lon_e6 = lon;
    }

    int hh = 0, mm = 0, ss = 0, dd = 0, mo = 0, yy = 0;
    if (parseTime(f[1], flen[1], hh, mm, ss) && parseDate(f[9], flen[9], dd, mo, yy)) {
      // Two-digit year with an 80 pivot: 80-99 are 19xx, 00-79 are 20xx.
      const int year = yy < 80 ? 2000 + yy : 1900 + yy;
      if (year >= 2000 && year <= 2099) {
        fix_.unix_time = static_cast<uint32_t>(daysFromCivil(year, mo, dd)) * 86400u +
                         static_cast<uint32_t>(hh) * 3600u + static_cast<uint32_t>(mm) * 60u +
                         static_cast<uint32_t>(ss);
      }
    }
  } else if (is_gga && nf >= 10) {
    // time, lat, N/S, lon, E/W, quality, numSV, HDOP, alt M, ...
    uint32_t u = 0;
    if (parseUint(f[7], flen[7], u) && u <= 255) fix_.sats = static_cast<uint8_t>(u);
    int32_t t = 0;
    if (parseTenths(f[8], flen[8], t) && t >= 0 && t <= 65535)
      fix_.hdop_x10 = static_cast<uint16_t>(t);
    if (parseTenths(f[9], flen[9], t)) fix_.alt_dm = t;
  }
}

}  // namespace cm::gps