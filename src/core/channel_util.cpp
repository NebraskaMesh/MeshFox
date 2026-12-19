#include "channel_util.h"
#include "sha256.h"
#include <string.h>

namespace cm {

const uint8_t PUBLIC_CHANNEL_KEY[CHANNEL_KEY_LEN] = {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a,
                                                     0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};

static const char HEX_DIGITS[] = "0123456789abcdef";
static const char LINK_PREFIX[] = "meshcore://";

void toHex(const uint8_t* in, size_t len, char* out) {
  for (size_t i = 0; i < len; i++) {
    out[i * 2] = HEX_DIGITS[in[i] >> 4];
    out[i * 2 + 1] = HEX_DIGITS[in[i] & 0x0f];
  }
  out[len * 2] = 0;
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool fromHex(const char* in, uint8_t* out, size_t len) {
  size_t n = 0;
  int hi = -1;
  for (const char* p = in; *p; p++) {
    if (*p == ' ' || *p == ':' || *p == '-') continue;
    int v = hexVal(*p);
    if (v < 0) return false;
    if (hi < 0) {
      hi = v;
    } else {
      if (n >= len) return false;
      out[n++] = (uint8_t)(hi << 4 | v);
      hi = -1;
    }
  }
  return hi < 0 && n == len;
}

void hashtagKey(const char* name, uint8_t out[CHANNEL_KEY_LEN]) {
  Sha256 h;
  if (name[0] != '#') {
    const uint8_t hash = '#';
    h.update(&hash, 1);
  }
  h.update((const uint8_t*)name, strlen(name));
  uint8_t digest[32];
  h.finish(digest);
  memcpy(out, digest, CHANNEL_KEY_LEN);
}

ChannelKind classify(const char* name, const uint8_t key[CHANNEL_KEY_LEN]) {
  if (memcmp(key, PUBLIC_CHANNEL_KEY, CHANNEL_KEY_LEN) == 0) return ChannelKind::Public;
  if (name && name[0] == '#') {
    uint8_t k[CHANNEL_KEY_LEN];
    hashtagKey(name, k);
    if (memcmp(k, key, CHANNEL_KEY_LEN) == 0) return ChannelKind::Hashtag;
  }
  return ChannelKind::Private;
}

const char* kindLabel(ChannelKind k) {
  switch (k) {
    case ChannelKind::Public:  return "Public";
    case ChannelKind::Hashtag: return "Hashtag";
    default:                   return "Private";
  }
}

bool isValidChannelName(const char* name) {
  if (!name) return false;
  size_t len = strlen(name);
  if (len == 0 || len > CHANNEL_NAME_MAX) return false;
  bool non_space = false;
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)name[i];
    if (c < 0x20 || c == 0x7f) return false;
    if (c != ' ') non_space = true;
  }
  return non_space;
}

bool generatePrivateKey(RandomFill rand_fill, uint8_t out[CHANNEL_KEY_LEN]) {
  static const uint8_t zero[CHANNEL_KEY_LEN] = {0};
  for (int attempt = 0; attempt < 8; attempt++) {
    rand_fill(out, CHANNEL_KEY_LEN);
    if (memcmp(out, zero, CHANNEL_KEY_LEN) != 0 && memcmp(out, PUBLIC_CHANNEL_KEY, CHANNEL_KEY_LEN) != 0)
      return true;
  }
  memset(out, 0, CHANNEL_KEY_LEN);
  return false;
}

static bool isUnreserved(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
         c == '.' || c == '~';
}

size_t urlEncode(const char* in, char* out, size_t out_size) {
  size_t n = 0;
  for (const unsigned char* p = (const unsigned char*)in; *p; p++) {
    if (isUnreserved(*p)) {
      if (n + 1 >= out_size) return 0;
      out[n++] = (char)*p;
    } else {
      if (n + 3 >= out_size) return 0;
      out[n++] = '%';
      out[n++] = "0123456789ABCDEF"[*p >> 4];
      out[n++] = "0123456789ABCDEF"[*p & 0x0f];
    }
  }
  if (n >= out_size) return 0;
  out[n] = 0;
  return n;
}

bool urlDecode(const char* in, size_t in_len, char* out, size_t out_size) {
  size_t n = 0;
  for (size_t i = 0; i < in_len; i++) {
    char c = in[i];
    if (c == '%') {
      if (i + 2 >= in_len) return false;
      int hi = hexVal(in[i + 1]), lo = hexVal(in[i + 2]);
      if (hi < 0 || lo < 0) return false;
      c = (char)(hi << 4 | lo);
      i += 2;
    } else if (c == '+') {
      c = ' ';
    }
    if (n + 1 >= out_size) return false;
    out[n++] = c;
  }
  out[n] = 0;
  return true;
}

size_t buildShareLink(const char* name, const uint8_t key[CHANNEL_KEY_LEN], const char* scope, char* out,
                      size_t out_size) {
  if (!isValidChannelName(name)) return 0;
  char enc_name[CHANNEL_NAME_MAX * 3 + 1];
  if (urlEncode(name, enc_name, sizeof(enc_name)) == 0) return 0;
  char hex[CHANNEL_KEY_LEN * 2 + 1];
  toHex(key, CHANNEL_KEY_LEN, hex);

  size_t need = strlen(LINK_PREFIX) + strlen("channel/add?name=") + strlen(enc_name) + strlen("&secret=") +
                strlen(hex) + 1;
  char enc_scope[SCOPE_MAX * 3 + 1] = "";
  bool has_scope = scope && scope[0];
  if (has_scope) {
    if (strlen(scope) > SCOPE_MAX || urlEncode(scope, enc_scope, sizeof(enc_scope)) == 0) return 0;
    need += strlen("&region_scope=") + strlen(enc_scope);
  }
  if (need > out_size) return 0;

  out[0] = 0;
  strcat(out, LINK_PREFIX);
  strcat(out, "channel/add?name=");
  strcat(out, enc_name);
  strcat(out, "&secret=");
  strcat(out, hex);
  if (has_scope) {
    strcat(out, "&region_scope=");
    strcat(out, enc_scope);
  }
  return strlen(out);
}

static bool isWordChar(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool findSecretKey(const char* text, uint8_t out[CHANNEL_KEY_LEN]) {
  if (!text) return false;
  const size_t n = strlen(text);
  for (size_t i = 0; i < n; i++) {
    if (hexVal(text[i]) < 0 || (i > 0 && isWordChar(text[i - 1]))) continue;  // must start a word
    char digits[CHANNEL_KEY_LEN * 2 + 1];
    size_t d = 0, j = i;
    bool too_long = false;
    while (j < n) {
      const char c = text[j];
      if (hexVal(c) >= 0) {
        if (d == CHANNEL_KEY_LEN * 2) {
          too_long = true;
          break;
        }
        digits[d++] = c;
        j++;
      } else if ((c == ' ' || c == ':' || c == '-') && d < CHANNEL_KEY_LEN * 2 && j + 1 < n &&
                 hexVal(text[j + 1]) >= 0) {
        j++;  // a separator between groups of digits
      } else {
        break;
      }
    }
    if (!too_long && d == CHANNEL_KEY_LEN * 2 && (j >= n || !isWordChar(text[j]))) {
      digits[d] = 0;
      return fromHex(digits, out, CHANNEL_KEY_LEN);
    }
    while (i + 1 < n && isWordChar(text[i + 1])) i++;  // skip the rest of this word
  }
  return false;
}

bool parseShareLink(const char* link, ChannelShare& out) {
  memset(&out, 0, sizeof(out));
  size_t plen = strlen(LINK_PREFIX);
  if (strncmp(link, LINK_PREFIX, plen) != 0) return false;
  const char* q = strchr(link + plen, '?');
  if (!q) return false;
  // the path must be empty (older form) or "channel/add"
  size_t path_len = (size_t)(q - (link + plen));
  if (!(path_len == 0 || (path_len == 11 && strncmp(link + plen, "channel/add", 11) == 0))) return false;

  bool have_name = false, have_key = false;
  const char* p = q + 1;
  while (*p) {
    const char* amp = p;
    while (*amp && *amp != '&' && *amp != ' ' && *amp != '\n' && *amp != '\r') amp++;
    const char* eq = (const char*)memchr(p, '=', (size_t)(amp - p));
    if (eq) {
      size_t klen = (size_t)(eq - p);
      const char* val = eq + 1;
      size_t vlen = (size_t)(amp - val);
      if (klen == 4 && strncmp(p, "name", 4) == 0) {
        if (!urlDecode(val, vlen, out.name, sizeof(out.name))) return false;
        have_name = true;
      } else if (klen == 6 && strncmp(p, "secret", 6) == 0) {
        char hex[65];
        if (vlen != 32 && vlen != 64) return false;
        memcpy(hex, val, vlen);
        hex[vlen] = 0;
        if (vlen == 32) {
          if (!fromHex(hex, out.key, CHANNEL_KEY_LEN)) return false;
        } else {
          // Older links carry 32 bytes (64 hex). MeshCore channels use only the
          // first 16 bytes of a secret, so keep those.
          uint8_t full[32];
          if (!fromHex(hex, full, 32)) return false;
          memcpy(out.key, full, CHANNEL_KEY_LEN);
        }
        have_key = true;
      } else if (klen == 12 && strncmp(p, "region_scope", 12) == 0) {
        if (!urlDecode(val, vlen, out.scope, sizeof(out.scope))) return false;
      }
    }
    if (*amp != '&') break;   // end of string, or whitespace ends the link
    p = amp + 1;
  }
  return have_name && have_key && isValidChannelName(out.name);
}

bool findShareLink(const char* text, size_t* start) {
  const char* hit = strstr(text, LINK_PREFIX);
  while (hit) {
    ChannelShare tmp;
    if (parseShareLink(hit, tmp)) {
      if (start) *start = (size_t)(hit - text);
      return true;
    }
    hit = strstr(hit + 1, LINK_PREFIX);
  }
  return false;
}

}  // namespace cm
