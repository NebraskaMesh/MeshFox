#pragma once
// Companion protocol codes for CardMesh.
// Copied from MeshCore companion-v1.19.0 (examples/companion_radio/MyMesh.cpp, lines 9-140).
// Same names, values and order as the #defines there, as constexpr uint8_t.

#include <stdint.h>

namespace cm {
namespace proto {

// Commands (app -> radio)
constexpr uint8_t CMD_APP_START               = 1;
constexpr uint8_t CMD_SEND_TXT_MSG            = 2;
constexpr uint8_t CMD_SEND_CHANNEL_TXT_MSG    = 3;
constexpr uint8_t CMD_GET_CONTACTS            = 4;  // with optional 'since' (for efficient sync)
constexpr uint8_t CMD_GET_DEVICE_TIME         = 5;
constexpr uint8_t CMD_SET_DEVICE_TIME         = 6;
constexpr uint8_t CMD_SEND_SELF_ADVERT        = 7;
constexpr uint8_t CMD_SET_ADVERT_NAME         = 8;
constexpr uint8_t CMD_ADD_UPDATE_CONTACT      = 9;
constexpr uint8_t CMD_SYNC_NEXT_MESSAGE       = 10;
constexpr uint8_t CMD_SET_RADIO_PARAMS        = 11;
constexpr uint8_t CMD_SET_RADIO_TX_POWER      = 12;
constexpr uint8_t CMD_RESET_PATH              = 13;
constexpr uint8_t CMD_SET_ADVERT_LATLON       = 14;
constexpr uint8_t CMD_REMOVE_CONTACT          = 15;
constexpr uint8_t CMD_SHARE_CONTACT           = 16;
constexpr uint8_t CMD_EXPORT_CONTACT          = 17;
constexpr uint8_t CMD_IMPORT_CONTACT          = 18;
constexpr uint8_t CMD_REBOOT                  = 19;
constexpr uint8_t CMD_GET_BATT_AND_STORAGE    = 20;  // was CMD_GET_BATTERY_VOLTAGE
constexpr uint8_t CMD_SET_TUNING_PARAMS       = 21;
constexpr uint8_t CMD_DEVICE_QUERY            = 22;
constexpr uint8_t CMD_EXPORT_PRIVATE_KEY      = 23;
constexpr uint8_t CMD_IMPORT_PRIVATE_KEY      = 24;
constexpr uint8_t CMD_SEND_RAW_DATA           = 25;
constexpr uint8_t CMD_SEND_LOGIN              = 26;
constexpr uint8_t CMD_SEND_STATUS_REQ         = 27;
constexpr uint8_t CMD_HAS_CONNECTION          = 28;
constexpr uint8_t CMD_LOGOUT                  = 29;  // 'Disconnect'
constexpr uint8_t CMD_GET_CONTACT_BY_KEY      = 30;
constexpr uint8_t CMD_GET_CHANNEL             = 31;
constexpr uint8_t CMD_SET_CHANNEL             = 32;
constexpr uint8_t CMD_SIGN_START              = 33;
constexpr uint8_t CMD_SIGN_DATA               = 34;
constexpr uint8_t CMD_SIGN_FINISH             = 35;
constexpr uint8_t CMD_SEND_TRACE_PATH         = 36;
constexpr uint8_t CMD_SET_DEVICE_PIN          = 37;
constexpr uint8_t CMD_SET_OTHER_PARAMS        = 38;
constexpr uint8_t CMD_SEND_TELEMETRY_REQ      = 39;  // can deprecate this
constexpr uint8_t CMD_GET_CUSTOM_VARS         = 40;
constexpr uint8_t CMD_SET_CUSTOM_VAR          = 41;
constexpr uint8_t CMD_GET_ADVERT_PATH         = 42;
constexpr uint8_t CMD_GET_TUNING_PARAMS       = 43;
// NOTE: CMD range 44..49 parked, potentially for WiFi operations
constexpr uint8_t CMD_SEND_BINARY_REQ         = 50;
constexpr uint8_t CMD_FACTORY_RESET           = 51;
constexpr uint8_t CMD_SEND_PATH_DISCOVERY_REQ = 52;
constexpr uint8_t CMD_SET_FLOOD_SCOPE_KEY     = 54;  // v8+
constexpr uint8_t CMD_SEND_CONTROL_DATA       = 55;  // v8+
constexpr uint8_t CMD_GET_STATS               = 56;  // v8+, second byte is stats type
constexpr uint8_t CMD_SEND_ANON_REQ           = 57;
constexpr uint8_t CMD_SET_AUTOADD_CONFIG      = 58;
constexpr uint8_t CMD_GET_AUTOADD_CONFIG      = 59;
constexpr uint8_t CMD_GET_ALLOWED_REPEAT_FREQ = 60;
constexpr uint8_t CMD_SET_PATH_HASH_MODE      = 61;
constexpr uint8_t CMD_SEND_CHANNEL_DATA       = 62;
constexpr uint8_t CMD_SET_DEFAULT_FLOOD_SCOPE = 63;
constexpr uint8_t CMD_GET_DEFAULT_FLOOD_SCOPE = 64;
constexpr uint8_t CMD_SEND_RAW_PACKET         = 65;
constexpr uint8_t CMD_RUN_CLI_COMMAND         = 66;  // v14+

// Responses (radio -> app)
constexpr uint8_t RESP_CODE_OK                  = 0;
constexpr uint8_t RESP_CODE_ERR                 = 1;
constexpr uint8_t RESP_CODE_CONTACTS_START      = 2;   // first reply to CMD_GET_CONTACTS
constexpr uint8_t RESP_CODE_CONTACT             = 3;   // multiple of these (after CMD_GET_CONTACTS)
constexpr uint8_t RESP_CODE_END_OF_CONTACTS     = 4;   // last reply to CMD_GET_CONTACTS
constexpr uint8_t RESP_CODE_SELF_INFO           = 5;   // reply to CMD_APP_START
constexpr uint8_t RESP_CODE_SENT                = 6;   // reply to CMD_SEND_TXT_MSG
constexpr uint8_t RESP_CODE_CONTACT_MSG_RECV    = 7;   // a reply to CMD_SYNC_NEXT_MESSAGE (ver < 3)
constexpr uint8_t RESP_CODE_CHANNEL_MSG_RECV    = 8;   // a reply to CMD_SYNC_NEXT_MESSAGE (ver < 3)
constexpr uint8_t RESP_CODE_CURR_TIME           = 9;   // a reply to CMD_GET_DEVICE_TIME
constexpr uint8_t RESP_CODE_NO_MORE_MESSAGES    = 10;  // a reply to CMD_SYNC_NEXT_MESSAGE
constexpr uint8_t RESP_CODE_EXPORT_CONTACT      = 11;
constexpr uint8_t RESP_CODE_BATT_AND_STORAGE    = 12;  // a reply to a CMD_GET_BATT_AND_STORAGE
constexpr uint8_t RESP_CODE_DEVICE_INFO         = 13;  // a reply to CMD_DEVICE_QUERY
constexpr uint8_t RESP_CODE_PRIVATE_KEY         = 14;  // a reply to CMD_EXPORT_PRIVATE_KEY
constexpr uint8_t RESP_CODE_DISABLED            = 15;
constexpr uint8_t RESP_CODE_CONTACT_MSG_RECV_V3 = 16;  // a reply to CMD_SYNC_NEXT_MESSAGE (ver >= 3)
constexpr uint8_t RESP_CODE_CHANNEL_MSG_RECV_V3 = 17;  // a reply to CMD_SYNC_NEXT_MESSAGE (ver >= 3)
constexpr uint8_t RESP_CODE_CHANNEL_INFO        = 18;  // a reply to CMD_GET_CHANNEL
constexpr uint8_t RESP_CODE_SIGN_START          = 19;
constexpr uint8_t RESP_CODE_SIGNATURE           = 20;
constexpr uint8_t RESP_CODE_CUSTOM_VARS         = 21;
constexpr uint8_t RESP_CODE_ADVERT_PATH         = 22;
constexpr uint8_t RESP_CODE_TUNING_PARAMS       = 23;
constexpr uint8_t RESP_CODE_STATS               = 24;  // v8+, second byte is stats type
constexpr uint8_t RESP_CODE_AUTOADD_CONFIG      = 25;
constexpr uint8_t RESP_CODE_CHANNEL_DATA_RECV   = 27;
constexpr uint8_t RESP_CODE_DEFAULT_FLOOD_SCOPE = 28;
constexpr uint8_t RESP_CODE_CLI_REPLY           = 29;  // v14+, a reply to CMD_RUN_CLI_COMMAND

// Pushes (radio -> app, at any time)
constexpr uint8_t PUSH_CODE_ADVERT                   = 0x80;
constexpr uint8_t PUSH_CODE_PATH_UPDATED             = 0x81;
constexpr uint8_t PUSH_CODE_SEND_CONFIRMED           = 0x82;
constexpr uint8_t PUSH_CODE_MSG_WAITING              = 0x83;
constexpr uint8_t PUSH_CODE_RAW_DATA                 = 0x84;
constexpr uint8_t PUSH_CODE_LOGIN_SUCCESS            = 0x85;
constexpr uint8_t PUSH_CODE_LOGIN_FAIL               = 0x86;
constexpr uint8_t PUSH_CODE_STATUS_RESPONSE          = 0x87;
constexpr uint8_t PUSH_CODE_LOG_RX_DATA              = 0x88;
constexpr uint8_t PUSH_CODE_TRACE_DATA               = 0x89;
constexpr uint8_t PUSH_CODE_NEW_ADVERT               = 0x8A;
constexpr uint8_t PUSH_CODE_TELEMETRY_RESPONSE       = 0x8B;
constexpr uint8_t PUSH_CODE_BINARY_RESPONSE          = 0x8C;
constexpr uint8_t PUSH_CODE_PATH_DISCOVERY_RESPONSE  = 0x8D;
constexpr uint8_t PUSH_CODE_CONTROL_DATA             = 0x8E;  // v8+
constexpr uint8_t PUSH_CODE_CONTACT_DELETED          = 0x8F;  // contact deleted when overwriting oldest
constexpr uint8_t PUSH_CODE_CONTACTS_FULL            = 0x90;  // contacts storage is full

// Error codes (second byte of RESP_CODE_ERR)
constexpr uint8_t ERR_CODE_UNSUPPORTED_CMD = 1;
constexpr uint8_t ERR_CODE_NOT_FOUND       = 2;
constexpr uint8_t ERR_CODE_TABLE_FULL      = 3;
constexpr uint8_t ERR_CODE_BAD_STATE       = 4;
constexpr uint8_t ERR_CODE_FILE_IO_ERROR   = 5;
constexpr uint8_t ERR_CODE_ILLEGAL_ARG     = 6;

}
}
