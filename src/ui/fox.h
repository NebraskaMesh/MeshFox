// MeshFox sprites (see tools/gen_fox.py). One 80x80 picture per expression.
#pragma once
#include <stdint.h>

namespace cm {
namespace fox {

constexpr int kSize = 80;
enum Sprite { Idle, Blink, Happy, Bored, Sad, Sleep, Excited, kCount };
extern const uint16_t* const kSprites[kCount];  // RGB565, 0 = transparent

}  // namespace fox
}  // namespace cm
