#include "gps/cas.h"

namespace cm::gps {

uint8_t sentenceChecksum(const char* body) {
  uint8_t sum = 0;
  for (const char* s = body; *s; s++) sum ^= static_cast<uint8_t>(*s);
  return sum;
}

bool buildSentence(const char* body, char* out, size_t cap) {
  size_t n = 0;
  while (body[n]) n++;
  // '$' + body + '*' + two hex digits + NUL.
  if (n + 5 > cap) return false;
  out[0] = '$';
  for (size_t i = 0; i < n; i++) out[1 + i] = body[i];
  out[1 + n] = '*';
  uint8_t sum = sentenceChecksum(body);
  static const char kHex[] = "0123456789ABCDEF";
  out[2 + n] = kHex[sum >> 4];
  out[3 + n] = kHex[sum & 15];
  out[4 + n] = '\0';
  return true;
}

}  // namespace cm::gps