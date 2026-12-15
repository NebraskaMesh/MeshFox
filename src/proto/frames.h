#pragma once
// Companion protocol frame builders and parsers for MeshFox.
// Pure C++17: no Arduino headers, no heap, no String. All multi-byte integers are
// little-endian, and field order matches exactly how MyMesh.cpp (companion-v1.19.0)
// reads and writes them. Byte layouts are documented per function below.

#include <stddef.h>
#include <stdint.h>
#include "codes.h"

namespace cm {
namespace proto {

constexpr size_t FRAME_MAX = 176;  // same as MeshCore's MAX_FRAME_SIZE

// Protocol version to report in CMD_DEVICE_QUERY. MyMesh only sends the _V3 message
// frames (with SNR) when the app's CMD_DEVICE_QUERY carried app_ver >= 3
// (app_target_ver, MyMesh.cpp:1046, checked at 430 and 548).
constexpr uint8_t APP_PROTOCOL_VER = 3;

// Debug helpers: human-readable names for protocol code bytes. CMD_* values (1-66)
// overlap RESP_CODE_* values (0-29) and ERR_CODE_* values, so one byte alone is
// ambiguous and they are named by separate functions: cmdName for CMD_* (app ->
// radio), rxName for RESP_CODE_* and PUSH_CODE_* (radio -> app; these two ranges do
// not overlap, PUSH is 0x80+), errName for the payload byte of an ERR frame.
const char* cmdName(uint8_t code);
const char* rxName(uint8_t code);
const char* errName(uint8_t code);

// ---------------------------------------------------------------------------
// Builders. Each returns the frame length, or 0 if it does not fit in cap.
// ---------------------------------------------------------------------------

// CMD_APP_START + 7 reserved bytes + app name (no NUL; MyMesh.cpp:1065-1069).
size_t buildAppStart(uint8_t* out, size_t cap, const char* app_name);

// CMD_DEVICE_QUERY + protocol version byte (MyMesh.cpp:1045-1046).
size_t buildDeviceQuery(uint8_t* out, size_t cap, uint8_t app_ver);

// CMD_GET_CONTACTS + 4-byte 'since' filter, little-endian (MyMesh.cpp:1229-1237).
size_t buildGetContacts(uint8_t* out, size_t cap, uint32_t since = 0);

// CMD_GET_CHANNEL + channel index (MyMesh.cpp:1743-1744).
size_t buildGetChannel(uint8_t* out, size_t cap, uint8_t idx);

// CMD_SET_CHANNEL + idx + 32-byte name field + 16-byte key (MyMesh.cpp:1760-1765).
size_t buildSetChannel(uint8_t* out, size_t cap, uint8_t idx, const char* name, const uint8_t key16[16]);

// CMD_SEND_CHANNEL_TXT_MSG + txt_type(PLAIN) + idx + 4-byte timestamp + text
// (MyMesh.cpp:1167-1176).
size_t buildSendChannelText(uint8_t* out, size_t cap, uint8_t idx, uint32_t timestamp, const char* text);

// CMD_SEND_TXT_MSG + txt_type(PLAIN) + attempt + 4-byte timestamp + 6-byte public key
// prefix + text (MyMesh.cpp:1121-1132).
size_t buildSendText(uint8_t* out, size_t cap, const uint8_t pubkey_prefix6[6], uint32_t timestamp,
                     const char* text, uint8_t attempt);

// CMD_SYNC_NEXT_MESSAGE, no payload (MyMesh.cpp:1406).
size_t buildSyncNextMessage(uint8_t* out, size_t cap);

// CMD_GET_BATT_AND_STORAGE, no payload (MyMesh.cpp:1508).
size_t buildGetBattAndStorage(uint8_t* out, size_t cap);

// CMD_SET_ADVERT_NAME + name bytes, no NUL. Returns 0 for an empty name or a
// name longer than 31 bytes (truncated to 31 otherwise).
size_t buildSetAdvertName(uint8_t* out, size_t cap, const char* name);

// CMD_SET_RADIO_PARAMS + freq u32 (kHz) + bw u32 (Hz) + sf + cr + repeat (0).
// The engine validates: freq 150000..2500000 kHz, bw 7000..500000 Hz, sf 5..12,
// cr 5..8, and answers RESP_CODE_ERR outside those ranges.
size_t buildSetRadioParams(uint8_t* out, size_t cap, uint32_t freq_khz, uint32_t bw_hz,
                           uint8_t sf, uint8_t cr);

// CMD_SET_RADIO_TX_POWER + one signed dBm byte.
size_t buildSetTxPower(uint8_t* out, size_t cap, int8_t dbm);

// CMD_SET_PATH_HASH_MODE + reserved 0 + mode byte: 0 = 1-byte, 1 = 2-byte,
// 2 = 3-byte path hash. The engine answers OK, or ERR for mode >= 3; this
// returns 0 for mode > 2 so the frame never goes out.
size_t buildSetPathHashMode(uint8_t* out, size_t cap, uint8_t mode);

// CMD_GET_DEVICE_TIME, no payload; the reply is RESP_CODE_CURR_TIME.
size_t buildGetDeviceTime(uint8_t* out, size_t cap);

// CMD_SET_DEVICE_TIME + unix seconds u32.
size_t buildSetDeviceTime(uint8_t* out, size_t cap, uint32_t unix_secs);

// CMD_SEND_SELF_ADVERT + 1 for a flood advert, 0 for zero-hop only.
size_t buildSendSelfAdvert(uint8_t* out, size_t cap, bool flood);

// CMD_SET_ADVERT_LATLON + lat i32 (*1e6 degrees) + lon i32 (*1e6 degrees).
size_t buildSetAdvertLatLon(uint8_t* out, size_t cap, int32_t lat_e6, int32_t lon_e6);

// CMD_SEND_LOGIN + 32-byte public key + password bytes, no NUL (MyMesh.cpp:1568-1572).
// Returns 0 for a password longer than 15 characters.
size_t buildSendLogin(uint8_t* out, size_t cap, const uint8_t pub32[32], const char* password);

// CMD_SEND_STATUS_REQ + 32-byte public key (MyMesh.cpp:1621-1622); 33 bytes.
size_t buildStatusReq(uint8_t* out, size_t cap, const uint8_t pub32[32]);

// Same layout as buildSendText but txt_type = TXT_TYPE_CLI_DATA (1) and attempt 0
// (MyMesh.cpp:1121-1132): a CLI command aimed at a repeater. Returns 0 for empty text.
size_t buildSendCli(uint8_t* out, size_t cap, const uint8_t prefix6[6], uint32_t timestamp,
                    const char* text);

// CMD_RESET_PATH (13) / CMD_REMOVE_CONTACT (15) / CMD_SHARE_CONTACT (16) + a
// 32-byte public key (MyMesh.cpp:1308-1361); 33 bytes.
size_t buildContactKeyCmd(uint8_t* out, size_t cap, uint8_t code, const uint8_t pub32[32]);

// CMD_ADD_UPDATE_CONTACT: code + pub32 + type + flags(0) + out_path_len(0xFF) +
// 64 zero path bytes + 32-byte name field (NUL-padded, max 31 chars) +
// last_advert u32 = 0, read by updateContactFromFrame (MyMesh.cpp:194-218);
// 136 bytes. Returns 0 for an empty name.
size_t buildAddContact(uint8_t* out, size_t cap, const uint8_t pub32[32], uint8_t type, const char* name);

// CMD_SET_OTHER_PARAMS + manual_add_contacts flag byte (MyMesh.cpp:1479-1480); 2 bytes.
size_t buildSetManualAdd(uint8_t* out, size_t cap, bool manual);

// ---------------------------------------------------------------------------
// Parsed results. Fixed char arrays are always NUL-terminated.
// ---------------------------------------------------------------------------

struct SelfInfo {          // RESP_CODE_SELF_INFO, MyMesh.cpp:1074-1105
  uint8_t adv_type;
  int8_t tx_power_dbm;
  uint8_t max_lora_tx_power;
  uint8_t pub_key[32];
  int32_t lat;             // microdegrees
  int32_t lon;             // microdegrees
  uint8_t multi_acks;
  uint8_t advert_loc_policy;
  uint8_t telemetry_modes;
  uint8_t manual_add_contacts;
  uint32_t freq_khz;       // node freq in kHz (MyMesh stores freq_MHz * 1000, MyMesh.cpp:1094)
  uint32_t bw_hz;          // node bandwidth in Hz (MyMesh stores bw_kHz * 1000, MyMesh.cpp:1097)
  uint8_t sf;
  uint8_t cr;
  char node_name[32];
};

struct DeviceInfo {        // RESP_CODE_DEVICE_INFO, MyMesh.cpp:1049-1063
  uint8_t firmware_ver_code;
  uint8_t max_contacts;
  uint8_t max_group_channels;
  uint32_t ble_pin;        // little-endian on the wire (MyMesh.cpp:1053)
  char firmware_build_date[13];  // 12 bytes on the wire, NUL-terminated here
  char manufacturer[41];         // 40 bytes on the wire
  char firmware_version[21];     // 20 bytes on the wire
  uint8_t repeat_enabled;
  uint8_t path_hash_mode;
  // True only for firmware v10+ frames (len >= 82) that carry the repeat and
  // path-hash bytes; older firmware sends the shorter 80-byte frame, then
  // path_hash_mode reads as 0.
  bool has_path_hash_mode;
};

struct Contact {           // RESP_CODE_CONTACT, writeContactRespFrame MyMesh.cpp:171-191
  uint8_t pub_key[32];
  uint8_t type;
  uint8_t flags;
  uint8_t out_path_len;
  uint8_t out_path[64];    // MAX_PATH_SIZE
  char name[33];           // 32 bytes on the wire
  uint32_t last_advert_timestamp;
  int32_t gps_lat;
  int32_t gps_lon;
  uint32_t lastmod;
};

struct ChannelInfo {       // RESP_CODE_CHANNEL_INFO, MyMesh.cpp:1748-1753
  uint8_t idx;
  char name[33];           // 32 bytes on the wire
  uint8_t secret[16];
};

struct ChannelMsg {        // RESP_CODE_CHANNEL_MSG_RECV / _V3, MyMesh.cpp:547-568
  bool has_snr;            // true for the _V3 variant
  int8_t snr_q4;           // SNR * 4 (valid when has_snr)
  uint8_t channel_idx;
  uint8_t path_len;        // 0xFF when not a flood route
  uint8_t txt_type;
  uint32_t timestamp;
  char text[166];          // max text is FRAME_MAX - 11 header bytes
};

struct ContactMsg {        // RESP_CODE_CONTACT_MSG_RECV / _V3, MyMesh.cpp:429-453
  bool has_snr;            // true for the _V3 variant
  int8_t snr_q4;           // SNR * 4 (valid when has_snr)
  uint8_t sender_prefix[6];
  uint8_t path_len;        // 0xFF when not a flood route
  uint8_t txt_type;        // 2 (SIGNED_PLAIN) frames carry 4 extra bytes before text
  uint32_t timestamp;
  char text[166];
};

struct Sent {              // RESP_CODE_SENT, MyMesh.cpp:1156-1159
  bool sent_flood;
  uint32_t expected_ack;
  uint32_t est_timeout;
};

struct Err {               // RESP_CODE_ERR, MyMesh.cpp:158-162
  uint8_t err_code;
};

bool parseSelfInfo(const uint8_t* f, size_t len, SelfInfo& out);
bool parseDeviceInfo(const uint8_t* f, size_t len, DeviceInfo& out);
bool parseContact(const uint8_t* f, size_t len, Contact& out);
bool parseChannelInfo(const uint8_t* f, size_t len, ChannelInfo& out);
// Parses both the plain (RESP_CODE_CHANNEL_MSG_RECV) and the _V3 (with SNR) variant.
bool parseChannelMsg(const uint8_t* f, size_t len, ChannelMsg& out);
// Parses both the plain (RESP_CODE_CONTACT_MSG_RECV) and the _V3 (with SNR) variant.
bool parseContactMsg(const uint8_t* f, size_t len, ContactMsg& out);
bool parseSent(const uint8_t* f, size_t len, Sent& out);
bool parseOk(const uint8_t* f, size_t len);
bool parseErr(const uint8_t* f, size_t len, Err& out);

// RESP_CODE_CURR_TIME + unix seconds u32 (reply to CMD_GET_DEVICE_TIME).
bool parseCurrTime(const uint8_t* f, size_t len, uint32_t& secs);

// Contacts stream: RESP_CODE_CONTACTS_START carries the total contact count,
// RESP_CODE_END_OF_CONTACTS the most recent lastmod seen (MyMesh.cpp:1240-1246, 1290-1296).
bool parseContactsStart(const uint8_t* f, size_t len, uint32_t& total);
bool parseEndOfContacts(const uint8_t* f, size_t len, uint32_t& most_recent_lastmod);

// PUSH_CODE_SEND_CONFIRMED: ack code u32 + round-trip ms u32 (MyMesh.cpp:1444-1449).
bool parseSendConfirmed(const uint8_t* f, size_t len, uint32_t& ack, uint32_t& round_trip_ms);

// PUSH_CODE_NEW_ADVERT: a full advert, same 148-byte contact layout as
// RESP_CODE_CONTACT but with the PUSH_CODE_NEW_ADVERT code (MyMesh.cpp:383-395).
bool parseNewAdvert(const uint8_t* f, size_t len, Contact& out);

// PUSH_CODE_ADVERT: 32-byte pubkey only (MyMesh.cpp:369-374).
bool parseAdvert(const uint8_t* f, size_t len, uint8_t pub_key[32]);

// ---------------------------------------------------------------------------
// Contact list limits: auto-add config, overwrite-oldest, favourites.
// ---------------------------------------------------------------------------

// autoadd_config bits (MyMesh.cpp:145-151). The type bits only matter while
// manual_add_contacts is on; OVERWRITE_OLDEST applies in both modes.
constexpr uint8_t AUTOADD_OVERWRITE_OLDEST = 0x01;  // replace the oldest non-favourite when full
constexpr uint8_t AUTOADD_CHAT = 0x02;
constexpr uint8_t AUTOADD_REPEATER = 0x04;
constexpr uint8_t AUTOADD_ROOM = 0x08;
constexpr uint8_t AUTOADD_SENSOR = 0x10;
// Contact flags byte: bit 0 is the favourite flag (BaseChatMesh.cpp:94).
constexpr uint8_t CONTACT_FLAG_FAVOURITE = 0x01;

// CMD_SET_AUTOADD_CONFIG + config + max hops (0 = any, 1 = direct only,
// N = up to N-1 hops; the engine caps it at 64) (MyMesh.cpp:2014-2020); 3 bytes.
size_t buildSetAutoAdd(uint8_t* out, size_t cap, uint8_t config, uint8_t max_hops);
// CMD_GET_AUTOADD_CONFIG; 1 byte.
size_t buildGetAutoAdd(uint8_t* out, size_t cap);
// RESP_CODE_AUTOADD_CONFIG + config + max hops (MyMesh.cpp:2021-2026).
bool parseAutoAddConfig(const uint8_t* f, size_t len, uint8_t& config, uint8_t& max_hops);

// CMD_ADD_UPDATE_CONTACT with every field of c, including its route, position
// and lastmod, so the engine keeps everything except what the caller changed
// (used to flip the favourite flag); 148 bytes.
size_t buildUpdateContact(uint8_t* out, size_t cap, const Contact& c);

// PUSH_CODE_CONTACT_DELETED + pub32: the engine overwrote this contact to make
// room (MyMesh.cpp:343-349).
bool parseContactDeleted(const uint8_t* f, size_t len, uint8_t pub_key[32]);

// ---------------------------------------------------------------------------
// Repeater login and status.
// ---------------------------------------------------------------------------

// PUSH_CODE_LOGIN_SUCCESS / _FAIL (MyMesh.cpp:677-700). code 0x85: ok, perms at
// f[1]; code 0x86: failed, perms 0. prefix = f[2..7]. When the frame carries the
// extended fields (len >= 14): server_time f[8..11], acl f[12], fw_level f[13].
struct LoginResult {
  bool ok;
  uint8_t prefix[6];
  uint8_t perms;
  bool has_ext;
  uint32_t server_time;
  uint8_t acl;
  uint8_t fw_level;
};
bool parseLoginResult(const uint8_t* f, size_t len, LoginResult& out);

// PUSH_CODE_STATUS_RESPONSE (MyMesh.cpp:702-724, repeater side MyMesh.cpp:297-330).
// code 0x87, f[1] reserved, prefix f[2..7], RepeaterStats from f+8. Offsets inside
// the stats block: batt 0, queue 2, noise 4, rssi 6, recv 8, sent 12, air 16,
// uptime 20, sent_flood 24, sent_direct 28, recv_flood 32, recv_direct 36,
// err 40, snr 42, ddups 44, fdups 46, rx_air 48, recv_err 52. Payload (len-8)
// >= 40 required; has_ext when >= 52; has_recv_errors when >= 56.
struct RepeaterStatus {
  uint8_t prefix[6];
  uint16_t batt_mv;
  uint16_t tx_queue;
  int16_t noise_floor;
  int16_t last_rssi;
  uint32_t recv, sent, air_secs, uptime_secs;
  uint32_t sent_flood, sent_direct, recv_flood, recv_direct;
  bool has_ext;
  uint16_t err_events;
  int16_t last_snr_q4;
  uint16_t direct_dups, flood_dups;
  uint32_t rx_air_secs;
  bool has_recv_errors;
  uint32_t recv_errors;
};
bool parseStatusResponse(const uint8_t* f, size_t len, RepeaterStatus& out);

}  // namespace proto
}  // namespace cm