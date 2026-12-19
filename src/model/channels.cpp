// Implementation of the high-level channel operations. See channels.h.
#include <string.h>

#include "model/channels.h"

namespace cm {
namespace model {

namespace {

// True when `a` and `b` name the same channel, ignoring a leading '#'.
bool sameName(const char* a, const char* b) {
  if (a[0] == '#') a++;
  if (b[0] == '#') b++;
  return strcmp(a, b) == 0;
}

bool nameTaken(const Store& store, const char* name) {
  for (uint8_t i = 0; i < kMaxChannels; i++) {
    if (store.channel(i).used && sameName(store.channel(i).name, name)) return true;
  }
  return false;
}

// Queues the SET_CHANNEL command for a free slot. Returns the slot index,
// or -1 when no slot is free or the client refused the op.
bool keyTaken(const Store& store, const uint8_t key[CHANNEL_KEY_LEN]) {
  for (uint8_t i = 0; i < kMaxChannels; i++) {
    if (store.channel(i).used && memcmp(store.channel(i).secret, key, CHANNEL_KEY_LEN) == 0) return true;
  }
  return false;
}

int queueNewChannel(Store& store, proto::CompanionClient& client, const char* name,
                    const uint8_t key[CHANNEL_KEY_LEN]) {
  const int idx = store.firstFreeChannel();
  if (idx < 0) return kAddFull;
  if (!client.setChannel((uint8_t)idx, name, key)) return kAddBusy;
  return idx;
}

}  // namespace

int addPrivateChannel(Store& store, proto::CompanionClient& client, const char* name,
                      RandomFill rng) {
  if (!isValidChannelName(name)) return kAddBad;
  if (nameTaken(store, name)) return kAddDuplicate;
  uint8_t key[CHANNEL_KEY_LEN];
  if (!generatePrivateKey(rng, key)) return kAddBusy;
  return queueNewChannel(store, client, name, key);
}

int joinHashtag(Store& store, proto::CompanionClient& client, const char* name) {
  if (!name) return kAddBad;
  // The stored name keeps the '#'; the base must still fit after prepending.
  const char* base = (name[0] == '#') ? name + 1 : name;
  if (!isValidChannelName(base) || strlen(base) > CHANNEL_NAME_MAX - 1) return kAddBad;
  if (nameTaken(store, base)) return kAddDuplicate;
  char full[CHANNEL_NAME_MAX + 1];
  full[0] = '#';
  memcpy(&full[1], base, strlen(base) + 1);
  uint8_t key[CHANNEL_KEY_LEN];
  hashtagKey(base, key);
  if (keyTaken(store, key)) return kAddDuplicate;  // same channel under another name
  return queueNewChannel(store, client, full, key);
}

int joinWithKey(Store& store, proto::CompanionClient& client, const char* name,
                const uint8_t key[CHANNEL_KEY_LEN]) {
  if (!name || !key || !isValidChannelName(name)) return kAddBad;
  if (keyTaken(store, key)) return kAddDuplicate;
  return queueNewChannel(store, client, name, key);
}

int joinFromLink(Store& store, proto::CompanionClient& client, const char* text) {
  if (!text) return kAddBad;
  size_t start = 0;
  if (!findShareLink(text, &start)) return kAddBad;
  ChannelShare share;
  if (!parseShareLink(text + start, share)) return kAddBad;
  // Only the key decides whether it is the same channel: another channel may
  // share its name (a private "test" next to "#test"), as in the phone app.
  if (keyTaken(store, share.key)) return kAddDuplicate;
  return queueNewChannel(store, client, share.name, share.key);
}

size_t shareLink(const Store& store, uint8_t idx, char* out, size_t cap) {
  if (idx >= kMaxChannels) return 0;
  const ChannelSlot& s = store.channel(idx);
  if (!s.used) return 0;
  return buildShareLink(s.name, s.secret, "", out, cap);
}

}  // namespace model
}  // namespace cm
