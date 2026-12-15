// Contact share links, the format the MeshCore app reads from QR codes:
//   meshcore://contact/add?name=Example+Contact&public_key=<64 hex>&type=1
// (docs.meshcore.io/qr_codes). Pure C++, tested natively.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace contact_link {

struct Link {
  char name[33];
  uint8_t pub[32];
  uint8_t type;  // 1 companion, 2 repeater, 3 room server, 4 sensor
};

// Parses a link. Params may come in any order; name is URL-decoded ('+' is
// a space); public_key must be 64 hex digits; type is optional (default 1,
// must be 1..4). Unknown params are ignored. False on anything else.
bool parse(const char* url, Link& out);

// Builds a link (name URL-encoded, key in lowercase hex). Returns its length,
// or 0 when it does not fit in cap (including the NUL).
size_t format(const char* name, const uint8_t pub32[32], uint8_t type, char* out, size_t cap);

}  // namespace contact_link
}  // namespace cm
