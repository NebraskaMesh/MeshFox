#pragma once
// MeshFox companion client: drives one MeshCore companion radio through the
// connect sequence (device query -> app start -> contacts -> channels -> sync)
// and keeps a model::Store up to date. Pure C++17: no Arduino, no heap.
//
// One command is in flight at a time. A command that gets no reply within
// kTimeoutMs is retried once, then resolved as a failure (send -> message
// marked Failed, GET_CHANNEL -> skipped, connect steps -> move on, sync ->
// Ready). Sends are never retried: the radio may have already sent them. User
// sends are queued (up to kMaxPendingSends) and flushed when Ready and idle,
// so a message typed during a sync is not lost. Channel set/remove ops use
// their own queue with the same rules (see lastOp() for the outcome).

#include <stddef.h>
#include <stdint.h>

#include "frames.h"
#include "model/store.h"

namespace cm {
namespace proto {

// Transport abstraction over the serial link to the radio. send() writes one
// frame; receive() pops one frame into out and returns its length, or 0 when
// no frame is available.
struct FrameLink {
  virtual bool send(const uint8_t* f, size_t len) = 0;
  virtual size_t receive(uint8_t* out) = 0;
  virtual ~FrameLink() {}
};

class CompanionClient {
 public:
  enum class State : uint8_t {
    Idle,        // before begin()
    DeviceQuery, // CMD_DEVICE_QUERY sent, waiting for RESP_CODE_DEVICE_INFO
    AppStart,    // CMD_APP_START sent, waiting for RESP_CODE_SELF_INFO
    GetContacts, // CMD_GET_CONTACTS sent, collecting CONTACT frames
    GetChannel,  // CMD_GET_CHANNEL per index
    Sync,        // CMD_SYNC_NEXT_MESSAGE loop until NO_MORE_MESSAGES
    Ready
  };

  static constexpr uint32_t kTimeoutMs = 5000;
  static constexpr size_t kMaxPendingSends = 8;

  CompanionClient(FrameLink& link, model::Store& store, uint32_t (*now_ms)());

  // Starts the connect sequence. Call loop() regularly afterwards.
  void begin();
  // Drains all received frames, advances the state machine, checks timeouts.
  void loop();

  State state() const { return state_; }
  bool isReady() const { return state_ == State::Ready; }
  // NULL until the radio has answered.
  const SelfInfo* selfInfo() const { return have_self_ ? &self_ : NULL; }
  const DeviceInfo* deviceInfo() const { return have_dev_ ? &dev_ : NULL; }
  const char* lastError() const { return last_error_; }

  // Queues an outgoing text message (added to the store as Pending). The frame
  // goes out when the client is Ready and idle. Returns false only when the
  // send queue is full.
  bool sendChannelText(uint8_t idx, const char* text, uint32_t timestamp);
  bool sendDirectText(const uint8_t prefix6[6], const char* text, uint32_t timestamp);

  // Result of the most recent setChannel/removeChannel command.
  struct OpStatus {
    uint16_t seq;  // 0 when no channel op has been accepted yet
    enum class Result : uint8_t { None, Pending, Ok, Failed } result;
  };
  OpStatus lastOp() const { return last_op_; }

  // Queues a channel set (create/rename) or removal. The frame goes out when
  // the client is Ready and idle, one at a time. On RESP_CODE_OK the store is
  // updated (upsert / removeChannel); on ERR or timeout the op is recorded as
  // Failed (never retried, same as sends). Returns false only when the op
  // queue is full; otherwise the op is Pending until lastOp() says Ok/Failed.
  bool setChannel(uint8_t idx, const char* name, const uint8_t key[16]);
  bool removeChannel(uint8_t idx);

  // Settings commands, same queue/op path as setChannel (one in flight, Ready
  // only, no retry). Each returns false only when the op queue is full.
  // setNodeName/setRadio/setTxPower/setLocation re-send CMD_APP_START after an
  // OK reply so selfInfo() reflects the change.
  bool setNodeName(const char* name);
  bool setRadio(uint32_t freq_khz, uint32_t bw_hz, uint8_t sf, uint8_t cr);
  bool setTxPower(int8_t dbm);
  bool setPathHashMode(uint8_t mode);  // 0=1-byte, 1=2-byte, 2=3-byte hash
  bool setClock(uint32_t unix_secs);
  bool sendAdvert(bool flood);
  bool setLocation(int32_t lat_e6, int32_t lon_e6);

  // --- Contact management (lastOp() tracks these; the store follows on OK) ----
  bool removeContact(const uint8_t pub32[32]);      // store drops it on OK
  bool resetPath(const uint8_t pub32[32]);          // route becomes unknown on OK
  bool shareContact(const uint8_t pub32[32]);       // zero-hop re-send of its advert
  bool addContact(const uint8_t pub32[32], uint8_t type, const char* name);  // store adds it on OK
  bool setManualAdd(bool manual);                   // APP_START follow-up refreshes self info
  // Sets or clears MeshCore's favourite flag (reads the contact first so its
  // route and position are written back unchanged). Favourites are never
  // overwritten when the list is full.
  bool setFavorite(const uint8_t pub32[32], bool on);
  // Auto-add settings (AUTOADD_* bits from frames.h, hop limit 0 = any).
  // Read once after connecting; hasAutoAdd() is false on firmware without it.
  bool setAutoAdd(uint8_t config, uint8_t max_hops);
  bool hasAutoAdd() const { return have_autoadd_; }
  uint8_t autoAddConfig() const { return autoadd_cfg_; }
  uint8_t autoAddMaxHops() const { return autoadd_hops_; }
  bool requestClock();

  // --- Repeater session (results land in store.session) ----------------------
  // These do not change lastOp(): the session state shows their progress.
  // Login with a password; an empty password logs in as guest.
  bool repeaterLogin(const uint8_t pub32[32], const char* password);
  bool repeaterStatus(const uint8_t pub32[32]);
  // A remote command (CLI) to the session's repeater; the reply is logged.
  bool repeaterCommand(const uint8_t pub32[32], const char* command);
  static constexpr uint32_t kRemoteMinWaitMs = 12000;  // at least this long for a reply
  // A clock time this many seconds behind the radio's counts as "already set".
  static constexpr uint32_t kClockSlackSecs = 5;

  // Device time from the last CMD_GET_DEVICE_TIME reply, and the same time with
  // elapsed seconds added. nowUnix() returns 0 until a reply has arrived.
  uint32_t deviceTime() const { return device_time_; }
  uint32_t nowUnix() const {
    if (!have_device_time_) return 0;
    return device_time_ + (now_ms_() - device_time_ms_) / 1000;
  }

 private:
  enum Wait : uint8_t {
    NoWait,
    DeviceQueryWait,
    AppStartWait,
    GetContactsWait,
    GetChannelWait,
    SyncWait,
    SendChannelWait,
    SendDirectWait,
    SetChannelWait,
    RemoveChannelWait,
    SetAdvertNameWait,
    SetRadioWait,
    SetTxPowerWait,
    SetPathHashModeWait,
    SetDeviceTimeWait,
    SendSelfAdvertWait,
    SetAdvertLatLonWait,
    ContactOpWait,
    GetDeviceTimeWait,
    LoginWait,
    StatusReqWait,
    CliWait,
    LookupWait,      // GET_CONTACT_BY_KEY after a PUSH_CODE_ADVERT: fetch the record
    FavReadWait,     // GET_CONTACT_BY_KEY before writing the favourite flag
    FavWriteWait,    // ADD_UPDATE_CONTACT with the new flags
    AutoAddGetWait,
    AutoAddSetWait
  };

  struct PendingSend {
    bool used = false;
    uint8_t kind = model::ConvChannel;  // ConvChannel or ConvDirect
    uint8_t idx = 0;
    uint8_t prefix[6] = {};
    uint32_t timestamp = 0;
    char text[161] = {};                // store kTextMax + NUL
    uint16_t msg_id = 0;
  };

  enum OpKind : uint8_t {
    OpSetChannel,
    OpRemoveChannel,
    OpSetAdvertName,
    OpSetRadio,
    OpSetTxPower,
    OpSetPathHashMode,
    OpSetDeviceTime,
    OpSendSelfAdvert,
    OpSetAdvertLatLon,
    OpGetDeviceTime,
    OpLogin,
    OpStatusReq,
    OpCli,
    OpRemoveContact,
    OpResetPath,
    OpShareContact,
    OpAddContact,
    OpSetManualAdd,
    OpLookupContact,  // untracked
    OpSetFavorite,
    OpGetAutoAdd,     // untracked
    OpSetAutoAdd
  };

  struct PendingOp {
    uint8_t kind = OpSetChannel;
    uint8_t idx = 0;
    char name[33] = {};
    uint8_t key[16] = {};               // all zero for removals
    // Settings op payloads (unused for channel ops):
    uint32_t freq_khz = 0;
    uint32_t bw_hz = 0;
    uint8_t sf = 0;
    uint8_t cr = 0;
    int8_t dbm = 0;
    uint8_t path_hash_mode = 0;
    uint32_t unix_secs = 0;
    bool flood = false;
    int32_t lat_e6 = 0;
    int32_t lon_e6 = 0;
    // Repeater ops:
    uint8_t pub[32] = {};
    char text[161] = {};              // password or command
  };

  void step();                          // send the next command when idle
  void handleFrame(const uint8_t* f, size_t len);
  void checkTimeout();
  void failCurrent();                   // resolve a failed command (no retry)
  void sendFrame();                     // transmit tx_ and start the timer
  void setError(const char* msg);
  bool queueSend(PendingSend& p);       // false when the queue is full
  uint16_t enqueueText(uint8_t kind, uint8_t idx, const uint8_t* prefix,
                       const char* text, uint32_t timestamp);
  void flushNextSend();
  bool queueOp(PendingOp& p, bool track = true);  // false when full; track = sets lastOp()
  void checkSession();                  // repeater reply deadlines
  uint32_t remoteDeadline(const uint8_t* sent_frame, size_t len);
  void flushNextOp();

  FrameLink& link_;
  model::Store& store_;
  uint32_t (*now_ms_)();

  State state_ = State::Idle;

  bool have_self_ = false;
  SelfInfo self_ = {};
  bool have_dev_ = false;
  DeviceInfo dev_ = {};
  char last_error_[48] = "";

  bool have_device_time_ = false;
  uint32_t device_time_ = 0;            // unix seconds when the reply arrived
  uint32_t device_time_ms_ = 0;         // now_ms() at that moment

  Wait awaiting_ = NoWait;
  uint8_t channel_idx_ = 0;             // next GET_CHANNEL index
  bool sync_requested_ = false;         // set by PUSH_CODE_MSG_WAITING
  uint16_t cur_msg_id_ = 0;             // message id of the in-flight send

  uint8_t tx_[FRAME_MAX] = {};          // last sent frame (for retry)
  size_t tx_len_ = 0;
  uint32_t last_send_ms_ = 0;
  uint8_t retry_count_ = 0;

  uint8_t rx_[FRAME_MAX] = {};

  PendingSend pending_[kMaxPendingSends] = {};
  size_t pending_head_ = 0;
  size_t pending_tail_ = 0;
  size_t pending_count_ = 0;

  PendingOp op_pending_[kMaxPendingSends] = {};
  size_t op_head_ = 0;
  size_t op_tail_ = 0;
  size_t op_count_ = 0;
  uint16_t op_seq_next_ = 1;  // 0 is reserved for "no op accepted"
  PendingOp cur_op_ = {};     // the in-flight op
  OpStatus last_op_ = {};
  bool app_start_followup_ = false;  // re-send APP_START after a settings OK
  bool autoadd_asked_ = false;       // GET_AUTOADD_CONFIG queued after the first Ready
  bool have_autoadd_ = false;
  uint8_t autoadd_cfg_ = 0;
  uint8_t autoadd_hops_ = 0;
};

}  // namespace proto
}  // namespace cm