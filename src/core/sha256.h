#pragma once
// Small, dependency-free SHA-256 (FIPS 180-4) so src/core builds and tests on the host without Arduino.
#include <stddef.h>
#include <stdint.h>

namespace cm {

class Sha256 {
public:
  Sha256() { reset(); }
  void reset();
  void update(const uint8_t* data, size_t len);
  void finish(uint8_t out[32]);

  static void hash(const uint8_t* data, size_t len, uint8_t out[32]) {
    Sha256 h;
    h.update(data, len);
    h.finish(out);
  }

private:
  void block(const uint8_t* p);
  uint32_t _h[8];
  uint8_t _buf[64];
  uint64_t _total;
  size_t _used;
};

}  // namespace cm
