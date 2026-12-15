// UTF-8 decode/encode helpers plus emoji-cluster awareness for CardMesh
// messages: code point decoding, emoji detection and cluster-safe string
// cutting for the 240x135 screen. Pure C++ (no Arduino), tested natively.
// All functions take NUL-terminated strings; len parameters never exceed the
// bytes before the NUL.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace utf8 {

// Decode one code point at p and advance p past it. Returns 0 at the NUL
// (p unchanged). Invalid, truncated or overlong bytes: returns 0xFFFD and
// advances exactly one byte, so the caller re-examines the next byte.
// Handles the usual well-formed-UTF-8 restrictions: no overlongs, no
// surrogates (D800-DFFF), no code points above 10FFFF.
uint32_t next(const char*& p);

// Encode one code point into out (no NUL written), returns 1..4 bytes.
// Surrogates and code points above 10FFFF are written as U+FFFD (3 bytes).
size_t encode(uint32_t cp, char* out);

// True for code points that start an emoji: the big emoji blocks plus the
// misc symbols that render in colour (copyright, trademark, arrows...).
bool isEmojiBase(uint32_t cp);

// True for the code points that modify a preceding emoji: variation
// selectors, keycap, skin tone modifiers and tag characters.
bool isClusterTail(uint32_t cp);

// Skip the tails that belong to the emoji just decoded at base: variation
// selectors / skin tones / tags, then ZWJ (0x200D) sequences (ZWJ + code
// point + that code point's tails, repeated), and for a regional indicator
// base (0x1F1E6-0x1F1FF) one following regional indicator (flag pair).
// Tails are skipped after any base, not only emoji bases.
void skipClusterTail(const char*& p, uint32_t base);

// Byte length after deleting the LAST user-visible character of s[0..len):
// one whole emoji cluster (base + tails + ZWJ parts + flag pair) if the last
// cluster is an emoji sequence, else one code point. Scans forward from the
// start with next()/skipClusterTail. Note: a keycap like "1\uFE0F\u20E3" is
// digit + tail-cluster, so the tails are removed and the digit stays.
size_t prevBoundary(const char* s, size_t len);

// Largest length <= max_bytes that does not cut a code point or cluster.
size_t fitBytes(const char* s, size_t max_bytes);

// Number of user-visible characters (an emoji cluster counts as one).
size_t countChars(const char* s);

}  // namespace utf8
}  // namespace cm