#pragma once
// Channel helpers with no Arduino dependency, so they run in host unit tests (pio test -e native).
//
// MeshCore channel types (docs.meshcore.io):
//   Public   - the well-known key 8b3387e9c5cdea6ac9e5edbaa115cd72
//   #Hashtag - key = first 16 bytes of SHA-256("#name"); anyone who knows the name can read it
//   Private  - a random 16-byte key, shared explicitly
// Share link (understood by the MeshCore phone app):
//   meshcore://channel/add?name=<url-encoded>&secret=<32 hex>[&region_scope=<scope>]
#include <stddef.h>
#include <stdint.h>

namespace cm {

static const size_t CHANNEL_KEY_LEN = 16;
static const size_t CHANNEL_NAME_MAX = 31;   // MeshCore stores 32 bytes including the terminator
static const size_t SCOPE_MAX = 31;

enum class ChannelKind : uint8_t { Public, Hashtag, Private };

extern const uint8_t PUBLIC_CHANNEL_KEY[CHANNEL_KEY_LEN];

// Lower-case hex, 2*len chars plus a terminator.
void toHex(const uint8_t* in, size_t len, char* out);
// Accepts upper or lower case, ignores spaces and ':' / '-' separators. True only for exactly `len` bytes.
bool fromHex(const char* in, uint8_t* out, size_t len);

// Key of a #hashtag channel. `name` may be given with or without the leading '#'.
void hashtagKey(const char* name, uint8_t out[CHANNEL_KEY_LEN]);

// Which kind of channel a (name, key) pair is, for the security label shown in the UI.
ChannelKind classify(const char* name, const uint8_t key[CHANNEL_KEY_LEN]);
const char* kindLabel(ChannelKind k);   // "Public", "Hashtag", "Private"

// 1..31 printable characters, no control characters, not only spaces.
bool isValidChannelName(const char* name);

// Fills `out` from `rand_fill` (e.g. the ESP32 hardware RNG) and retries until the key is usable:
// not all zero and not the public key. Returns false if the RNG never produced a usable key.
typedef void (*RandomFill)(uint8_t* dest, size_t len);
bool generatePrivateKey(RandomFill rand_fill, uint8_t out[CHANNEL_KEY_LEN]);

// Percent-encoding for query values (RFC 3986 unreserved characters pass through).
// Returns the length written, or 0 if `out_size` is too small.
size_t urlEncode(const char* in, char* out, size_t out_size);
// Decodes %XX and '+' (as space). Returns false on malformed input or overflow.
bool urlDecode(const char* in, size_t in_len, char* out, size_t out_size);

struct ChannelShare {
  char name[CHANNEL_NAME_MAX + 1];
  uint8_t key[CHANNEL_KEY_LEN];
  char scope[SCOPE_MAX + 1];   // empty when the link has none
};

// Builds the share link. Returns the length written, or 0 on error (bad name, or `out` too small).
size_t buildShareLink(const char* name, const uint8_t key[CHANNEL_KEY_LEN], const char* scope,
                      char* out, size_t out_size);

// Parses meshcore://channel/add?... (and the older meshcore://?name=...&secret=... form).
// A 64-hex secret (older links) is accepted; its first 16 bytes are the channel key.
bool parseShareLink(const char* link, ChannelShare& out);

// True if `text` (e.g. a received DM) contains a channel share link; `start` receives its offset.
bool findShareLink(const char* text, size_t* start);

// True if `text` contains a channel secret: exactly 32 hex digits standing on their own,
// optionally split by single spaces, ':' or '-' ("0a1b2c..." or "0a1b 2c3d ..."). Fills `out`.
bool findSecretKey(const char* text, uint8_t out[CHANNEL_KEY_LEN]);

}  // namespace cm
