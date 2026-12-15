// Implementation of the companion protocol builders and parsers. See frames.h.
#include "frames.h"

#include <string.h>

namespace cm {
namespace proto {

namespace {

// Little-endian helpers (ESP32 is little-endian, but we stay explicit).
inline void putU32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v);
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}
inline uint32_t getU32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline void putU16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v);
  p[1] = (uint8_t)(v >> 8);
}
inline uint16_t getU16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
inline int16_t getI16(const uint8_t* p) {
  return (int16_t)getU16(p);
}
inline size_t strLen(const char* s) {
  size_t n = 0;
  while (s[n]) n++;
  return n;
}
// Copy into a fixed field of size field_len, truncating and NUL-terminating.
inline void copyStr(char* dst, size_t field_len, const char* src) {
  size_t n = strLen(src);
  if (n > field_len - 1) n = field_len - 1;
  memcpy(dst, src, n);
  dst[n] = 0;
}

// Contact field parsing shared by parseContact (RESP_CODE_CONTACT) and
// parseNewAdvert (PUSH_CODE_NEW_ADVERT); the caller checks the code byte.
bool parseContactBody(const uint8_t* f, size_t len, Contact& out);

constexpr uint8_t TXT_TYPE_PLAIN = 0;          // TxtDataHelpers.h:6
constexpr uint8_t TXT_TYPE_CLI_DATA = 1;       // TxtDataHelpers.h:7
constexpr uint8_t TXT_TYPE_SIGNED_PLAIN = 2;   // TxtDataHelpers.h:8

bool parseContactBody(const uint8_t* f, size_t len, Contact& out) {
  // Layout: writeContactRespFrame, MyMesh.cpp:171-191.
  // 1 + 32 + 1 + 1 + 1 + 64 + 32 + 4 + 4 + 4 + 4 = 148.
  if (len < 148) return false;
  memcpy(out.pub_key, &f[1], 32);
  out.type = f[33];
  out.flags = f[34];
  out.out_path_len = f[35];
  memcpy(out.out_path, &f[36], 64);
  memcpy(out.name, &f[100], 32);
  out.name[32] = 0;
  out.last_advert_timestamp = getU32(&f[132]);
  out.gps_lat = (int32_t)getU32(&f[136]);
  out.gps_lon = (int32_t)getU32(&f[140]);
  out.lastmod = getU32(&f[144]);
  return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// cmdName / rxName / errName (see frames.h: the code ranges overlap, so one
// byte alone is ambiguous and each direction has its own name function)
// ---------------------------------------------------------------------------

const char* cmdName(uint8_t code) {
  switch (code) {
    case CMD_APP_START: return "CMD_APP_START";
    case CMD_SEND_TXT_MSG: return "CMD_SEND_TXT_MSG";
    case CMD_SEND_CHANNEL_TXT_MSG: return "CMD_SEND_CHANNEL_TXT_MSG";
    case CMD_GET_CONTACTS: return "CMD_GET_CONTACTS";
    case CMD_GET_DEVICE_TIME: return "CMD_GET_DEVICE_TIME";
    case CMD_SET_DEVICE_TIME: return "CMD_SET_DEVICE_TIME";
    case CMD_SEND_SELF_ADVERT: return "CMD_SEND_SELF_ADVERT";
    case CMD_SET_ADVERT_NAME: return "CMD_SET_ADVERT_NAME";
    case CMD_ADD_UPDATE_CONTACT: return "CMD_ADD_UPDATE_CONTACT";
    case CMD_SYNC_NEXT_MESSAGE: return "CMD_SYNC_NEXT_MESSAGE";
    case CMD_SET_RADIO_PARAMS: return "CMD_SET_RADIO_PARAMS";
    case CMD_SET_RADIO_TX_POWER: return "CMD_SET_RADIO_TX_POWER";
    case CMD_RESET_PATH: return "CMD_RESET_PATH";
    case CMD_SET_ADVERT_LATLON: return "CMD_SET_ADVERT_LATLON";
    case CMD_REMOVE_CONTACT: return "CMD_REMOVE_CONTACT";
    case CMD_SHARE_CONTACT: return "CMD_SHARE_CONTACT";
    case CMD_EXPORT_CONTACT: return "CMD_EXPORT_CONTACT";
    case CMD_IMPORT_CONTACT: return "CMD_IMPORT_CONTACT";
    case CMD_REBOOT: return "CMD_REBOOT";
    case CMD_GET_BATT_AND_STORAGE: return "CMD_GET_BATT_AND_STORAGE";
    case CMD_SET_TUNING_PARAMS: return "CMD_SET_TUNING_PARAMS";
    case CMD_DEVICE_QUERY: return "CMD_DEVICE_QUERY";
    case CMD_EXPORT_PRIVATE_KEY: return "CMD_EXPORT_PRIVATE_KEY";
    case CMD_IMPORT_PRIVATE_KEY: return "CMD_IMPORT_PRIVATE_KEY";
    case CMD_SEND_RAW_DATA: return "CMD_SEND_RAW_DATA";
    case CMD_SEND_LOGIN: return "CMD_SEND_LOGIN";
    case CMD_SEND_STATUS_REQ: return "CMD_SEND_STATUS_REQ";
    case CMD_HAS_CONNECTION: return "CMD_HAS_CONNECTION";
    case CMD_LOGOUT: return "CMD_LOGOUT";
    case CMD_GET_CONTACT_BY_KEY: return "CMD_GET_CONTACT_BY_KEY";
    case CMD_GET_CHANNEL: return "CMD_GET_CHANNEL";
    case CMD_SET_CHANNEL: return "CMD_SET_CHANNEL";
    case CMD_SIGN_START: return "CMD_SIGN_START";
    case CMD_SIGN_DATA: return "CMD_SIGN_DATA";
    case CMD_SIGN_FINISH: return "CMD_SIGN_FINISH";
    case CMD_SEND_TRACE_PATH: return "CMD_SEND_TRACE_PATH";
    case CMD_SET_DEVICE_PIN: return "CMD_SET_DEVICE_PIN";
    case CMD_SET_OTHER_PARAMS: return "CMD_SET_OTHER_PARAMS";
    case CMD_SEND_TELEMETRY_REQ: return "CMD_SEND_TELEMETRY_REQ";
    case CMD_GET_CUSTOM_VARS: return "CMD_GET_CUSTOM_VARS";
    case CMD_SET_CUSTOM_VAR: return "CMD_SET_CUSTOM_VAR";
    case CMD_GET_ADVERT_PATH: return "CMD_GET_ADVERT_PATH";
    case CMD_GET_TUNING_PARAMS: return "CMD_GET_TUNING_PARAMS";
    case CMD_SEND_BINARY_REQ: return "CMD_SEND_BINARY_REQ";
    case CMD_FACTORY_RESET: return "CMD_FACTORY_RESET";
    case CMD_SEND_PATH_DISCOVERY_REQ: return "CMD_SEND_PATH_DISCOVERY_REQ";
    case CMD_SET_FLOOD_SCOPE_KEY: return "CMD_SET_FLOOD_SCOPE_KEY";
    case CMD_SEND_CONTROL_DATA: return "CMD_SEND_CONTROL_DATA";
    case CMD_GET_STATS: return "CMD_GET_STATS";
    case CMD_SEND_ANON_REQ: return "CMD_SEND_ANON_REQ";
    case CMD_SET_AUTOADD_CONFIG: return "CMD_SET_AUTOADD_CONFIG";
    case CMD_GET_AUTOADD_CONFIG: return "CMD_GET_AUTOADD_CONFIG";
    case CMD_GET_ALLOWED_REPEAT_FREQ: return "CMD_GET_ALLOWED_REPEAT_FREQ";
    case CMD_SET_PATH_HASH_MODE: return "CMD_SET_PATH_HASH_MODE";
    case CMD_SEND_CHANNEL_DATA: return "CMD_SEND_CHANNEL_DATA";
    case CMD_SET_DEFAULT_FLOOD_SCOPE: return "CMD_SET_DEFAULT_FLOOD_SCOPE";
    case CMD_GET_DEFAULT_FLOOD_SCOPE: return "CMD_GET_DEFAULT_FLOOD_SCOPE";
    case CMD_SEND_RAW_PACKET: return "CMD_SEND_RAW_PACKET";
    case CMD_RUN_CLI_COMMAND: return "CMD_RUN_CLI_COMMAND";
    default: return "UNKNOWN";
  }
}

const char* rxName(uint8_t code) {
  // RESP_CODE_* (0-29) and PUSH_CODE_* (0x80-0x90) do not overlap.
  switch (code) {
    case RESP_CODE_OK: return "RESP_CODE_OK";
    case RESP_CODE_ERR: return "RESP_CODE_ERR";
    case RESP_CODE_CONTACTS_START: return "RESP_CODE_CONTACTS_START";
    case RESP_CODE_CONTACT: return "RESP_CODE_CONTACT";
    case RESP_CODE_END_OF_CONTACTS: return "RESP_CODE_END_OF_CONTACTS";
    case RESP_CODE_SELF_INFO: return "RESP_CODE_SELF_INFO";
    case RESP_CODE_SENT: return "RESP_CODE_SENT";
    case RESP_CODE_CONTACT_MSG_RECV: return "RESP_CODE_CONTACT_MSG_RECV";
    case RESP_CODE_CHANNEL_MSG_RECV: return "RESP_CODE_CHANNEL_MSG_RECV";
    case RESP_CODE_CURR_TIME: return "RESP_CODE_CURR_TIME";
    case RESP_CODE_NO_MORE_MESSAGES: return "RESP_CODE_NO_MORE_MESSAGES";
    case RESP_CODE_EXPORT_CONTACT: return "RESP_CODE_EXPORT_CONTACT";
    case RESP_CODE_BATT_AND_STORAGE: return "RESP_CODE_BATT_AND_STORAGE";
    case RESP_CODE_DEVICE_INFO: return "RESP_CODE_DEVICE_INFO";
    case RESP_CODE_PRIVATE_KEY: return "RESP_CODE_PRIVATE_KEY";
    case RESP_CODE_DISABLED: return "RESP_CODE_DISABLED";
    case RESP_CODE_CONTACT_MSG_RECV_V3: return "RESP_CODE_CONTACT_MSG_RECV_V3";
    case RESP_CODE_CHANNEL_MSG_RECV_V3: return "RESP_CODE_CHANNEL_MSG_RECV_V3";
    case RESP_CODE_CHANNEL_INFO: return "RESP_CODE_CHANNEL_INFO";
    case RESP_CODE_SIGN_START: return "RESP_CODE_SIGN_START";
    case RESP_CODE_SIGNATURE: return "RESP_CODE_SIGNATURE";
    case RESP_CODE_CUSTOM_VARS: return "RESP_CODE_CUSTOM_VARS";
    case RESP_CODE_ADVERT_PATH: return "RESP_CODE_ADVERT_PATH";
    case RESP_CODE_TUNING_PARAMS: return "RESP_CODE_TUNING_PARAMS";
    case RESP_CODE_STATS: return "RESP_CODE_STATS";
    case RESP_CODE_AUTOADD_CONFIG: return "RESP_CODE_AUTOADD_CONFIG";
    case RESP_CODE_CHANNEL_DATA_RECV: return "RESP_CODE_CHANNEL_DATA_RECV";
    case RESP_CODE_DEFAULT_FLOOD_SCOPE: return "RESP_CODE_DEFAULT_FLOOD_SCOPE";
    case RESP_CODE_CLI_REPLY: return "RESP_CODE_CLI_REPLY";
    case PUSH_CODE_ADVERT: return "PUSH_CODE_ADVERT";
    case PUSH_CODE_PATH_UPDATED: return "PUSH_CODE_PATH_UPDATED";
    case PUSH_CODE_SEND_CONFIRMED: return "PUSH_CODE_SEND_CONFIRMED";
    case PUSH_CODE_MSG_WAITING: return "PUSH_CODE_MSG_WAITING";
    case PUSH_CODE_RAW_DATA: return "PUSH_CODE_RAW_DATA";
    case PUSH_CODE_LOGIN_SUCCESS: return "PUSH_CODE_LOGIN_SUCCESS";
    case PUSH_CODE_LOGIN_FAIL: return "PUSH_CODE_LOGIN_FAIL";
    case PUSH_CODE_STATUS_RESPONSE: return "PUSH_CODE_STATUS_RESPONSE";
    case PUSH_CODE_LOG_RX_DATA: return "PUSH_CODE_LOG_RX_DATA";
    case PUSH_CODE_TRACE_DATA: return "PUSH_CODE_TRACE_DATA";
    case PUSH_CODE_NEW_ADVERT: return "PUSH_CODE_NEW_ADVERT";
    case PUSH_CODE_TELEMETRY_RESPONSE: return "PUSH_CODE_TELEMETRY_RESPONSE";
    case PUSH_CODE_BINARY_RESPONSE: return "PUSH_CODE_BINARY_RESPONSE";
    case PUSH_CODE_PATH_DISCOVERY_RESPONSE: return "PUSH_CODE_PATH_DISCOVERY_RESPONSE";
    case PUSH_CODE_CONTROL_DATA: return "PUSH_CODE_CONTROL_DATA";
    case PUSH_CODE_CONTACT_DELETED: return "PUSH_CODE_CONTACT_DELETED";
    case PUSH_CODE_CONTACTS_FULL: return "PUSH_CODE_CONTACTS_FULL";
    default: return "UNKNOWN";
  }
}

const char* errName(uint8_t code) {
  switch (code) {
    case ERR_CODE_UNSUPPORTED_CMD: return "ERR_CODE_UNSUPPORTED_CMD";
    case ERR_CODE_NOT_FOUND: return "ERR_CODE_NOT_FOUND";
    case ERR_CODE_TABLE_FULL: return "ERR_CODE_TABLE_FULL";
    case ERR_CODE_BAD_STATE: return "ERR_CODE_BAD_STATE";
    case ERR_CODE_FILE_IO_ERROR: return "ERR_CODE_FILE_IO_ERROR";
    case ERR_CODE_ILLEGAL_ARG: return "ERR_CODE_ILLEGAL_ARG";
    default: return "UNKNOWN";
  }
}

// ---------------------------------------------------------------------------
// Builders
// ---------------------------------------------------------------------------

size_t buildAppStart(uint8_t* out, size_t cap, const char* app_name) {
  size_t nlen = strLen(app_name);
  size_t len = 8 + nlen;  // code + 7 reserved + name (MyMesh.cpp:1065-1069)
  if (len > cap) return 0;
  out[0] = CMD_APP_START;
  memset(&out[1], 0, 7);
  memcpy(&out[8], app_name, nlen);
  return len;
}

size_t buildDeviceQuery(uint8_t* out, size_t cap, uint8_t app_ver) {
  if (cap < 2) return 0;
  out[0] = CMD_DEVICE_QUERY;
  out[1] = app_ver;
  return 2;
}

size_t buildGetContacts(uint8_t* out, size_t cap, uint32_t since) {
  if (cap < 5) return 0;  // 'since' is required to hit the len >= 5 path (MyMesh.cpp:1233)
  out[0] = CMD_GET_CONTACTS;
  putU32(&out[1], since);
  return 5;
}

size_t buildGetChannel(uint8_t* out, size_t cap, uint8_t idx) {
  if (cap < 2) return 0;
  out[0] = CMD_GET_CHANNEL;
  out[1] = idx;
  return 2;
}

size_t buildSetChannel(uint8_t* out, size_t cap, uint8_t idx, const char* name, const uint8_t key16[16]) {
  const size_t len = 2 + 32 + 16;  // MyMesh.cpp:1760-1765
  if (cap < len) return 0;
  out[0] = CMD_SET_CHANNEL;
  out[1] = idx;
  memset(&out[2], 0, 32);
  copyStr((char*)&out[2], 32, name);
  memcpy(&out[2 + 32], key16, 16);
  return len;
}

size_t buildSendChannelText(uint8_t* out, size_t cap, uint8_t idx, uint32_t timestamp, const char* text) {
  size_t tlen = strLen(text);
  size_t len = 7 + tlen;  // code, txt_type, idx, timestamp (MyMesh.cpp:1170-1176)
  if (len > cap) return 0;
  out[0] = CMD_SEND_CHANNEL_TXT_MSG;
  out[1] = TXT_TYPE_PLAIN;
  out[2] = idx;
  putU32(&out[3], timestamp);
  memcpy(&out[7], text, tlen);
  return len;
}

size_t buildSendText(uint8_t* out, size_t cap, const uint8_t pubkey_prefix6[6], uint32_t timestamp,
                     const char* text, uint8_t attempt) {
  size_t tlen = strLen(text);
  if (tlen == 0) return 0;  // MyMesh.cpp:1134 only accepts len >= 14, i.e. non-empty text
  size_t len = 13 + tlen;  // code, txt_type, attempt, timestamp, prefix6 (MyMesh.cpp:1122-1132)
  if (len > cap) return 0;
  out[0] = CMD_SEND_TXT_MSG;
  out[1] = TXT_TYPE_PLAIN;
  out[2] = attempt;
  putU32(&out[3], timestamp);
  memcpy(&out[7], pubkey_prefix6, 6);
  memcpy(&out[13], text, tlen);
  return len;
}

size_t buildSyncNextMessage(uint8_t* out, size_t cap) {
  if (cap < 1) return 0;
  out[0] = CMD_SYNC_NEXT_MESSAGE;
  return 1;
}

size_t buildGetBattAndStorage(uint8_t* out, size_t cap) {
  if (cap < 1) return 0;
  out[0] = CMD_GET_BATT_AND_STORAGE;
  return 1;
}

size_t buildSetAdvertName(uint8_t* out, size_t cap, const char* name) {
  // setAdvertName, MyMesh.cpp:1655-1667 - CMD_SET_ADVERT_NAME + name bytes, no NUL.
  size_t nlen = strLen(name);
  if (nlen == 0 || nlen > 31) return 0;
  if (cap < 1 + nlen) return 0;
  out[0] = CMD_SET_ADVERT_NAME;
  memcpy(&out[1], name, nlen);
  return 1 + nlen;
}

size_t buildSetRadioParams(uint8_t* out, size_t cap, uint32_t freq_khz, uint32_t bw_hz,
                           uint8_t sf, uint8_t cr) {
  // setRadioParams, MyMesh.cpp:1670-1697 - freq u32 kHz + bw u32 Hz + sf + cr + repeat.
  if (cap < 14) return 0;
  out[0] = CMD_SET_RADIO_PARAMS;
  putU32(&out[1], freq_khz);
  putU32(&out[5], bw_hz);
  out[9] = sf;
  out[10] = cr;
  out[11] = 0;  // repeat off
  return 12;
}

size_t buildSetTxPower(uint8_t* out, size_t cap, int8_t dbm) {
  // setTxPower, MyMesh.cpp:1700-1707 - CMD_SET_RADIO_TX_POWER + one signed dBm byte.
  if (cap < 2) return 0;
  out[0] = CMD_SET_RADIO_TX_POWER;
  out[1] = (uint8_t)dbm;
  return 2;
}

size_t buildSetPathHashMode(uint8_t* out, size_t cap, uint8_t mode) {
  // CMD_SET_PATH_HASH_MODE + reserved 0 + mode byte (0=1-byte, 1=2-byte,
  // 2=3-byte hash). The engine replies ERR for mode >= 3, so refuse it here.
  if (cap < 3 || mode > 2) return 0;
  out[0] = CMD_SET_PATH_HASH_MODE;
  out[1] = 0;
  out[2] = mode;
  return 3;
}

size_t buildGetDeviceTime(uint8_t* out, size_t cap) {
  if (cap < 1) return 0;
  out[0] = CMD_GET_DEVICE_TIME;
  return 1;
}

size_t buildSetDeviceTime(uint8_t* out, size_t cap, uint32_t unix_secs) {
  // setDeviceTime, MyMesh.cpp:1710-1715 - CMD_SET_DEVICE_TIME + unix seconds u32.
  if (cap < 5) return 0;
  out[0] = CMD_SET_DEVICE_TIME;
  putU32(&out[1], unix_secs);
  return 5;
}

size_t buildSendSelfAdvert(uint8_t* out, size_t cap, bool flood) {
  // sendSelfAdvert, MyMesh.cpp:1718-1723 - CMD_SEND_SELF_ADVERT + flood flag byte.
  if (cap < 2) return 0;
  out[0] = CMD_SEND_SELF_ADVERT;
  out[1] = flood ? 1 : 0;
  return 2;
}

size_t buildSetAdvertLatLon(uint8_t* out, size_t cap, int32_t lat_e6, int32_t lon_e6) {
  // setAdvertLatLon, MyMesh.cpp:1726-1733 - lat i32 (*1e6 deg) + lon i32 (*1e6 deg).
  if (cap < 9) return 0;
  out[0] = CMD_SET_ADVERT_LATLON;
  putU32(&out[1], (uint32_t)lat_e6);
  putU32(&out[5], (uint32_t)lon_e6);
  return 9;
}

size_t buildSendLogin(uint8_t* out, size_t cap, const uint8_t pub32[32], const char* password) {
  // CMD_SEND_LOGIN + 32-byte public key + password bytes, no NUL
  // (MyMesh.cpp:1568-1572). The repeater stores at most 15 password bytes.
  size_t plen = strLen(password);
  if (plen > 15) return 0;
  size_t len = 33 + plen;
  if (len > cap) return 0;
  out[0] = CMD_SEND_LOGIN;
  memcpy(&out[1], pub32, 32);
  memcpy(&out[33], password, plen);
  return len;
}

size_t buildStatusReq(uint8_t* out, size_t cap, const uint8_t pub32[32]) {
  // CMD_SEND_STATUS_REQ + 32-byte public key (MyMesh.cpp:1621-1622).
  if (cap < 33) return 0;
  out[0] = CMD_SEND_STATUS_REQ;
  memcpy(&out[1], pub32, 32);
  return 33;
}

size_t buildSendCli(uint8_t* out, size_t cap, const uint8_t prefix6[6], uint32_t timestamp,
                    const char* text) {
  // Same frame as buildSendText but txt_type = TXT_TYPE_CLI_DATA (1) and attempt 0
  // (MyMesh.cpp:1121-1132): a CLI command aimed at a repeater.
  size_t tlen = strLen(text);
  if (tlen == 0) return 0;
  size_t len = 13 + tlen;
  if (len > cap) return 0;
  out[0] = CMD_SEND_TXT_MSG;
  out[1] = TXT_TYPE_CLI_DATA;
  out[2] = 0;  // attempt
  putU32(&out[3], timestamp);
  memcpy(&out[7], prefix6, 6);
  memcpy(&out[13], text, tlen);
  return len;
}

size_t buildContactKeyCmd(uint8_t* out, size_t cap, uint8_t code, const uint8_t pub32[32]) {
  // CMD_RESET_PATH / CMD_REMOVE_CONTACT / CMD_SHARE_CONTACT + 32-byte public key
  // (MyMesh.cpp:1308-1361); 33 bytes total.
  if (cap < 33) return 0;
  out[0] = code;
  memcpy(&out[1], pub32, 32);
  return 33;
}

size_t buildAddContact(uint8_t* out, size_t cap, const uint8_t pub32[32], uint8_t type, const char* name) {
  // CMD_ADD_UPDATE_CONTACT, read by updateContactFromFrame (MyMesh.cpp:194-218):
  // code + pub32 + type + flags + out_path_len + out_path[64] + name[32] +
  // last_advert u32 = 1 + 32 + 1 + 1 + 1 + 64 + 32 + 4 = 136 bytes. The name is
  // zero-padded to 32 bytes (max 31 chars); an empty name is refused.
  if (cap < 136) return 0;
  if (!name || !name[0]) return 0;
  size_t nlen = strLen(name);
  if (nlen > 31) nlen = 31;
  memset(out, 0, 136);
  out[0] = CMD_ADD_UPDATE_CONTACT;
  memcpy(&out[1], pub32, 32);
  out[33] = type;
  out[34] = 0;     // flags
  out[35] = 0xFF;  // out_path_len: no stored route
  memcpy(&out[100], name, nlen);
  // out[132..135] (last_advert) stays 0.
  return 136;
}

size_t buildSetManualAdd(uint8_t* out, size_t cap, bool manual) {
  // CMD_SET_OTHER_PARAMS + manual_add_contacts flag (MyMesh.cpp:1479-1480).
  if (cap < 2) return 0;
  out[0] = CMD_SET_OTHER_PARAMS;
  out[1] = manual ? 1 : 0;
  return 2;
}

size_t buildSetAutoAdd(uint8_t* out, size_t cap, uint8_t config, uint8_t max_hops) {
  if (cap < 3) return 0;
  out[0] = CMD_SET_AUTOADD_CONFIG;
  out[1] = config;
  out[2] = max_hops > 64 ? 64 : max_hops;
  return 3;
}

size_t buildGetAutoAdd(uint8_t* out, size_t cap) {
  if (cap < 1) return 0;
  out[0] = CMD_GET_AUTOADD_CONFIG;
  return 1;
}

size_t buildUpdateContact(uint8_t* out, size_t cap, const Contact& c) {
  // Same 148-byte layout as writeContactRespFrame; updateContactFromFrame reads
  // the optional lat/lon/lastmod tail when present (MyMesh.cpp:194-218).
  if (cap < 148) return 0;
  memset(out, 0, 148);
  out[0] = CMD_ADD_UPDATE_CONTACT;
  memcpy(&out[1], c.pub_key, 32);
  out[33] = c.type;
  out[34] = c.flags;
  out[35] = c.out_path_len;
  memcpy(&out[36], c.out_path, 64);
  memcpy(&out[100], c.name, strnlen(c.name, 32));
  putU32(&out[132], c.last_advert_timestamp);
  putU32(&out[136], (uint32_t)c.gps_lat);
  putU32(&out[140], (uint32_t)c.gps_lon);
  putU32(&out[144], c.lastmod);
  return 148;
}

// ---------------------------------------------------------------------------
// Parsers
// ---------------------------------------------------------------------------

bool parseSelfInfo(const uint8_t* f, size_t len, SelfInfo& out) {
  // Layout: MyMesh.cpp:1074-1105. 58 bytes of fixed fields, then the node name.
  if (len < 58) return false;
  if (f[0] != RESP_CODE_SELF_INFO) return false;
  out.adv_type = f[1];
  out.tx_power_dbm = (int8_t)f[2];
  out.max_lora_tx_power = f[3];
  memcpy(out.pub_key, &f[4], 32);
  out.lat = (int32_t)getU32(&f[36]);
  out.lon = (int32_t)getU32(&f[40]);
  out.multi_acks = f[44];
  out.advert_loc_policy = f[45];
  out.telemetry_modes = f[46];
  out.manual_add_contacts = f[47];
  out.freq_khz = getU32(&f[48]);
  out.bw_hz = getU32(&f[52]);
  out.sf = f[56];
  out.cr = f[57];
  size_t nlen = len - 58;
  if (nlen > sizeof(out.node_name) - 1) nlen = sizeof(out.node_name) - 1;
  memcpy(out.node_name, &f[58], nlen);
  out.node_name[nlen] = 0;
  return true;
}

bool parseDeviceInfo(const uint8_t* f, size_t len, DeviceInfo& out) {
  // Layout: MyMesh.cpp:1049-1063. 1 + 1 + 1 + 1 + 4 + 12 + 40 + 20 = 80 base
  // bytes; firmware v10+ appends repeat_enabled and path_hash_mode (82 total).
  if (len < 80) return false;
  if (f[0] != RESP_CODE_DEVICE_INFO) return false;
  out.firmware_ver_code = f[1];
  out.max_contacts = f[2];
  out.max_group_channels = f[3];
  out.ble_pin = getU32(&f[4]);  // little-endian on the wire (MyMesh.cpp:1053)
  memcpy(out.firmware_build_date, &f[8], 12);
  out.firmware_build_date[12] = 0;
  memcpy(out.manufacturer, &f[20], 40);
  out.manufacturer[40] = 0;
  memcpy(out.firmware_version, &f[60], 20);
  out.firmware_version[20] = 0;
  if (len >= 82) {
    out.repeat_enabled = f[80];
    out.path_hash_mode = f[81];
    out.has_path_hash_mode = true;
  } else {
    // Older firmware: no repeat/path-hash bytes; mode reads as 0.
    out.repeat_enabled = 0;
    out.path_hash_mode = 0;
    out.has_path_hash_mode = false;
  }
  return true;
}

bool parseContact(const uint8_t* f, size_t len, Contact& out) {
  // Layout: writeContactRespFrame, MyMesh.cpp:171-191 (shared with parseNewAdvert).
  if (len < 148) return false;
  if (f[0] != RESP_CODE_CONTACT) return false;
  return parseContactBody(f, len, out);
}

bool parseChannelInfo(const uint8_t* f, size_t len, ChannelInfo& out) {
  // Layout: MyMesh.cpp:1748-1753. 1 + 1 + 32 + 16 = 50.
  if (len < 50) return false;
  if (f[0] != RESP_CODE_CHANNEL_INFO) return false;
  out.idx = f[1];
  memcpy(out.name, &f[2], 32);
  out.name[32] = 0;
  memcpy(out.secret, &f[34], 16);
  return true;
}

bool parseChannelMsg(const uint8_t* f, size_t len, ChannelMsg& out) {
  // Plain: code, idx, path_len, txt_type, timestamp4, text (MyMesh.cpp:554-568).
  // V3: adds snr + 2 reserved bytes after the code (MyMesh.cpp:549-552).
  if (len == 0) return false;
  size_t hdr;
  if (f[0] == RESP_CODE_CHANNEL_MSG_RECV_V3) {
    if (len < 11) return false;
    out.has_snr = true;
    out.snr_q4 = (int8_t)f[1];
    out.channel_idx = f[4];
    out.path_len = f[5];
    out.txt_type = f[6];
    out.timestamp = getU32(&f[7]);
    hdr = 11;
  } else if (f[0] == RESP_CODE_CHANNEL_MSG_RECV) {
    if (len < 8) return false;  // code + idx + path_len + txt_type + timestamp4
    out.has_snr = false;
    out.snr_q4 = 0;
    out.channel_idx = f[1];
    out.path_len = f[2];
    out.txt_type = f[3];
    out.timestamp = getU32(&f[4]);
    hdr = 8;
  } else {
    return false;
  }
  size_t tlen = len - hdr;
  if (tlen > sizeof(out.text) - 1) tlen = sizeof(out.text) - 1;
  memcpy(out.text, &f[hdr], tlen);
  out.text[tlen] = 0;
  return true;
}

bool parseContactMsg(const uint8_t* f, size_t len, ContactMsg& out) {
  // Plain: code, prefix6, path_len, txt_type, timestamp4, [extra4], text (MyMesh.cpp:436-453).
  // V3: adds snr + 2 reserved bytes after the code (MyMesh.cpp:431-434).
  // The 4 extra bytes appear only for TXT_TYPE_SIGNED_PLAIN (MyMesh.cpp:444-447, 542).
  if (len == 0) return false;
  size_t hdr;
  size_t prefix_at;
  if (f[0] == RESP_CODE_CONTACT_MSG_RECV_V3) {
    if (len < 16) return false;  // 4 (snr hdr) + 6 + 1 + 1 + 4
    out.has_snr = true;
    out.snr_q4 = (int8_t)f[1];
    prefix_at = 4;
    hdr = 16;
  } else if (f[0] == RESP_CODE_CONTACT_MSG_RECV) {
    if (len < 13) return false;  // 6 + 1 + 1 + 4
    out.has_snr = false;
    out.snr_q4 = 0;
    prefix_at = 1;
    hdr = 13;
  } else {
    return false;
  }
  memcpy(out.sender_prefix, &f[prefix_at], 6);
  out.path_len = f[prefix_at + 6];
  out.txt_type = f[prefix_at + 7];
  out.timestamp = getU32(&f[prefix_at + 8]);
  size_t text_at = hdr;
  if (out.txt_type == TXT_TYPE_SIGNED_PLAIN) text_at += 4;  // skip the 4-byte sender prefix
  size_t tlen = (len > text_at) ? len - text_at : 0;
  if (tlen > sizeof(out.text) - 1) tlen = sizeof(out.text) - 1;
  memcpy(out.text, &f[text_at], tlen);
  out.text[tlen] = 0;
  return true;
}

bool parseSent(const uint8_t* f, size_t len, Sent& out) {
  // Layout: MyMesh.cpp:1156-1159. 1 + 1 + 4 + 4 = 10.
  if (len < 10) return false;
  if (f[0] != RESP_CODE_SENT) return false;
  out.sent_flood = f[1] != 0;
  out.expected_ack = getU32(&f[2]);
  out.est_timeout = getU32(&f[6]);
  return true;
}

bool parseOk(const uint8_t* f, size_t len) {
  if (len < 1) return false;
  return f[0] == RESP_CODE_OK;
}

bool parseErr(const uint8_t* f, size_t len, Err& out) {
  if (len < 2) return false;
  if (f[0] != RESP_CODE_ERR) return false;
  out.err_code = f[1];
  return true;
}

bool parseCurrTime(const uint8_t* f, size_t len, uint32_t& secs) {
  // currTime, MyMesh.cpp:1041-1046 - RESP_CODE_CURR_TIME + unix seconds u32.
  if (len < 5) return false;
  if (f[0] != RESP_CODE_CURR_TIME) return false;
  secs = getU32(&f[1]);
  return true;
}

bool parseContactsStart(const uint8_t* f, size_t len, uint32_t& total) {
  // MyMesh.cpp:1240-1246 - code + total contact count u32.
  if (len < 5) return false;
  if (f[0] != RESP_CODE_CONTACTS_START) return false;
  total = getU32(&f[1]);
  return true;
}

bool parseEndOfContacts(const uint8_t* f, size_t len, uint32_t& most_recent_lastmod) {
  // MyMesh.cpp:1290-1296 - code + most recent lastmod u32.
  if (len < 5) return false;
  if (f[0] != RESP_CODE_END_OF_CONTACTS) return false;
  most_recent_lastmod = getU32(&f[1]);
  return true;
}

bool parseSendConfirmed(const uint8_t* f, size_t len, uint32_t& ack, uint32_t& round_trip_ms) {
  // MyMesh.cpp:1444-1449 - code + ack code u32 + round-trip ms u32.
  if (len < 9) return false;
  if (f[0] != PUSH_CODE_SEND_CONFIRMED) return false;
  ack = getU32(&f[1]);
  round_trip_ms = getU32(&f[5]);
  return true;
}

bool parseNewAdvert(const uint8_t* f, size_t len, Contact& out) {
  // MyMesh.cpp:383-395 - PUSH_CODE_NEW_ADVERT with the same 148-byte contact
  // layout as RESP_CODE_CONTACT; only the code byte differs.
  if (len < 148) return false;
  if (f[0] != PUSH_CODE_NEW_ADVERT) return false;
  return parseContactBody(f, len, out);
}

bool parseAdvert(const uint8_t* f, size_t len, uint8_t pub_key[32]) {
  // MyMesh.cpp:369-374 - PUSH_CODE_ADVERT + 32-byte pubkey.
  if (len < 33) return false;
  if (f[0] != PUSH_CODE_ADVERT) return false;
  memcpy(pub_key, &f[1], 32);
  return true;
}

bool parseLoginResult(const uint8_t* f, size_t len, LoginResult& out) {
  // onContactResponse, MyMesh.cpp:685-709. LOGIN_SUCCESS (0x85): perms at f[1],
  // prefix at f[2..7]; legacy OK frames are 8 bytes, new ones 14 (server_time at
  // f[8..11], acl f[12], fw_level f[13]). LOGIN_FAIL (0x86): f[1] reserved, no ext.
  if (len < 8) return false;
  if (f[0] != PUSH_CODE_LOGIN_SUCCESS && f[0] != PUSH_CODE_LOGIN_FAIL) return false;
  out.ok = f[0] == PUSH_CODE_LOGIN_SUCCESS;
  out.perms = out.ok ? f[1] : 0;
  memcpy(out.prefix, &f[2], 6);
  out.has_ext = false;
  out.server_time = 0;
  out.acl = 0;
  out.fw_level = 0;
  if (out.ok && len >= 14) {
    out.has_ext = true;
    out.server_time = getU32(&f[8]);
    out.acl = f[12];
    out.fw_level = f[13];
  }
  return true;
}

bool parseStatusResponse(const uint8_t* f, size_t len, RepeaterStatus& out) {
  // onContactResponse, MyMesh.cpp:718-724: code + reserved + prefix6, then the
  // raw RepeaterStats block from f+8 (simple_repeater MyMesh.h:45-61, offsets in
  // frames.h). Payload >= 40 bytes required; has_ext at >= 52; recv_errors at >= 56.
  if (len < 8) return false;
  if (f[0] != PUSH_CODE_STATUS_RESPONSE) return false;
  const uint8_t* s = &f[8];
  size_t slen = len - 8;
  if (slen < 40) return false;
  memcpy(out.prefix, &f[2], 6);
  out.batt_mv = getU16(&s[0]);
  out.tx_queue = getU16(&s[2]);
  out.noise_floor = getI16(&s[4]);
  out.last_rssi = getI16(&s[6]);
  out.recv = getU32(&s[8]);
  out.sent = getU32(&s[12]);
  out.air_secs = getU32(&s[16]);
  out.uptime_secs = getU32(&s[20]);
  out.sent_flood = getU32(&s[24]);
  out.sent_direct = getU32(&s[28]);
  out.recv_flood = getU32(&s[32]);
  out.recv_direct = getU32(&s[36]);
  out.has_ext = false;
  out.has_recv_errors = false;
  out.err_events = 0;
  out.last_snr_q4 = 0;
  out.direct_dups = 0;
  out.flood_dups = 0;
  out.rx_air_secs = 0;
  out.recv_errors = 0;
  if (slen >= 52) {
    out.has_ext = true;
    out.err_events = getU16(&s[40]);
    out.last_snr_q4 = getI16(&s[42]);
    out.direct_dups = getU16(&s[44]);
    out.flood_dups = getU16(&s[46]);
    out.rx_air_secs = getU32(&s[48]);
    if (slen >= 56) {
      out.has_recv_errors = true;
      out.recv_errors = getU32(&s[52]);
    }
  }
  return true;
}

bool parseAutoAddConfig(const uint8_t* f, size_t len, uint8_t& config, uint8_t& max_hops) {
  if (len < 3 || f[0] != RESP_CODE_AUTOADD_CONFIG) return false;
  config = f[1];
  max_hops = f[2];
  return true;
}

bool parseContactDeleted(const uint8_t* f, size_t len, uint8_t pub_key[32]) {
  if (len < 33 || f[0] != PUSH_CODE_CONTACT_DELETED) return false;
  memcpy(pub_key, &f[1], 32);
  return true;
}

}  // namespace proto
}  // namespace cm
