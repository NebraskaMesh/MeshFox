#include "store.h"

#include <string.h>

namespace cm {
namespace model {

namespace {

bool convEqual(const ConvId& a, const ConvId& b) {
  if (a.kind != b.kind) return false;
  if (a.kind == ConvChannel) return a.idx == b.idx;
  return memcmp(a.prefix, b.prefix, sizeof(a.prefix)) == 0;
}

// Copies at most cap - 1 characters from src and NUL-terminates.
void copyStr(char* dst, size_t cap, const char* src) {
  if (!src) {
    dst[0] = 0;
    return;
  }
  size_t n = strlen(src);
  if (n >= cap) n = cap - 1;
  memcpy(dst, src, n);
  dst[n] = 0;
}

bool secretIsZero(const uint8_t secret[16]) {
  for (size_t i = 0; i < 16; i++) {
    if (secret[i] != 0) return false;
  }
  return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Contacts
// ---------------------------------------------------------------------------

bool Store::upsertContact(const proto::Contact& c) {
  for (size_t i = 0; i < kMaxContacts; i++) {
    if (contacts[i].used && memcmp(contacts[i].pub_key, c.pub_key, 32) == 0) {
      copyStr(contacts[i].name, sizeof(contacts[i].name), c.name);
      contacts[i].type = c.type;
      contacts[i].last_advert = c.last_advert_timestamp;
      contacts[i].lat = c.gps_lat;
      contacts[i].lon = c.gps_lon;
      contacts[i].out_path_len = c.out_path_len;
      contacts[i].flags = c.flags;
      change_counter++;
      return true;
    }
  }
  removeDiscovered(c.pub_key);  // it is a contact now
  for (size_t i = 0; i < kMaxContacts; i++) {
    if (!contacts[i].used) {
      contacts[i].used = true;
      memcpy(contacts[i].pub_key, c.pub_key, 32);
      copyStr(contacts[i].name, sizeof(contacts[i].name), c.name);
      contacts[i].type = c.type;
      contacts[i].last_advert = c.last_advert_timestamp;
      contacts[i].lat = c.gps_lat;
      contacts[i].lon = c.gps_lon;
      contacts[i].out_path_len = c.out_path_len;
      contacts[i].flags = c.flags;
      change_counter++;
      return true;
    }
  }
  return false;  // table full
}

int Store::findContactByPrefix(const uint8_t* prefix, size_t n) const {
  if (n > 32) return -1;
  for (size_t i = 0; i < kMaxContacts; i++) {
    if (contacts[i].used && memcmp(contacts[i].pub_key, prefix, n) == 0) return (int)i;
  }
  return -1;
}

size_t Store::contactCount() const {
  size_t n = 0;
  for (size_t i = 0; i < kMaxContacts; i++) {
    if (contacts[i].used) n++;
  }
  return n;
}

const Contact& Store::contact(size_t i) const { return contacts[i]; }

// ---------------------------------------------------------------------------
// Channels
// ---------------------------------------------------------------------------

void Store::upsertChannel(const proto::ChannelInfo& ci) {
  if (ci.idx >= kMaxChannels) return;
  ChannelSlot& s = channels[ci.idx];
  copyStr(s.name, sizeof(s.name), ci.name);
  memcpy(s.secret, ci.secret, 16);
  // MeshCore reports removed channels with an empty name and a zero secret.
  s.used = !(s.name[0] == 0 && secretIsZero(s.secret));
  s.kind = classify(s.name, s.secret);
  change_counter++;
}

void Store::removeChannel(uint8_t idx) {
  if (idx >= kMaxChannels) return;
  ChannelSlot& s = channels[idx];
  s.used = false;
  s.name[0] = 0;
  memset(s.secret, 0, sizeof(s.secret));
  // Drop the channel's unread entry; the messages themselves stay in the ring.
  ConvId conv = {};
  conv.kind = ConvChannel;
  conv.idx = idx;
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (unread[i].used && convEqual(unread[i].conv, conv)) {
      unread[i].used = false;
      break;
    }
  }
  change_counter++;
}

int Store::firstFreeChannel() const {
  for (size_t i = 0; i < kMaxChannels; i++) {
    if (!channels[i].used) return (int)i;
  }
  return -1;
}

const ChannelSlot& Store::channel(uint8_t idx) const { return channels[idx]; }

// ---------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------

int Store::newestSlot(size_t i) const {
  if (i >= msg_count) return -1;
  return (int)((msg_head + kMaxMessages - 1 - i) % kMaxMessages);
}

uint16_t Store::pushMessage(const ConvId& conv, const char* sender, const char* text,
                            uint32_t timestamp, bool has_snr, int8_t snr_q4, uint8_t path_len,
                            bool outgoing) {
  uint16_t id = next_id++;
  if (next_id == 0) next_id = 1;  // id 0 is reserved, never handed out
  Message& m = messages[msg_head];
  m.id = id;
  m.conv = conv;
  copyStr(m.sender, sizeof(m.sender), sender);
  copyStr(m.text, sizeof(m.text), text);
  m.timestamp = timestamp;
  m.snr_q4 = snr_q4;
  m.has_snr = has_snr;
  m.outgoing = outgoing;
  m.path_len = path_len;
  m.status = outgoing ? MsgStatus::Pending : MsgStatus::Delivered;
  m.expected_ack = 0;
  msg_head = (uint8_t)((msg_head + 1) % kMaxMessages);
  if (msg_count < kMaxMessages) msg_count++;
  change_counter++;
  history_counter++;
  if (!outgoing) incoming_counter++;
  return id;
}

uint16_t Store::addChannelMsg(const proto::ChannelMsg& m) {
  ConvId conv;
  conv.kind = ConvChannel;
  conv.idx = m.channel_idx;
  memset(conv.prefix, 0, sizeof(conv.prefix));
  // Channel text arrives as "SenderName: message"; split at the FIRST ": ".
  char sender_buf[kNameMax + 1];
  const char* sender = "?";
  const char* body = m.text;
  const char* sep = strstr(m.text, ": ");
  if (sep) {
    size_t nlen = (size_t)(sep - m.text);
    if (nlen > kNameMax) nlen = kNameMax;
    memcpy(sender_buf, m.text, nlen);
    sender_buf[nlen] = 0;
    if (sender_buf[0] != 0) sender = sender_buf;
    body = sep + 2;
  }
  uint16_t id = pushMessage(conv, sender, body, m.timestamp, m.has_snr, m.snr_q4, m.path_len, false);
  bumpUnread(conv);
  return id;
}

uint16_t Store::addContactMsg(const proto::ContactMsg& m) {
  ConvId conv;
  conv.kind = ConvDirect;
  conv.idx = 0;
  memcpy(conv.prefix, m.sender_prefix, sizeof(conv.prefix));
  char hex[13];
  int ci = findContactByPrefix(m.sender_prefix, 6);
  const char* sender;
  if (ci >= 0) {
    sender = contacts[ci].name;
  } else {
    toHex(m.sender_prefix, 6, hex);
    sender = hex;
  }
  uint16_t id = pushMessage(conv, sender, m.text, m.timestamp, m.has_snr, m.snr_q4, m.path_len, false);
  bumpUnread(conv);
  return id;
}

uint16_t Store::addOutgoing(ConvId conv, const char* sender, const char* text, uint32_t timestamp) {
  return pushMessage(conv, sender, text, timestamp, false, 0, 0, true);
}

Message* Store::findById(uint16_t id) {
  for (size_t i = 0; i < msg_count; i++) {
    Message& m = messages[(size_t)newestSlot(i)];
    if (m.id == id) return &m;
  }
  return nullptr;  // overwritten in the ring (or never existed)
}

void Store::markSent(uint16_t id, const proto::Sent& s) {
  Message* m = findById(id);
  if (!m) return;
  m->status = MsgStatus::Sent;
  m->expected_ack = s.expected_ack;
  change_counter++;
  history_counter++;
}

void Store::markDelivered(uint32_t ack_code) {
  if (ack_code == 0) return;  // 0 means "no ack", never a delivery
  for (size_t i = 0; i < msg_count; i++) {
    Message& m = messages[(size_t)newestSlot(i)];
    if (m.outgoing && m.status == MsgStatus::Sent && m.expected_ack == ack_code) {
      m.status = MsgStatus::Delivered;
      change_counter++;
      history_counter++;
      return;
    }
  }
}

void Store::markFailed(uint16_t id) {
  Message* m = findById(id);
  if (!m) return;
  m->status = MsgStatus::Failed;
  change_counter++;
  history_counter++;
}

// ---------------------------------------------------------------------------
// Unread
// ---------------------------------------------------------------------------

void Store::bumpUnread(const ConvId& conv) {
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (unread[i].used && convEqual(unread[i].conv, conv)) {
      if (unread[i].count < 0xFFFF) unread[i].count++;
      return;
    }
  }
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (!unread[i].used) {
      unread[i].used = true;
      unread[i].conv = conv;
      unread[i].count = 1;
      return;
    }
  }
  // Table full: reuse a slot that was read (count == 0).
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (unread[i].count == 0) {
      unread[i].conv = conv;
      unread[i].count = 1;
      return;
    }
  }
}

void Store::markRead(ConvId conv) {
  bool changed = false;
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (unread[i].used && convEqual(unread[i].conv, conv)) {
      unread[i].count = 0;
      changed = true;
      break;
    }
  }
  if (changed) {
    change_counter++;
    history_counter++;
  }
}

uint32_t Store::totalUnread() const {
  uint32_t total = 0;
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (unread[i].used) total += unread[i].count;
  }
  return total;
}

uint32_t Store::unreadFor(ConvId conv) const {
  for (size_t i = 0; i < kMaxUnreadConvs; i++) {
    if (unread[i].used && convEqual(unread[i].conv, conv)) return unread[i].count;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Iteration
// ---------------------------------------------------------------------------

size_t Store::messagesFor(ConvId conv, const Message** out, size_t max) const {
  size_t filled = 0;
  for (size_t i = 0; i < msg_count && filled < max; i++) {
    const Message& m = messages[(size_t)newestSlot(i)];
    if (convEqual(m.conv, conv)) out[filled++] = &m;
  }
  return filled;
}

size_t Store::messagesAll(const Message** out, size_t max) const {
  size_t filled = 0;
  for (size_t i = 0; i < msg_count && filled < max; i++) {
    out[filled++] = &messages[(size_t)newestSlot(i)];
  }
  return filled;
}

const Contact* Store::contactByPrefix(const uint8_t prefix6[6]) const {
  int i = findContactByPrefix(prefix6, 6);
  return i < 0 ? nullptr : &contacts[i];
}

bool Store::removeContact(const uint8_t pub32[32]) {
  int i = findContactByPrefix(pub32, 32);
  if (i < 0) return false;
  ConvId conv = {};
  conv.kind = ConvDirect;
  memcpy(conv.prefix, pub32, 6);
  markRead(conv);
  contacts[i] = Contact{};
  contacts_full = false;
  change_counter++;
  return true;
}

void Store::setPathUnknown(const uint8_t pub32[32]) {
  int i = findContactByPrefix(pub32, 32);
  if (i < 0) return;
  contacts[i].out_path_len = 0xFF;
  change_counter++;
}

// ---------------------------------------------------------------------------
// Message history on flash
// ---------------------------------------------------------------------------

namespace {
struct HistoryHeader {
  char magic[4];          // "MFH1"
  uint16_t msg_size;      // sizeof(Message): a layout change makes old files invalid
  uint16_t max_messages;
  uint16_t unread_size;
  uint16_t max_unread;
  uint16_t msg_count;
  uint16_t msg_head;
  uint16_t next_id;
  uint16_t reserved;
};
}  // namespace

bool Store::saveHistory(bool (*write)(void* ctx, const void* data, size_t len), void* ctx) const {
  HistoryHeader h = {};
  memcpy(h.magic, "MFH1", 4);
  h.msg_size = (uint16_t)sizeof(Message);
  h.max_messages = (uint16_t)kMaxMessages;
  h.unread_size = (uint16_t)sizeof(UnreadEntry);
  h.max_unread = (uint16_t)kMaxUnreadConvs;
  h.msg_count = (uint16_t)msg_count;
  h.msg_head = msg_head;
  h.next_id = next_id;
  return write(ctx, &h, sizeof(h)) && write(ctx, messages, sizeof(messages)) &&
         write(ctx, unread, sizeof(unread));
}

bool Store::loadHistory(bool (*read)(void* ctx, void* data, size_t len), void* ctx) {
  HistoryHeader h = {};
  if (!read(ctx, &h, sizeof(h))) return false;
  if (memcmp(h.magic, "MFH1", 4) != 0 || h.msg_size != sizeof(Message) || h.max_messages != kMaxMessages ||
      h.unread_size != sizeof(UnreadEntry) || h.max_unread != kMaxUnreadConvs || h.msg_count > kMaxMessages ||
      h.msg_head >= kMaxMessages || h.next_id == 0)
    return false;
  // Read straight into the ring (no 27 KB scratch copy); a short read leaves
  // an empty history rather than half a file.
  if (!read(ctx, messages, sizeof(messages)) || !read(ctx, unread, sizeof(unread))) {
    memset(messages, 0, sizeof(messages));
    memset(unread, 0, sizeof(unread));
    msg_count = 0;
    msg_head = 0;
    change_counter++;
    return false;
  }
  msg_count = h.msg_count;
  msg_head = (uint8_t)h.msg_head;
  next_id = h.next_id;
  // A send that was in flight at power-off never got its answer.
  for (size_t i = 0; i < kMaxMessages; i++) {
    messages[i].text[kTextMax] = 0;
    messages[i].sender[kNameMax] = 0;
    if (messages[i].outgoing && messages[i].status == MsgStatus::Pending) messages[i].status = MsgStatus::Failed;
  }
  change_counter++;
  return true;
}

void Store::setContactFlags(const uint8_t pub32[32], uint8_t flags) {
  int i = findContactByPrefix(pub32, 32);
  if (i < 0) return;
  contacts[i].flags = flags;
  change_counter++;
}

void Store::addDiscovered(const proto::Contact& c) {
  if (findContactByPrefix(c.pub_key, 32) >= 0) return;
  int slot = -1;
  for (size_t i = 0; i < kMaxDiscovered; i++) {
    if (discovered_[i].used && memcmp(discovered_[i].pub_key, c.pub_key, 32) == 0) {
      slot = (int)i;
      break;
    }
  }
  if (slot < 0) {
    for (size_t i = 0; i < kMaxDiscovered; i++) {
      if (!discovered_[i].used) {
        slot = (int)i;
        break;
      }
    }
  }
  if (slot < 0) {  // full: replace the least recently heard
    slot = 0;
    for (size_t i = 1; i < kMaxDiscovered; i++)
      if (discovered_[i].heard_seq < discovered_[slot].heard_seq) slot = (int)i;
  }
  Discovered& d = discovered_[slot];
  d.used = true;
  memcpy(d.pub_key, c.pub_key, 32);
  copyStr(d.name, sizeof(d.name), c.name);
  d.type = c.type;
  d.lat = c.gps_lat;
  d.lon = c.gps_lon;
  d.path_len = c.out_path_len;
  d.heard_seq = ++discovered_seq_;
  change_counter++;
}

bool Store::removeDiscovered(const uint8_t pub32[32]) {
  for (size_t i = 0; i < kMaxDiscovered; i++) {
    if (discovered_[i].used && memcmp(discovered_[i].pub_key, pub32, 32) == 0) {
      discovered_[i] = Discovered{};
      change_counter++;
      return true;
    }
  }
  return false;
}

size_t Store::discoveredCount() const {
  size_t n = 0;
  for (size_t i = 0; i < kMaxDiscovered; i++)
    if (discovered_[i].used) n++;
  return n;
}

const Discovered& Store::discovered(size_t i) const {
  // Selection by rank: kMaxDiscovered is small, so an O(n^2) walk is fine.
  static const Discovered kNone = {};
  uint32_t below = 0xFFFFFFFFu;
  const Discovered* pick = &kNone;
  for (size_t r = 0; r <= i; r++) {
    pick = &kNone;
    for (size_t k = 0; k < kMaxDiscovered; k++) {
      const Discovered& d = discovered_[k];
      if (d.used && d.heard_seq < below && (pick == &kNone || d.heard_seq > pick->heard_seq)) pick = &d;
    }
    if (pick == &kNone) return kNone;
    below = pick->heard_seq;
  }
  return *pick;
}

}  // namespace model
}  // namespace cm
