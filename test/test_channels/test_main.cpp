// Unity tests for the channel command path: CompanionClient setChannel /
// removeChannel (src/proto/client) and the high-level helpers in
// src/model/channels. FakeLink + fake clock follow test/test_client.
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "core/channel_util.h"
#include "model/channels.h"
#include "model/store.h"
#include "proto/codes.h"
#include "proto/client.h"
#include "proto/frames.h"

using namespace cm;
using namespace cm::proto;
using namespace cm::model;

// ---------------------------------------------------------------------------
// Harness: fake radio link, fake clock, fresh store per test.
// ---------------------------------------------------------------------------

static Store g_store;

struct FakeLink : FrameLink {
  uint8_t sent[16][FRAME_MAX];
  size_t sent_len[16];
  size_t sent_count = 0;
  uint8_t rx[16][FRAME_MAX];
  size_t rx_len[16];
  size_t rx_head = 0, rx_tail = 0, rx_count = 0;

  bool send(const uint8_t* f, size_t len) override {
    if (sent_count < 16) {
      memcpy(sent[sent_count], f, len);
      sent_len[sent_count] = len;
      sent_count++;
    }
    return true;
  }
  size_t receive(uint8_t* out) override {
    if (rx_count == 0) return 0;
    memcpy(out, rx[rx_head], rx_len[rx_head]);
    size_t n = rx_len[rx_head];
    rx_head = (rx_head + 1) % 16;
    rx_count--;
    return n;
  }
  void push(const uint8_t* f, size_t len) {
    memcpy(rx[rx_tail], f, len);
    rx_len[rx_tail] = len;
    rx_tail = (rx_tail + 1) % 16;
    rx_count++;
  }
  size_t sentCount() const { return sent_count; }
  const uint8_t* lastSent() const { return sent[sent_count - 1]; }
};

static uint32_t g_now = 0;
static uint32_t fakeNow() { return g_now; }

void setUp(void) {
  g_now = 0;
  g_store = Store();
}
void tearDown(void) {}

// Deterministic RNG stand-in: never all zero, never the public key.
static void testRng(uint8_t* dest, size_t len) {
  static uint8_t c = 0xA5;
  for (size_t i = 0; i < len; i++) {
    c++;
    dest[i] = c;
  }
}

// ---------------------------------------------------------------------------
// Connect helper (same layout as test_client): drives the client to Ready
// with no channels preloaded, so every slot is free.
// ---------------------------------------------------------------------------

static void connectReady(FakeLink& link, CompanionClient& client) {
  uint8_t f[FRAME_MAX];
  // device info (82 bytes), 4 group channels
  memset(f, 0, 82);
  f[0] = RESP_CODE_DEVICE_INFO;
  f[1] = 2; f[2] = 50; f[3] = 4;
  f[80] = 1; f[81] = 2;
  link.push(f, 82);
  // self info (58 + name)
  memset(f, 0, 69);
  f[0] = RESP_CODE_SELF_INFO;
  f[1] = 1; f[2] = 22;
  for (int i = 0; i < 32; i++) f[4 + i] = (uint8_t)(0xC0 + i);
  f[48] = 0xE8; f[49] = 0x03;
  f[56] = 7; f[57] = 5;
  memcpy(&f[58], "N0CALL", 6);
  link.push(f, 69);
  // contacts: start(0), end(0)
  static const uint8_t cs[] = { RESP_CODE_CONTACTS_START, 0, 0, 0, 0 };
  link.push(cs, 5);
  static const uint8_t ec[] = { RESP_CODE_END_OF_CONTACTS, 0, 0, 0, 0 };
  link.push(ec, 5);
  // all four channels: not on the radio
  for (uint8_t i = 0; i < 4; i++) {
    static const uint8_t err[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
    link.push(err, sizeof(err));
  }
  // sync: nothing waiting
  static const uint8_t no_more[] = { RESP_CODE_NO_MORE_MESSAGES };
  link.push(no_more, 1);
  // First Ready: the client asks for the auto-add config once.
  static const uint8_t autoadd[] = { RESP_CODE_AUTOADD_CONFIG, 0x00, 0 };
  link.push(autoadd, sizeof(autoadd));
  client.begin();
  client.loop();
}

// The SET_CHANNEL frame the client should have just sent: CMD_SET_CHANNEL,
// idx, NUL-padded 32-byte name, 16-byte key. Returns its length.
static size_t expectSetChannel(FakeLink& link, uint8_t idx, const char* name,
                               const uint8_t* key) {
  TEST_ASSERT_EQUAL_UINT(50, link.sent_len[link.sent_count - 1]);
  const uint8_t* f = link.lastSent();
  TEST_ASSERT_EQUAL_UINT8(CMD_SET_CHANNEL, f[0]);
  TEST_ASSERT_EQUAL_UINT8(idx, f[1]);
  uint8_t want_name[32] = {};
  memcpy(want_name, name, strlen(name));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want_name, &f[2], 32);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(key, &f[34], 16);
  return 50;
}

// ---------------------------------------------------------------------------
// CompanionClient channel ops
// ---------------------------------------------------------------------------

void test_set_channel_sends_frame_and_updates_store_on_ok(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);
  TEST_ASSERT_TRUE(client.isReady());

  static const uint8_t key[16] = {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
    0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF
  };
  TEST_ASSERT_TRUE(client.setChannel(2, "TestChan", key));
  TEST_ASSERT_EQUAL_UINT(1, client.lastOp().seq);
  TEST_ASSERT_EQUAL_INT((int)CompanionClient::OpStatus::Result::Pending,
                        (int)client.lastOp().result);

  client.loop();  // flushes the op now that we are Ready
  expectSetChannel(link, 2, "TestChan", key);

  // store untouched until the radio answers
  TEST_ASSERT_FALSE(g_store.channel(2).used);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL_INT((int)CompanionClient::OpStatus::Result::Ok,
                        (int)client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT(1, client.lastOp().seq);
  TEST_ASSERT_TRUE(g_store.channel(2).used);
  TEST_ASSERT_EQUAL_STRING("TestChan", g_store.channel(2).name);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(key, g_store.channel(2).secret, 16);
}

void test_set_channel_err_marks_failed_and_store_unchanged(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  static const uint8_t key[16] = {
    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
    0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x00
  };
  TEST_ASSERT_TRUE(client.setChannel(1, "TestChan", key));
  client.loop();

  static const uint8_t err[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
  link.push(err, sizeof(err));
  client.loop();
  TEST_ASSERT_EQUAL_INT((int)CompanionClient::OpStatus::Result::Failed,
                        (int)client.lastOp().result);
  TEST_ASSERT_FALSE(g_store.channel(1).used);
}

void test_remove_channel_sends_empty_name_zero_key_and_frees_slot(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  // preload a channel into the store directly
  ChannelInfo ci = {};
  ci.idx = 1;
  snprintf(ci.name, sizeof(ci.name), "ChanA");
  memset(ci.secret, 0x5A, 16);
  g_store.upsertChannel(ci);
  TEST_ASSERT_TRUE(g_store.channel(1).used);

  TEST_ASSERT_TRUE(client.removeChannel(1));
  client.loop();

  static const uint8_t zero_key[16] = {};
  expectSetChannel(link, 1, "", zero_key);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL_INT((int)CompanionClient::OpStatus::Result::Ok,
                        (int)client.lastOp().result);
  TEST_ASSERT_FALSE(g_store.channel(1).used);
  TEST_ASSERT_EQUAL_STRING("", g_store.channel(1).name);
}

// ---------------------------------------------------------------------------
// High-level helpers (src/model/channels)
// ---------------------------------------------------------------------------

void test_add_private_channel_uses_first_free_slot_and_random_key(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  int idx = addPrivateChannel(g_store, client, "MyChan", testRng);
  TEST_ASSERT_EQUAL_INT(0, idx);  // slot 0 is the first free one
  client.loop();

  const uint8_t* f = link.lastSent();
  TEST_ASSERT_EQUAL_UINT8(CMD_SET_CHANNEL, f[0]);
  TEST_ASSERT_EQUAL_UINT8(0, f[1]);
  uint8_t want_name[32] = {};
  memcpy(want_name, "MyChan", 6);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want_name, &f[2], 32);
  const uint8_t* key = &f[34];
  TEST_ASSERT_NOT_EQUAL(0, memcmp(key, PUBLIC_CHANNEL_KEY, CHANNEL_KEY_LEN));
  int all_zero = 1;
  for (size_t i = 0; i < CHANNEL_KEY_LEN; i++)
    if (key[i]) all_zero = 0;
  TEST_ASSERT_FALSE(all_zero);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_TRUE(g_store.channel(0).used);
  TEST_ASSERT_EQUAL_STRING("MyChan", g_store.channel(0).name);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(key, g_store.channel(0).secret, 16);
}

void test_duplicate_channel_name_rejected(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  ChannelInfo ci = {};
  ci.idx = 1;
  snprintf(ci.name, sizeof(ci.name), "DupChan");
  memset(ci.secret, 0x33, 16);
  g_store.upsertChannel(ci);

  size_t before = link.sentCount();
  TEST_ASSERT_EQUAL_INT(kAddDuplicate, addPrivateChannel(g_store, client, "DupChan", testRng));
  TEST_ASSERT_EQUAL_INT(kAddDuplicate, joinHashtag(g_store, client, "DupChan"));  // '#' ignored
  TEST_ASSERT_EQUAL_UINT(before, link.sentCount());  // nothing was queued
}

void test_join_hashtag_uses_sha256_key(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  int idx = joinHashtag(g_store, client, "mesh");
  TEST_ASSERT_EQUAL_INT(0, idx);
  client.loop();

  // key = first 16 bytes of SHA-256("#mesh")
  static const uint8_t want_key[16] = {
    0x5B, 0x66, 0x4C, 0xDE, 0x0B, 0x08, 0xB2, 0x20,
    0x61, 0x21, 0x13, 0xDB, 0x98, 0x06, 0x50, 0xF3
  };
  expectSetChannel(link, 0, "#mesh", want_key);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_TRUE(g_store.channel(0).used);
  TEST_ASSERT_EQUAL_STRING("#mesh", g_store.channel(0).name);
}

void test_join_from_link_round_trips_share_link(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  // a channel to share
  static const uint8_t key[16] = {
    0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
    0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10
  };
  ChannelInfo ci = {};
  ci.idx = 3;
  snprintf(ci.name, sizeof(ci.name), "LinkChan");
  memcpy(ci.secret, key, 16);
  g_store.upsertChannel(ci);

  char buf[160];
  TEST_ASSERT_TRUE(shareLink(g_store, 3, buf, sizeof(buf)) > 0);
  char text[220];
  snprintf(text, sizeof(text), "hey Alice, join us: %s", buf);

  // Joining a channel we already have is refused (same name and key).
  TEST_ASSERT_EQUAL_INT(kAddDuplicate, joinFromLink(g_store, client, text));
  // A link for the same key under a different name is refused too.
  char renamed[160];
  TEST_ASSERT_TRUE(buildShareLink("Other", key, "", renamed, sizeof(renamed)) > 0);
  TEST_ASSERT_EQUAL_INT(kAddDuplicate, joinFromLink(g_store, client, renamed));
  // After leaving it, the link joins again.
  g_store.removeChannel(3);

  int idx = joinFromLink(g_store, client, text);
  TEST_ASSERT_EQUAL_INT(0, idx);  // first free slot, not the original idx
  client.loop();

  uint8_t want_name[32] = {};
  memcpy(want_name, "LinkChan", 8);
  const uint8_t* f = link.lastSent();
  TEST_ASSERT_EQUAL_UINT8(CMD_SET_CHANNEL, f[0]);
  TEST_ASSERT_EQUAL_UINT8(0, f[1]);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want_name, &f[2], 32);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(key, &f[34], 16);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_TRUE(g_store.channel(0).used);
  TEST_ASSERT_EQUAL_STRING("LinkChan", g_store.channel(0).name);

  // the channel now exists: the same link is a duplicate
  TEST_ASSERT_EQUAL_INT(kAddDuplicate, joinFromLink(g_store, client, text));
}

void test_join_from_link_rejects_bad_links(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);

  size_t before = link.sentCount();
  TEST_ASSERT_EQUAL_INT(kAddBad, joinFromLink(g_store, client, "no link in this message"));
  TEST_ASSERT_EQUAL_INT(kAddBad, joinFromLink(g_store, client, "meshcore://channel/add?name=x"));
  TEST_ASSERT_EQUAL_INT(kAddBad, joinFromLink(g_store, client, NULL));
  TEST_ASSERT_EQUAL_UINT(before, link.sentCount());
}

void test_join_from_link_same_name_other_key_and_long_secret(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);
  // We already have #test (hashtag key). A private channel also named "test"
  // is a different channel, so its link joins.
  ChannelInfo ci = {};
  ci.idx = 2;
  snprintf(ci.name, sizeof(ci.name), "#test");
  hashtagKey("test", ci.secret);
  g_store.upsertChannel(ci);
  const char* priv = "meshcore://channel/add?name=test&secret=00112233445566778899aabbccddeeff";
  TEST_ASSERT_EQUAL_INT(0, joinFromLink(g_store, client, priv));
  client.loop();
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_TRUE(g_store.channel(0).used);

  // Older link with a 64-hex (32-byte) secret: the first 16 bytes are the key.
  const char* longer =
      "meshcore://?name=Old&secret=0123456789abcdeffedcba9876543210a1a2a3a4a5a6a7a8a9aaabacadaeafb0";
  ChannelShare sh;
  TEST_ASSERT_TRUE(parseShareLink(longer, sh));
  static const uint8_t want[16] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                   0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, sh.key, 16);
  TEST_ASSERT_EQUAL_STRING("Old", sh.name);
}

// ---------------------------------------------------------------------------

void test_find_secret_key_and_join_with_key(void) {
  static const uint8_t want[16] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                   0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10};
  uint8_t k[16];
  TEST_ASSERT_TRUE(findSecretKey("key: 0123456789abcdefFEDCBA9876543210.", k));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, k, 16);
  TEST_ASSERT_TRUE(findSecretKey("0123 4567 89ab cdef fedc ba98 7654 3210", k));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(want, k, 16);
  TEST_ASSERT_TRUE(findSecretKey("01:23:45:67:89:ab:cd:ef:fe:dc:ba:98:76:54:32:10", k));
  TEST_ASSERT_FALSE(findSecretKey("0123456789abcdef", k));                     // too short
  TEST_ASSERT_FALSE(findSecretKey("0123456789abcdeffedcba98765432100", k));    // 33 digits
  TEST_ASSERT_FALSE(findSecretKey("x0123456789abcdeffedcba9876543210", k));    // inside a word
  TEST_ASSERT_FALSE(findSecretKey("a bad cafe face, see me", k));
  TEST_ASSERT_FALSE(findSecretKey(NULL, k));

  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client);
  TEST_ASSERT_EQUAL_INT(kAddBad, joinWithKey(g_store, client, "", want));
  TEST_ASSERT_EQUAL_INT(0, joinWithKey(g_store, client, "Ops", want));
  client.loop();
  expectSetChannel(link, 0, "Ops", want);
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL_INT(kAddDuplicate, joinWithKey(g_store, client, "Ops2", want));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_set_channel_sends_frame_and_updates_store_on_ok);
  RUN_TEST(test_set_channel_err_marks_failed_and_store_unchanged);
  RUN_TEST(test_remove_channel_sends_empty_name_zero_key_and_frees_slot);
  RUN_TEST(test_add_private_channel_uses_first_free_slot_and_random_key);
  RUN_TEST(test_duplicate_channel_name_rejected);
  RUN_TEST(test_join_hashtag_uses_sha256_key);
  RUN_TEST(test_join_from_link_round_trips_share_link);
  RUN_TEST(test_join_from_link_rejects_bad_links);
  RUN_TEST(test_join_from_link_same_name_other_key_and_long_secret);
  RUN_TEST(test_find_secret_key_and_join_with_key);
  return UNITY_END();
}