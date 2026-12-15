// The MeshFox logo bitmap (see tools/gen_logo.py).
#pragma once
#include <stdint.h>

namespace cm {
namespace logo {

constexpr int kSize = 72;
extern const uint16_t kPixels[kSize * kSize];  // RGB565, 0 = transparent

}  // namespace logo
}  // namespace cm
