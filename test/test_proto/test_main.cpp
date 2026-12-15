// Unity tests for the companion protocol layer (src/proto).
// Every expected byte array below is derived from how MyMesh.cpp (companion-v1.19.0,
// examples/companion_radio/) WRITES or PARSES that frame; the MyMesh.cpp line that
// defines the layout is named in a comment above each array.
#include <unity.h>
#include <string.h>
#include "proto/codes.h"
#include "proto/frames.h"

using namespace cm::proto;

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------
// Builders
// ---------------------------------------------------------------------------

void test_build_app_start(void) {
  // MyMesh.cpp:1065-1069 - CMD_APP_START + 7 reserved bytes + app name (no NUL).
  static const uint8_t expected[] = {
    CMD_APP_START, 0, 0, 0, 0, 0, 0, 0,
    'C', 'a', 'r', 'd', 'M', 'e', 's', 'h'
  };
  uint8_t out[FRAME_MAX];
  size_t len = buildAppStart(out, FRAME_MAX, "CardMesh");
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_device_query(void) {
  // MyMesh.cpp:1045-1046 - CMD_DEVICE_QUERY + one app-protocol-version byte.
  static const uint8_t expected[] = { CMD_DEVICE_QUERY, APP_PROTOCOL_VER };
  uint8_t out[FRAME_MAX];
  size_t len = buildDeviceQuery(out, FRAME_MAX, APP_PROTOCOL_VER);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_get_contacts(void) {
  // MyMesh.cpp:1229-1237 - CMD_GET_CONTACTS + 4-byte little-endian 'since' filter.
  static const uint8_t expected[] = { CMD_GET_CONTACTS, 0x78, 0x56, 0x34, 0x12 };
  uint8_t out[FRAME_MAX];
  size_t len = buildGetContacts(out, FRAME_MAX, 0x12345678u);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_get_channel(void) {
  // MyMesh.cpp:1743-1744 - CMD_GET_CHANNEL + one channel index byte (len >= 2).
  static const uint8_t expected[] = { CMD_GET_CHANNEL, 2 };
  uint8_t out[FRAME_MAX];
  size_t len = buildGetChannel(out, FRAME_MAX, 2);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_set_channel(void) {
  // MyMesh.cpp:1760-1765 - CMD_SET_CHANNEL + idx + 32-byte name field + 16-byte key.
  static const uint8_t key16[16] = {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
    0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF
  };
  uint8_t expected[50];
  expected[0] = CMD_SET_CHANNEL;
  expected[1] = 1;
  memset(&expected[2], 0, 32);          // strzcpy: NUL-padded 32-byte name field
  memcpy(&expected[2], "Alice", 5);
  memcpy(&expected[34], key16, 16);
  uint8_t out[FRAME_MAX];
  size_t len = buildSetChannel(out, FRAME_MAX, 1, "Alice", key16);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_send_channel_text(void) {
  // MyMesh.cpp:1167-1176 - CMD_SEND_CHANNEL_TXT_MSG, txt_type, channel_idx,
  // 4-byte timestamp, text (len >= 7 header).
  static const uint8_t expected[] = {
    CMD_SEND_CHANNEL_TXT_MSG, 0 /* TXT_TYPE_PLAIN */, 2,
    0x04, 0x03, 0x02, 0x01,             // timestamp 0x01020304, little-endian
    'h', 'i'
  };
  uint8_t out[FRAME_MAX];
  size_t len = buildSendChannelText(out, FRAME_MAX, 2, 0x01020304u, "hi");
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
  // Too-small capacity must return 0.
  TEST_ASSERT_EQUAL_UINT(0, buildSendChannelText(out, 8, 2, 0, "hi"));
}

void test_build_send_text(void) {
  // MyMesh.cpp:1121-1135 - CMD_SEND_TXT_MSG, txt_type, attempt, 4-byte timestamp,
  // 6-byte public key prefix, text (len >= 14 header).
  static const uint8_t prefix6[6] = { 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6 };
  static const uint8_t expected[] = {
    CMD_SEND_TXT_MSG, 0 /* TXT_TYPE_PLAIN */, 0,
    0x44, 0x33, 0x22, 0x11,             // timestamp 0x11223344, little-endian
    0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6,
    'y', 'o'
  };
  uint8_t out[FRAME_MAX];
  size_t len = buildSendText(out, FRAME_MAX, prefix6, 0x11223344u, "yo", 0);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_sync_next_message(void) {
  // MyMesh.cpp:1406 - CMD_SYNC_NEXT_MESSAGE with no payload.
  static const uint8_t expected[] = { CMD_SYNC_NEXT_MESSAGE };
  uint8_t out[FRAME_MAX];
  size_t len = buildSyncNextMessage(out, FRAME_MAX);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_get_batt_and_storage(void) {
  // MyMesh.cpp:1508 - CMD_GET_BATT_AND_STORAGE with no payload.
  static const uint8_t expected[] = { CMD_GET_BATT_AND_STORAGE };
  uint8_t out[FRAME_MAX];
  size_t len = buildGetBattAndStorage(out, FRAME_MAX);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

// ---------------------------------------------------------------------------
// Parsers. Each frame is laid out exactly as MyMesh.cpp writes it.
// ---------------------------------------------------------------------------

void test_parse_ok(void) {
  // MyMesh.cpp:153-157 - writeOKFrame: a single RESP_CODE_OK byte.
  static const uint8_t frame[] = { RESP_CODE_OK };
  TEST_ASSERT_TRUE(parseOk(frame, sizeof(frame)));
  static const uint8_t wrong[] = { RESP_CODE_ERR };
  TEST_ASSERT_FALSE(parseOk(wrong, sizeof(wrong)));
  TEST_ASSERT_FALSE(parseOk(frame, 0));  // too short
}

void test_parse_err(void) {
  // MyMesh.cpp:158-163 - writeErrFrame: RESP_CODE_ERR + err code byte.
  static const uint8_t frame[] = { RESP_CODE_ERR, ERR_CODE_NOT_FOUND };
  Err err;
  TEST_ASSERT_TRUE(parseErr(frame, sizeof(frame), err));
  TEST_ASSERT_EQUAL_UINT(ERR_CODE_NOT_FOUND, err.err_code);
  TEST_ASSERT_FALSE(parseErr(frame, 1, err));  // too short
}

void test_parse_sent(void) {
  // MyMesh.cpp:1156-1160 - RESP_CODE_SENT, flood flag, expected_ack u32, est_timeout u32.
  static const uint8_t frame[] = {
    RESP_CODE_SENT, 1,
    0x78, 0x56, 0x34, 0x12,             // expected_ack = 0x12345678
    0xE8, 0x03, 0x00, 0x00              // est_timeout = 1000
  };
  Sent sent;
  TEST_ASSERT_TRUE(parseSent(frame, sizeof(frame), sent));
  TEST_ASSERT_TRUE(sent.sent_flood);
  TEST_ASSERT_EQUAL_UINT32(0x12345678u, sent.expected_ack);
  TEST_ASSERT_EQUAL_UINT32(1000u, sent.est_timeout);
  TEST_ASSERT_FALSE(parseSent(frame, 9, sent));  // too short
}

void test_parse_device_info(void) {
  // MyMesh.cpp:1049-1063 - 82 bytes: code, fw ver code, max_contacts/2, max_channels,
  // ble_pin u32, build_date[12], manufacturer[40], fw_version[20], repeat, hash mode.
  uint8_t frame[82];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_DEVICE_INFO;
  frame[1] = 2;                          // FIRMWARE_VER_CODE (:1050)
  frame[2] = 50;                         // MAX_CONTACTS / 2 (:1051)
  frame[3] = 40;                         // MAX_GROUP_CHANNELS (:1052)
  frame[4] = 0x34; frame[5] = 0x12;      // ble_pin = 0x1234, little-endian (:1053)
  memcpy(&frame[8], "01234567890", 11);  // build_date, 12-byte zero-padded field (:1055-1057)
  memcpy(&frame[20], "M5Stack", 7);      // manufacturer, 40-byte field (:1058)
  memcpy(&frame[60], "cardmesh-v0.0.1", 15);  // fw_version, 20-byte field (:1060)
  frame[80] = 1;                         // repeat_en (:1062)
  frame[81] = 2;                         // path_hash_mode (:1063)
  DeviceInfo info;
  TEST_ASSERT_TRUE(parseDeviceInfo(frame, sizeof(frame), info));
  TEST_ASSERT_EQUAL_UINT(2, info.firmware_ver_code);
  TEST_ASSERT_EQUAL_UINT(50, info.max_contacts);
  TEST_ASSERT_EQUAL_UINT(40, info.max_group_channels);
  TEST_ASSERT_EQUAL_UINT32(0x1234u, info.ble_pin);
  TEST_ASSERT_EQUAL_STRING("01234567890", info.firmware_build_date);
  TEST_ASSERT_EQUAL_STRING("M5Stack", info.manufacturer);
  TEST_ASSERT_EQUAL_STRING("cardmesh-v0.0.1", info.firmware_version);
  TEST_ASSERT_EQUAL_UINT(1, info.repeat_enabled);
  TEST_ASSERT_EQUAL_UINT(2, info.path_hash_mode);
  TEST_ASSERT_TRUE(info.has_path_hash_mode);
  TEST_ASSERT_FALSE(parseDeviceInfo(frame, 79, info));  // too short
}

void test_parse_device_info_old_firmware(void) {
  // Firmware before v10 sends only the 80 base bytes: no repeat / path-hash
  // tail. It parses fine; has_path_hash_mode is false and mode reads as 0.
  uint8_t frame[80];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_DEVICE_INFO;
  frame[1] = 1;                          // older firmware ver code
  frame[2] = 50;
  frame[3] = 8;
  frame[60] = 'v'; frame[61] = '1'; frame[62] = '0';
  DeviceInfo info;
  memset(&info, 0xFF, sizeof(info));     // every field must be overwritten
  TEST_ASSERT_TRUE(parseDeviceInfo(frame, sizeof(frame), info));
  TEST_ASSERT_EQUAL_UINT(1, info.firmware_ver_code);
  TEST_ASSERT_EQUAL_STRING("v10", info.firmware_version);
  TEST_ASSERT_FALSE(info.has_path_hash_mode);
  TEST_ASSERT_EQUAL_UINT(0, info.repeat_enabled);
  TEST_ASSERT_EQUAL_UINT(0, info.path_hash_mode);
  // An 81-byte frame also parses: the extra byte is simply ignored.
  TEST_ASSERT_TRUE(parseDeviceInfo(frame, 81, info));
  TEST_ASSERT_FALSE(info.has_path_hash_mode);
}

void test_parse_self_info(void) {
  // MyMesh.cpp:1074-1105 - 58 fixed bytes, then the node name.
  uint8_t frame[69];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_SELF_INFO;
  frame[1] = 1;                          // adv_type (:1075)
  frame[2] = 22;                         // tx_power_dbm (:1076)
  frame[3] = 22;                         // max_lora_tx_power (:1077)
  for (int i = 0; i < 32; i++) frame[4 + i] = (uint8_t)(0xC0 + i);  // pub_key (:1078-1079)
  frame[36] = 0x04; frame[37] = 0x03; frame[38] = 0x02; frame[39] = 0x01;  // lat (:1084-1085)
  frame[40] = 0x08; frame[41] = 0x07; frame[42] = 0x06; frame[43] = 0x05;  // lon (:1086-1087)
  frame[44] = 1;                         // multi_acks (:1088)
  frame[45] = 0;                         // advert_loc_policy (:1089)
  frame[46] = 0x25;                      // telemetry_modes (:1090-1091)
  frame[47] = 1;                         // manual_add_contacts (:1092)
  frame[48] = 0xE8; frame[49] = 0x03;    // freq_khz = 1000 (:1094-1096)
  frame[52] = 0x24; frame[53] = 0xF4;    // bw_hz = 62500 (:1097-1099)
  frame[56] = 7;                         // sf (:1100)
  frame[57] = 5;                         // cr (:1101)
  memcpy(&frame[58], "N0CALL-TEST", 11); // node_name (:1103-1105)
  SelfInfo info;
  TEST_ASSERT_TRUE(parseSelfInfo(frame, sizeof(frame), info));
  TEST_ASSERT_EQUAL_UINT(1, info.adv_type);
  TEST_ASSERT_EQUAL_INT(22, info.tx_power_dbm);
  TEST_ASSERT_EQUAL_UINT8(0xC0, info.pub_key[0]);
  TEST_ASSERT_EQUAL_UINT8(0xDF, info.pub_key[31]);
  TEST_ASSERT_EQUAL_INT32(0x01020304, info.lat);
  TEST_ASSERT_EQUAL_INT32(0x05060708, info.lon);
  TEST_ASSERT_EQUAL_UINT(1, info.multi_acks);
  TEST_ASSERT_EQUAL_UINT(0x25, info.telemetry_modes);
  TEST_ASSERT_EQUAL_UINT32(1000u, info.freq_khz);
  TEST_ASSERT_EQUAL_UINT32(62500u, info.bw_hz);
  TEST_ASSERT_EQUAL_UINT(7, info.sf);
  TEST_ASSERT_EQUAL_UINT(5, info.cr);
  TEST_ASSERT_EQUAL_STRING("N0CALL-TEST", info.node_name);
  TEST_ASSERT_FALSE(parseSelfInfo(frame, 57, info));  // too short
}

void test_parse_contact(void) {
  // MyMesh.cpp:171-191 (writeContactRespFrame) - 148 bytes: code, pub_key[32],
  // type, flags, out_path_len, out_path[64], name[32], 4 x u32 timestamps/GPS.
  uint8_t frame[148];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_CONTACT;
  for (int i = 0; i < 32; i++) frame[1 + i] = (uint8_t)(0x10 + i);  // pub_key (:174-175)
  frame[33] = 1;                          // type (:176)
  frame[34] = 2;                          // flags (:177)
  frame[35] = 3;                          // out_path_len (:178)
  memcpy(&frame[36], "\x01\x02\x03", 3);  // out_path, 64-byte field (:179-180)
  memcpy(&frame[100], "N0CALL", 6);       // name, 32-byte strzcpy field (:181-182)
  frame[132] = 0x01;                      // last_advert_timestamp (:183-184)
  frame[136] = 0x02;                      // gps_lat (:185-186)
  frame[140] = 0x03;                      // gps_lon (:187-188)
  frame[144] = 0x04;                      // lastmod (:189-190)
  Contact contact;
  TEST_ASSERT_TRUE(parseContact(frame, sizeof(frame), contact));
  TEST_ASSERT_EQUAL_UINT8(0x10, contact.pub_key[0]);
  TEST_ASSERT_EQUAL_UINT8(0x2F, contact.pub_key[31]);
  TEST_ASSERT_EQUAL_UINT(1, contact.type);
  TEST_ASSERT_EQUAL_UINT(2, contact.flags);
  TEST_ASSERT_EQUAL_UINT(3, contact.out_path_len);
  TEST_ASSERT_EQUAL_UINT8(0x02, contact.out_path[1]);
  TEST_ASSERT_EQUAL_STRING("N0CALL", contact.name);
  TEST_ASSERT_EQUAL_UINT32(1u, contact.last_advert_timestamp);
  TEST_ASSERT_EQUAL_INT32(2, contact.gps_lat);
  TEST_ASSERT_EQUAL_INT32(3, contact.gps_lon);
  TEST_ASSERT_EQUAL_UINT32(4u, contact.lastmod);
  TEST_ASSERT_FALSE(parseContact(frame, 147, contact));  // too short
}

void test_parse_channel_info(void) {
  // MyMesh.cpp:1748-1753 - RESP_CODE_CHANNEL_INFO, idx, name[32], secret[16] = 50 bytes.
  uint8_t frame[50];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_CHANNEL_INFO;
  frame[1] = 1;                           // idx (:1749)
  memcpy(&frame[2], "Alice", 5);          // name, 32-byte field (:1750-1751)
  for (int i = 0; i < 16; i++) frame[34 + i] = (uint8_t)(0xA0 + i);  // secret (:1752-1753)
  ChannelInfo info;
  TEST_ASSERT_TRUE(parseChannelInfo(frame, sizeof(frame), info));
  TEST_ASSERT_EQUAL_UINT(1, info.idx);
  TEST_ASSERT_EQUAL_STRING("Alice", info.name);
  TEST_ASSERT_EQUAL_UINT8(0xA0, info.secret[0]);
  TEST_ASSERT_EQUAL_UINT8(0xAF, info.secret[15]);
  TEST_ASSERT_FALSE(parseChannelInfo(frame, 49, info));  // too short
}

void test_parse_channel_msg(void) {
  // MyMesh.cpp:547-568 - V3: code, snr, 0, 0, idx, path_len, TXT_TYPE_PLAIN, ts u32, text.
  // Plain (ver < 3): code, idx, path_len, txt_type, ts u32, text.
  static const uint8_t frame_v3[] = {
    RESP_CODE_CHANNEL_MSG_RECV_V3,
    (int8_t)40, 0, 0,                     // snr * 4 + reserved (:549-552)
    2,                                    // channel_idx (:558)
    0xFF,                                 // path_len, not a flood route (:559)
    0,                                    // TXT_TYPE_PLAIN (:561)
    0x04, 0x03, 0x02, 0x01,              // timestamp (:562-563)
    'h', 'i'
  };
  ChannelMsg msg;
  TEST_ASSERT_TRUE(parseChannelMsg(frame_v3, sizeof(frame_v3), msg));
  TEST_ASSERT_TRUE(msg.has_snr);
  TEST_ASSERT_EQUAL_INT(40, msg.snr_q4);
  TEST_ASSERT_EQUAL_UINT(2, msg.channel_idx);
  TEST_ASSERT_EQUAL_UINT(0xFF, msg.path_len);
  TEST_ASSERT_EQUAL_UINT32(0x01020304u, msg.timestamp);
  TEST_ASSERT_EQUAL_STRING("hi", msg.text);

  static const uint8_t frame_plain[] = {
    RESP_CODE_CHANNEL_MSG_RECV,
    1, 0xFF, 0,                           // idx, path_len, txt_type (:554-561)
    0x08, 0x07, 0x06, 0x05,              // timestamp
    'x'
  };
  TEST_ASSERT_TRUE(parseChannelMsg(frame_plain, sizeof(frame_plain), msg));
  TEST_ASSERT_FALSE(msg.has_snr);
  TEST_ASSERT_EQUAL_UINT(1, msg.channel_idx);
  TEST_ASSERT_EQUAL_STRING("x", msg.text);

  TEST_ASSERT_FALSE(parseChannelMsg(frame_v3, 5, msg));  // too short V3
}

void test_parse_contact_msg(void) {
  // MyMesh.cpp:427-453 (queueMessage) - V3: code, snr, 0, 0, prefix[6], path_len,
  // txt_type, ts u32, [4 extra bytes if SIGNED_PLAIN], text. Plain: same without snr.
  // The 4 extra bytes come from the call site MyMesh.cpp:542 (sender_prefix, 4).
  static const uint8_t frame_v3_signed[] = {
    RESP_CODE_CONTACT_MSG_RECV_V3,
    (int8_t)44, 0, 0,                     // snr * 4 + reserved (:431-434)
    0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6,   // 6-byte sender prefix (:438-439)
    0xFF,                                 // path_len (:440)
    2,                                    // TXT_TYPE_SIGNED_PLAIN
    0x04, 0x03, 0x02, 0x01,              // sender_timestamp (:442-443)
    0xDE, 0xAD, 0xBE, 0xEF,              // 4 extra bytes, extra_len > 0 (:444-447)
    'h', 'i'
  };
  ContactMsg msg;
  TEST_ASSERT_TRUE(parseContactMsg(frame_v3_signed, sizeof(frame_v3_signed), msg));
  TEST_ASSERT_TRUE(msg.has_snr);
  TEST_ASSERT_EQUAL_INT(44, msg.snr_q4);
  TEST_ASSERT_EQUAL_UINT8(0xA1, msg.sender_prefix[0]);
  TEST_ASSERT_EQUAL_UINT8(0xA6, msg.sender_prefix[5]);
  TEST_ASSERT_EQUAL_UINT(0xFF, msg.path_len);
  TEST_ASSERT_EQUAL_UINT(2, msg.txt_type);
  TEST_ASSERT_EQUAL_UINT32(0x01020304u, msg.timestamp);
  TEST_ASSERT_EQUAL_STRING("hi", msg.text);  // the 4 extra bytes must be skipped

  static const uint8_t frame_plain[] = {
    RESP_CODE_CONTACT_MSG_RECV,
    0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6,
    0xFF, 0,                              // path_len, TXT_TYPE_PLAIN
    0x08, 0x07, 0x06, 0x05,
    'y'
  };
  TEST_ASSERT_TRUE(parseContactMsg(frame_plain, sizeof(frame_plain), msg));
  TEST_ASSERT_FALSE(msg.has_snr);
  TEST_ASSERT_EQUAL_STRING("y", msg.text);

  TEST_ASSERT_FALSE(parseContactMsg(frame_v3_signed, 9, msg));  // too short V3
}

// ---------------------------------------------------------------------------
// Regression tests for earlier parser fixes, one test each.
// ---------------------------------------------------------------------------

void test_fix1_parse_self_info_short_name(void) {
  // Fix 1: parseSelfInfo copies min(len - 58, 31) name bytes and NUL-terminates.
  // A 64-byte frame = 58 fixed + 6 name bytes ("N0CALL").
  uint8_t frame[64];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_SELF_INFO;
  memcpy(&frame[58], "N0CALL", 6);
  SelfInfo info;
  memset(&info, 0xFF, sizeof(info));  // node_name must be overwritten, not left dirty
  TEST_ASSERT_TRUE(parseSelfInfo(frame, sizeof(frame), info));
  TEST_ASSERT_EQUAL_STRING("N0CALL", info.node_name);
  TEST_ASSERT_EQUAL_UINT(0, (unsigned)info.node_name[6]);  // NUL right after the name
}

void test_fix2_build_send_text_empty(void) {
  // Fix 2: buildSendText returns 0 for empty text; MyMesh.cpp:1121 only accepts
  // len >= 14, so a 13-byte header-only frame would be rejected by the radio.
  static const uint8_t prefix6[6] = { 0, 0, 0, 0, 0, 0 };
  uint8_t out[FRAME_MAX];
  TEST_ASSERT_EQUAL_UINT(0, buildSendText(out, FRAME_MAX, prefix6, 0, "", 0));
}

void test_fix3_msg_parsers_zero_length(void) {
  // Fix 3: parseChannelMsg and parseContactMsg return false for len == 0
  // (they read f[0] before any length check would otherwise apply).
  uint8_t dummy = RESP_CODE_CHANNEL_MSG_RECV;
  ChannelMsg cmsg;
  ContactMsg pmsg;
  TEST_ASSERT_FALSE(parseChannelMsg(&dummy, 0, cmsg));
  TEST_ASSERT_FALSE(parseContactMsg(&dummy, 0, pmsg));
}

void test_fix4_device_info_ble_pin_little_endian(void) {
  // Fix 4: ble_pin is a uint32_t read little-endian, not 4 raw bytes.
  // Frame bytes 34 12 00 00 mean pin 0x00001234, not 0x34120000.
  uint8_t frame[82];
  memset(frame, 0, sizeof(frame));
  frame[0] = RESP_CODE_DEVICE_INFO;
  frame[4] = 0x34; frame[5] = 0x12; frame[6] = 0x00; frame[7] = 0x00;
  DeviceInfo info;
  TEST_ASSERT_TRUE(parseDeviceInfo(frame, sizeof(frame), info));
  TEST_ASSERT_EQUAL_UINT32(0x00001234u, info.ble_pin);
}

void test_fix5_app_protocol_ver(void) {
  // Fix 5: APP_PROTOCOL_VER = 3; MyMesh.cpp sends _V3 message frames only when
  // CMD_DEVICE_QUERY carried app_ver >= 3 (app_target_ver, MyMesh.cpp:1046, 430, 548).
  TEST_ASSERT_EQUAL_UINT(3, APP_PROTOCOL_VER);
}

// ---------------------------------------------------------------------------
// Phase 1c parsers: contacts stream, send confirmed, adverts.
// ---------------------------------------------------------------------------

void test_parse_contacts_start(void) {
  // MyMesh.cpp:1240-1246 - RESP_CODE_CONTACTS_START + total contact count u32.
  static const uint8_t frame[] = { RESP_CODE_CONTACTS_START, 0x02, 0x00, 0x00, 0x00 };
  uint32_t total = 0;
  TEST_ASSERT_TRUE(parseContactsStart(frame, sizeof(frame), total));
  TEST_ASSERT_EQUAL_UINT32(2u, total);
  static const uint8_t wrong[] = { RESP_CODE_END_OF_CONTACTS, 0, 0, 0, 0 };
  TEST_ASSERT_FALSE(parseContactsStart(wrong, sizeof(wrong), total));
  TEST_ASSERT_FALSE(parseContactsStart(frame, 4, total));  // too short
}

void test_parse_end_of_contacts(void) {
  // MyMesh.cpp:1290-1296 - RESP_CODE_END_OF_CONTACTS + most recent lastmod u32.
  static const uint8_t frame[] = {
    RESP_CODE_END_OF_CONTACTS,
    0x78, 0x56, 0x34, 0x12             // lastmod = 0x12345678
  };
  uint32_t lastmod = 0;
  TEST_ASSERT_TRUE(parseEndOfContacts(frame, sizeof(frame), lastmod));
  TEST_ASSERT_EQUAL_UINT32(0x12345678u, lastmod);
  static const uint8_t wrong[] = { RESP_CODE_CONTACTS_START, 0, 0, 0, 0 };
  TEST_ASSERT_FALSE(parseEndOfContacts(wrong, sizeof(wrong), lastmod));
  TEST_ASSERT_FALSE(parseEndOfContacts(frame, 4, lastmod));  // too short
}

void test_parse_send_confirmed(void) {
  // MyMesh.cpp:1444-1449 - PUSH_CODE_SEND_CONFIRMED + ack u32 + round_trip_ms u32.
  static const uint8_t frame[] = {
    PUSH_CODE_SEND_CONFIRMED,
    0x11, 0x22, 0x33, 0x44,            // ack = 0x44332211
    0xE8, 0x03, 0x00, 0x00             // round_trip_ms = 1000
  };
  uint32_t ack = 0, rt = 0;
  TEST_ASSERT_TRUE(parseSendConfirmed(frame, sizeof(frame), ack, rt));
  TEST_ASSERT_EQUAL_UINT32(0x44332211u, ack);
  TEST_ASSERT_EQUAL_UINT32(1000u, rt);
  static const uint8_t wrong[] = { PUSH_CODE_MSG_WAITING, 0, 0, 0, 0, 0, 0, 0, 0 };
  TEST_ASSERT_FALSE(parseSendConfirmed(wrong, sizeof(wrong), ack, rt));
  TEST_ASSERT_FALSE(parseSendConfirmed(frame, 8, ack, rt));  // too short
}

void test_parse_new_advert(void) {
  // MyMesh.cpp:383-395 - PUSH_CODE_NEW_ADVERT, same 148-byte layout as
  // RESP_CODE_CONTACT (writeContactRespFrame), only the code byte differs.
  uint8_t frame[148];
  memset(frame, 0, sizeof(frame));
  frame[0] = PUSH_CODE_NEW_ADVERT;
  for (int i = 0; i < 32; i++) frame[1 + i] = (uint8_t)(0xB0 + i);  // pub_key
  frame[33] = 2;                          // type
  frame[34] = 0;                          // flags
  frame[35] = 3;                          // out_path_len
  frame[36] = 0xAA; frame[37] = 0xBB; frame[38] = 0xCC;  // out_path
  memcpy(&frame[100], "Bob", 3);          // name, 32-byte field
  frame[132] = 0x01;                      // last_advert_timestamp = 1
  frame[144] = 0x2A;                      // lastmod = 42
  Contact c;
  TEST_ASSERT_TRUE(parseNewAdvert(frame, sizeof(frame), c));
  TEST_ASSERT_EQUAL_HEX8(0xB0, c.pub_key[0]);
  TEST_ASSERT_EQUAL_HEX8(0xCF, c.pub_key[31]);
  TEST_ASSERT_EQUAL_UINT(2, c.type);
  TEST_ASSERT_EQUAL_UINT(3, c.out_path_len);
  TEST_ASSERT_EQUAL_HEX8(0xCC, c.out_path[2]);
  TEST_ASSERT_EQUAL_STRING("Bob", c.name);
  TEST_ASSERT_EQUAL_UINT32(1u, c.last_advert_timestamp);
  TEST_ASSERT_EQUAL_UINT32(42u, c.lastmod);
  // A RESP_CODE_CONTACT frame must NOT parse as a new advert (and vice versa).
  frame[0] = RESP_CODE_CONTACT;
  TEST_ASSERT_FALSE(parseNewAdvert(frame, sizeof(frame), c));
  TEST_ASSERT_FALSE(parseNewAdvert(frame, 147, c));  // too short
}

void test_parse_advert(void) {
  // MyMesh.cpp:369-374 - PUSH_CODE_ADVERT + 32-byte pubkey.
  uint8_t frame[33];
  frame[0] = PUSH_CODE_ADVERT;
  for (int i = 0; i < 32; i++) frame[1 + i] = (uint8_t)(0xC0 + i);
  uint8_t key[32];
  TEST_ASSERT_TRUE(parseAdvert(frame, sizeof(frame), key));
  TEST_ASSERT_EQUAL_HEX8(0xC0, key[0]);
  TEST_ASSERT_EQUAL_HEX8(0xDF, key[31]);
  frame[0] = PUSH_CODE_NEW_ADVERT;  // wrong code
  TEST_ASSERT_FALSE(parseAdvert(frame, sizeof(frame), key));
  TEST_ASSERT_FALSE(parseAdvert(frame, 32, key));  // too short
}

void test_build_set_advert_name(void) {
  // MyMesh.cpp:1655-1667 - CMD_SET_ADVERT_NAME + name bytes, no NUL, max 31.
  static const uint8_t expected[] = { CMD_SET_ADVERT_NAME, 'A', 'l', 'i', 'c', 'e' };
  uint8_t out[FRAME_MAX];
  size_t len = buildSetAdvertName(out, FRAME_MAX, "Alice");
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
  TEST_ASSERT_EQUAL_UINT(0, buildSetAdvertName(out, FRAME_MAX, ""));       // empty
  TEST_ASSERT_EQUAL_UINT(0, buildSetAdvertName(out, FRAME_MAX, "0123456789012345678901234567890123"));  // >31
}

void test_build_set_radio_params(void) {
  // MyMesh.cpp:1670-1697 - freq u32 kHz + bw u32 Hz + sf + cr + repeat (0), all LE.
  static const uint8_t expected[] = {
    CMD_SET_RADIO_PARAMS,
    0xBD, 0xE4, 0x0D, 0x00,        // 910525 kHz = 0x000DE4BD
    0x24, 0xF4, 0x00, 0x00,        // 62500 Hz = 0x0000F424
    7, 5, 0
  };
  uint8_t out[FRAME_MAX];
  size_t len = buildSetRadioParams(out, FRAME_MAX, 910525, 62500, 7, 5);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_set_tx_power(void) {
  // MyMesh.cpp:1700-1707 - CMD_SET_RADIO_TX_POWER + one signed dBm byte.
  static const uint8_t expected[] = { CMD_SET_RADIO_TX_POWER, 22 };
  uint8_t out[FRAME_MAX];
  size_t len = buildSetTxPower(out, FRAME_MAX, 22);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
  static const uint8_t expected_neg[] = { CMD_SET_RADIO_TX_POWER, (uint8_t)(int8_t)-5 };
  len = buildSetTxPower(out, FRAME_MAX, -5);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected_neg), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_neg, out, len);
}

void test_build_set_path_hash_mode(void) {
  // CMD_SET_PATH_HASH_MODE + reserved 0 + mode byte: 0 = 1-byte, 1 = 2-byte,
  // 2 = 3-byte hash. The engine answers ERR for mode >= 3, so mode 3 is refused.
  uint8_t out[FRAME_MAX];
  static const uint8_t expected[] = { CMD_SET_PATH_HASH_MODE, 0, 1 };
  size_t len = buildSetPathHashMode(out, FRAME_MAX, 1);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
  static const uint8_t expected0[] = { CMD_SET_PATH_HASH_MODE, 0, 0 };
  len = buildSetPathHashMode(out, FRAME_MAX, 0);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected0), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected0, out, len);
  static const uint8_t expected2[] = { CMD_SET_PATH_HASH_MODE, 0, 2 };
  len = buildSetPathHashMode(out, FRAME_MAX, 2);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected2), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected2, out, len);
  TEST_ASSERT_EQUAL_UINT(0, buildSetPathHashMode(out, FRAME_MAX, 3));  // engine would ERR
  TEST_ASSERT_EQUAL_UINT(0, buildSetPathHashMode(out, 2, 0));          // cap too small
}

void test_build_device_time(void) {
  // MyMesh.cpp:1710-1723 - CMD_GET_DEVICE_TIME (no payload), CMD_SET_DEVICE_TIME + u32.
  uint8_t out[FRAME_MAX];
  size_t len = buildGetDeviceTime(out, FRAME_MAX);
  TEST_ASSERT_EQUAL_UINT(1, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_GET_DEVICE_TIME, out[0]);
  static const uint8_t expected[] = { CMD_SET_DEVICE_TIME, 0x78, 0x56, 0x34, 0x12 };
  len = buildSetDeviceTime(out, FRAME_MAX, 0x12345678u);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_build_send_self_advert(void) {
  // MyMesh.cpp:1718-1723 - CMD_SEND_SELF_ADVERT + flood flag (1 flood, 0 zero hop).
  uint8_t out[FRAME_MAX];
  static const uint8_t expected_flood[] = { CMD_SEND_SELF_ADVERT, 1 };
  static const uint8_t expected_local[] = { CMD_SEND_SELF_ADVERT, 0 };
  size_t len = buildSendSelfAdvert(out, FRAME_MAX, true);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected_flood), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_flood, out, len);
  len = buildSendSelfAdvert(out, FRAME_MAX, false);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected_local), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected_local, out, len);
}

void test_build_set_advert_latlon(void) {
  // MyMesh.cpp:1726-1733 - CMD_SET_ADVERT_LATLON + lat i32 (*1e6) + lon i32 (*1e6).
  // 45.500000 deg = 45500000 = 0x02B64660; -122.600000 deg = -122600000 = 0xF8B145C0.
  static const uint8_t expected[] = {
    CMD_SET_ADVERT_LATLON,
    0x60, 0x46, 0xB6, 0x02,
    0xC0, 0x45, 0xB1, 0xF8
  };
  uint8_t out[FRAME_MAX];
  size_t len = buildSetAdvertLatLon(out, FRAME_MAX, 45500000, -122600000);
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), len);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, out, len);
}

void test_parse_curr_time(void) {
  // MyMesh.cpp:1041-1046 - RESP_CODE_CURR_TIME + unix seconds u32, total len 5.
  uint8_t frame[] = { RESP_CODE_CURR_TIME, 0x78, 0x56, 0x34, 0x12 };
  uint32_t secs = 0;
  TEST_ASSERT_TRUE(parseCurrTime(frame, sizeof(frame), secs));
  TEST_ASSERT_EQUAL_UINT32(0x12345678u, secs);
  frame[0] = RESP_CODE_OK;  // wrong code
  TEST_ASSERT_FALSE(parseCurrTime(frame, sizeof(frame), secs));
  TEST_ASSERT_FALSE(parseCurrTime(frame, 4, secs));  // too short
}

// ---------------------------------------------------------------------------
// Phase 4a: repeater login, status and CLI frames. Test frames are built with
// the little-endian writer helpers below instead of hand-computed hex.
// ---------------------------------------------------------------------------

static void putU16le(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static void putU32le(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static const uint8_t PUB32[32] = {
  0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
  0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
  0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
  0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F
};

void test_build_send_login(void) {
  // MyMesh.cpp:1568-1572 - CMD_SEND_LOGIN + 32-byte pubkey + password, no NUL.
  uint8_t out[FRAME_MAX];
  size_t len = buildSendLogin(out, FRAME_MAX, PUB32, "hunter2");
  TEST_ASSERT_EQUAL_UINT(40, len);  // 1 + 32 + 7
  TEST_ASSERT_EQUAL_HEX8(CMD_SEND_LOGIN, out[0]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(PUB32, &out[1], 32);
  TEST_ASSERT_EQUAL_MEMORY("hunter2", &out[33], 7);
  TEST_ASSERT_EQUAL_UINT(48, buildSendLogin(out, FRAME_MAX, PUB32, "0123456789abcde"));  // 15 chars OK
  TEST_ASSERT_EQUAL_UINT(0, buildSendLogin(out, FRAME_MAX, PUB32, "0123456789abcdef"));  // 16 refused
  TEST_ASSERT_EQUAL_UINT(0, buildSendLogin(out, 39, PUB32, "hunter2"));  // cap too small
}

void test_build_status_req(void) {
  // MyMesh.cpp:1621-1622 - CMD_SEND_STATUS_REQ + 32-byte pubkey; 33 bytes total.
  uint8_t out[FRAME_MAX];
  size_t len = buildStatusReq(out, FRAME_MAX, PUB32);
  TEST_ASSERT_EQUAL_UINT(33, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_SEND_STATUS_REQ, out[0]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(PUB32, &out[1], 32);
  TEST_ASSERT_EQUAL_UINT(0, buildStatusReq(out, 32, PUB32));  // cap too small
}

void test_build_send_cli(void) {
  // buildSendText layout with txt_type = TXT_TYPE_CLI_DATA (1) and attempt 0
  // (MyMesh.cpp:1121-1132): a CLI command aimed at a repeater.
  static const uint8_t prefix6[6] = { 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF };
  uint8_t out[FRAME_MAX];
  size_t len = buildSendCli(out, FRAME_MAX, prefix6, 0x11223344u, "reboot");
  TEST_ASSERT_EQUAL_UINT(19, len);  // 13 header + 6 text
  TEST_ASSERT_EQUAL_HEX8(CMD_SEND_TXT_MSG, out[0]);
  TEST_ASSERT_EQUAL_HEX8(1, out[1]);  // TXT_TYPE_CLI_DATA
  TEST_ASSERT_EQUAL_HEX8(0, out[2]);  // attempt
  TEST_ASSERT_EQUAL_HEX8(0x44, out[3]);
  TEST_ASSERT_EQUAL_HEX8(0x33, out[4]);
  TEST_ASSERT_EQUAL_HEX8(0x22, out[5]);
  TEST_ASSERT_EQUAL_HEX8(0x11, out[6]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(prefix6, &out[7], 6);
  TEST_ASSERT_EQUAL_MEMORY("reboot", &out[13], 6);
  TEST_ASSERT_EQUAL_UINT(0, buildSendCli(out, FRAME_MAX, prefix6, 0, ""));  // empty text
}

void test_build_contact_key_cmd(void) {
  // CMD_RESET_PATH / CMD_REMOVE_CONTACT / CMD_SHARE_CONTACT + 32-byte pubkey
  // (MyMesh.cpp:1308-1361); 33 bytes total.
  uint8_t out[FRAME_MAX];
  size_t len = buildContactKeyCmd(out, FRAME_MAX, CMD_REMOVE_CONTACT, PUB32);
  TEST_ASSERT_EQUAL_UINT(33, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_REMOVE_CONTACT, out[0]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(PUB32, &out[1], 32);
  len = buildContactKeyCmd(out, FRAME_MAX, CMD_RESET_PATH, PUB32);
  TEST_ASSERT_EQUAL_UINT(33, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_RESET_PATH, out[0]);
  len = buildContactKeyCmd(out, FRAME_MAX, CMD_SHARE_CONTACT, PUB32);
  TEST_ASSERT_EQUAL_UINT(33, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_SHARE_CONTACT, out[0]);
  TEST_ASSERT_EQUAL_UINT(0, buildContactKeyCmd(out, 32, CMD_REMOVE_CONTACT, PUB32));  // cap too small
}

void test_build_add_contact(void) {
  // CMD_ADD_UPDATE_CONTACT layout (MyMesh.cpp:194-218): 136 bytes total.
  uint8_t out[FRAME_MAX];
  size_t len = buildAddContact(out, FRAME_MAX, PUB32, 2, "Bob");
  TEST_ASSERT_EQUAL_UINT(136, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_ADD_UPDATE_CONTACT, out[0]);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(PUB32, &out[1], 32);
  TEST_ASSERT_EQUAL_HEX8(2, out[33]);     // type
  TEST_ASSERT_EQUAL_HEX8(0, out[34]);     // flags
  TEST_ASSERT_EQUAL_HEX8(0xFF, out[35]);  // out_path_len
  for (size_t i = 36; i < 100; i++) TEST_ASSERT_EQUAL_HEX8(0, out[i]);  // path field
  TEST_ASSERT_EQUAL_MEMORY("Bob", &out[100], 3);
  TEST_ASSERT_EQUAL_HEX8(0, out[103]);  // name field NUL-padded
  for (size_t i = 132; i < 136; i++) TEST_ASSERT_EQUAL_HEX8(0, out[i]);  // last_advert
  // Refusals: empty name, cap too small.
  TEST_ASSERT_EQUAL_UINT(0, buildAddContact(out, FRAME_MAX, PUB32, 1, ""));
  TEST_ASSERT_EQUAL_UINT(0, buildAddContact(out, 135, PUB32, 1, "Bob"));
  // A 40-char name is truncated to 31 chars.
  len = buildAddContact(out, FRAME_MAX, PUB32, 1, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcd");
  TEST_ASSERT_EQUAL_UINT(136, len);
  TEST_ASSERT_EQUAL_MEMORY("ABCDEFGHIJKLMNOPQRSTUVWXYZ01234", &out[100], 31);
  TEST_ASSERT_EQUAL_HEX8(0, out[131]);
}

void test_build_set_manual_add(void) {
  // CMD_SET_OTHER_PARAMS + manual_add_contacts flag byte (MyMesh.cpp:1479-1480).
  uint8_t out[FRAME_MAX];
  size_t len = buildSetManualAdd(out, FRAME_MAX, true);
  TEST_ASSERT_EQUAL_UINT(2, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_SET_OTHER_PARAMS, out[0]);
  TEST_ASSERT_EQUAL_HEX8(1, out[1]);
  len = buildSetManualAdd(out, FRAME_MAX, false);
  TEST_ASSERT_EQUAL_UINT(2, len);
  TEST_ASSERT_EQUAL_HEX8(CMD_SET_OTHER_PARAMS, out[0]);
  TEST_ASSERT_EQUAL_HEX8(0, out[1]);
  TEST_ASSERT_EQUAL_UINT(0, buildSetManualAdd(out, 1, true));  // cap too small
}

void test_parse_login_result(void) {
  // MyMesh.cpp:685-709 - three response shapes for a sendLogin() reply.
  static const uint8_t prefix6[6] = { 9, 8, 7, 6, 5, 4 };

  // Legacy OK: 8 bytes; the perms byte is 0 (legacy: is_admin = false).
  static const uint8_t ok_legacy[] = { PUSH_CODE_LOGIN_SUCCESS, 0, 9, 8, 7, 6, 5, 4 };
  LoginResult lr;
  TEST_ASSERT_TRUE(parseLoginResult(ok_legacy, sizeof(ok_legacy), lr));
  TEST_ASSERT_TRUE(lr.ok);
  TEST_ASSERT_EQUAL_UINT(0, lr.perms);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(prefix6, lr.prefix, 6);
  TEST_ASSERT_FALSE(lr.has_ext);

  // New OK: 14 bytes with server_time, acl and fw_level.
  uint8_t ok_new[14];
  ok_new[0] = PUSH_CODE_LOGIN_SUCCESS;
  ok_new[1] = 3;  // permissions (eg. is_admin)
  memcpy(&ok_new[2], prefix6, 6);
  putU32le(&ok_new[8], 0x12345678u);  // server timestamp
  ok_new[12] = 2;                     // ACL permissions
  ok_new[13] = 7;                     // FIRMWARE_VER_LEVEL
  memset(&lr, 0xFF, sizeof(lr));      // every field must be overwritten
  TEST_ASSERT_TRUE(parseLoginResult(ok_new, sizeof(ok_new), lr));
  TEST_ASSERT_TRUE(lr.ok);
  TEST_ASSERT_EQUAL_UINT(3, lr.perms);
  TEST_ASSERT_TRUE(lr.has_ext);
  TEST_ASSERT_EQUAL_UINT32(0x12345678u, lr.server_time);
  TEST_ASSERT_EQUAL_UINT(2, lr.acl);
  TEST_ASSERT_EQUAL_UINT(7, lr.fw_level);

  // Fail: 8 bytes; ok false and perms forced to 0 even if the byte is set.
  static const uint8_t fail[] = { PUSH_CODE_LOGIN_FAIL, 0xFF, 9, 8, 7, 6, 5, 4 };
  TEST_ASSERT_TRUE(parseLoginResult(fail, sizeof(fail), lr));
  TEST_ASSERT_FALSE(lr.ok);
  TEST_ASSERT_EQUAL_UINT(0, lr.perms);
  TEST_ASSERT_FALSE(lr.has_ext);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(prefix6, lr.prefix, 6);

  // Refusals.
  static const uint8_t wrong[] = { RESP_CODE_OK, 0, 9, 8, 7, 6, 5, 4 };
  TEST_ASSERT_FALSE(parseLoginResult(wrong, sizeof(wrong), lr));
  TEST_ASSERT_FALSE(parseLoginResult(ok_legacy, 7, lr));  // too short
}

void test_parse_status_response(void) {
  // MyMesh.cpp:718-724 + RepeaterStats (simple_repeater MyMesh.h:45-61).
  // Frame = code + reserved + prefix6 + stats block. Base block is 40 bytes;
  // the ext fields (err_events..rx_air) sit at 40..51, recv_errors at 52..55.
  static const uint8_t prefix6[6] = { 1, 2, 3, 4, 5, 6 };
  uint8_t frame[8 + 56];
  memset(frame, 0, sizeof(frame));
  frame[0] = PUSH_CODE_STATUS_RESPONSE;
  frame[1] = 0;  // reserved
  memcpy(&frame[2], prefix6, 6);
  uint8_t* s = &frame[8];
  putU16le(&s[0], 4050);                    // batt_mv
  putU16le(&s[2], 3);                       // tx_queue
  putU16le(&s[4], (uint16_t)(int16_t)-110); // noise_floor
  putU16le(&s[6], (uint16_t)(int16_t)-45);  // last_rssi
  putU32le(&s[8], 100);                     // recv
  putU32le(&s[12], 50);                     // sent
  putU32le(&s[16], 120);                    // air_secs
  putU32le(&s[20], 3600);                   // uptime_secs
  putU32le(&s[24], 10);                     // sent_flood
  putU32le(&s[28], 40);                     // sent_direct
  putU32le(&s[32], 7);                      // recv_flood
  putU32le(&s[36], 93);                     // recv_direct
  putU16le(&s[40], 2);                      // err_events
  putU16le(&s[42], (uint16_t)(int16_t)-12); // last_snr (x4) = -3.0 dB
  putU16le(&s[44], 1);                      // direct_dups
  putU16le(&s[46], 2);                      // flood_dups
  putU32le(&s[48], 99);                     // rx_air_secs
  putU32le(&s[52], 5);                      // recv_errors

  // 48-byte frame = the minimal valid payload (40 bytes): base fields only.
  RepeaterStatus st;
  memset(&st, 0xFF, sizeof(st));  // every field must be overwritten
  TEST_ASSERT_TRUE(parseStatusResponse(frame, 48, st));
  TEST_ASSERT_EQUAL_HEX8_ARRAY(prefix6, st.prefix, 6);
  TEST_ASSERT_EQUAL_UINT16(4050, st.batt_mv);
  TEST_ASSERT_EQUAL_UINT16(3, st.tx_queue);
  TEST_ASSERT_EQUAL_INT16(-110, st.noise_floor);
  TEST_ASSERT_EQUAL_INT16(-45, st.last_rssi);
  TEST_ASSERT_EQUAL_UINT32(100u, st.recv);
  TEST_ASSERT_EQUAL_UINT32(50u, st.sent);
  TEST_ASSERT_EQUAL_UINT32(120u, st.air_secs);
  TEST_ASSERT_EQUAL_UINT32(3600u, st.uptime_secs);
  TEST_ASSERT_EQUAL_UINT32(10u, st.sent_flood);
  TEST_ASSERT_EQUAL_UINT32(40u, st.sent_direct);
  TEST_ASSERT_EQUAL_UINT32(7u, st.recv_flood);
  TEST_ASSERT_EQUAL_UINT32(93u, st.recv_direct);
  TEST_ASSERT_FALSE(st.has_ext);
  TEST_ASSERT_FALSE(st.has_recv_errors);
  TEST_ASSERT_EQUAL_UINT16(0, st.err_events);
  TEST_ASSERT_EQUAL_INT16(0, st.last_snr_q4);
  TEST_ASSERT_EQUAL_UINT32(0u, st.recv_errors);

  // Full 56-byte payload: ext fields and recv_errors.
  memset(&st, 0xFF, sizeof(st));
  TEST_ASSERT_TRUE(parseStatusResponse(frame, sizeof(frame), st));
  TEST_ASSERT_TRUE(st.has_ext);
  TEST_ASSERT_EQUAL_UINT16(2, st.err_events);
  TEST_ASSERT_EQUAL_INT16(-12, st.last_snr_q4);
  TEST_ASSERT_EQUAL_UINT16(1, st.direct_dups);
  TEST_ASSERT_EQUAL_UINT16(2, st.flood_dups);
  TEST_ASSERT_EQUAL_UINT32(99u, st.rx_air_secs);
  TEST_ASSERT_TRUE(st.has_recv_errors);
  TEST_ASSERT_EQUAL_UINT32(5u, st.recv_errors);

  // Refusals.
  TEST_ASSERT_FALSE(parseStatusResponse(frame, 47, st));  // payload < 40
  frame[0] = RESP_CODE_OK;                                // wrong code
  TEST_ASSERT_FALSE(parseStatusResponse(frame, sizeof(frame), st));
}

void test_code_name(void) {
  // The three ranges overlap numerically (CMD 1-66 vs RESP 0-29 vs ERR 1-6),
  // so the same byte names differently per direction.
  TEST_ASSERT_EQUAL_STRING("CMD_SEND_TXT_MSG", cmdName(CMD_SEND_TXT_MSG));
  TEST_ASSERT_EQUAL_STRING("RESP_CODE_CONTACTS_START", rxName(2));  // byte 2 as rx
  TEST_ASSERT_EQUAL_STRING("RESP_CODE_SENT", rxName(RESP_CODE_SENT));
  TEST_ASSERT_EQUAL_STRING("PUSH_CODE_ADVERT", rxName(PUSH_CODE_ADVERT));
  TEST_ASSERT_EQUAL_STRING("ERR_CODE_NOT_FOUND", errName(ERR_CODE_NOT_FOUND));
  TEST_ASSERT_EQUAL_STRING("UNKNOWN", cmdName(0xFF));
  TEST_ASSERT_EQUAL_STRING("UNKNOWN", rxName(0xFF));
  TEST_ASSERT_EQUAL_STRING("UNKNOWN", errName(0));
}


void test_autoadd_and_update_contact_frames(void) {
  uint8_t out[FRAME_MAX];
  TEST_ASSERT_EQUAL_UINT(3, buildSetAutoAdd(out, sizeof(out), 0x1F, 3));
  TEST_ASSERT_EQUAL_UINT8(58, out[0]);
  TEST_ASSERT_EQUAL_UINT8(0x1F, out[1]);
  TEST_ASSERT_EQUAL_UINT8(3, out[2]);
  buildSetAutoAdd(out, sizeof(out), 0, 200);
  TEST_ASSERT_EQUAL_UINT8(64, out[2]);  // engine cap
  TEST_ASSERT_EQUAL_UINT(1, buildGetAutoAdd(out, sizeof(out)));
  TEST_ASSERT_EQUAL_UINT8(59, out[0]);
  const uint8_t resp[] = {25, 0x03, 2};
  uint8_t cfg = 0, hops = 0;
  TEST_ASSERT_TRUE(parseAutoAddConfig(resp, sizeof(resp), cfg, hops));
  TEST_ASSERT_EQUAL_UINT8(0x03, cfg);
  TEST_ASSERT_EQUAL_UINT8(2, hops);
  TEST_ASSERT_FALSE(parseAutoAddConfig(resp, 2, cfg, hops));

  // Round trip: a parsed CONTACT frame written back is the same bytes with code 9.
  uint8_t f[148];
  for (int i = 0; i < 148; i++) f[i] = (uint8_t)(i * 7 + 1);
  f[0] = 3;  // RESP_CODE_CONTACT
  memset(&f[100], 0, 32);
  memcpy(&f[100], "Hilltop", 7);
  Contact c;
  TEST_ASSERT_TRUE(parseContact(f, sizeof(f), c));
  TEST_ASSERT_EQUAL_UINT(148, buildUpdateContact(out, sizeof(out), c));
  TEST_ASSERT_EQUAL_UINT8(9, out[0]);
  TEST_ASSERT_EQUAL_MEMORY(&f[1], &out[1], 147);
  TEST_ASSERT_EQUAL_UINT(0, buildUpdateContact(out, 100, c));

  uint8_t del[33] = {0x8F};
  memset(&del[1], 0xAB, 32);
  uint8_t pub[32];
  TEST_ASSERT_TRUE(parseContactDeleted(del, sizeof(del), pub));
  TEST_ASSERT_EQUAL_UINT8(0xAB, pub[31]);
  TEST_ASSERT_FALSE(parseContactDeleted(del, 20, pub));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_autoadd_and_update_contact_frames);
  RUN_TEST(test_build_app_start);
  RUN_TEST(test_build_device_query);
  RUN_TEST(test_build_get_contacts);
  RUN_TEST(test_build_get_channel);
  RUN_TEST(test_build_set_channel);
  RUN_TEST(test_build_send_channel_text);
  RUN_TEST(test_build_send_text);
  RUN_TEST(test_build_sync_next_message);
  RUN_TEST(test_build_get_batt_and_storage);
  RUN_TEST(test_build_set_advert_name);
  RUN_TEST(test_build_set_radio_params);
  RUN_TEST(test_build_set_tx_power);
  RUN_TEST(test_build_set_path_hash_mode);
  RUN_TEST(test_build_device_time);
  RUN_TEST(test_build_send_self_advert);
  RUN_TEST(test_build_set_advert_latlon);
  RUN_TEST(test_parse_curr_time);
  RUN_TEST(test_parse_ok);
  RUN_TEST(test_parse_err);
  RUN_TEST(test_parse_sent);
  RUN_TEST(test_parse_device_info);
  RUN_TEST(test_parse_device_info_old_firmware);
  RUN_TEST(test_parse_self_info);
  RUN_TEST(test_parse_contact);
  RUN_TEST(test_parse_channel_info);
  RUN_TEST(test_parse_channel_msg);
  RUN_TEST(test_parse_contact_msg);
  RUN_TEST(test_fix1_parse_self_info_short_name);
  RUN_TEST(test_fix2_build_send_text_empty);
  RUN_TEST(test_fix3_msg_parsers_zero_length);
  RUN_TEST(test_fix4_device_info_ble_pin_little_endian);
  RUN_TEST(test_fix5_app_protocol_ver);
  RUN_TEST(test_parse_contacts_start);
  RUN_TEST(test_parse_end_of_contacts);
  RUN_TEST(test_parse_send_confirmed);
  RUN_TEST(test_parse_new_advert);
  RUN_TEST(test_parse_advert);
  RUN_TEST(test_build_send_login);
  RUN_TEST(test_build_status_req);
  RUN_TEST(test_build_send_cli);
  RUN_TEST(test_build_contact_key_cmd);
  RUN_TEST(test_build_add_contact);
  RUN_TEST(test_build_set_manual_add);
  RUN_TEST(test_parse_login_result);
  RUN_TEST(test_parse_status_response);
  RUN_TEST(test_code_name);
  return UNITY_END();
}
