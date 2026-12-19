// MeshFox companion client implementation. See client.h for the design.
#include <stdio.h>
#include <string.h>

#include "proto/client.h"
#include "ui/strings.h"

namespace cm {
namespace proto {

CompanionClient::CompanionClient(FrameLink& link, model::Store& store, uint32_t (*now_ms)())
    : link_(link), store_(store), now_ms_(now_ms) {}

void CompanionClient::begin() {
  state_ = State::DeviceQuery;
  awaiting_ = NoWait;
  sync_requested_ = false;
  channel_idx_ = 0;
  step();
}

void CompanionClient::loop() {
  for (;;) {
    size_t n = link_.receive(rx_);
    if (n == 0) break;
    handleFrame(rx_, n);
    step();
  }
  checkTimeout();
  checkSession();
  step();
}

// --- Command pacing ----------------------------------------------------------

void CompanionClient::sendFrame() {
  link_.send(tx_, tx_len_);
  last_send_ms_ = now_ms_();
}

// Sends the next command, but only when nothing is in flight. Connection steps
// run in order; once Ready, queued user sends are flushed first and a sync
// starts only when PUSH_CODE_MSG_WAITING flagged one.
void CompanionClient::step() {
  if (awaiting_ != NoWait) return;
  if (state_ == State::Idle) return;
  if (state_ == State::Ready) {
    if (op_count_ > 0) {
      flushNextOp();
      return;
    }
    if (app_start_followup_) {
      // A settings op just got OK: re-send APP_START so the engine pushes a
      // fresh SELF_INFO and selfInfo() reflects the change.
      app_start_followup_ = false;
      uint8_t followup[FRAME_MAX];
      const size_t n = buildAppStart(followup, FRAME_MAX, strings::app_title);
      if (n == 0) return;
      tx_len_ = n;
      memcpy(tx_, followup, n);
      retry_count_ = 0;
      awaiting_ = AppStartWait;
      sendFrame();
      return;
    }
    if (pending_count_ > 0) {
      flushNextSend();
      return;
    }
    if (!autoadd_asked_) {  // once, after the first Ready with nothing else to send
      autoadd_asked_ = true;
      PendingOp p = {};
      p.kind = OpGetAutoAdd;
      if (queueOp(p, false)) flushNextOp();
      return;
    }
    if (!sync_requested_) return;
    state_ = State::Sync;  // MSG_WAITING arrived while Ready
  }
  if (state_ == State::GetChannel &&
      channel_idx_ >= (have_dev_ ? dev_.max_group_channels : 0)) {
    state_ = State::Sync;  // every channel index has been asked for
  }
  uint8_t frame[FRAME_MAX];
  size_t n = 0;
  switch (state_) {
    case State::DeviceQuery:
      n = buildDeviceQuery(frame, FRAME_MAX, APP_PROTOCOL_VER);
      awaiting_ = DeviceQueryWait;
      break;
    case State::AppStart:
      n = buildAppStart(frame, FRAME_MAX, strings::app_title);
      awaiting_ = AppStartWait;
      break;
    case State::GetContacts:
      n = buildGetContacts(frame, FRAME_MAX, 0);
      awaiting_ = GetContactsWait;
      break;
    case State::GetChannel:
      n = buildGetChannel(frame, FRAME_MAX, channel_idx_);
      awaiting_ = GetChannelWait;
      break;
    case State::Sync:
      n = buildSyncNextMessage(frame, FRAME_MAX);
      awaiting_ = SyncWait;
      break;
    default:
      return;
  }
  if (n == 0) {
    awaiting_ = NoWait;
    return;
  }
  tx_len_ = n;
  memcpy(tx_, frame, n);
  retry_count_ = 0;
  sendFrame();
}

// --- Incoming frames ---------------------------------------------------------

void CompanionClient::handleFrame(const uint8_t* f, size_t len) {
  const uint8_t code = f[0];

  // Pushes can arrive in any state, including while a command is in flight.
  if (code == PUSH_CODE_MSG_WAITING) {
    sync_requested_ = true;
    return;
  }
  if (code == PUSH_CODE_SEND_CONFIRMED) {
    uint32_t ack = 0, round_trip_ms = 0;
    if (parseSendConfirmed(f, len, ack, round_trip_ms)) store_.markDelivered(ack);
    return;
  }
  if (code == PUSH_CODE_LOGIN_SUCCESS || code == PUSH_CODE_LOGIN_FAIL) {
    LoginResult r;
    model::Session& se = store_.session;
    if (parseLoginResult(f, len, r) && se.matches(r.prefix) && se.state == model::Session::LoggingIn) {
      se.state = r.ok ? model::Session::LoggedIn : model::Session::LoginFailed;
      se.admin = r.ok && r.perms != 0;
      store_.touch();
    }
    return;
  }
  if (code == PUSH_CODE_STATUS_RESPONSE) {
    RepeaterStatus st;
    model::Session& se = store_.session;
    if (parseStatusResponse(f, len, st) && se.matches(st.prefix)) {
      se.status = st;
      se.has_status = true;
      se.status_pending = false;
      se.status_timeout = false;
      se.status_rx_ms = now_ms_();
      store_.touch();
    }
    return;
  }
  // The engine pushes PUSH_CODE_ADVERT (key only) for any node that is in its
  // contact list after the advert, including one it has just auto-added, and
  // PUSH_CODE_NEW_ADVERT (full record) only for a node it heard but did NOT add
  // (manual add, a type or hop limit, or the list full) - BaseChatMesh.cpp:158,
  // MyMesh.cpp:359-368.
  if (code == PUSH_CODE_ADVERT) {
    // Fetch the record: new contacts appear, known ones get the new
    // last-heard time, route and position.
    uint8_t pub[32];
    if (!parseAdvert(f, len, pub)) return;
    if (awaiting_ == LookupWait && memcmp(cur_op_.pub, pub, 32) == 0) return;  // already asking
    for (size_t i = 0, k = op_head_; i < op_count_; i++, k = (k + 1) % kMaxPendingSends)
      if (op_pending_[k].kind == OpLookupContact && memcmp(op_pending_[k].pub, pub, 32) == 0) return;
    PendingOp p = {};
    p.kind = OpLookupContact;
    memcpy(p.pub, pub, 32);
    queueOp(p, false);  // queue full: refreshed by the next advert or reconnect
    return;
  }
  if (code == PUSH_CODE_NEW_ADVERT) {
    Contact c;
    if (!parseNewAdvert(f, len, c)) return;
    if (store_.findContactByPrefix(c.pub_key, 32) >= 0) store_.upsertContact(c);
    else store_.addDiscovered(c);
    return;
  }
  if (code == PUSH_CODE_CONTACT_DELETED) {  // overwritten to make room
    uint8_t pub[32];
    if (parseContactDeleted(f, len, pub)) store_.removeContact(pub);
    return;
  }
  if (code == PUSH_CODE_CONTACTS_FULL) {
    store_.contacts_full = true;
    store_.touch();
    return;
  }

  switch (awaiting_) {
    case DeviceQueryWait:
      if (code == RESP_CODE_DEVICE_INFO && parseDeviceInfo(f, len, dev_)) {
        have_dev_ = true;
        awaiting_ = NoWait;
        state_ = State::AppStart;
      }
      break;

    case AppStartWait:
      if (code == RESP_CODE_SELF_INFO && parseSelfInfo(f, len, self_)) {
        have_self_ = true;
        awaiting_ = NoWait;
        // During connect this moves on to GetContacts; a follow-up APP_START
        // sent after a settings op just refreshes self_ in place.
        if (state_ == State::AppStart) state_ = State::GetContacts;
      }
      break;

    case GetContactsWait:
      if (code == RESP_CODE_CONTACT) {
        Contact c;
        if (parseContact(f, len, c)) store_.upsertContact(c);
      } else if (code == RESP_CODE_CONTACTS_START) {
        uint32_t total = 0;
        parseContactsStart(f, len, total);  // count is informational for now
      } else if (code == RESP_CODE_END_OF_CONTACTS) {
        uint32_t lastmod = 0;
        parseEndOfContacts(f, len, lastmod);
        awaiting_ = NoWait;
        state_ = State::GetChannel;
        channel_idx_ = 0;
      }
      break;

    case GetChannelWait:
      if (code == RESP_CODE_CHANNEL_INFO) {
        ChannelInfo ci;
        if (parseChannelInfo(f, len, ci)) store_.upsertChannel(ci);
        channel_idx_++;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        channel_idx_++;  // channel not on the radio: skip it
        awaiting_ = NoWait;
      }
      break;

    case SyncWait:
      if (code == RESP_CODE_CONTACT_MSG_RECV || code == RESP_CODE_CONTACT_MSG_RECV_V3) {
        ContactMsg m;
        if (parseContactMsg(f, len, m)) {
          if (m.txt_type == 1) {  // TXT_TYPE_CLI_DATA: a repeater's command reply
            model::Session& se = store_.session;
            if (se.matches(m.sender_prefix)) {
              se.addCli(m.text);
              se.cli_pending = false;
              store_.touch();
            }
          } else {
            store_.addContactMsg(m);
          }
        }
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_CHANNEL_MSG_RECV || code == RESP_CODE_CHANNEL_MSG_RECV_V3) {
        ChannelMsg m;
        if (parseChannelMsg(f, len, m)) store_.addChannelMsg(m);
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_NO_MORE_MESSAGES) {
        awaiting_ = NoWait;
        state_ = State::Ready;
        sync_requested_ = false;
      }
      break;

    case SendChannelWait:
      if (code == RESP_CODE_OK) {
        Sent s = {};
        store_.markSent(cur_msg_id_, s);  // an OK reply carries no expected_ack
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        store_.markFailed(cur_msg_id_);
        awaiting_ = NoWait;
        setError("send rejected");
      }
      break;

    case SendDirectWait:
      if (code == RESP_CODE_SENT) {
        Sent s;
        if (parseSent(f, len, s)) store_.markSent(cur_msg_id_, s);
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        store_.markFailed(cur_msg_id_);
        awaiting_ = NoWait;
        setError("send rejected");
      }
      break;

    case SetChannelWait:
    case RemoveChannelWait:
      if (code == RESP_CODE_OK) {
        if (awaiting_ == SetChannelWait) {
          ChannelInfo ci = {};
          ci.idx = cur_op_.idx;
          snprintf(ci.name, sizeof(ci.name), "%s", cur_op_.name);
          memcpy(ci.secret, cur_op_.key, 16);
          store_.upsertChannel(ci);
        } else {
          store_.removeChannel(cur_op_.idx);
        }
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("channel command rejected");
      }
      break;

    case SetAdvertNameWait:
    case SetRadioWait:
    case SetTxPowerWait:
    case SetAdvertLatLonWait:
      // Name/radio/power/location changes: on OK, follow up with APP_START.
      if (code == RESP_CODE_OK) {
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
        app_start_followup_ = true;
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("settings command rejected");
      }
      break;

    case ContactOpWait:
      if (code == RESP_CODE_OK) {
        switch (cur_op_.kind) {
          case OpRemoveContact: store_.removeContact(cur_op_.pub); break;
          case OpResetPath: store_.setPathUnknown(cur_op_.pub); break;
          case OpAddContact: {
            Contact c = {};
            memcpy(c.pub_key, cur_op_.pub, 32);
            c.type = cur_op_.idx;
            c.out_path_len = 0xFF;
            snprintf(c.name, sizeof(c.name), "%s", cur_op_.name);
            store_.upsertContact(c);
            break;
          }
          case OpSetManualAdd: app_start_followup_ = true; break;
          default: break;
        }
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("contact command rejected");
      }
      break;

    case SetPathHashModeWait:
      // Path hash size: on OK, record the new mode in the cached device info.
      // No APP_START follow-up; the mode is not part of self info.
      if (code == RESP_CODE_OK) {
        dev_.path_hash_mode = cur_op_.path_hash_mode;
        dev_.has_path_hash_mode = true;
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("settings command rejected");
      }
      break;

    case SetDeviceTimeWait:
    case SendSelfAdvertWait:
      if (code == RESP_CODE_OK) {
        if (awaiting_ == SetDeviceTimeWait) {  // the engine accepted: use it as our clock too
          device_time_ = cur_op_.unix_secs;
          device_time_ms_ = now_ms_();
          have_device_time_ = true;
        }
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        // The engine never moves its clock backwards: it refuses a time
        // earlier than its own. Within a few seconds that just means the
        // clock is already right, so count it as done.
        const uint32_t dev = nowUnix();
        if (awaiting_ == SetDeviceTimeWait && dev != 0 && cur_op_.unix_secs <= dev &&
            dev - cur_op_.unix_secs <= kClockSlackSecs) {
          last_op_.result = OpStatus::Result::Ok;
        } else {
          last_op_.result = OpStatus::Result::Failed;
          setError(awaiting_ == SetDeviceTimeWait ? "radio clock is ahead of that time"
                                                  : "settings command rejected");
        }
        awaiting_ = NoWait;
      }
      break;

    case LoginWait:
    case StatusReqWait:
    case CliWait: {
      model::Session& se = store_.session;
      if (code == RESP_CODE_SENT) {
        const uint32_t deadline = remoteDeadline(f, len);
        if (awaiting_ == LoginWait) se.login_deadline_ms = deadline;
        else if (awaiting_ == StatusReqWait) se.status_deadline_ms = deadline;
        else se.cli_deadline_ms = deadline;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        if (awaiting_ == LoginWait) se.state = model::Session::LoginFailed;
        else if (awaiting_ == StatusReqWait) se.status_pending = false;
        else { se.cli_pending = false; se.addCli(strings::cli_send_failed); }
        awaiting_ = NoWait;
        setError("repeater request rejected");
        store_.touch();
      }
      break;
    }

    case LookupWait:
      if (code == RESP_CODE_CONTACT) {
        Contact c;
        if (parseContact(f, len, c)) store_.upsertContact(c);  // also leaves the heard list
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        awaiting_ = NoWait;  // gone meanwhile (removed or overwritten)
      }
      break;

    case FavReadWait:
      if (code == RESP_CODE_CONTACT) {
        Contact c;
        if (!parseContact(f, len, c)) break;
        if (cur_op_.flood) c.flags |= CONTACT_FLAG_FAVOURITE;
        else c.flags &= (uint8_t)~CONTACT_FLAG_FAVOURITE;
        cur_op_.idx = c.flags;
        const size_t n = buildUpdateContact(tx_, FRAME_MAX, c);
        if (n == 0) {
          awaiting_ = NoWait;
          last_op_.result = OpStatus::Result::Failed;
          break;
        }
        tx_len_ = n;
        retry_count_ = 0;
        awaiting_ = FavWriteWait;
        sendFrame();
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("contact not found");
      }
      break;

    case FavWriteWait:
      if (code == RESP_CODE_OK) {
        store_.setContactFlags(cur_op_.pub, cur_op_.idx);
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("contact command rejected");
      }
      break;

    case AutoAddGetWait:
      if (code == RESP_CODE_AUTOADD_CONFIG) {
        have_autoadd_ = parseAutoAddConfig(f, len, autoadd_cfg_, autoadd_hops_);
        store_.touch();
        awaiting_ = NoWait;
      } else if (code == RESP_CODE_ERR) {
        have_autoadd_ = false;  // older firmware
        awaiting_ = NoWait;
      }
      break;

    case AutoAddSetWait:
      if (code == RESP_CODE_OK) {
        have_autoadd_ = true;
        autoadd_cfg_ = cur_op_.idx;
        autoadd_hops_ = cur_op_.path_hash_mode;
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
        store_.touch();
      } else if (code == RESP_CODE_ERR) {
        last_op_.result = OpStatus::Result::Failed;
        awaiting_ = NoWait;
        setError("settings command rejected");
      }
      break;

    case GetDeviceTimeWait: {
      uint32_t secs = 0;
      if (code == RESP_CODE_CURR_TIME && parseCurrTime(f, len, secs)) {
        device_time_ = secs;
        device_time_ms_ = now_ms_();
        have_device_time_ = true;
        last_op_.result = OpStatus::Result::Ok;
        awaiting_ = NoWait;
      }
      break;
    }

    default:
      break;  // unknown or unsolicited frame: ignore, keep waiting
  }
}

// --- Timeout -----------------------------------------------------------------

void CompanionClient::checkTimeout() {
  if (awaiting_ == NoWait) return;
  if (now_ms_() - last_send_ms_ < kTimeoutMs) return;
  // Sends are NEVER retried: the radio may already have put the message on
  // air, so a retry would duplicate it. Channel ops are not retried either.
  // Everything else is retried once.
  const bool may_retry = awaiting_ != SendChannelWait && awaiting_ != SendDirectWait &&
                         awaiting_ != SetChannelWait && awaiting_ != RemoveChannelWait &&
                         awaiting_ != SetAdvertNameWait && awaiting_ != SetRadioWait &&
                         awaiting_ != SetTxPowerWait && awaiting_ != SetPathHashModeWait &&
                         awaiting_ != SetDeviceTimeWait &&
                         awaiting_ != SendSelfAdvertWait && awaiting_ != SetAdvertLatLonWait &&
                         awaiting_ != GetDeviceTimeWait && awaiting_ != LoginWait &&
                         awaiting_ != StatusReqWait && awaiting_ != CliWait;
  if (retry_count_ == 0 && may_retry) {
    retry_count_ = 1;
    link_.send(tx_, tx_len_);  // retry the identical frame once
    last_send_ms_ = now_ms_();
    return;
  }
  failCurrent();
}

// Resolves a command that timed out after its single retry: sends are marked
// Failed, a channel fetch is skipped, connect steps move on, sync ends Ready
// (otherwise a dead radio would loop the sync forever).
void CompanionClient::failCurrent() {
  const Wait w = awaiting_;
  awaiting_ = NoWait;
  tx_len_ = 0;
  switch (w) {
    case SendChannelWait:
    case SendDirectWait:
      store_.markFailed(cur_msg_id_);
      setError("send timed out");
      break;
    case SetChannelWait:
    case RemoveChannelWait:
      last_op_.result = OpStatus::Result::Failed;
      setError("channel command timed out");
      break;
    case SetAdvertNameWait:
    case SetRadioWait:
    case SetTxPowerWait:
    case SetPathHashModeWait:
    case SetDeviceTimeWait:
    case SendSelfAdvertWait:
    case SetAdvertLatLonWait:
    case GetDeviceTimeWait:
    case ContactOpWait:
    case FavReadWait:
    case FavWriteWait:
    case AutoAddSetWait:
      last_op_.result = OpStatus::Result::Failed;
      setError("settings command timed out");
      break;
    case LoginWait:
      store_.session.state = model::Session::LoginTimeout;
      store_.touch();
      break;
    case StatusReqWait:
      store_.session.status_pending = false;
      store_.session.status_timeout = true;
      store_.touch();
      break;
    case CliWait:
      store_.session.cli_pending = false;
      store_.session.addCli(strings::cli_no_reply);
      store_.touch();
      break;
    case GetChannelWait:
      channel_idx_++;
      setError("channel timed out");
      break;
    case GetContactsWait:
      state_ = State::GetChannel;
      channel_idx_ = 0;
      setError("contacts timed out");
      break;
    case DeviceQueryWait:
      state_ = State::AppStart;
      setError("device info timed out");
      break;
    case AppStartWait:
      if (state_ == State::AppStart) state_ = State::GetContacts;
      setError("self info timed out");
      break;
    case SyncWait:
      state_ = State::Ready;
      sync_requested_ = false;
      setError("sync timed out");  // end the sync; step() must not restart it
      break;
    default:
      break;
  }
}

// --- Outgoing sends ----------------------------------------------------------

void CompanionClient::flushNextSend() {
  if (pending_count_ == 0) return;
  PendingSend p = pending_[pending_head_];
  pending_head_ = (pending_head_ + 1) % kMaxPendingSends;
  pending_count_--;
  size_t n;
  if (p.kind == model::ConvDirect) {
    n = buildSendText(tx_, FRAME_MAX, p.prefix, p.timestamp, p.text, 0);
    if (n == 0) {
      store_.markFailed(p.msg_id);
      setError("frame too large");
      return;
    }
    awaiting_ = SendDirectWait;
  } else {
    n = buildSendChannelText(tx_, FRAME_MAX, p.idx, p.timestamp, p.text);
    if (n == 0) {
      store_.markFailed(p.msg_id);
      setError("frame too large");
      return;
    }
    awaiting_ = SendChannelWait;
  }
  tx_len_ = n;
  cur_msg_id_ = p.msg_id;
  retry_count_ = 0;
  sendFrame();
}

// Adds the message to the store first so the UI sees it as Pending right away.
// Returns 0 when the queue is full or the store refused the message.
uint16_t CompanionClient::enqueueText(uint8_t kind, uint8_t idx, const uint8_t* prefix,
                                      const char* text, uint32_t timestamp) {
  if (pending_count_ >= kMaxPendingSends) return 0;
  model::ConvId conv = {};
  conv.kind = kind;
  conv.idx = idx;
  if (prefix) memcpy(conv.prefix, prefix, 6);
  const char* sender = have_self_ ? self_.node_name : "";
  return store_.addOutgoing(conv, sender, text, timestamp);
}

bool CompanionClient::queueSend(PendingSend& p) {
  if (pending_count_ >= kMaxPendingSends) return false;
  p.used = true;
  pending_[pending_tail_] = p;
  pending_tail_ = (pending_tail_ + 1) % kMaxPendingSends;
  pending_count_++;
  return true;
}

bool CompanionClient::sendChannelText(uint8_t idx, const char* text, uint32_t timestamp) {
  PendingSend p = {};
  p.kind = model::ConvChannel;
  p.idx = idx;
  p.timestamp = timestamp;
  p.msg_id = enqueueText(model::ConvChannel, idx, NULL, text, timestamp);
  if (p.msg_id == 0) return false;
  snprintf(p.text, sizeof(p.text), "%s", text);
  return queueSend(p);
}

bool CompanionClient::sendDirectText(const uint8_t prefix6[6], const char* text, uint32_t timestamp) {
  PendingSend p = {};
  p.kind = model::ConvDirect;
  p.timestamp = timestamp;
  memcpy(p.prefix, prefix6, 6);
  p.msg_id = enqueueText(model::ConvDirect, 0, prefix6, text, timestamp);
  if (p.msg_id == 0) return false;
  snprintf(p.text, sizeof(p.text), "%s", text);
  return queueSend(p);
}

// --- Channel ops ---------------------------------------------------------------

bool CompanionClient::queueOp(PendingOp& p, bool track) {
  if (op_count_ >= kMaxPendingSends) return false;
  op_pending_[op_tail_] = p;
  op_tail_ = (op_tail_ + 1) % kMaxPendingSends;
  op_count_++;
  if (track) last_op_ = OpStatus{op_seq_next_++, OpStatus::Result::Pending};
  return true;
}

bool CompanionClient::setChannel(uint8_t idx, const char* name, const uint8_t key[16]) {
  PendingOp p = {};
  p.kind = OpSetChannel;
  p.idx = idx;
  snprintf(p.name, sizeof(p.name), "%s", name);
  memcpy(p.key, key, 16);
  return queueOp(p);
}

bool CompanionClient::removeChannel(uint8_t idx) {
  PendingOp p = {};  // empty name, all-zero key: how MeshCore removes channels
  p.kind = OpRemoveChannel;
  p.idx = idx;
  return queueOp(p);
}

void CompanionClient::flushNextOp() {
  if (op_count_ == 0) return;
  cur_op_ = op_pending_[op_head_];
  op_head_ = (op_head_ + 1) % kMaxPendingSends;
  op_count_--;
  size_t n = 0;
  switch (cur_op_.kind) {
    case OpSetAdvertName:
      n = buildSetAdvertName(tx_, FRAME_MAX, cur_op_.name);
      awaiting_ = SetAdvertNameWait;
      break;
    case OpSetRadio:
      n = buildSetRadioParams(tx_, FRAME_MAX, cur_op_.freq_khz, cur_op_.bw_hz, cur_op_.sf,
                              cur_op_.cr);
      awaiting_ = SetRadioWait;
      break;
    case OpSetTxPower:
      n = buildSetTxPower(tx_, FRAME_MAX, cur_op_.dbm);
      awaiting_ = SetTxPowerWait;
      break;
    case OpSetPathHashMode:
      n = buildSetPathHashMode(tx_, FRAME_MAX, cur_op_.path_hash_mode);
      awaiting_ = SetPathHashModeWait;
      break;
    case OpSetDeviceTime:
      n = buildSetDeviceTime(tx_, FRAME_MAX, cur_op_.unix_secs);
      awaiting_ = SetDeviceTimeWait;
      break;
    case OpSendSelfAdvert:
      n = buildSendSelfAdvert(tx_, FRAME_MAX, cur_op_.flood);
      awaiting_ = SendSelfAdvertWait;
      break;
    case OpSetAdvertLatLon:
      n = buildSetAdvertLatLon(tx_, FRAME_MAX, cur_op_.lat_e6, cur_op_.lon_e6);
      awaiting_ = SetAdvertLatLonWait;
      break;
    case OpRemoveContact:
      n = buildContactKeyCmd(tx_, FRAME_MAX, CMD_REMOVE_CONTACT, cur_op_.pub);
      awaiting_ = ContactOpWait;
      break;
    case OpResetPath:
      n = buildContactKeyCmd(tx_, FRAME_MAX, CMD_RESET_PATH, cur_op_.pub);
      awaiting_ = ContactOpWait;
      break;
    case OpShareContact:
      n = buildContactKeyCmd(tx_, FRAME_MAX, CMD_SHARE_CONTACT, cur_op_.pub);
      awaiting_ = ContactOpWait;
      break;
    case OpAddContact:
      n = buildAddContact(tx_, FRAME_MAX, cur_op_.pub, cur_op_.idx, cur_op_.name);
      awaiting_ = ContactOpWait;
      break;
    case OpSetManualAdd:
      n = buildSetManualAdd(tx_, FRAME_MAX, cur_op_.flood);
      awaiting_ = ContactOpWait;
      break;
    case OpLookupContact:
      n = buildContactKeyCmd(tx_, FRAME_MAX, CMD_GET_CONTACT_BY_KEY, cur_op_.pub);
      awaiting_ = LookupWait;
      break;
    case OpSetFavorite:
      n = buildContactKeyCmd(tx_, FRAME_MAX, CMD_GET_CONTACT_BY_KEY, cur_op_.pub);
      awaiting_ = FavReadWait;
      break;
    case OpGetAutoAdd:
      n = buildGetAutoAdd(tx_, FRAME_MAX);
      awaiting_ = AutoAddGetWait;
      break;
    case OpSetAutoAdd:
      n = buildSetAutoAdd(tx_, FRAME_MAX, cur_op_.idx, cur_op_.path_hash_mode);
      awaiting_ = AutoAddSetWait;
      break;
    case OpGetDeviceTime:
      n = buildGetDeviceTime(tx_, FRAME_MAX);
      awaiting_ = GetDeviceTimeWait;
      break;
    case OpLogin:
      n = buildSendLogin(tx_, FRAME_MAX, cur_op_.pub, cur_op_.text);
      awaiting_ = LoginWait;
      break;
    case OpStatusReq:
      n = buildStatusReq(tx_, FRAME_MAX, cur_op_.pub);
      awaiting_ = StatusReqWait;
      break;
    case OpCli:
      n = buildSendCli(tx_, FRAME_MAX, cur_op_.pub, nowUnix(), cur_op_.text);
      awaiting_ = CliWait;
      break;
    default: {
      awaiting_ = NoWait;
      n = buildSetChannel(tx_, FRAME_MAX, cur_op_.idx, cur_op_.name, cur_op_.key);
      awaiting_ = cur_op_.kind == OpRemoveChannel ? RemoveChannelWait : SetChannelWait;
      break;
    }
  }
  if (n == 0) {
    const uint8_t k = cur_op_.kind;
    awaiting_ = NoWait;
    setError("frame too large");
    if (k == OpLogin || k == OpStatusReq || k == OpCli) {
      model::Session& se = store_.session;
      if (k == OpLogin) se.state = model::Session::LoginFailed;
      else if (k == OpStatusReq) se.status_pending = false;
      else { se.cli_pending = false; se.addCli(strings::cli_send_failed); }
      store_.touch();
      return;
    }
    if (k == OpLookupContact || k == OpGetAutoAdd) return;  // untracked
    last_op_.result = OpStatus::Result::Failed;
    return;
  }
  tx_len_ = n;
  retry_count_ = 0;
  sendFrame();
}

bool CompanionClient::setNodeName(const char* name) {
  PendingOp p = {};
  p.kind = OpSetAdvertName;
  snprintf(p.name, sizeof(p.name), "%s", name);
  return queueOp(p);
}

bool CompanionClient::setRadio(uint32_t freq_khz, uint32_t bw_hz, uint8_t sf, uint8_t cr) {
  PendingOp p = {};
  p.kind = OpSetRadio;
  p.freq_khz = freq_khz;
  p.bw_hz = bw_hz;
  p.sf = sf;
  p.cr = cr;
  return queueOp(p);
}

bool CompanionClient::removeContact(const uint8_t pub32[32]) {
  PendingOp p = {};
  p.kind = OpRemoveContact;
  memcpy(p.pub, pub32, 32);
  return queueOp(p);
}

bool CompanionClient::resetPath(const uint8_t pub32[32]) {
  PendingOp p = {};
  p.kind = OpResetPath;
  memcpy(p.pub, pub32, 32);
  return queueOp(p);
}

bool CompanionClient::shareContact(const uint8_t pub32[32]) {
  PendingOp p = {};
  p.kind = OpShareContact;
  memcpy(p.pub, pub32, 32);
  return queueOp(p);
}

bool CompanionClient::addContact(const uint8_t pub32[32], uint8_t type, const char* name) {
  if (!name || !name[0]) return false;
  PendingOp p = {};
  p.kind = OpAddContact;
  memcpy(p.pub, pub32, 32);
  p.idx = type;
  snprintf(p.name, sizeof(p.name), "%s", name);
  return queueOp(p);
}

bool CompanionClient::setManualAdd(bool manual) {
  PendingOp p = {};
  p.kind = OpSetManualAdd;
  p.flood = manual;
  return queueOp(p);
}

bool CompanionClient::setFavorite(const uint8_t pub32[32], bool on) {
  PendingOp p = {};
  p.kind = OpSetFavorite;
  memcpy(p.pub, pub32, 32);
  p.flood = on;
  return queueOp(p);
}

bool CompanionClient::setAutoAdd(uint8_t config, uint8_t max_hops) {
  PendingOp p = {};
  p.kind = OpSetAutoAdd;
  p.idx = config;
  p.path_hash_mode = max_hops > 64 ? 64 : max_hops;
  return queueOp(p);
}

bool CompanionClient::setTxPower(int8_t dbm) {
  PendingOp p = {};
  p.kind = OpSetTxPower;
  p.dbm = dbm;
  return queueOp(p);
}

bool CompanionClient::setPathHashMode(uint8_t mode) {
  if (mode > 2) return false;  // engine would answer ERR; never send it
  PendingOp p = {};
  p.kind = OpSetPathHashMode;
  p.path_hash_mode = mode;
  return queueOp(p);
}

bool CompanionClient::setClock(uint32_t unix_secs) {
  PendingOp p = {};
  p.kind = OpSetDeviceTime;
  p.unix_secs = unix_secs;
  return queueOp(p);
}

bool CompanionClient::sendAdvert(bool flood) {
  PendingOp p = {};
  p.kind = OpSendSelfAdvert;
  p.flood = flood;
  return queueOp(p);
}

bool CompanionClient::setLocation(int32_t lat_e6, int32_t lon_e6) {
  PendingOp p = {};
  p.kind = OpSetAdvertLatLon;
  p.lat_e6 = lat_e6;
  p.lon_e6 = lon_e6;
  return queueOp(p);
}

// --- Repeater session -------------------------------------------------------------

uint32_t CompanionClient::remoteDeadline(const uint8_t* f, size_t len) {
  Sent s;
  uint32_t wait = 0;
  if (parseSent(f, len, s)) wait = s.est_timeout + 4000;  // engine's estimate + margin
  if (wait < kRemoteMinWaitMs) wait = kRemoteMinWaitMs;
  if (wait > 60000) wait = 60000;
  return now_ms_() + wait;
}

bool CompanionClient::repeaterLogin(const uint8_t pub32[32], const char* password) {
  PendingOp p = {};
  p.kind = OpLogin;
  memcpy(p.pub, pub32, 32);
  snprintf(p.text, sizeof(p.text), "%s", password ? password : "");
  if (!queueOp(p, false)) return false;
  model::Session& se = store_.session;
  se.begin(pub32);
  se.state = model::Session::LoggingIn;
  se.admin = false;
  se.login_deadline_ms = now_ms_() + 60000;  // until RESP_CODE_SENT gives the estimate
  store_.touch();
  return true;
}

bool CompanionClient::repeaterStatus(const uint8_t pub32[32]) {
  PendingOp p = {};
  p.kind = OpStatusReq;
  memcpy(p.pub, pub32, 32);
  if (!queueOp(p, false)) return false;
  model::Session& se = store_.session;
  se.begin(pub32);
  se.status_pending = true;
  se.status_timeout = false;
  se.status_deadline_ms = now_ms_() + 60000;
  store_.touch();
  return true;
}

bool CompanionClient::repeaterCommand(const uint8_t pub32[32], const char* command) {
  if (!command || !command[0]) return false;
  PendingOp p = {};
  p.kind = OpCli;
  memcpy(p.pub, pub32, 32);  // only the first 6 bytes (prefix) go on the wire
  snprintf(p.text, sizeof(p.text), "%s", command);
  if (!queueOp(p, false)) return false;
  model::Session& se = store_.session;
  se.begin(pub32);
  char line[model::kCliLineMax + 1];
  snprintf(line, sizeof(line), "> %s", command);
  se.addCli(line);
  se.cli_pending = true;
  se.cli_deadline_ms = now_ms_() + 60000;
  store_.touch();
  return true;
}

void CompanionClient::checkSession() {
  model::Session& se = store_.session;
  if (!se.active) return;
  const uint32_t now = now_ms_();
  bool changed = false;
  if (se.state == model::Session::LoggingIn && (int32_t)(now - se.login_deadline_ms) >= 0) {
    se.state = model::Session::LoginTimeout;
    changed = true;
  }
  if (se.status_pending && (int32_t)(now - se.status_deadline_ms) >= 0) {
    se.status_pending = false;
    se.status_timeout = true;
    changed = true;
  }
  if (se.cli_pending && (int32_t)(now - se.cli_deadline_ms) >= 0) {
    se.cli_pending = false;
    se.addCli(strings::cli_no_reply);
    changed = true;
  }
  if (changed) store_.touch();
}

bool CompanionClient::requestClock() {
  PendingOp p = {};
  p.kind = OpGetDeviceTime;
  return queueOp(p);
}

void CompanionClient::setError(const char* msg) {
  snprintf(last_error_, sizeof(last_error_), "%s", msg);
}

}  // namespace proto
}  // namespace cm