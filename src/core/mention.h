// @mentions in message text, the way the MeshCore phone app writes them:
// "@[Name]" (any text inside the brackets), or plain "@Name" followed by a
// non-name character. Case-insensitive (ASCII). Pure C++, tested natively.
#pragma once
#include <stddef.h>

namespace cm {
namespace mention {

// True when text mentions name ("@[name]" or "@name" + boundary).
bool mentions(const char* text, const char* name);

// Writes "@[name] " into out (cap bytes incl. NUL); returns its length, or 0
// when it does not fit.
size_t format(const char* name, char* out, size_t cap);

}  // namespace mention
}  // namespace cm
