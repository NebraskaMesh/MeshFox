// Unity tests for the data model (src/model/store.cpp).
// Placeholders only: Alice, Bob, N0CALL. No real callsigns or locations.
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "model/store.h"
#include "model/passwords.h"

using namespace cm;
using namespace cm::model;

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static void copyStr(char* dst, size_t cap, const char* src) {
  size_t n = strlen(src);
  if (n >= cap) n = cap - 1;
  memcpy(dst, src, n);
  dst[n] = 0;
}

static proto::Contact makeContact(const char* name, uint8_t p0, uint8_t p1, uint32_t last_advert) {
  proto::Contact c;
  memset(&c, 0, sizeof(c));
  c.pub_key[0] = p0;
  c.pub_key[1] = p1;
  copyStr(c.name, sizeof(c.name), name);
  c.last_advert_timestamp = last_advert;
  c.gps_lat = 1000;
  c.gps_lon = 2000;
  c.out_path_len = 2;
  return c;
}

static proto::ChannelMsg makeChannelMsg(uint8_t idx, const char* text, uint32_t ts) {
  proto::ChannelMsg m;
  memset(&m, 0, sizeof(m));
  m.channel_idx = idx;
  m.timestamp = ts;
  copyStr(m.text, sizeof(m.text), text);
  return m;
}

static proto::ContactMsg makeContactMsg(const uint8_t prefix[6], const char* text, uint32_t ts) {
  proto::ContactMsg m;
  memset(&m, 0, sizeof(m));
  memcpy(m.sender_prefix, prefix, 6);
  m.timestamp = ts;
  copyStr(m.text, sizeof(m.text), text);
  return m;
}

static ConvId chanConv(uint8_t idx) {
  ConvId c;
  memset(&c, 0, sizeof(c));
  c.kind = ConvChannel;
  c.idx = idx;
  return c;
}

static ConvId directConv(const uint8_t prefix[6]) {
  ConvId c;
  memset(&c, 0, sizeof(c));
  c.kind = ConvDirect;
  memcpy(c.prefix, prefix, 6);
  return c;
}

// ---------------------------------------------------------------------------
// Contacts
// ---------------------------------------------------------------------------

void test_contact_upsert_updates_in_place(void) {
  Store store;
  proto::Contact alice = makeContact("Alice", 0xA1, 0xB2, 100);
  TEST_ASSERT_TRUE(store.upsertContact(alice));
  TEST_ASSERT_EQUAL_UINT(1, store.contactCount());

  // Same pubkey again: updates the existing slot, does not add a second one.
  copyStr(alice.name, sizeof(alice.name), "Alice2");
  alice.last_advert_timestamp = 200;
  TEST_ASSERT_TRUE(store.upsertContact(alice));
  TEST_ASSERT_EQUAL_UINT(1, store.contactCount());

  const Contact& c = store.contact(0);
  TEST_ASSERT_EQUAL_STRING("Alice2", c.name);
  TEST_ASSERT_EQUAL_UINT(200, c.last_advert);
  TEST_ASSERT_EQUAL_INT(1000, c.lat);
  TEST_ASSERT_EQUAL_INT(2000, c.lon);
  TEST_ASSERT_EQUAL_UINT(2, c.out_path_len);
}

void test_contact_prefix_lookup(void) {
  Store store;
  proto::Contact alice = makeContact("Alice", 0xA1, 0xB2, 100);
  proto::Contact bob = makeContact("Bob", 0xC3, 0xD4, 100);
  TEST_ASSERT_TRUE(store.upsertContact(alice));
  TEST_ASSERT_TRUE(store.upsertContact(bob));

  uint8_t pfx[6] = {0xA1, 0xB2, 0, 0, 0, 0};
  TEST_ASSERT_EQUAL_INT(0, store.findContactByPrefix(pfx, 6));
  // A 2-byte prefix of the same key matches the same contact.
  TEST_ASSERT_EQUAL_INT(0, store.findContactByPrefix(pfx, 2));
  uint8_t unknown[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  TEST_ASSERT_EQUAL_INT(-1, store.findContactByPrefix(unknown, 6));
}

// ---------------------------------------------------------------------------
// Channels
// ---------------------------------------------------------------------------

void test_channel_kind_classify(void) {
  Store store;
  // Well-known public key 8b3387e9c5cdea6ac9e5edbaa115cd72.
  static const uint8_t pub_key[16] = {0x8b, 0x33, 0x87, 0xe9, 0xc5, 0xcd, 0xea, 0x6a,
                                      0xc9, 0xe5, 0xed, 0xba, 0xa1, 0x15, 0xcd, 0x72};
  proto::ChannelInfo ci;
  memset(&ci, 0, sizeof(ci));
  ci.idx = 0;
  copyStr(ci.name, sizeof(ci.name), "main");
  memcpy(ci.secret, pub_key, 16);
  store.upsertChannel(ci);
  TEST_ASSERT_EQUAL_INT((int)ChannelKind::Public, (int)store.channel(0).kind);

  // A #hashtag channel: key = first 16 bytes of SHA-256("#name").
  proto::ChannelInfo ht;
  memset(&ht, 0, sizeof(ht));
  ht.idx = 1;
  copyStr(ht.name, sizeof(ht.name), "#meshcore");
  cm::hashtagKey("#meshcore", ht.secret);
  store.upsertChannel(ht);
  TEST_ASSERT_EQUAL_INT((int)ChannelKind::Hashtag, (int)store.channel(1).kind);

  // A random key is Private.
  proto::ChannelInfo priv;
  memset(&priv, 0, sizeof(priv));
  priv.idx = 2;
  copyStr(priv.name, sizeof(priv.name), "secret-club");
  for (size_t i = 0; i < 16; i++) priv.secret[i] = (uint8_t)(0x10 + i);
  store.upsertChannel(priv);
  TEST_ASSERT_EQUAL_INT((int)ChannelKind::Private, (int)store.channel(2).kind);
}

void test_channel_unused_slot_rule(void) {
  Store store;
  TEST_ASSERT_EQUAL_INT(0, store.firstFreeChannel());

  proto::ChannelInfo ci;
  memset(&ci, 0, sizeof(ci));
  ci.idx = 0;
  copyStr(ci.name, sizeof(ci.name), "main");
  ci.secret[0] = 0x8b;
  store.upsertChannel(ci);
  TEST_ASSERT_EQUAL_INT(1, store.firstFreeChannel());

  // MeshCore removes a channel by sending an empty name and an all-zero secret:
  // the slot counts as unused again.
  proto::ChannelInfo gone;
  memset(&gone, 0, sizeof(gone));
  gone.idx = 0;
  store.upsertChannel(gone);
  TEST_ASSERT_EQUAL_INT(0, store.firstFreeChannel());
  TEST_ASSERT_FALSE(store.channel(0).used);
}

// ---------------------------------------------------------------------------
// Messages: incoming
// ---------------------------------------------------------------------------

void test_channel_text_split(void) {
  Store store;
  proto::ChannelMsg m = makeChannelMsg(3, "Alice: hi: there", 500);
  store.addChannelMsg(m);

  const Message* msgs[4];
  TEST_ASSERT_EQUAL_UINT(1, store.messagesFor(chanConv(3), msgs, 4));
  TEST_ASSERT_EQUAL_STRING("Alice", msgs[0]->sender);
  TEST_ASSERT_EQUAL_STRING("hi: there", msgs[0]->text);  // only the FIRST ": " splits
  TEST_ASSERT_EQUAL_UINT(500, msgs[0]->timestamp);
  TEST_ASSERT_FALSE(msgs[0]->outgoing);

  // No separator: sender is "?" and the whole text is the body.
  proto::ChannelMsg m2 = makeChannelMsg(3, "no separator here", 501);
  store.addChannelMsg(m2);
  TEST_ASSERT_EQUAL_UINT(2, store.messagesFor(chanConv(3), msgs, 4));
  TEST_ASSERT_EQUAL_STRING("?", msgs[0]->sender);
  TEST_ASSERT_EQUAL_STRING("no separator here", msgs[0]->text);
}

void test_direct_msg_sender_name_vs_hex(void) {
  Store store;
  proto::Contact alice = makeContact("Alice", 0xA1, 0xB2, 100);
  TEST_ASSERT_TRUE(store.upsertContact(alice));

  // Known contact: sender is the contact name.
  uint8_t pfx[6] = {0xA1, 0xB2, 0x00, 0x00, 0x00, 0x00};
  proto::ContactMsg m = makeContactMsg(pfx, "hello", 600);
  store.addContactMsg(m);
  const Message* msgs[4];
  TEST_ASSERT_EQUAL_UINT(1, store.messagesFor(directConv(pfx), msgs, 4));
  TEST_ASSERT_EQUAL_STRING("Alice", msgs[0]->sender);
  TEST_ASSERT_EQUAL_STRING("hello", msgs[0]->text);

  // Unknown sender: 12 lowercase hex chars of the prefix.
  uint8_t unknown[6] = {0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x23};
  proto::ContactMsg m2 = makeContactMsg(unknown, "who is this", 601);
  store.addContactMsg(m2);
  TEST_ASSERT_EQUAL_UINT(1, store.messagesFor(directConv(unknown), msgs, 4));
  TEST_ASSERT_EQUAL_STRING("deadbeef0123", msgs[0]->sender);
}

// ---------------------------------------------------------------------------
// Messages: ring, send, status
// ---------------------------------------------------------------------------

void test_ring_overwrite_after_129(void) {
  Store store;
  for (uint32_t i = 0; i < 129; i++) {
    char text[24];
    snprintf(text, sizeof(text), "msg %u", i);
    proto::ChannelMsg m = makeChannelMsg(1, text, 1000 + i);
    store.addChannelMsg(m);
  }
  const Message* msgs[kMaxMessages + 1];
  TEST_ASSERT_EQUAL_UINT(kMaxMessages, store.messagesFor(chanConv(1), msgs, kMaxMessages + 1));
  // Oldest (msg 0) was overwritten; newest is msg 128.
  TEST_ASSERT_EQUAL_STRING("msg 128", msgs[0]->text);
  TEST_ASSERT_EQUAL_STRING("msg 1", msgs[kMaxMessages - 1]->text);
}

void test_send_mark_sent_mark_delivered(void) {
  Store store;
  ConvId conv = chanConv(2);
  uint16_t id = store.addOutgoing(conv, "me", "hello world", 700);

  // A fresh outgoing message is Pending.
  const Message* msgs[4];
  TEST_ASSERT_EQUAL_UINT(1, store.messagesFor(conv, msgs, 4));
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Pending, (int)msgs[0]->status);
  TEST_ASSERT_TRUE(msgs[0]->outgoing);

  proto::Sent sent;
  sent.sent_flood = false;
  sent.expected_ack = 0x1234ABCDu;
  sent.est_timeout = 30;
  store.markSent(id, sent);
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Sent, (int)msgs[0]->status);
  TEST_ASSERT_EQUAL_UINT(0x1234ABCDu, msgs[0]->expected_ack);

  // An unknown ack code changes nothing...
  store.markDelivered(0x99999999u);
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Sent, (int)msgs[0]->status);
  // ...the matching one marks the message Delivered.
  store.markDelivered(0x1234ABCDu);
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Delivered, (int)msgs[0]->status);

  // markFailed on another outgoing message.
  uint16_t id2 = store.addOutgoing(conv, "me", "second", 701);
  store.markFailed(id2);
  TEST_ASSERT_EQUAL_UINT(2, store.messagesFor(conv, msgs, 4));
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Failed, (int)msgs[0]->status);     // newest: "second"
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Delivered, (int)msgs[1]->status);  // "hello world"
}

void test_stale_id_after_ring_wrap(void) {
  Store store;
  ConvId conv = chanConv(4);
  uint16_t old_id = store.addOutgoing(conv, "me", "first", 800);

  // 128 incoming messages push the outgoing message out of the ring; the
  // slot now holds a different message id.
  for (uint32_t i = 0; i < kMaxMessages; i++) {
    char text[24];
    snprintf(text, sizeof(text), "fill %u", i);
    store.addChannelMsg(makeChannelMsg(4, text, 900 + i));
  }

  uint32_t before = store.change_counter;
  store.markFailed(old_id);
  TEST_ASSERT_EQUAL_UINT(before, store.change_counter);
  proto::Sent s;
  memset(&s, 0, sizeof(s));
  store.markSent(old_id, s);
  TEST_ASSERT_EQUAL_UINT(before, store.change_counter);
}

void test_mark_delivered_zero_ack_ignored(void) {
  Store store;
  ConvId conv = chanConv(6);
  uint16_t id = store.addOutgoing(conv, "me", "no ack yet", 110);
  const Message* msgs[4];

  // A fresh outgoing message is Pending with expected_ack 0; ack_code 0 must
  // not deliver it.
  store.markDelivered(0);
  TEST_ASSERT_EQUAL_UINT(1, store.messagesFor(conv, msgs, 4));
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Pending, (int)msgs[0]->status);

  // Only messages in Sent state flip to Delivered.
  proto::Sent sent;
  memset(&sent, 0, sizeof(sent));
  sent.expected_ack = 0x77u;
  store.markSent(id, sent);
  store.markDelivered(0);
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Sent, (int)msgs[0]->status);
  store.markDelivered(0x77u);
  TEST_ASSERT_EQUAL_INT((int)MsgStatus::Delivered, (int)msgs[0]->status);
}

// ---------------------------------------------------------------------------
// Unread
// ---------------------------------------------------------------------------

void test_unread_and_mark_read(void) {
  Store store;
  ConvId ch = chanConv(5);
  uint8_t pfx[6] = {0xA1, 0xB2, 0, 0, 0, 0};
  ConvId dm = directConv(pfx);

  store.addChannelMsg(makeChannelMsg(5, "Alice: one", 10));
  store.addChannelMsg(makeChannelMsg(5, "Bob: two", 11));
  store.addContactMsg(makeContactMsg(pfx, "hi", 12));
  TEST_ASSERT_EQUAL_UINT(3, store.totalUnread());

  // Outgoing messages do not add unread.
  store.addOutgoing(ch, "me", "reply", 13);
  TEST_ASSERT_EQUAL_UINT(3, store.totalUnread());

  store.markRead(ch);
  TEST_ASSERT_EQUAL_UINT(1, store.totalUnread());

  store.markRead(dm);
  TEST_ASSERT_EQUAL_UINT(0, store.totalUnread());
}

// ---------------------------------------------------------------------------
// Iteration order
// ---------------------------------------------------------------------------

void test_messages_for_newest_first(void) {
  Store store;
  ConvId ch = chanConv(7);
  store.addChannelMsg(makeChannelMsg(7, "Alice: first", 1));
  store.addChannelMsg(makeChannelMsg(8, "Bob: other conv", 2));
  store.addChannelMsg(makeChannelMsg(7, "Alice: second", 3));
  store.addChannelMsg(makeChannelMsg(7, "Alice: third", 4));

  const Message* msgs[8];
  TEST_ASSERT_EQUAL_UINT(3, store.messagesFor(ch, msgs, 8));
  TEST_ASSERT_EQUAL_STRING("third", msgs[0]->text);
  TEST_ASSERT_EQUAL_STRING("second", msgs[1]->text);
  TEST_ASSERT_EQUAL_STRING("first", msgs[2]->text);

  // max caps the number filled.
  TEST_ASSERT_EQUAL_UINT(2, store.messagesFor(ch, msgs, 2));
}

// ---------------------------------------------------------------------------
// Incoming message counter
// ---------------------------------------------------------------------------

// incoming_counter tracks received messages only: addChannelMsg and
// addContactMsg each bump it by 1; addOutgoing leaves it alone.
void test_incoming_counter(void) {
  Store store;
  uint8_t prefix[6] = {0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6};

  TEST_ASSERT_EQUAL_UINT(0, store.incoming_counter);

  store.addChannelMsg(makeChannelMsg(7, "Alice: hello", 100));
  TEST_ASSERT_EQUAL_UINT(1, store.incoming_counter);

  store.addContactMsg(makeContactMsg(prefix, "hi", 101));
  TEST_ASSERT_EQUAL_UINT(2, store.incoming_counter);

  // Outgoing messages do not bump the counter.
  store.addOutgoing(chanConv(7), "me", "reply", 102);
  TEST_ASSERT_EQUAL_UINT(2, store.incoming_counter);
}

void test_password_book(void) {
  cm::model::PasswordBook b;
  uint8_t a[6] = {1, 1, 1, 1, 1, 1}, c[6] = {2, 2, 2, 2, 2, 2};
  TEST_ASSERT_NULL(b.find(a));
  TEST_ASSERT_TRUE(b.remember(a, "alpha"));
  TEST_ASSERT_TRUE(b.remember(c, "charlie"));
  TEST_ASSERT_EQUAL_STRING("alpha", b.find(a));
  TEST_ASSERT_FALSE(b.remember(c, "charlie"));       // same, already newest
  TEST_ASSERT_FALSE(b.remember(a, "0123456789abcdef"));  // 16 chars: too long
  TEST_ASSERT_TRUE(b.remember(a, ""));                // blank (guest) forgets
  TEST_ASSERT_NULL(b.find(a));
  for (uint8_t i = 0; i < 10; i++) { uint8_t p[6] = {9, i, 0, 0, 0, 0}; b.remember(p, "x"); }
  TEST_ASSERT_EQUAL_UINT8(cm::model::kPwEntries, b.count);
  TEST_ASSERT_NULL(b.find(c));                         // oldest dropped
  uint8_t blob[256];
  size_t n = b.serialize(blob, sizeof(blob));
  TEST_ASSERT_EQUAL_UINT(6 + 8 * 22 + 1, n);
  cm::model::PasswordBook r;
  TEST_ASSERT_TRUE(r.deserialize(blob, n));
  uint8_t p9[6] = {9, 9, 0, 0, 0, 0};
  TEST_ASSERT_EQUAL_STRING("x", r.find(p9));
  blob[10] ^= 1;
  TEST_ASSERT_FALSE(r.deserialize(blob, n));
}


void test_discovered_list(void) {
  Store st;
  proto::Contact c = {};
  for (int k = 0; k < 18; k++) {  // 18 nodes into 16 slots: the 2 oldest drop out
    memset(c.pub_key, 0x40 + k, 32);
    snprintf(c.name, sizeof(c.name), "N%d", k);
    c.out_path_len = 1;
    st.addDiscovered(c);
  }
  TEST_ASSERT_EQUAL_UINT(16, st.discoveredCount());
  TEST_ASSERT_EQUAL_STRING("N17", st.discovered(0).name);
  TEST_ASSERT_EQUAL_STRING("N2", st.discovered(15).name);
  // Hearing N5 again moves it to the front without a duplicate.
  memset(c.pub_key, 0x45, 32);
  snprintf(c.name, sizeof(c.name), "N5");
  st.addDiscovered(c);
  TEST_ASSERT_EQUAL_UINT(16, st.discoveredCount());
  TEST_ASSERT_EQUAL_STRING("N5", st.discovered(0).name);
  // Becoming a contact removes it from the heard list; contacts are never listed.
  TEST_ASSERT_TRUE(st.upsertContact(c));
  TEST_ASSERT_EQUAL_UINT(15, st.discoveredCount());
  st.addDiscovered(c);
  TEST_ASSERT_EQUAL_UINT(15, st.discoveredCount());
  // Favourite flag round trip; removing a contact clears "full".
  c.flags = 1;
  TEST_ASSERT_TRUE(st.upsertContact(c));
  TEST_ASSERT_TRUE(st.contactByPrefix(c.pub_key)->favorite());
  st.setContactFlags(c.pub_key, 0);
  TEST_ASSERT_FALSE(st.contactByPrefix(c.pub_key)->favorite());
  st.contacts_full = true;
  TEST_ASSERT_TRUE(st.removeContact(c.pub_key));
  TEST_ASSERT_FALSE(st.contacts_full);
}


static uint8_t s_hist[40000];
static size_t s_hist_len = 0, s_hist_pos = 0;
static bool histWrite(void*, const void* d, size_t n) {
  if (s_hist_len + n > sizeof(s_hist)) return false;
  memcpy(s_hist + s_hist_len, d, n);
  s_hist_len += n;
  return true;
}
static bool histRead(void*, void* d, size_t n) {
  if (s_hist_pos + n > s_hist_len) return false;
  memcpy(d, s_hist + s_hist_pos, n);
  s_hist_pos += n;
  return true;
}

void test_history_save_load(void) {
  Store a;
  proto::ChannelMsg m = {};
  m.channel_idx = 1;
  for (int i = 0; i < 140; i++) {  // wraps the 128 ring
    snprintf(m.text, sizeof(m.text), "Bob: msg %d", i);
    m.timestamp = 1000 + i;
    a.addChannelMsg(m);
  }
  ConvId c = {};
  c.kind = ConvChannel;
  c.idx = 1;
  const uint16_t out_id = a.addOutgoing(c, "me", "pending one", 5000);
  (void)out_id;
  const uint32_t before = a.history_counter;
  TEST_ASSERT_TRUE(before > 0);
  s_hist_len = 0;
  TEST_ASSERT_TRUE(a.saveHistory(histWrite, nullptr));
  Store b;
  s_hist_pos = 0;
  TEST_ASSERT_TRUE(b.loadHistory(histRead, nullptr));
  const Message* list[4];
  TEST_ASSERT_EQUAL_UINT(4, b.messagesFor(c, list, 4));
  TEST_ASSERT_EQUAL_STRING("pending one", list[0]->text);
  TEST_ASSERT_EQUAL(MsgStatus::Failed, list[0]->status);  // never answered
  TEST_ASSERT_EQUAL_STRING("msg 139", list[1]->text);
  TEST_ASSERT_EQUAL_UINT32(a.unreadFor(c), b.unreadFor(c));
  // New messages after loading continue the ring and the ids.
  snprintf(m.text, sizeof(m.text), "Bob: after");
  b.addChannelMsg(m);
  TEST_ASSERT_EQUAL_UINT(1, b.messagesFor(c, list, 1));
  TEST_ASSERT_EQUAL_STRING("after", list[0]->text);
  // A damaged or foreign file is refused and changes nothing.
  s_hist[0] = 'X';
  s_hist_pos = 0;
  Store d;
  TEST_ASSERT_FALSE(d.loadHistory(histRead, nullptr));
  TEST_ASSERT_EQUAL_UINT(0, d.messagesFor(c, list, 4));
  s_hist_len = 10;  // truncated inside the header
  s_hist_pos = 0;
  TEST_ASSERT_FALSE(d.loadHistory(histRead, nullptr));
  // Cut short after a valid header: empty history, no half-loaded ring.
  s_hist[0] = 'M';
  s_hist_len = 1000;
  s_hist_pos = 0;
  TEST_ASSERT_FALSE(d.loadHistory(histRead, nullptr));
  TEST_ASSERT_EQUAL_UINT(0, d.messagesFor(c, list, 4));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_contact_upsert_updates_in_place);
  RUN_TEST(test_contact_prefix_lookup);
  RUN_TEST(test_channel_kind_classify);
  RUN_TEST(test_channel_unused_slot_rule);
  RUN_TEST(test_channel_text_split);
  RUN_TEST(test_direct_msg_sender_name_vs_hex);
  RUN_TEST(test_ring_overwrite_after_129);
  RUN_TEST(test_discovered_list);
  RUN_TEST(test_history_save_load);
  RUN_TEST(test_send_mark_sent_mark_delivered);
  RUN_TEST(test_stale_id_after_ring_wrap);
  RUN_TEST(test_mark_delivered_zero_ack_ignored);
  RUN_TEST(test_unread_and_mark_read);
  RUN_TEST(test_messages_for_newest_first);
  RUN_TEST(test_incoming_counter);
  RUN_TEST(test_password_book);
  return UNITY_END();
}