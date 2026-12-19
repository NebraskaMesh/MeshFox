// Unity tests for the companion client state machine (src/proto/client).
// FakeLink records the frames the client sends and hands back pre-canned
// replies; a fake clock drives the 5000 ms timeout. Reply frame layouts are
// the same ones the parser tests use (MyMesh.cpp companion-v1.19.0 line refs
// in src/proto/frames.h and test/test_proto/test_main.cpp).
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "proto/codes.h"
#include "proto/client.h"
#include "proto/frames.h"
#include "model/store.h"

using namespace cm::proto;
using namespace cm::model;

// ---------------------------------------------------------------------------
// Harness: fake radio link, fake clock, fresh store per test.
// ---------------------------------------------------------------------------

static Store g_store;

struct FakeLink : FrameLink {
  uint8_t sent[16][FRAME_MAX];
  size_t sent_count = 0;
  uint8_t rx[16][FRAME_MAX];
  size_t rx_len[16];
  size_t rx_head = 0, rx_tail = 0, rx_count = 0;

  bool send(const uint8_t* f, size_t len) override {
    if (sent_count < 16) {
      memcpy(sent[sent_count], f, len);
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

// ---------------------------------------------------------------------------
// Reply-frame builders (layouts per MyMesh.cpp; see frames.h comments).
// ---------------------------------------------------------------------------

static void makeDeviceInfo(uint8_t* f, uint8_t max_channels) {
  // MyMesh.cpp:1049-1063 - 82 bytes.
  memset(f, 0, 82);
  f[0] = RESP_CODE_DEVICE_INFO;
  f[1] = 2;   // firmware_ver_code
  f[2] = 50;  // max_contacts
  f[3] = max_channels;
  f[80] = 1;  // repeat_enabled
  f[81] = 2;  // path_hash_mode
}

static void makeSelfInfo(uint8_t* f, const char* name) {
  // MyMesh.cpp:1074-1105 - 58 fixed bytes + node name.
  memset(f, 0, 69);
  f[0] = RESP_CODE_SELF_INFO;
  f[1] = 1;  // adv_type
  f[2] = 22; // tx_power_dbm
  for (int i = 0; i < 32; i++) f[4 + i] = (uint8_t)(0xC0 + i);
  f[48] = 0xE8; f[49] = 0x03;  // freq_khz = 1000
  f[56] = 7;  // sf
  f[57] = 5;  // cr
  memcpy(&f[58], name, strlen(name));
}

static void makeContact(uint8_t* f, uint8_t key0, const char* name) {
  // MyMesh.cpp:171-191 - 148-byte RESP_CODE_CONTACT.
  memset(f, 0, 148);
  f[0] = RESP_CODE_CONTACT;
  for (int i = 0; i < 32; i++) f[1 + i] = (uint8_t)(key0 + i);
  f[33] = 1;  // type
  memcpy(&f[100], name, strlen(name));
}

static void makeChannelInfo(uint8_t* f, uint8_t idx, const char* name) {
  // MyMesh.cpp:1748-1753 - 50 bytes.
  memset(f, 0, 50);
  f[0] = RESP_CODE_CHANNEL_INFO;
  f[1] = idx;
  memcpy(&f[2], name, strlen(name));
}

static size_t makeChannelMsg(uint8_t* f, uint8_t idx, const char* text) {
  // MyMesh.cpp:547-568 - V3: code, snr, 0, 0, idx, path_len, TXT_TYPE_PLAIN, ts, text.
  f[0] = RESP_CODE_CHANNEL_MSG_RECV_V3;
  f[1] = (int8_t)40; f[2] = 0; f[3] = 0;
  f[4] = idx;
  f[5] = 0xFF;  // path_len, not a flood route
  f[6] = 0;     // TXT_TYPE_PLAIN
  f[7] = 0x01; f[8] = 0; f[9] = 0; f[10] = 0;  // timestamp = 1
  size_t n = strlen(text);
  memcpy(&f[11], text, n);
  return 11 + n;
}

// RESP_CODE_CONTACTS_START / END_OF_CONTACTS: code + u32 little-endian.
static void pushU32Frame(FakeLink& link, uint8_t code, uint32_t val) {
  uint8_t f[5] = { code, (uint8_t)val, (uint8_t)(val >> 8), (uint8_t)(val >> 16),
                   (uint8_t)(val >> 24) };
  link.push(f, 5);
}

// Queues a whole connect: device info, self info, `contacts` contacts, channel
// replies (first `ok_channels` answer CHANNEL_INFO, the rest ERR), one channel
// message during sync (when sync_text != NULL) and NO_MORE_MESSAGES.
static void connectReady(FakeLink& link, CompanionClient& client, uint8_t max_channels,
                         uint8_t ok_channels, uint8_t contacts,
                         const char* sync_text = NULL) {
  uint8_t f[FRAME_MAX];
  makeDeviceInfo(f, max_channels);
  link.push(f, 82);
  makeSelfInfo(f, "N0CALL");
  link.push(f, 69);
  pushU32Frame(link, RESP_CODE_CONTACTS_START, contacts);
  for (uint8_t i = 0; i < contacts; i++) {
    makeContact(f, (uint8_t)(0x10 + i * 0x10), i == 0 ? "Alice" : "Bob");
    link.push(f, 148);
  }
  pushU32Frame(link, RESP_CODE_END_OF_CONTACTS, 0);
  for (uint8_t i = 0; i < max_channels; i++) {
    if (i < ok_channels) {
      makeChannelInfo(f, i, i == 0 ? "ChanA" : "ChanB");
      link.push(f, 50);
    } else {
      static const uint8_t err[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
      link.push(err, sizeof(err));
    }
  }
  if (sync_text) {
    size_t n = makeChannelMsg(f, 1, sync_text);
    link.push(f, n);
  }
  static const uint8_t no_more[] = { RESP_CODE_NO_MORE_MESSAGES };
  link.push(no_more, 1);
  // First Ready: the client asks for the auto-add config once.
  static const uint8_t autoadd[] = { RESP_CODE_AUTOADD_CONFIG, 0x00, 0 };
  link.push(autoadd, sizeof(autoadd));
  client.begin();
  client.loop();
}

static ConvId chanConv(uint8_t idx) {
  ConvId c = {};
  c.kind = ConvChannel;
  c.idx = idx;
  return c;
}

static ConvId dirConv(const uint8_t prefix6[6]) {
  ConvId c = {};
  c.kind = ConvDirect;
  memcpy(c.prefix, prefix6, 6);
  return c;
}

// Newest message of a conversation, or NULL.
static const Message* firstMsg(const ConvId& conv) {
  const Message* msgs[4];
  size_t n = g_store.messagesFor(conv, msgs, 4);
  return n == 0 ? NULL : msgs[0];
}

// ---------------------------------------------------------------------------
// Connect sequence
// ---------------------------------------------------------------------------

void test_connect_full(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 4, 2, 2, "Alice: hello");

  TEST_ASSERT_TRUE(client.isReady());
  TEST_ASSERT_NOT_NULL(client.selfInfo());
  TEST_ASSERT_EQUAL_STRING("N0CALL", client.selfInfo()->node_name);
  TEST_ASSERT_NOT_NULL(client.deviceInfo());
  TEST_ASSERT_EQUAL_UINT(2, (unsigned)g_store.contactCount());
  TEST_ASSERT_EQUAL_STRING("Alice", g_store.contact(0).name);
  TEST_ASSERT_EQUAL_STRING("Bob", g_store.contact(1).name);
  // Channels 0 and 1 answered, 2 and 3 got ERR and were skipped.
  TEST_ASSERT_TRUE(g_store.channel(0).used);
  TEST_ASSERT_EQUAL_STRING("ChanA", g_store.channel(0).name);
  TEST_ASSERT_TRUE(g_store.channel(1).used);
  TEST_ASSERT_EQUAL_STRING("ChanB", g_store.channel(1).name);
  TEST_ASSERT_FALSE(g_store.channel(2).used);
  TEST_ASSERT_FALSE(g_store.channel(3).used);
  // The queued channel message landed in the store.
  const Message* m = firstMsg(chanConv(1));
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL_STRING("Alice", m->sender);
  TEST_ASSERT_EQUAL_STRING("hello", m->text);
  // Commands went out in order: query, app start, contacts, 4x get_channel, sync.
  TEST_ASSERT_EQUAL_UINT(CMD_DEVICE_QUERY, link.sent[0][0]);
  TEST_ASSERT_EQUAL_UINT(CMD_APP_START, link.sent[1][0]);
  TEST_ASSERT_EQUAL_UINT(CMD_GET_CONTACTS, link.sent[2][0]);
  TEST_ASSERT_EQUAL_UINT(CMD_GET_CHANNEL, link.sent[3][0]);
  TEST_ASSERT_EQUAL_UINT(0, link.sent[3][1]);
  TEST_ASSERT_EQUAL_UINT(CMD_GET_CHANNEL, link.sent[6][0]);
  TEST_ASSERT_EQUAL_UINT(3, link.sent[6][1]);
  TEST_ASSERT_EQUAL_UINT(CMD_SYNC_NEXT_MESSAGE, link.sent[7][0]);
}

void test_connect_command_retry(void) {
  // A connect command with no reply is retried once, then the sequence moves on.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  client.begin();
  TEST_ASSERT_EQUAL_UINT(1, link.sentCount());
  TEST_ASSERT_EQUAL_UINT(CMD_DEVICE_QUERY, link.lastSent()[0]);

  g_now += CompanionClient::kTimeoutMs;
  client.loop();  // no reply: retry the identical frame
  TEST_ASSERT_EQUAL_UINT(2, link.sentCount());
  TEST_ASSERT_EQUAL_HEX8_ARRAY(link.sent[0], link.sent[1], 2);

  // Now answer everything; the connect must still complete.
  uint8_t f[FRAME_MAX];
  makeDeviceInfo(f, 0);
  link.push(f, 82);
  makeSelfInfo(f, "N0CALL");
  link.push(f, 69);
  pushU32Frame(link, RESP_CODE_CONTACTS_START, 0);
  pushU32Frame(link, RESP_CODE_END_OF_CONTACTS, 0);
  static const uint8_t no_more[] = { RESP_CODE_NO_MORE_MESSAGES };
  link.push(no_more, 1);
  client.loop();
  TEST_ASSERT_TRUE(client.isReady());
  // device_query, device_query (retry), app_start, get_contacts, sync, get_autoadd
  TEST_ASSERT_EQUAL_UINT(6, link.sentCount());
  TEST_ASSERT_EQUAL_UINT(CMD_GET_AUTOADD_CONFIG, link.lastSent()[0]);
}

void test_msg_waiting_triggers_sync(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.isReady());
  size_t sent_before = link.sentCount();

  uint8_t f[FRAME_MAX];
  f[0] = PUSH_CODE_MSG_WAITING;
  link.push(f, 1);
  size_t n = makeChannelMsg(f, 2, "Bob: hi");
  link.push(f, n);
  static const uint8_t no_more[] = { RESP_CODE_NO_MORE_MESSAGES };
  link.push(no_more, 1);
  client.loop();

  TEST_ASSERT_TRUE(client.isReady());
  const Message* m = firstMsg(chanConv(2));
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL_STRING("Bob", m->sender);
  TEST_ASSERT_EQUAL_STRING("hi", m->text);
  // One sync for the push, one more after the message; then it stops.
  TEST_ASSERT_EQUAL_UINT(sent_before + 2, link.sentCount());
  TEST_ASSERT_EQUAL_UINT(CMD_SYNC_NEXT_MESSAGE, link.lastSent()[0]);
}

// ---------------------------------------------------------------------------
// Outgoing sends
// ---------------------------------------------------------------------------

void test_send_channel_ok(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);

  TEST_ASSERT_TRUE(client.sendChannelText(1, "hi", 1000));
  client.loop();  // flush the queued send

  // The message is in the store as Pending, sender = our node name.
  const Message* m = firstMsg(chanConv(1));
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL(MsgStatus::Pending, m->status);
  TEST_ASSERT_EQUAL_STRING("N0CALL", m->sender);

  // CMD_SEND_CHANNEL_TXT_MSG + PLAIN + idx + ts LE + text (MyMesh.cpp:1167-1176).
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_CHANNEL_TXT_MSG, s[0]);
  TEST_ASSERT_EQUAL_UINT(0, s[1]);
  TEST_ASSERT_EQUAL_UINT(1, s[2]);
  TEST_ASSERT_EQUAL_HEX8(0xE8, s[3]); TEST_ASSERT_EQUAL_HEX8(0x03, s[4]);
  TEST_ASSERT_EQUAL_HEX8(0x00, s[5]); TEST_ASSERT_EQUAL_HEX8(0x00, s[6]);
  TEST_ASSERT_EQUAL_MEMORY("hi", &s[7], 2);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  m = firstMsg(chanConv(1));
  TEST_ASSERT_EQUAL(MsgStatus::Sent, m->status);
  TEST_ASSERT_EQUAL_UINT32(0u, m->expected_ack);  // an OK reply carries no ack
}

void test_send_direct_then_delivered(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  static const uint8_t prefix6[6] = { 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6 };

  TEST_ASSERT_TRUE(client.sendDirectText(prefix6, "yo", 2000));
  client.loop();

  // CMD_SEND_TXT_MSG + PLAIN + attempt 0 + ts LE + prefix6 + text (MyMesh.cpp:1121-1132).
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_TXT_MSG, s[0]);
  TEST_ASSERT_EQUAL_UINT(0, s[1]);
  TEST_ASSERT_EQUAL_UINT(0, s[2]);
  TEST_ASSERT_EQUAL_HEX8(0xD0, s[3]); TEST_ASSERT_EQUAL_HEX8(0x07, s[4]);  // 2000 LE
  TEST_ASSERT_EQUAL_MEMORY(prefix6, &s[7], 6);
  TEST_ASSERT_EQUAL_MEMORY("yo", &s[13], 2);

  // RESP_CODE_SENT with expected_ack 0x12345678 (MyMesh.cpp:1156-1160).
  static const uint8_t sent_frame[] = {
    RESP_CODE_SENT, 1, 0x78, 0x56, 0x34, 0x12, 0xE8, 0x03, 0x00, 0x00
  };
  link.push(sent_frame, sizeof(sent_frame));
  client.loop();
  const Message* m = firstMsg(dirConv(prefix6));
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL(MsgStatus::Sent, m->status);
  TEST_ASSERT_EQUAL_UINT32(0x12345678u, m->expected_ack);

  // PUSH_CODE_SEND_CONFIRMED with the same ack -> Delivered (MyMesh.cpp:1444-1449).
  static const uint8_t conf[] = {
    PUSH_CODE_SEND_CONFIRMED, 0x78, 0x56, 0x34, 0x12, 0xE8, 0x03, 0x00, 0x00
  };
  link.push(conf, sizeof(conf));
  client.loop();
  m = firstMsg(dirConv(prefix6));
  TEST_ASSERT_EQUAL(MsgStatus::Delivered, m->status);
}

void test_send_err_failed(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.sendChannelText(0, "nope", 1));
  client.loop();
  static const uint8_t err[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
  link.push(err, sizeof(err));
  client.loop();
  const Message* m = firstMsg(chanConv(0));
  TEST_ASSERT_EQUAL(MsgStatus::Failed, m->status);
  TEST_ASSERT_TRUE(strlen(client.lastError()) > 0);
}

void test_send_queued_during_sync(void) {
  // A send typed while the sync loop is running must go out after it ends.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  uint8_t f[FRAME_MAX];
  makeDeviceInfo(f, 0);
  link.push(f, 82);
  makeSelfInfo(f, "N0CALL");
  link.push(f, 69);
  pushU32Frame(link, RESP_CODE_CONTACTS_START, 0);
  pushU32Frame(link, RESP_CODE_END_OF_CONTACTS, 0);
  client.begin();
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::State::Sync, client.state());  // sync in flight
  size_t sent_before = link.sentCount();
  TEST_ASSERT_EQUAL_UINT(CMD_SYNC_NEXT_MESSAGE, link.lastSent()[0]);

  TEST_ASSERT_TRUE(client.sendChannelText(0, "later", 5));
  client.loop();  // still syncing: nothing goes out yet
  TEST_ASSERT_EQUAL_UINT(sent_before, link.sentCount());
  TEST_ASSERT_EQUAL(MsgStatus::Pending, firstMsg(chanConv(0))->status);

  // Sync completes; the queued send is flushed right after.
  size_t n = makeChannelMsg(f, 0, "queued");
  link.push(f, n);
  static const uint8_t no_more[] = { RESP_CODE_NO_MORE_MESSAGES };
  link.push(no_more, 1);
  client.loop();
  TEST_ASSERT_TRUE(client.isReady());
  // One more sync after the message, then the queued channel send.
  TEST_ASSERT_EQUAL_UINT(sent_before + 2, link.sentCount());
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_CHANNEL_TXT_MSG, link.lastSent()[0]);
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  const Message* msgs[4]; size_t k = g_store.messagesFor(chanConv(0), msgs, 4);
  const Message* out = nullptr; for (size_t i = 0; i < k; i++) if (msgs[i]->outgoing) out = msgs[i];
  TEST_ASSERT_NOT_NULL(out);
  TEST_ASSERT_EQUAL(MsgStatus::Sent, out->status);
}

// ---------------------------------------------------------------------------
// Timeout behaviour
// ---------------------------------------------------------------------------

void test_fixA_send_timeout_no_retry(void) {
  // Fix A: a send that times out is NEVER retried (the radio may already have
  // put it on air); it fails immediately.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  static const uint8_t prefix6[6] = { 0, 0, 0, 0, 0, 1 };
  TEST_ASSERT_TRUE(client.sendDirectText(prefix6, "x", 1));
  client.loop();
  size_t sent_before = link.sentCount();

  g_now += CompanionClient::kTimeoutMs;
  client.loop();  // timeout: fail now, no second frame

  TEST_ASSERT_EQUAL_UINT(sent_before, link.sentCount());
  const Message* m = firstMsg(dirConv(prefix6));
  TEST_ASSERT_EQUAL(MsgStatus::Failed, m->status);
  TEST_ASSERT_EQUAL_STRING("send timed out", client.lastError());
}

void test_fixB_sync_timeout_ends_sync(void) {
  // Fix B: a sync that times out (after its one retry) ends with Ready; it must
  // not loop SYNC_NEXT_MESSAGE forever against a dead radio.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  uint8_t f[FRAME_MAX];
  makeDeviceInfo(f, 0);
  link.push(f, 82);
  makeSelfInfo(f, "N0CALL");
  link.push(f, 69);
  pushU32Frame(link, RESP_CODE_CONTACTS_START, 0);
  pushU32Frame(link, RESP_CODE_END_OF_CONTACTS, 0);
  client.begin();
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::State::Sync, client.state());

  g_now += CompanionClient::kTimeoutMs;
  client.loop();  // first timeout: sync IS retried once
  TEST_ASSERT_EQUAL_UINT(5, link.sentCount());
  TEST_ASSERT_EQUAL_UINT(CMD_SYNC_NEXT_MESSAGE, link.lastSent()[0]);

  g_now += CompanionClient::kTimeoutMs;
  client.loop();  // retry timed out too: sync ends
  TEST_ASSERT_TRUE(client.isReady());
  TEST_ASSERT_EQUAL_STRING("sync timed out", client.lastError());

  // Now Ready: the one-time auto-add query goes out, then nothing more.
  TEST_ASSERT_EQUAL_UINT(6, link.sentCount());
  TEST_ASSERT_EQUAL_UINT(CMD_GET_AUTOADD_CONFIG, link.lastSent()[0]);
  static const uint8_t autoadd[] = { RESP_CODE_AUTOADD_CONFIG, 0x00, 0 };
  link.push(autoadd, sizeof(autoadd));
  client.loop();  // and it stays put
  client.loop();
  TEST_ASSERT_EQUAL_UINT(6, link.sentCount());
}

// ---------------------------------------------------------------------------
// Settings commands (phase 5a)
// ---------------------------------------------------------------------------

void test_settings_set_nodename_ok_then_appstart(void) {
  // setNodeName OK -> follow-up APP_START -> SELF_INFO refreshes selfInfo().
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);

  TEST_ASSERT_TRUE(client.setNodeName("Alice"));
  client.loop();  // flush the op
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Pending, client.lastOp().result);
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SET_ADVERT_NAME, s[0]);
  TEST_ASSERT_EQUAL_MEMORY("Alice", &s[1], 5);

  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();  // OK, then the APP_START follow-up goes out in the same loop
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT(CMD_APP_START, link.lastSent()[0]);

  uint8_t f[FRAME_MAX];
  makeSelfInfo(f, "Alice");
  link.push(f, 69);
  client.loop();
  TEST_ASSERT_TRUE(client.isReady());
  TEST_ASSERT_NOT_NULL(client.selfInfo());
  TEST_ASSERT_EQUAL_STRING("Alice", client.selfInfo()->node_name);
}

void test_settings_set_radio_err_no_followup(void) {
  // setRadio ERR -> Failed and no APP_START follow-up.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);

  TEST_ASSERT_TRUE(client.setRadio(910525, 62500, 7, 5));
  client.loop();
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SET_RADIO_PARAMS, s[0]);
  TEST_ASSERT_EQUAL_HEX8(0xBD, s[1]); TEST_ASSERT_EQUAL_HEX8(0xE4, s[2]);
  TEST_ASSERT_EQUAL_HEX8(0x0D, s[3]); TEST_ASSERT_EQUAL_HEX8(0x00, s[4]);  // 910525 = 0x000DE4BD LE
  TEST_ASSERT_EQUAL_HEX8(0x24, s[5]); TEST_ASSERT_EQUAL_HEX8(0xF4, s[6]);  // 62500 = 0xF424 LE
  TEST_ASSERT_EQUAL_HEX8(0x00, s[7]); TEST_ASSERT_EQUAL_HEX8(0x00, s[8]);  // 62500 LE
  TEST_ASSERT_EQUAL_HEX8(7, s[9]);
  TEST_ASSERT_EQUAL_HEX8(5, s[10]);
  TEST_ASSERT_EQUAL_HEX8(0, s[11]);  // repeat off

  size_t sent_before = link.sentCount();
  static const uint8_t err[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
  link.push(err, sizeof(err));
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Failed, client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT(sent_before, link.sentCount());  // no follow-up sent
}

void test_settings_request_clock_and_now_unix(void) {
  // requestClock -> RESP_CODE_CURR_TIME; nowUnix() adds elapsed seconds.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_EQUAL_UINT32(0u, client.nowUnix());  // nothing answered yet

  TEST_ASSERT_TRUE(client.requestClock());
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_GET_DEVICE_TIME, link.lastSent()[0]);

  // 1000000 unix seconds = 0x000F4240 (MyMesh.cpp:1041-1046).
  uint8_t f[5] = { RESP_CODE_CURR_TIME, 0x40, 0x42, 0x0F, 0x00 };
  link.push(f, 5);
  client.loop();  // the reply is stamped with the time it arrives
  TEST_ASSERT_EQUAL_UINT32(1000000u, client.deviceTime());
  TEST_ASSERT_EQUAL_UINT32(1000000u, client.nowUnix());
  g_now += 50000;  // 50 s later
  TEST_ASSERT_EQUAL_UINT32(1000050u, client.nowUnix());
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);

  g_now += 3000;
  TEST_ASSERT_EQUAL_UINT32(1000053u, client.nowUnix());
}

void test_settings_set_clock_ok_updates_now_unix(void) {
  // setClock OK -> nowUnix() follows the time that was set (GPS clock).
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.setClock(1797226200u));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_SET_DEVICE_TIME, link.lastSent()[0]);
  TEST_ASSERT_EQUAL_UINT32(0u, client.nowUnix());  // not until the engine says OK
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT32(1797226200u, client.nowUnix());
  g_now += 2000;
  TEST_ASSERT_EQUAL_UINT32(1797226202u, client.nowUnix());
}

void test_settings_set_clock_slightly_behind_counts_as_done(void) {
  // The engine refuses a time earlier than its clock (MyMesh.cpp:1282). A few
  // seconds behind means the clock is already right: report Ok, not Failed.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  static const uint8_t err[] = { RESP_CODE_ERR, 6 };
  TEST_ASSERT_TRUE(client.setClock(1797226200u));  // clock known: 1797226200
  client.loop();
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  g_now += 10000;  // radio clock now 1797226210

  TEST_ASSERT_TRUE(client.setClock(1797226207u));  // 3 s behind
  client.loop();
  link.push(err, 2);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);

  TEST_ASSERT_TRUE(client.setClock(1797226100u));  // 110 s behind: a real failure
  client.loop();
  link.push(err, 2);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Failed, client.lastOp().result);
}

void test_settings_send_advert_frame_bytes(void) {
  // sendAdvert(true) -> CMD_SEND_SELF_ADVERT + 1; OK needs no follow-up.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);

  TEST_ASSERT_TRUE(client.sendAdvert(true));
  client.loop();
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_SELF_ADVERT, s[0]);
  TEST_ASSERT_EQUAL_HEX8(1, s[1]);

  size_t sent_before = link.sentCount();
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT(sent_before, link.sentCount());  // no APP_START follow-up

  TEST_ASSERT_TRUE(client.sendAdvert(false));
  client.loop();
  TEST_ASSERT_EQUAL_HEX8(0, link.lastSent()[1]);  // zero-hop only
}

// ---------------------------------------------------------------------------
// Path hash size setting (phase 5b-1)
// ---------------------------------------------------------------------------

void test_settings_set_path_hash_mode_ok(void) {
  // setPathHashMode(1) -> [CMD_SET_PATH_HASH_MODE, 0, 1]; on OK the cached
  // deviceInfo().path_hash_mode updates and no APP_START follow-up is sent.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);  // device info carries path_hash_mode 2
  TEST_ASSERT_EQUAL_UINT(2, client.deviceInfo()->path_hash_mode);

  TEST_ASSERT_TRUE(client.setPathHashMode(1));
  client.loop();  // flush the op
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Pending, client.lastOp().result);
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SET_PATH_HASH_MODE, s[0]);
  TEST_ASSERT_EQUAL_HEX8(0, s[1]);
  TEST_ASSERT_EQUAL_HEX8(1, s[2]);

  size_t sent_before = link.sentCount();
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT(1, client.deviceInfo()->path_hash_mode);
  TEST_ASSERT_EQUAL_UINT(sent_before, link.sentCount());  // no APP_START follow-up

  // Mode 3 would make the engine answer ERR: never queued.
  TEST_ASSERT_FALSE(client.setPathHashMode(3));
}

void test_settings_set_path_hash_mode_err_keeps_mode(void) {
  // ERR -> Failed, error set, and the stored mode stays at its old value.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);  // stored path_hash_mode is 2

  TEST_ASSERT_TRUE(client.setPathHashMode(0));
  client.loop();
  static const uint8_t err[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
  link.push(err, sizeof(err));
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Failed, client.lastOp().result);
  TEST_ASSERT_TRUE(strlen(client.lastError()) > 0);
  TEST_ASSERT_EQUAL_UINT(2, client.deviceInfo()->path_hash_mode);  // unchanged
}


// --- Repeater session ------------------------------------------------------------
static const uint8_t kRptKey[32] = {0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                    17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};

static void pushSent(FakeLink& link, uint32_t est_timeout_ms) {
  uint8_t f[10] = {RESP_CODE_SENT, 0, 0, 0, 0, 0};
  f[6] = est_timeout_ms & 0xFF; f[7] = (est_timeout_ms >> 8) & 0xFF;
  f[8] = (est_timeout_ms >> 16) & 0xFF; f[9] = (est_timeout_ms >> 24) & 0xFF;
  link.push(f, 10);
}

void test_repeater_login_ok_admin(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  const CompanionClient::OpStatus before = client.lastOp();
  TEST_ASSERT_TRUE(client.repeaterLogin(kRptKey, "secret"));
  TEST_ASSERT_EQUAL_UINT8(Session::LoggingIn, g_store.session.state);
  client.loop();
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_LOGIN, s[0]);
  TEST_ASSERT_EQUAL_MEMORY(kRptKey, s + 1, 32);
  TEST_ASSERT_EQUAL_MEMORY("secret", s + 33, 6);
  pushSent(link, 3000);
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(Session::LoggingIn, g_store.session.state);
  // New-style login OK: perms (is_admin) = 1.
  uint8_t ok[14] = {PUSH_CODE_LOGIN_SUCCESS, 1};
  memcpy(ok + 2, kRptKey, 6);
  link.push(ok, 14);
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(Session::LoggedIn, g_store.session.state);
  TEST_ASSERT_TRUE(g_store.session.admin);
  // lastOp() untouched by repeater ops.
  TEST_ASSERT_EQUAL_UINT32(before.seq, client.lastOp().seq);
}

void test_repeater_login_fail_and_other_prefix_ignored(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  client.repeaterLogin(kRptKey, "");
  client.loop();
  pushSent(link, 3000);
  client.loop();
  uint8_t other[8] = {PUSH_CODE_LOGIN_SUCCESS, 1, 9, 9, 9, 9, 9, 9};
  link.push(other, 8);
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(Session::LoggingIn, g_store.session.state);
  uint8_t fail[8] = {PUSH_CODE_LOGIN_FAIL, 0};
  memcpy(fail + 2, kRptKey, 6);
  link.push(fail, 8);
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(Session::LoginFailed, g_store.session.state);
  TEST_ASSERT_FALSE(g_store.session.admin);
}

void test_repeater_login_timeout(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  client.repeaterLogin(kRptKey, "pw");
  client.loop();
  pushSent(link, 2000);
  client.loop();
  g_now += 2000 + 4000 + CompanionClient::kRemoteMinWaitMs;  // past min wait
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(Session::LoginTimeout, g_store.session.state);
}

void test_repeater_status(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.repeaterStatus(kRptKey));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_STATUS_REQ, link.lastSent()[0]);
  pushSent(link, 3000);
  client.loop();
  TEST_ASSERT_TRUE(g_store.session.status_pending);
  uint8_t f[8 + 56] = {PUSH_CODE_STATUS_RESPONSE, 0};
  memcpy(f + 2, kRptKey, 6);
  f[8] = 0xD2; f[9] = 0x0F;     // 4050 mV
  f[12] = 0x90; f[13] = 0xFF;   // noise -112
  f[8 + 20] = 0x10; f[8 + 21] = 0x0E;  // uptime 3600 s
  link.push(f, sizeof(f));
  uint32_t c0 = g_store.change_counter;
  client.loop();
  TEST_ASSERT_TRUE(g_store.session.has_status);
  TEST_ASSERT_FALSE(g_store.session.status_pending);
  TEST_ASSERT_EQUAL_UINT16(4050, g_store.session.status.batt_mv);
  TEST_ASSERT_EQUAL_INT16(-112, g_store.session.status.noise_floor);
  TEST_ASSERT_EQUAL_UINT32(3600, g_store.session.status.uptime_secs);
  TEST_ASSERT_TRUE(g_store.change_counter != c0);
}

void test_repeater_cli_reply_goes_to_session_not_chats(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.repeaterCommand(kRptKey, "ver"));
  client.loop();
  const uint8_t* s = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_SEND_TXT_MSG, s[0]);
  TEST_ASSERT_EQUAL_UINT(1, s[1]);  // TXT_TYPE_CLI_DATA
  TEST_ASSERT_EQUAL_MEMORY(kRptKey, s + 7, 6);
  TEST_ASSERT_EQUAL_MEMORY("ver", s + 13, 3);
  pushSent(link, 3000);
  client.loop();
  TEST_ASSERT_TRUE(g_store.session.cli_pending);
  // Reply arrives through a sync.
  uint8_t w[1] = {PUSH_CODE_MSG_WAITING};
  link.push(w, 1);
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_SYNC_NEXT_MESSAGE, link.lastSent()[0]);
  uint8_t m[40] = {RESP_CODE_CONTACT_MSG_RECV_V3, 20, 0, 0};
  memcpy(m + 4, kRptKey, 6);
  m[10] = 0; m[11] = 1;  // path_len, TXT_TYPE_CLI_DATA
  memcpy(m + 16, "v1.11.0", 7);
  link.push(m, 23);
  client.loop();
  uint8_t end[1] = {RESP_CODE_NO_MORE_MESSAGES};
  link.push(end, 1);
  client.loop();
  TEST_ASSERT_FALSE(g_store.session.cli_pending);
  TEST_ASSERT_EQUAL_UINT(2, g_store.session.cliCount());
  TEST_ASSERT_EQUAL_STRING("> ver", g_store.session.cliLine(0));
  TEST_ASSERT_EQUAL_STRING("v1.11.0", g_store.session.cliLine(1));
  TEST_ASSERT_EQUAL_UINT32(0, g_store.totalUnread());  // not a chat message
}

void test_session_switch_clears(void) {
  Session se;
  uint8_t a[6] = {1, 2, 3, 4, 5, 6}, b[6] = {9, 9, 9, 9, 9, 9};
  se.begin(a);
  se.addCli("x");
  se.state = Session::LoggedIn;
  se.begin(a);
  TEST_ASSERT_EQUAL_UINT(1, se.cliCount());
  se.begin(b);
  TEST_ASSERT_EQUAL_UINT(0, se.cliCount());
  TEST_ASSERT_EQUAL_UINT8(Session::Idle, se.state);
  for (int i = 0; i < 20; i++) { char l[8]; snprintf(l, sizeof(l), "%d", i); se.addCli(l); }
  TEST_ASSERT_EQUAL_UINT(kCliLines, se.cliCount());
  TEST_ASSERT_EQUAL_STRING("8", se.cliLine(0));
  TEST_ASSERT_EQUAL_STRING("19", se.cliLine(kCliLines - 1));
}


// --- Contact management -------------------------------------------------------------
static void okReply(FakeLink& link) { static const uint8_t ok[] = {RESP_CODE_OK}; link.push(ok, 1); }

void test_contact_remove_reset_add(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  cm::proto::Contact c = {};
  memcpy(c.pub_key, kRptKey, 32);
  snprintf(c.name, sizeof(c.name), "Tower");
  c.type = 2;
  c.out_path_len = 2;
  g_store.upsertContact(c);
  TEST_ASSERT_TRUE(g_store.findContactByPrefix(kRptKey, 32) >= 0);

  // Reset path.
  TEST_ASSERT_TRUE(client.resetPath(kRptKey));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_RESET_PATH, link.lastSent()[0]);
  TEST_ASSERT_EQUAL_MEMORY(kRptKey, link.lastSent() + 1, 32);
  okReply(link);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);
  TEST_ASSERT_EQUAL_UINT8(0xFF, g_store.contact(g_store.findContactByPrefix(kRptKey, 32)).out_path_len);

  // Share (zero hop).
  TEST_ASSERT_TRUE(client.shareContact(kRptKey));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_SHARE_CONTACT, link.lastSent()[0]);
  okReply(link);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);

  // Remove: the store follows on OK only.
  TEST_ASSERT_TRUE(client.removeContact(kRptKey));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_REMOVE_CONTACT, link.lastSent()[0]);
  TEST_ASSERT_TRUE(g_store.findContactByPrefix(kRptKey, 32) >= 0);
  okReply(link);
  client.loop();
  TEST_ASSERT_EQUAL_INT(-1, g_store.findContactByPrefix(kRptKey, 32));

  // Add from a link.
  TEST_ASSERT_TRUE(client.addContact(kRptKey, 1, "Alice"));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_ADD_UPDATE_CONTACT, link.lastSent()[0]);
  TEST_ASSERT_EQUAL_UINT(1, link.lastSent()[33]);
  okReply(link);
  client.loop();
  int i = g_store.findContactByPrefix(kRptKey, 32);
  TEST_ASSERT_TRUE(i >= 0);
  TEST_ASSERT_EQUAL_STRING("Alice", g_store.contact(i).name);
  TEST_ASSERT_EQUAL_UINT8(1, g_store.contact(i).type);
  TEST_ASSERT_FALSE(client.addContact(kRptKey, 1, ""));
}

void test_contact_op_error(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.removeContact(kRptKey));
  client.loop();
  static const uint8_t err[] = {RESP_CODE_ERR, 2};
  link.push(err, 2);
  client.loop();
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Failed, client.lastOp().result);
}

void test_set_manual_add_followup(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.setManualAdd(true));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_SET_OTHER_PARAMS, link.lastSent()[0]);
  TEST_ASSERT_EQUAL_UINT(1, link.lastSent()[1]);
  okReply(link);
  client.loop();
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_APP_START, link.lastSent()[0]);  // refreshes self info
}


// --- Contact list limits ---------------------------------------------------------

static size_t makeNewAdvert(uint8_t* f, uint8_t key0, const char* name) {
  makeContact(f, key0, name);
  f[0] = PUSH_CODE_NEW_ADVERT;
  f[35] = 2;  // out_path_len: heard over 2 hops
  return 148;
}

void test_new_advert_not_added_goes_to_heard_list(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 1);
  TEST_ASSERT_EQUAL_UINT(1, g_store.contactCount());
  const size_t sent = link.sentCount();
  uint8_t f[FRAME_MAX];
  link.push(f, makeNewAdvert(f, 0x80, "Hilltop"));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(sent, link.sentCount());      // NEW_ADVERT = not added: no lookup
  TEST_ASSERT_EQUAL_UINT(1, g_store.contactCount());
  TEST_ASSERT_EQUAL_UINT(1, g_store.discoveredCount());
  TEST_ASSERT_EQUAL_STRING("Hilltop", g_store.discovered(0).name);
  TEST_ASSERT_EQUAL_UINT8(2, g_store.discovered(0).path_len);
  link.push(f, makeNewAdvert(f, 0x80, "Hilltop"));       // heard again: refreshed, no duplicate
  client.loop();
  TEST_ASSERT_EQUAL_UINT(1, g_store.discoveredCount());
}

static void pushAdvert(FakeLink& link, uint8_t key0) {
  uint8_t f[33];
  f[0] = PUSH_CODE_ADVERT;
  for (int i = 0; i < 32; i++) f[1 + i] = (uint8_t)(key0 + i);
  link.push(f, 33);
}

void test_advert_push_adds_auto_added_contact(void) {
  // The bug a tester hit: repeaters the engine auto-added only showed up
  // after a reboot, because it announces them with PUSH_CODE_ADVERT.
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  pushAdvert(link, 0x80);
  pushAdvert(link, 0x80);  // a repeat while the lookup is queued: no second lookup
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_GET_CONTACT_BY_KEY, link.lastSent()[0]);
  TEST_ASSERT_EQUAL_UINT8(0x80, link.lastSent()[1]);
  uint8_t f[FRAME_MAX];
  makeContact(f, 0x80, "Hilltop RPT");
  f[33] = 2;  // repeater
  link.push(f, 148);
  client.loop();
  TEST_ASSERT_EQUAL_UINT(1, g_store.contactCount());
  TEST_ASSERT_EQUAL_UINT8(2, g_store.contact(0).type);
  // A known contact's advert refreshes its record (new last-heard time).
  link.sent_count = 0;  // (the fake link only records 16 frames)
  const size_t sent = link.sentCount();
  pushAdvert(link, 0x80);
  client.loop();
  TEST_ASSERT_EQUAL_UINT(sent + 1, link.sentCount());
  f[132] = 0x10;  // last_advert changed
  link.push(f, 148);
  client.loop();
  TEST_ASSERT_EQUAL_UINT32(0x10, g_store.contact(0).last_advert);
  TEST_ASSERT_EQUAL_UINT(sent + 1, link.sentCount());
}

void test_contact_overwritten_and_full(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 2);
  TEST_ASSERT_EQUAL_UINT(2, g_store.contactCount());
  uint8_t f[FRAME_MAX];
  f[0] = PUSH_CODE_CONTACT_DELETED;
  for (int i = 0; i < 32; i++) f[1 + i] = (uint8_t)(0x10 + i);  // first contact
  link.push(f, 33);
  client.loop();
  TEST_ASSERT_EQUAL_UINT(1, g_store.contactCount());
  TEST_ASSERT_EQUAL_INT(-1, g_store.findContactByPrefix(&f[1], 32));

  f[0] = PUSH_CODE_CONTACTS_FULL;
  link.push(f, 1);
  client.loop();
  TEST_ASSERT_TRUE(g_store.contacts_full);
  uint8_t key[32];
  for (int i = 0; i < 32; i++) key[i] = (uint8_t)(0x20 + i);
  TEST_ASSERT_TRUE(client.removeContact(key));
  client.loop();
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_FALSE(g_store.contacts_full);  // room again
}

void test_set_favorite_keeps_route(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 1);
  uint8_t key[32];
  for (int i = 0; i < 32; i++) key[i] = (uint8_t)(0x10 + i);
  TEST_ASSERT_TRUE(client.setFavorite(key, true));
  client.loop();
  TEST_ASSERT_EQUAL_UINT(CMD_GET_CONTACT_BY_KEY, link.lastSent()[0]);
  uint8_t f[FRAME_MAX];
  makeContact(f, 0x10, "Alice");
  f[34] = 0x04;               // some other flag bit stays as is
  f[35] = 3;                  // route: 3 hops
  f[36] = 0xAA; f[37] = 0xBB; f[38] = 0xCC;
  f[144] = 0x78; f[145] = 0x56; f[146] = 0x34; f[147] = 0x12;  // lastmod
  link.push(f, 148);
  client.loop();
  const uint8_t* w = link.lastSent();
  TEST_ASSERT_EQUAL_UINT(CMD_ADD_UPDATE_CONTACT, w[0]);
  TEST_ASSERT_EQUAL_UINT8(0x05, w[34]);
  TEST_ASSERT_EQUAL_UINT8(3, w[35]);
  TEST_ASSERT_EQUAL_UINT8(0xBB, w[37]);
  TEST_ASSERT_EQUAL_STRING("Alice", (const char*)&w[100]);
  TEST_ASSERT_EQUAL_UINT8(0x12, w[147]);  // lastmod kept: overwrite order unchanged
  TEST_ASSERT_FALSE(g_store.contact(0).favorite());
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_TRUE(g_store.contact(0).favorite());
  TEST_ASSERT_EQUAL(CompanionClient::OpStatus::Result::Ok, client.lastOp().result);

  TEST_ASSERT_TRUE(client.setFavorite(key, false));
  client.loop();
  f[34] = 0x05;
  link.push(f, 148);
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(0x04, link.lastSent()[34]);
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_FALSE(g_store.contact(0).favorite());
}

void test_autoadd_get_and_set(void) {
  FakeLink link;
  CompanionClient client(link, g_store, fakeNow);
  connectReady(link, client, 0, 0, 0);
  TEST_ASSERT_TRUE(client.hasAutoAdd());
  TEST_ASSERT_EQUAL_UINT8(0, client.autoAddConfig());
  TEST_ASSERT_TRUE(client.setAutoAdd(AUTOADD_OVERWRITE_OLDEST | AUTOADD_CHAT, 3));
  client.loop();
  const uint8_t* w = link.lastSent();
  TEST_ASSERT_EQUAL_UINT8(CMD_SET_AUTOADD_CONFIG, w[0]);
  TEST_ASSERT_EQUAL_UINT8(0x03, w[1]);
  TEST_ASSERT_EQUAL_UINT8(3, w[2]);
  static const uint8_t ok[] = { RESP_CODE_OK };
  link.push(ok, 1);
  client.loop();
  TEST_ASSERT_EQUAL_UINT8(0x03, client.autoAddConfig());
  TEST_ASSERT_EQUAL_UINT8(3, client.autoAddMaxHops());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_connect_full);
  RUN_TEST(test_connect_command_retry);
  RUN_TEST(test_msg_waiting_triggers_sync);
  RUN_TEST(test_send_channel_ok);
  RUN_TEST(test_send_direct_then_delivered);
  RUN_TEST(test_send_err_failed);
  RUN_TEST(test_send_queued_during_sync);
  RUN_TEST(test_fixA_send_timeout_no_retry);
  RUN_TEST(test_fixB_sync_timeout_ends_sync);
  RUN_TEST(test_settings_set_nodename_ok_then_appstart);
  RUN_TEST(test_settings_set_radio_err_no_followup);
  RUN_TEST(test_settings_request_clock_and_now_unix);
  RUN_TEST(test_settings_set_clock_ok_updates_now_unix);
  RUN_TEST(test_settings_set_clock_slightly_behind_counts_as_done);
  RUN_TEST(test_settings_send_advert_frame_bytes);
  RUN_TEST(test_settings_set_path_hash_mode_ok);
  RUN_TEST(test_settings_set_path_hash_mode_err_keeps_mode);
  RUN_TEST(test_repeater_login_ok_admin);
  RUN_TEST(test_repeater_login_fail_and_other_prefix_ignored);
  RUN_TEST(test_repeater_login_timeout);
  RUN_TEST(test_repeater_status);
  RUN_TEST(test_repeater_cli_reply_goes_to_session_not_chats);
  RUN_TEST(test_session_switch_clears);
  RUN_TEST(test_contact_remove_reset_add);
  RUN_TEST(test_contact_op_error);
  RUN_TEST(test_set_manual_add_followup);
  RUN_TEST(test_new_advert_not_added_goes_to_heard_list);
  RUN_TEST(test_advert_push_adds_auto_added_contact);
  RUN_TEST(test_contact_overwritten_and_full);
  RUN_TEST(test_set_favorite_keeps_route);
  RUN_TEST(test_autoadd_get_and_set);
  return UNITY_END();
}