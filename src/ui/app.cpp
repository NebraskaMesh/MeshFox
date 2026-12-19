// MeshFox UI logic implementation. See app.h for the contract.

#include "ui/app.h"

#include <stdio.h>
#include <string.h>

#include "core/channel_util.h"
#include "ui/strings.h"

namespace cm {
namespace ui {

namespace {

constexpr int kTabCount = 5;

// One conversation in the Chats list while it is being built.
struct ChatEntry {
  model::ConvId conv;
  uint32_t ts;  // timestamp of the newest message, 0 when there is none
  uint32_t unread;
  char preview[kPreviewMax];
  bool is_channel;
  bool mention = false;
};

void copyTrunc(char* dst, size_t cap, const char* src) {
  size_t n = strlen(src);
  if (n >= cap) n = utf8::fitBytes(src, cap - 1);  // never cut a character in half
  memcpy(dst, src, n);
  dst[n] = 0;
}

bool sameConv(const model::ConvId& a, const model::ConvId& b) {
  if (a.kind != b.kind) return false;
  if (a.kind == model::ConvChannel) return a.idx == b.idx;
  return memcmp(a.prefix, b.prefix, 6) == 0;
}

// Title for a conversation row: channel name, contact name, or 12 hex chars
// when the direct sender is not a known contact.
void convTitle(const model::ConvId& conv, const model::Store& store, char* out, size_t cap) {
  if (conv.kind == model::ConvChannel) {
    copyTrunc(out, cap, store.channel(conv.idx).name);
    return;
  }
  int ci = store.findContactByPrefix(conv.prefix, 6);
  if (ci >= 0) {
    copyTrunc(out, cap, store.contact((size_t)ci).name);
    return;
  }
  char hex[13];
  toHex(conv.prefix, 6, hex);
  copyTrunc(out, cap, hex);
}

}  // namespace

// Fixed-point parse of one decimal token: "62.5" -> 62500 with 3 decimals.
static bool parseMilli(const char*& p, uint32_t* out) {
  while (*p == ' ' || *p == ',') p++;
  if (*p < '0' || *p > '9') return false;
  uint32_t whole = 0;
  while (*p >= '0' && *p <= '9') {
    whole = whole * 10 + (uint32_t)(*p - '0');
    if (whole > 100000) return false;
    p++;
  }
  uint32_t frac = 0, scale = 100;
  if (*p == '.') {
    p++;
    while (*p >= '0' && *p <= '9') {
      if (scale > 0) {
        frac += (uint32_t)(*p - '0') * scale;
        scale /= 10;
      }
      p++;
    }
  }
  if (*p && *p != ' ' && *p != ',') return false;
  *out = whole * 1000 + frac;
  return true;
}

bool parseRadioText(const char* text, uint32_t* freq_khz, uint32_t* bw_hz, uint8_t* sf, uint8_t* cr) {
  if (!text) return false;
  const char* p = text;
  uint32_t f, b, s, c;
  if (!parseMilli(p, &f) || !parseMilli(p, &b) || !parseMilli(p, &s) || !parseMilli(p, &c)) return false;
  while (*p == ' ') p++;
  if (*p) return false;  // extra tokens
  if (f < 150000 || f > 2500000) return false;        // 150..2500 MHz, in kHz
  if (b < 7000 || b > 500000) return false;           // 7..500 kHz, in Hz
  if (s % 1000 || c % 1000) return false;             // SF and CR are whole numbers
  s /= 1000;
  c /= 1000;
  if (s < 5 || s > 12 || c < 5 || c > 8) return false;
  *freq_khz = f;
  *bw_hz = b;
  *sf = (uint8_t)s;
  *cr = (uint8_t)c;
  return true;
}

App::App(model::Store& store, SendFn send) : store_(store), send_(send) {
  for (size_t i = 0; i < model::kMaxMessages; i++) chat_[i] = nullptr;
  rebuild();
}

const char* App::tabName() const {
  static const char* const names[kTabCount] = {strings::tab_chats, strings::tab_contacts,
                                               strings::tab_repeaters, strings::tab_gps,
                                               strings::tab_setup};
  return names[tab_];
}

const char* App::draft() const { return draft_; }

void App::setSelfInfo(const proto::SelfInfo* info) {
  if (info && self_info_ && memcmp(info, &self_info_copy_, sizeof(*info)) == 0) return;
  if (info == nullptr) {
    self_info_ = nullptr;
    return;
  }
  self_info_copy_ = *info;
  self_info_ = &self_info_copy_;
}

// ---------------------------------------------------------------------------
// Key handling
// ---------------------------------------------------------------------------

void App::handleKey(const input::KeyEvent& key) {
  last_key_ms_ = now_ms_;
  if (fox_idle_) {  // any key just wakes the screen
    fox_idle_ = false;
    dirty_ = true;
    return;
  }
  if (in_fox_ && mode_ == Mode::Normal) {
    handleFoxKey(key);
    dirty_ = true;
    return;
  }
  if (key.ch == '0' && pet_ && mode_ == Mode::Normal && !in_chat_ && !in_console_ && !in_radar_ &&
      !cp_open_ && !hd_open_ && !rpt_open_ && !help_) {
    in_fox_ = true;
    fox_stats_ = false;
    pending_sound_ = Sound::Select;
    dirty_ = true;
    return;
  }
  if (key.tab && in_chat_ && mode_ == Mode::Normal && mentionSuggestion()) {
    completeMention();
    dirty_ = true;
    return;
  }
  if (mode_ == Mode::Wizard) {
    handleWizardKey(key);
    dirty_ = true;
    return;
  }
  if (mode_ == Mode::Emoji) {
    handlePickerKey(key);
    dirty_ = true;
    return;
  }
  if (isEmojiKey(key) && ((in_chat_ && mode_ == Mode::Normal) || mode_ == Mode::Input ||
                          (in_console_ && mode_ == Mode::Normal))) {
    picker_target_ = mode_ == Mode::Input ? PtInput : in_console_ ? PtConsole : PtDraft;
    openPicker();
    dirty_ = true;
    return;
  }
  // The overlay text field types like a chat draft.
  if (in_radar_ && mode_ == Mode::Normal) {
    handleRadarKey(key);
    dirty_ = true;
    return;
  }
  if (tab_ == 1 && mode_ == Mode::Normal && !in_chat_ && !cp_open_ && !hd_open_ && (key.ch == 'f' || key.ch == 'F')) {
    cp_filter_ = (uint8_t)((cp_filter_ + 1) % CfCount);
    highlight_ = 0;
    static char msg[40];
    snprintf(msg, sizeof(msg), strings::showing_fmt, strings::contact_filter_names[cp_filter_]);
    setStatus(msg);
    rebuild();
    dirty_ = true;
    return;
  }
  bool typing_state = typing_ || in_chat_ || in_console_ || mode_ == Mode::Input;
  input::Action a = input::mapKey(key, typing_state);
  if (a == input::Action::None) return;

  if (in_console_ && mode_ == Mode::Normal) {
    handleConsoleKey(a, key);
    dirty_ = true;
    return;
  }

  // While a Menu/Input/Confirm/Share overlay is open, normal keys (tab jumps,
  // paging, New, Options, Help) do nothing; only the overlay reacts.
  if (mode_ != Mode::Normal) {
    handleOverlay(a, key);
    dirty_ = true;
    return;
  }

  if (in_chat_) {
    refreshChat();  // pick up messages that arrived while the chat was open
  } else {
    rebuild();
  }

  switch (a) {
    case input::Action::Up:
    case input::Action::Down: {
      int dir = (a == input::Action::Down) ? 1 : -1;
      if (in_chat_) {
        if (dir > 0 && chat_top_ + 1 < chat_count_) chat_top_++;
        if (dir < 0 && chat_top_ > 0) chat_top_--;
      } else if (row_count > 0) {
        size_t n = row_count;
        highlight_ = (highlight_ + n + (size_t)dir) % n;  // wraps
      }
      break;
    }
    case input::Action::PrevPage:
      if (!in_chat_ && row_count > 0) {
        highlight_ = (highlight_ >= 5) ? highlight_ - 5 : 0;
      }
      break;
    case input::Action::NextPage:
      if (!in_chat_ && row_count > 0) {
        highlight_ = (highlight_ + 5 < row_count) ? highlight_ + 5 : row_count - 1;
      }
      break;
    case input::Action::Open:
      if (!in_chat_) openHighlighted();
      break;
    case input::Action::Back:
      if (in_chat_) {  // one press leaves the chat; the draft is kept for it
        typing_ = false;
        in_chat_ = false;
        rebuild();
      } else if (tab_ == 1 && (cp_open_ || hd_open_)) {  // back to the contact list
        cp_open_ = false;
        hd_open_ = false;
        highlight_ = 0;
        rebuild();
      } else if (tab_ == 2 && rpt_open_) {  // back to the repeater list
        rpt_open_ = false;
        highlight_ = 0;
        rebuild();
      }
      break;
    case input::Action::PrevTab:
      tab_ = (tab_ + kTabCount - 1) % kTabCount;
      typing_ = false;
      highlight_ = 0;
      rebuild();
      break;
    case input::Action::NextTab:
      tab_ = (tab_ + 1) % kTabCount;
      typing_ = false;
      highlight_ = 0;
      rebuild();
      break;
    case input::Action::JumpTab:
      if (key.ch >= '1' && key.ch <= '5') {
        tab_ = key.ch - '1';
        typing_ = false;
        highlight_ = 0;
        rebuild();
      }
      break;
    case input::Action::Options:
      handleOptions();
      break;
    case input::Action::New:
      handleNew();
      break;
    case input::Action::Help:
      help_ = !help_;
      break;
    case input::Action::Char:
      if (in_chat_) {
        typing_ = true;
        appendChar(key.ch);
      }
      break;
    case input::Action::Backspace:
      if (typing_) eraseChar();
      break;
    case input::Action::Send:
      if (typing_) sendDraft();
      break;
    case input::Action::CursorLeft:
    case input::Action::CursorRight:
      break;  // no draft cursor editing yet
    default:
      break;
  }
  // Rows must reflect the action just taken (e.g. the Transmit row after a
  // toggle), so rebuild after the switch, not just before it.
  if (in_chat_) {
    refreshChat();
  } else {
    rebuild();
  }
  dirty_ = true;
}

// ---------------------------------------------------------------------------
// Lists
// ---------------------------------------------------------------------------

void App::refresh() {
  pollOpResult();  // finish a pending channel change if the radio answered
  checkNewMentions();
  if (in_console_) {
    const size_t n = consoleCount();
    if (n == 0 || console_scroll_ + 1 >= n || console_follow_) consoleFollow();
    rebuild();
    dirty_ = true;
    return;
  }
  if (in_chat_) {
    bool at_bottom = chat_count_ == 0 || chat_top_ + 1 >= chat_count_;
    store_.markRead(chat_conv_);  // the open chat is being read
    refreshChat();
    if (at_bottom && chat_count_ > 0) chat_top_ = chat_count_ - 1;  // follow new messages
  } else {
    rebuild();
  }
  dirty_ = true;
}

void App::rebuild() {
  row_count = 0;
  for (size_t i = 0; i < kMaxRows; i++) rows[i].mention = false;
  switch (tab_) {
    case 0: buildChats(); break;
    case 1: buildContacts(); break;
    case 2: buildRepeaters(); break;
    case 3:
      if (in_radar_) buildRadar();
      buildGps();
      break;
    case 4: buildSetup(); break;
    default: break;
  }
  if (highlight_ >= row_count) highlight_ = 0;
}

void App::buildChats() {
  static ChatEntry entries[kMaxRows];  // static: too big for the loop task's stack
  size_t n = 0;

  // Messages come newest first; the first time a conversation shows up is
  // its newest message, so entries start out in the right order.
  const model::Message* msgs[model::kMaxMessages];
  size_t mcount = store_.messagesAll(msgs, model::kMaxMessages);
  for (size_t i = 0; i < mcount && n < kMaxRows; i++) {
    const model::Message& m = *msgs[i];
    bool seen = false;
    for (size_t j = 0; j < n; j++) {
      if (sameConv(entries[j].conv, m.conv)) { seen = true; break; }
    }
    if (seen) continue;
    ChatEntry& e = entries[n++];
    e.conv = m.conv;
    e.ts = m.timestamp;
    e.unread = store_.unreadFor(m.conv);
    e.is_channel = (m.conv.kind == model::ConvChannel);
    e.mention = false;
    if (e.unread) {  // does any unread message here mention us?
      const model::Message* um[16];
      size_t un = store_.messagesFor(m.conv, um, e.unread < 16 ? e.unread : 16);
      for (size_t k = 0; k < un && !e.mention; k++) e.mention = mentionsMe(*um[k]);
    }
    // Channel previews show "Sender: text" ("You" for our own messages);
    // direct previews are just the text.
    char pbuf[model::kTextMax + model::kNameMax + 8];  // full text; copyTrunc cuts it safely
    if (e.is_channel) {
      snprintf(pbuf, sizeof(pbuf), "%s: %s", m.outgoing ? strings::you : m.sender, m.text);
    } else {
      snprintf(pbuf, sizeof(pbuf), "%s", m.text);
    }
    copyTrunc(e.preview, sizeof(e.preview), pbuf);
  }

  // Used channels without messages go last.
  for (uint8_t idx = 0; idx < model::kMaxChannels && n < kMaxRows; idx++) {
    if (!store_.channel(idx).used) continue;
    model::ConvId conv = {};
    conv.kind = model::ConvChannel;
    conv.idx = idx;
    bool seen = false;
    for (size_t j = 0; j < n; j++) {
      if (sameConv(entries[j].conv, conv)) { seen = true; break; }
    }
    if (seen) continue;
    ChatEntry& e = entries[n++];
    e.conv = conv;
    e.ts = 0;
    e.unread = store_.unreadFor(conv);
    e.preview[0] = 0;
    e.is_channel = true;
  }

  // Stable sort by newest timestamp, descending (ts 0 stays last).
  for (size_t i = 1; i < n; i++) {
    ChatEntry key = entries[i];
    size_t j = i;
    while (j > 0 && entries[j - 1].ts < key.ts) {
      entries[j] = entries[j - 1];
      j--;
    }
    entries[j] = key;
  }

  for (size_t i = 0; i < n; i++) {
    convTitle(entries[i].conv, store_, rows[i].title, sizeof(rows[i].title));
    rows[i].unread = entries[i].unread;
    rows[i].mention = entries[i].mention;
    copyTrunc(rows[i].preview, sizeof(rows[i].preview), entries[i].preview);
    row_conv[i] = entries[i].conv;
    row_actionable[i] = true;
    rows[i].last_ts = entries[i].ts;
    if (entries[i].conv.kind == model::ConvChannel) {
      switch (store_.channel(entries[i].conv.idx).kind) {
        case ChannelKind::Hashtag: rows[i].icon = RowIcon::Hashtag; break;
        case ChannelKind::Private: rows[i].icon = RowIcon::Private; break;
        case ChannelKind::Public: rows[i].icon = RowIcon::Public; break;
      }
    } else {
      rows[i].icon = RowIcon::Direct;
    }
  }
  row_count = n;
}

static bool contactTypeMatches(uint8_t filter, uint8_t type) {
  switch (filter) {
    case App::CfCompanions: return type == 1 || type == 0;
    case App::CfRepeaters: return type == 2;
    case App::CfRooms: return type == 3;
    case App::CfSensors: return type == 4;
    default: return true;
  }
}

static uint8_t contactIcon(uint8_t type) {
  switch (type) {
    case 2: return RowIcon::Repeater;
    case 3: return RowIcon::Room;
    case 4: return RowIcon::Sensor;
    default: return RowIcon::Contact;
  }
}

static const char* contactTypeName(uint8_t type) {
  switch (type) {
    case 2: return strings::type_repeater;
    case 3: return strings::type_room;
    case 4: return strings::type_sensor;
    default: return strings::type_companion;
  }
}

// "Repeater, 2 hops" / "Companion, direct" / "Room, route unknown".
static void routeText(const model::Contact& c, char* out, size_t cap) {
  const uint8_t hops = c.out_path_len & 0x3F;
  char r[24];
  if (c.out_path_len == 0xFF) snprintf(r, sizeof(r), "%s", strings::cp_route_unknown);
  else if (hops == 0) snprintf(r, sizeof(r), "%s", strings::cp_direct);
  else if (hops == 1) snprintf(r, sizeof(r), "%s", strings::cp_one_hop);
  else snprintf(r, sizeof(r), strings::cp_hops_fmt, (unsigned)hops);
  snprintf(out, cap, "%s, %s", contactTypeName(c.type), r);
}

void App::buildContacts() {
  if (cp_open_) {
    buildContactPage();
    return;
  }
  if (hd_open_) {
    buildHeardPage();
    return;
  }
  cl_heard_row_ = -1;
  size_t idxs[model::kMaxContacts];
  size_t n = 0;
  for (size_t i = 0; i < model::kMaxContacts && n < kMaxRows; i++) {
    const model::Contact& c = store_.contact(i);
    if (c.used && contactTypeMatches(cp_filter_, c.type)) idxs[n++] = i;
  }
  // Favorites first, then most recently heard, then by name.
  auto before = [this](const model::Contact& a, const model::Contact& b) {
    const bool fa = a.favorite(), fb = b.favorite();
    if (fa != fb) return fa;
    if (a.last_advert != b.last_advert) return a.last_advert > b.last_advert;
    return strcmp(a.name, b.name) < 0;
  };
  for (size_t i = 1; i < n; i++) {
    size_t v = idxs[i];
    size_t j = i;
    while (j > 0 && before(store_.contact(v), store_.contact(idxs[j - 1]))) {
      idxs[j] = idxs[j - 1];
      j--;
    }
    idxs[j] = v;
  }
  // Status rows above the contacts: list full, and nodes heard but not added.
  size_t r = 0;
  auto info = [&](const char* title, const char* preview, bool actionable) {
    copyTrunc(rows[r].title, sizeof(rows[r].title), title);
    copyTrunc(rows[r].preview, sizeof(rows[r].preview), preview);
    rows[r].unread = 0;
    rows[r].icon = RowIcon::Setting;
    rows[r].last_ts = 0;
    row_conv[r] = model::ConvId{};
    row_actionable[r] = actionable;
    r++;
  };
  const size_t total = store_.contactCount();
  char line[kTitleMax + 16];
  if (store_.contacts_full || total >= model::kMaxContacts) {
    uint8_t cfg = 0, hops = 0;
    const bool over = contact_actions_ && contact_actions_->autoadd &&
                      contact_actions_->autoadd(&cfg, &hops) && (cfg & proto::AUTOADD_OVERWRITE_OLDEST);
    snprintf(line, sizeof(line), strings::cl_full_fmt, (unsigned)total, (unsigned)model::kMaxContacts);
    info(line, over ? strings::cl_full_hint_over : strings::cl_full_hint_stop, false);
  }
  const size_t heard = store_.discoveredCount();
  if (heard > 0 && cp_filter_ == CfAll) {
    snprintf(line, sizeof(line), strings::cl_heard_fmt, (unsigned)heard);
    cl_heard_row_ = (int)r;
    info(line, strings::cl_heard_hint, true);
  }
  if (n == 0) {
    info(cp_filter_ == CfAll ? strings::contacts_none : strings::contacts_none_filter, "", false);
    rows[r - 1].icon = RowIcon::None;
    row_count = r;
    return;
  }
  if (n + r + 1 > kMaxRows) n = kMaxRows - r - 1;
  for (size_t k = 0; k < n; k++) {
    const size_t i = r + k;
    const model::Contact& c = store_.contact(idxs[k]);
    const bool fav = c.favorite();
    char title[kTitleMax + 8];
    snprintf(title, sizeof(title), "%s%s", fav ? "\xE2\xAD\x90 " : "", c.name);  // star emoji
    copyTrunc(rows[i].title, sizeof(rows[i].title), title);
    model::ConvId conv = {};
    conv.kind = model::ConvDirect;
    memcpy(conv.prefix, c.pub_key, 6);
    conv.idx = 0;
    rows[i].unread = store_.unreadFor(conv);
    rows[i].icon = contactIcon(c.type);
    const model::Message* m = nullptr;
    if (store_.messagesFor(conv, &m, 1) > 0) {
      copyTrunc(rows[i].preview, sizeof(rows[i].preview), m->text);
    } else {
      routeText(c, rows[i].preview, sizeof(rows[i].preview));
    }
    rows[i].last_ts = c.last_advert;
    row_conv[i] = conv;
    row_actionable[i] = true;
  }
  r += n;
  // Footer: how full the list is.
  snprintf(line, sizeof(line), strings::cl_count_fmt, (unsigned)total, (unsigned)model::kMaxContacts);
  info(line, strings::cl_count_hint, false);
  rows[r - 1].icon = RowIcon::None;
  row_count = r;
}

void App::buildHeardPage() {
  size_t n = 0;
  const size_t count = store_.discoveredCount();
  for (size_t i = 0; i < count && n < kMaxRows; i++) {
    const model::Discovered& d = store_.discovered(i);
    copyTrunc(rows[n].title, sizeof(rows[n].title), d.name[0] ? d.name : "?");
    char r[24];
    if (d.path_len == 0xFF) copyTrunc(r, sizeof(r), "");
    else if (d.path_len == 0) copyTrunc(r, sizeof(r), strings::cp_direct);
    else snprintf(r, sizeof(r), strings::cp_hops_fmt, (unsigned)(d.path_len & 0x3F));
    char p[kPreviewMax + 8];
    snprintf(p, sizeof(p), "%s%s%s", contactTypeName(d.type), r[0] ? ", " : "", r);
    copyTrunc(rows[n].preview, sizeof(rows[n].preview), p);
    rows[n].unread = 0;
    rows[n].icon = contactIcon(d.type);
    rows[n].last_ts = 0;
    row_conv[n] = model::ConvId{};
    memcpy(row_conv[n].prefix, d.pub_key, 6);
    row_actionable[n] = true;
    n++;
  }
  if (n == 0) {
    copyTrunc(rows[0].title, sizeof(rows[0].title), strings::heard_none);
    rows[0].preview[0] = 0;
    rows[0].unread = 0;
    rows[0].icon = RowIcon::None;
    rows[0].last_ts = 0;
    row_conv[0] = model::ConvId{};
    row_actionable[0] = false;
    n = 1;
  }
  row_count = n;
}

void App::heardPageOpen(size_t row) {
  if (row >= store_.discoveredCount()) return;
  const model::Discovered& d = store_.discovered(row);
  if (!contact_actions_ || !contact_actions_->add || !settings_) {
    setStatus(strings::not_available);
    return;
  }
  if (waiting_) {
    setStatus(strings::status_busy);
    return;
  }
  startSetting(contact_actions_->add(d.pub_key, d.type, d.name[0] ? d.name : "?"));
}

void App::autoaddToggle(uint8_t bit) {
  uint8_t cfg = 0, hops = 0;
  if (!contact_actions_ || !contact_actions_->autoadd || !contact_actions_->set_autoadd ||
      !contact_actions_->autoadd(&cfg, &hops) || !settings_) {
    setStatus(strings::not_available);
    return;
  }
  if (waiting_) {
    setStatus(strings::status_busy);
    return;
  }
  startSetting(contact_actions_->set_autoadd((uint8_t)(cfg ^ bit), hops));
}

void App::buildContactPage() {
  const int ci = store_.findContactByPrefix(cp_key_, 32);
  if (ci < 0) {  // removed: back to the list
    cp_open_ = false;
    highlight_ = 0;
    buildContacts();
    return;
  }
  const model::Contact& c = store_.contact((size_t)ci);
  size_t n = 0;
  auto add = [&](const char* title, const char* preview, bool actionable, uint8_t icon, uint32_t ts) {
    copyTrunc(rows[n].title, sizeof(rows[n].title), title);
    copyTrunc(rows[n].preview, sizeof(rows[n].preview), preview ? preview : "");
    rows[n].unread = 0;
    rows[n].icon = icon;
    rows[n].last_ts = ts;
    row_conv[n] = model::ConvId{};
    row_actionable[n] = actionable;
    n++;
  };
  char buf[kPreviewMax + 16];
  routeText(c, buf, sizeof(buf));
  add(c.name, buf, false, contactIcon(c.type), c.last_advert);
  add(c.type == 2 ? strings::cp_open_rpt : strings::cp_send, "", true, RowIcon::Setting, 0);
  const bool fav = c.favorite();
  add(fav ? strings::cp_fav_on : strings::cp_fav_off, strings::cp_fav_hint, true, RowIcon::Setting, 0);
  add(strings::cp_share_qr, strings::cp_share_qr_hint, true, RowIcon::Setting, 0);
  add(strings::cp_share_near, strings::cp_share_near_hint, true, RowIcon::Setting, 0);
  add(strings::cp_reset, strings::cp_reset_hint, true, RowIcon::Setting, 0);
  add(strings::cp_remove, strings::cp_remove_hint, true, RowIcon::Setting, 0);
  // Details.
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", c.pub_key[i]);
  char t[kTitleMax + 16];
  snprintf(t, sizeof(t), "%s %.24s", strings::cp_key, hex);
  add(t, hex + 24, false, RowIcon::None, 0);
  if (geo::known(c.lat, c.lon)) {
    char la[16], lo[16];
    snprintf(la, sizeof(la), "%.4f", c.lat / 1e6);
    snprintf(lo, sizeof(lo), "%.4f", c.lon / 1e6);
    snprintf(t, sizeof(t), "%s %s, %s", strings::cp_loc, la, lo);
    buf[0] = 0;
    int32_t olat, olon;
    bool gps;
    if (radarOrigin(olat, olon, gps)) {
      char d[16];
      const float m = geo::distanceM(olat, olon, c.lat, c.lon);
      const float b = geo::bearingDeg(olat, olon, c.lat, c.lon);
      geo::formatDistance(m, metric(), d, sizeof(d));
      snprintf(buf, sizeof(buf), "%s %s from you", d, geo::compass16(b));
    }
    add(t, buf, false, RowIcon::None, 0);
  }
  row_count = n;
}

void App::contactPageOpen(size_t row) {
  const int ci = store_.findContactByPrefix(cp_key_, 32);
  if (ci < 0) return;
  const model::Contact& c = store_.contact((size_t)ci);
  const ContactActions* ca = contact_actions_;
  switch (row) {
    case CpMain:
      if (c.type == 2) {  // repeater: its page on the Repeaters tab
        cp_open_ = false;
        tab_ = 2;
        openRepeaterPage(c);
        rebuild();
      } else {
        model::ConvId conv = {};
        conv.kind = model::ConvDirect;
        memcpy(conv.prefix, c.pub_key, 6);
        openChat(conv);
      }
      return;
    case CpFavorite:
      if (!ca || !ca->set_favorite || !settings_) {
        setStatus(strings::not_available);
        return;
      }
      if (waiting_) {
        setStatus(strings::status_busy);
        return;
      }
      startSetting(ca->set_favorite(c.pub_key, !c.favorite()));
      return;
    case CpShareQr:
      share_text_[0] = 0;
      if (!ca || !ca->link_for || !ca->link_for(c.pub_key, share_text_, sizeof(share_text_))) {
        setStatus(strings::not_available);
        return;
      }
      copyTrunc(share_name_, sizeof(share_name_), c.name);
      mode_ = Mode::Share;
      return;
    case CpShareNearby:
    case CpResetPath:
      if (!ca || !settings_) {
        setStatus(strings::not_available);
        return;
      }
      if (waiting_) {
        setStatus(strings::status_busy);
        return;
      }
      startSetting(row == CpShareNearby ? (ca->share && ca->share(c.pub_key))
                                        : (ca->reset_path && ca->reset_path(c.pub_key)));
      return;
    case CpRemove:
      if (!ca || !settings_) {
        setStatus(strings::not_available);
        return;
      }
      snprintf(confirm_text_, sizeof(confirm_text_), strings::confirm_remove_fmt, c.name);
      confirm_kind_ = ConfirmRemoveContact;
      mode_ = Mode::Confirm;
      return;
    default:
      return;
  }
  rebuild();
}

// Signed fixed-point degrees: -96712345 -> "-96.712345".
static void formatE6(int32_t v, char* out, size_t cap) {
  uint32_t a = v < 0 ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
  snprintf(out, cap, "%s%u.%06u", v < 0 ? "-" : "", (unsigned)(a / 1000000u), (unsigned)(a % 1000000u));
}

void formatUtc(uint32_t t, char* out, size_t cap) {
  // civil_from_days (Howard Hinnant), valid for the 1970-2099 range used here.
  uint32_t days = t / 86400u, secs = t % 86400u;
  int32_t z = (int32_t)days + 719468;
  int32_t era = z / 146097;
  uint32_t doe = (uint32_t)(z - era * 146097);
  uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int32_t y = (int32_t)yoe + era * 400;
  uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  uint32_t mp = (5 * doy + 2) / 153;
  uint32_t d = doy - (153 * mp + 2) / 5 + 1;
  uint32_t m = mp < 10 ? mp + 3 : mp - 9;
  if (m <= 2) y++;
  snprintf(out, cap, "%04d-%02u-%02u %02u:%02u:%02u", (int)y, (unsigned)m, (unsigned)d,
           (unsigned)(secs / 3600), (unsigned)((secs / 60) % 60), (unsigned)(secs % 60));
}

void App::buildGps() {
  char buf[kTitleMax + 16], num[20];
  const gps::Fix* f = gps_fix_;
  size_t n = 0;
  auto add = [&](const char* text, bool actionable) {
    copyTrunc(rows[n].title, sizeof(rows[n].title), text);
    rows[n].unread = 0;
    rows[n].preview[0] = 0;
    rows[n].icon = actionable ? RowIcon::Setting : RowIcon::None;
    rows[n].last_ts = 0;
    row_conv[n] = model::ConvId{};
    row_actionable[n] = actionable;
    n++;
  };
  if (power_ && power_->gps_mode == power::GpsOff) {
    add(strings::gps_off_setup, false);
  } else if (gps_sleeping_) {
    add(strings::gps_sleeping, false);  // the last fix stays readable below
  }
  if (power_ && power_->gps_mode == power::GpsOff) {
    // nothing more: no live data while the module is off
  } else if (!f || (!f->valid && f->sats == 0 && f->unix_time == 0)) {
    if (!gps_sleeping_) add(strings::gps_no_data, false);
  } else {
    snprintf(buf, sizeof(buf), f->valid ? strings::gps_fix_fmt : strings::gps_search_fmt, (unsigned)f->sats);
    add(buf, false);
    if (f->valid) {
      formatE6(f->lat_e6, num, sizeof(num));
      snprintf(buf, sizeof(buf), "%s %s", strings::gps_lat, num);
      add(buf, false);
      formatE6(f->lon_e6, num, sizeof(num));
      snprintf(buf, sizeof(buf), "%s %s", strings::gps_lon, num);
      add(buf, false);
      snprintf(buf, sizeof(buf), strings::gps_alt_fmt, (long)(f->alt_dm / 10),
               (unsigned)(f->hdop_x10 / 10), (unsigned)(f->hdop_x10 % 10));
      add(buf, false);
    }
    if (f->unix_time) {
      formatUtc(f->unix_time, num, sizeof(num));
      snprintf(buf, sizeof(buf), "%s %s", strings::gps_utc, num);
      add(buf, false);
    }
  }
  // Actions stay at fixed positions from the end so they are easy to find.
  add(strings::gps_radar, true);
  add(strings::gps_set_clock, true);
  add(strings::gps_use_position, true);
  row_count = n;
}

void App::gpsOpen(size_t row) {
  const char* title = rows[row].title;
  if (strcmp(title, strings::gps_radar) == 0) {
    in_radar_ = true;
    help_ = false;
    radar_sel_valid_ = false;
    radar_sel_ = 0;
    buildRadar();
    return;
  }
  if (!gps_actions_ || !settings_) {
    setStatus(strings::not_available);
    return;
  }
  if (waiting_) {
    setStatus(strings::status_busy);
    return;
  }
  const gps::Fix* f = gps_fix_;
  if (strcmp(title, strings::gps_set_clock) == 0) {
    if (!f || f->unix_time == 0) {
      setStatus(strings::gps_need_time);
      return;
    }
    startSetting(gps_actions_->set_clock && gps_actions_->set_clock(f->unix_time));
  } else if (strcmp(title, strings::gps_use_position) == 0) {
    if (!f || !f->valid) {
      setStatus(strings::gps_need_fix);
      return;
    }
    startSetting(gps_actions_->set_location && gps_actions_->set_location(f->lat_e6, f->lon_e6));
  }
}

void App::openRepeaterPage(const model::Contact& c) {
  memcpy(rpt_key_, c.pub_key, 32);
  copyTrunc(rpt_name_, sizeof(rpt_name_), c.name);
  rpt_open_ = true;
  in_console_ = false;
  highlight_ = RrLogin;
}

bool App::radarOrigin(int32_t& lat, int32_t& lon, bool& from_gps) const {
  if (gps_fix_ && gps_fix_->valid && geo::known(gps_fix_->lat_e6, gps_fix_->lon_e6)) {
    lat = gps_fix_->lat_e6;
    lon = gps_fix_->lon_e6;
    from_gps = true;
    return true;
  }
  if (self_pos_ && geo::known(self_pos_[0], self_pos_[1])) {
    lat = self_pos_[0];
    lon = self_pos_[1];
    from_gps = false;
    return true;
  }
  return false;
}

static bool radarTypeMatches(uint8_t filter, uint8_t type) {
  switch (filter) {
    case App::RfRepeaters: return type == 2;
    case App::RfCompanions: return type == 1;
    case App::RfRooms: return type == 3;
    default: return true;
  }
}

void App::buildRadar() {
  radar_count_ = 0;
  int32_t olat, olon;
  bool gps;
  if (!radarOrigin(olat, olon, gps)) return;
  for (size_t i = 0; i < model::kMaxContacts; i++) {
    const model::Contact& c = store_.contact(i);
    if (!c.used || !geo::known(c.lat, c.lon) || !radarTypeMatches(radar_filter_, c.type)) continue;
    RadarTarget t;
    t.contact = (uint8_t)i;
    t.dist_m = geo::distanceM(olat, olon, c.lat, c.lon);
    t.bearing = geo::bearingDeg(olat, olon, c.lat, c.lon);
    // Insert sorted, nearest first.
    size_t j = radar_count_;
    while (j > 0 && radar_[j - 1].dist_m > t.dist_m) {
      radar_[j] = radar_[j - 1];
      j--;
    }
    radar_[j] = t;
    radar_count_++;
  }
  // Keep the same node selected when the list changes.
  radar_sel_ = radar_count_ && radar_sel_ >= radar_count_ ? radar_count_ - 1 : radar_sel_;
  if (radar_sel_valid_) {
    for (size_t k = 0; k < radar_count_; k++) {
      if (memcmp(store_.contact(radar_[k].contact).pub_key, radar_sel_key_, 6) == 0) {
        radar_sel_ = k;
        break;
      }
    }
  }
  if (radar_count_) {
    memcpy(radar_sel_key_, store_.contact(radar_[radar_sel_].contact).pub_key, 6);
    radar_sel_valid_ = true;
  }
  if (radar_auto_) {
    // Fit the selected node and most of the others (one far outlier should
    // not squeeze everything into the middle).
    float d = 0;
    if (radar_count_) {
      size_t p80 = (radar_count_ * 8 + 9) / 10;  // ceil(0.8 n)
      d = radar_[p80 - 1].dist_m;
      if (radar_[radar_sel_].dist_m > d) d = radar_[radar_sel_].dist_m;
    }
    radar_range_ = geo::niceRange(d * 1.05f, metric());
  }
}

void App::handleRadarKey(const input::KeyEvent& key) {
  if (key.esc || key.backspace || key.ch == '`') {
    in_radar_ = false;
    rebuild();
    return;
  }
  if (key.enter) {
    if (!radar_count_) return;
    const model::Contact& c = store_.contact(radar_[radar_sel_].contact);
    pending_sound_ = Sound::Select;
    in_radar_ = false;
    if (c.type == 2) {  // repeater: its page on the Repeaters tab
      tab_ = 2;
      openRepeaterPage(c);
      rebuild();
    } else {           // companion / room: the direct chat
      model::ConvId conv = {};
      conv.kind = model::ConvDirect;
      memcpy(conv.prefix, c.pub_key, 6);
      tab_ = 1;
      rebuild();
      openChat(conv);
    }
    return;
  }
  if (key.ch >= '1' && key.ch <= '5') {
    in_radar_ = false;
    tab_ = key.ch - '1';
    highlight_ = 0;
    rebuild();
    return;
  }
  switch (key.ch) {
    case ';':
      if (radar_count_) radar_sel_ = radar_sel_ ? radar_sel_ - 1 : radar_count_ - 1;
      break;
    case '.':
      if (radar_count_) radar_sel_ = (radar_sel_ + 1) % radar_count_;
      break;
    case ',':
      radar_auto_ = false;
      radar_range_ = geo::rangeStep(radar_range_, metric(), -1);
      break;
    case '/':
      radar_auto_ = false;
      radar_range_ = geo::rangeStep(radar_range_, metric(), +1);
      break;
    case 'a':
      radar_auto_ = true;
      break;
    case 'f':
      radar_filter_ = (uint8_t)((radar_filter_ + 1) % RfCount);
      radar_sel_ = 0;
      radar_sel_valid_ = false;
      break;
    case '?':
      help_ = !help_;
      return;
    default:
      return;
  }
  if (radar_count_) {
    memcpy(radar_sel_key_, store_.contact(radar_[radar_sel_].contact).pub_key, 6);
    radar_sel_valid_ = true;
  }
  buildRadar();
}

void App::buildRepeaters() {
  if (rpt_open_) {
    buildRepeaterPage();
    return;
  }
  static constexpr uint8_t kTypeRepeater = 2;  // ADV_TYPE_REPEATER
  size_t idxs[model::kMaxContacts];
  size_t n = 0;
  for (size_t i = 0; i < model::kMaxContacts && n < kMaxRows; i++) {
    const model::Contact& c = store_.contact(i);
    if (c.used && c.type == kTypeRepeater) idxs[n++] = i;
  }
  // Newest advert first (stable insertion sort).
  for (size_t i = 1; i < n; i++) {
    size_t v = idxs[i];
    size_t j = i;
    while (j > 0 && store_.contact(idxs[j - 1]).last_advert < store_.contact(v).last_advert) {
      idxs[j] = idxs[j - 1];
      j--;
    }
    idxs[j] = v;
  }
  if (n == 0) {
    copyTrunc(rows[0].title, sizeof(rows[0].title), strings::rpt_none);
    rows[0].preview[0] = 0;
    rows[0].unread = 0;
    rows[0].icon = RowIcon::None;
    rows[0].last_ts = 0;
    row_conv[0] = model::ConvId{};
    row_actionable[0] = false;
    row_count = 1;
    return;
  }
  for (size_t i = 0; i < n; i++) {
    const model::Contact& c = store_.contact(idxs[i]);
    copyTrunc(rows[i].title, sizeof(rows[i].title), c.name);
    const uint8_t hops = c.out_path_len & 0x3F;
    if (c.out_path_len == 0xFF) copyTrunc(rows[i].preview, sizeof(rows[i].preview), strings::rpt_no_path);
    else if (hops == 0) copyTrunc(rows[i].preview, sizeof(rows[i].preview), strings::rpt_direct);
    else if (hops == 1) copyTrunc(rows[i].preview, sizeof(rows[i].preview), strings::rpt_one_hop);
    else snprintf(rows[i].preview, sizeof(rows[i].preview), strings::rpt_hops_fmt, (unsigned)hops);
    rows[i].unread = 0;
    rows[i].icon = RowIcon::Repeater;
    rows[i].last_ts = c.last_advert;
    model::ConvId conv = {};
    conv.kind = model::ConvDirect;
    memcpy(conv.prefix, c.pub_key, 6);
    row_conv[i] = conv;
    row_actionable[i] = true;
  }
  row_count = n;
}

// Human-friendly durations: "3d 4h", "2h 5m", "45s".
static void fmtDuration(uint32_t s, char* out, size_t cap) {
  if (s >= 86400) snprintf(out, cap, "%lud %luh", (unsigned long)(s / 86400), (unsigned long)((s / 3600) % 24));
  else if (s >= 3600) snprintf(out, cap, "%luh %lum", (unsigned long)(s / 3600), (unsigned long)((s / 60) % 60));
  else if (s >= 60) snprintf(out, cap, "%lum %lus", (unsigned long)(s / 60), (unsigned long)(s % 60));
  else snprintf(out, cap, "%lus", (unsigned long)s);
}

static void fmtSnr(int16_t q4, char* out, size_t cap) {
  int v = q4 * 25;  // hundredths of a dB
  int a = v < 0 ? -v : v;
  snprintf(out, cap, "%s%d.%d", v < 0 ? "-" : "", a / 100, (a % 100) / 10);
}

void App::buildRepeaterPage() {
  const model::Session& se = store_.session;
  const bool mine = se.matches(rpt_key_);
  const uint8_t st = mine ? se.state : (uint8_t)model::Session::Idle;
  size_t n = 0;
  auto add = [&](const char* title, const char* preview, bool actionable, uint8_t icon) {
    if (n >= kMaxRows) return;
    copyTrunc(rows[n].title, sizeof(rows[n].title), title);
    copyTrunc(rows[n].preview, sizeof(rows[n].preview), preview ? preview : "");
    rows[n].unread = 0;
    rows[n].icon = icon;
    rows[n].last_ts = 0;
    row_conv[n] = model::ConvId{};
    row_actionable[n] = actionable;
    n++;
  };
  const char* state_text = st == model::Session::LoggingIn  ? strings::rpt_state_logging
                           : st == model::Session::LoggedIn ? (se.admin ? strings::rpt_state_admin : strings::rpt_state_guest)
                           : st == model::Session::LoginFailed  ? strings::rpt_state_failed
                           : st == model::Session::LoginTimeout ? strings::rpt_state_timeout
                                                                : strings::rpt_state_idle;
  add(rpt_name_, state_text, false, RowIcon::Repeater);
  const bool saved = rpt_actions_ && rpt_actions_->saved_password && rpt_actions_->saved_password(rpt_key_);
  add(strings::rpt_login, saved ? strings::rpt_login_saved : strings::rpt_login_hint, true, RowIcon::Setting);
  const char* status_text = !mine                ? strings::rpt_status_hint
                            : se.status_pending  ? strings::rpt_status_wait
                            : se.status_timeout  ? strings::rpt_status_none
                            : se.has_status      ? strings::rpt_status_got
                                                 : strings::rpt_status_hint;
  add(strings::rpt_get_status, status_text, true, RowIcon::Setting);
  const bool admin = mine && st == model::Session::LoggedIn && se.admin;
  add(strings::rpt_send_command,
      mine && se.cli_pending ? strings::rpt_cmd_wait
                             : (admin ? strings::rpt_cmd_hint_admin : strings::rpt_cmd_hint_guest),
      true, RowIcon::Setting);
  if (admin) {
    for (size_t q = 0; q < strings::rpt_quick_count; q++)
      add(strings::rpt_quick_label[q], strings::rpt_quick_hint[q], true, RowIcon::Setting);
  }

  if (mine && se.has_status) {
    const proto::RepeaterStatus& s = se.status;
    char t[kTitleMax + 16], p[kPreviewMax + 16], a[16], b[16];
    fmtDuration(s.uptime_secs, a, sizeof(a));
    snprintf(t, sizeof(t), "Battery %u.%02u V", (unsigned)(s.batt_mv / 1000), (unsigned)((s.batt_mv % 1000) / 10));
    snprintf(p, sizeof(p), "Up %s", a);
    add(t, p, false, RowIcon::None);
    snprintf(t, sizeof(t), "Noise %d dBm", (int)s.noise_floor);
    if (s.has_ext) {
      fmtSnr(s.last_snr_q4, a, sizeof(a));
      snprintf(p, sizeof(p), "Last RSSI %d  SNR %s", (int)s.last_rssi, a);
    } else {
      snprintf(p, sizeof(p), "Last RSSI %d", (int)s.last_rssi);
    }
    add(t, p, false, RowIcon::None);
    snprintf(t, sizeof(t), "Received %lu", (unsigned long)s.recv);
    snprintf(p, sizeof(p), "flood %lu  direct %lu", (unsigned long)s.recv_flood, (unsigned long)s.recv_direct);
    add(t, p, false, RowIcon::None);
    snprintf(t, sizeof(t), "Sent %lu", (unsigned long)s.sent);
    snprintf(p, sizeof(p), "flood %lu  direct %lu", (unsigned long)s.sent_flood, (unsigned long)s.sent_direct);
    add(t, p, false, RowIcon::None);
    fmtDuration(s.air_secs, a, sizeof(a));
    snprintf(t, sizeof(t), "Airtime TX %s", a);
    if (s.has_ext) {
      fmtDuration(s.rx_air_secs, b, sizeof(b));
      snprintf(p, sizeof(p), "RX %s", b);
    } else {
      p[0] = 0;
    }
    add(t, p, false, RowIcon::None);
    snprintf(t, sizeof(t), "Queue %u", (unsigned)s.tx_queue);
    if (s.has_ext)
      snprintf(p, sizeof(p), "Errors %u  Dups %u/%u", (unsigned)s.err_events, (unsigned)s.direct_dups,
               (unsigned)s.flood_dups);
    else
      p[0] = 0;
    add(t, p, false, RowIcon::None);
  }
  if (mine && se.cliCount() > 0) {
    add(strings::rpt_log_header, "", false, RowIcon::None);
    for (size_t i = 0; i < se.cliCount(); i++) {
      const char* line = se.cliLine(i);
      size_t len = strlen(line);
      const size_t tmax = sizeof(rows[0].title) - 1;
      add(line, len > tmax ? line + tmax : "", false, RowIcon::None);
    }
  }
  row_count = n;
}

size_t App::consoleCount() const {
  const model::Session& se = store_.session;
  return se.matches(rpt_key_) ? se.cliCount() : 0;
}

const char* App::consoleLine(size_t i) const {
  const model::Session& se = store_.session;
  return (se.matches(rpt_key_) && i < se.cliCount()) ? se.cliLine(i) : "";
}

bool App::consolePending() const {
  const model::Session& se = store_.session;
  return se.matches(rpt_key_) && se.cli_pending;
}

void App::consoleFollow() {
  const size_t n = consoleCount();
  console_scroll_ = n ? n - 1 : 0;
  console_follow_ = true;
}

void App::handleConsoleKey(input::Action a, const input::KeyEvent& key) {
  const size_t n = consoleCount();
  switch (a) {
    case input::Action::Char:
      if (console_len_ < kConsoleMax) {
        console_draft_[console_len_++] = key.ch;
        console_draft_[console_len_] = 0;
      }
      break;
    case input::Action::Backspace:
      if (console_len_ > 0) {
        console_len_ = utf8::prevBoundary(console_draft_, console_len_);
        console_draft_[console_len_] = 0;
      }
      break;
    case input::Action::Send: {
      // Trim spaces; an empty line does nothing.
      size_t s = 0, e = console_len_;
      while (s < e && console_draft_[s] == ' ') s++;
      while (e > s && console_draft_[e - 1] == ' ') e--;
      if (s == e) break;
      char cmd[kConsoleMax + 1];
      memcpy(cmd, console_draft_ + s, e - s);
      cmd[e - s] = 0;
      if (rpt_actions_ && rpt_actions_->command && rpt_actions_->command(rpt_key_, cmd)) {
        console_len_ = 0;
        console_draft_[0] = 0;
        pending_sound_ = Sound::Send;
        consoleFollow();
      } else {
        pending_sound_ = Sound::Fail;
        setStatus(strings::rpt_busy);
      }
      break;
    }
    case input::Action::Up:  // Fn+; : older
      if (n && console_scroll_ > 0) console_scroll_--;
      console_follow_ = false;
      break;
    case input::Action::Down:  // Fn+. : newer
      if (n && console_scroll_ + 1 < n) console_scroll_++;
      if (n == 0 || console_scroll_ + 1 >= n) console_follow_ = true;
      break;
    case input::Action::Back:  // leave; the typed line is kept
      in_console_ = false;
      rebuild();
      break;
    default:
      break;  // Tab and the rest do nothing here
  }
}

void App::repeaterPageOpen(size_t row) {
  if (!rpt_actions_) {
    setStatus(strings::not_available);
    return;
  }
  const model::Session& se = store_.session;
  const bool mine = se.matches(rpt_key_);
  if (row == RrLogin) {
    input_kind_ = InLogin;
    input_prompt_ = strings::prompt_login;
    const char* pw = rpt_actions_->saved_password ? rpt_actions_->saved_password(rpt_key_) : nullptr;
    copyTrunc(input_text_, sizeof(input_text_), pw ? pw : "");
    input_len_ = strlen(input_text_);
    mode_ = Mode::Input;
  } else if (row == RrStatus) {
    if (!rpt_actions_->status || !rpt_actions_->status(rpt_key_)) setStatus(strings::rpt_busy);
  } else if (row == RrCommand) {
    if (!(mine && se.state == model::Session::LoggedIn && se.admin)) {
      setStatus(strings::rpt_need_admin);
      return;
    }
    in_console_ = true;
    help_ = false;
    consoleFollow();
  } else if (row >= RrQuick0 && row < RrQuick0 + strings::rpt_quick_count) {
    if (!(mine && se.state == model::Session::LoggedIn && se.admin)) return;
    const char* cmd = strings::rpt_quick_cmd[row - RrQuick0];
    if (!rpt_actions_->command || !rpt_actions_->command(rpt_key_, cmd)) setStatus(strings::rpt_busy);
  }
  rebuild();
}

void App::buildSetup() {
  const proto::SelfInfo* si = self_info_;
  const proto::DeviceInfo* di = (settings_ && settings_->device_info) ? settings_->device_info() : nullptr;
  char buf[kTitleMax + 16];

  snprintf(buf, sizeof(buf), "%s %s", strings::label_name, si ? si->node_name : strings::none);
  copyTrunc(rows[0].title, sizeof(rows[0].title), buf);

  if (si) {
    snprintf(buf, sizeof(buf), "%s %u.%03u MHz %u.%u/%u/%u", strings::label_radio_row,
             (unsigned)(si->freq_khz / 1000), (unsigned)(si->freq_khz % 1000),
             (unsigned)(si->bw_hz / 1000), (unsigned)((si->bw_hz % 1000) / 100),
             (unsigned)si->sf, (unsigned)si->cr);
  } else {
    snprintf(buf, sizeof(buf), "%s %s", strings::label_radio_row, strings::none);
  }
  copyTrunc(rows[1].title, sizeof(rows[1].title), buf);

  if (si) snprintf(buf, sizeof(buf), "%s %d dBm", strings::label_tx_power, (int)si->tx_power_dbm);
  else snprintf(buf, sizeof(buf), "%s %s", strings::label_tx_power, strings::none);
  copyTrunc(rows[2].title, sizeof(rows[2].title), buf);

  const char* hash = strings::unknown;
  if (di && di->has_path_hash_mode) {
    hash = di->path_hash_mode == 0 ? strings::hash_1 : di->path_hash_mode == 1 ? strings::hash_2 : strings::hash_3;
  }
  snprintf(buf, sizeof(buf), "%s %s", strings::label_path_hash, hash);
  copyTrunc(rows[3].title, sizeof(rows[3].title), buf);

  copyTrunc(rows[4].title, sizeof(rows[4].title), strings::row_send_advert);
  copyTrunc(rows[5].title, sizeof(rows[5].title), transmit_on_ ? strings::transmit_on : strings::transmit_off);

  size_t n = 6;
  if (display_) {
    const char* tname = display_->theme == kThemeCustom ? strings::theme_custom_name
                                                        : builtin(display_->theme).name;
    snprintf(buf, sizeof(buf), "%s %s", strings::label_theme, tname);
    copyTrunc(rows[6].title, sizeof(rows[6].title), buf);
    snprintf(buf, sizeof(buf), "%s %s", strings::label_text_size,
             display_->text_size == kTextCompact ? strings::text_compact : strings::text_large);
    copyTrunc(rows[7].title, sizeof(rows[7].title), buf);
    copyTrunc(rows[8].title, sizeof(rows[8].title), strings::row_edit_colors);
    n = 9;
  }
  if (sound_level_) {
    const char* lv = *sound_level_ == 0 ? strings::sound_off
                     : *sound_level_ == 1 ? strings::sound_low : strings::sound_high;
    snprintf(buf, sizeof(buf), "%s %s", strings::label_sound, lv);
    copyTrunc(rows[n].title, sizeof(rows[n].title), buf);
    n++;
  }
  if (metric_) {
    snprintf(buf, sizeof(buf), "%s %s", strings::label_units, *metric_ ? strings::units_metric : strings::units_imperial);
    copyTrunc(rows[n].title, sizeof(rows[n].title), buf);
    n++;
  }
  if (time_) {
    snprintf(buf, sizeof(buf), "%s %s", strings::label_clock,
             time_->source == tz::ClockManual ? strings::clock_manual : strings::clock_gps);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
    if (time_->source == tz::ClockManual)
      copyTrunc(rows[n++].title, sizeof(rows[0].title), strings::row_set_time);
    char z[32];
    if (time_->zone_auto) snprintf(z, sizeof(z), strings::zone_auto_fmt, tz::zoneLabel(*time_));
    else copyTrunc(z, sizeof(z), tz::zoneLabel(*time_));
    snprintf(buf, sizeof(buf), "%s %s", strings::label_zone, z);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
    snprintf(buf, sizeof(buf), "%s %s", strings::label_dst,
             time_->dst == tz::DstOn ? strings::dst_on : time_->dst == tz::DstOff ? strings::dst_off : strings::dst_auto);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
    snprintf(buf, sizeof(buf), "%s %s", strings::label_format, time_->hour24 ? strings::fmt_24 : strings::fmt_12);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
  }
  if (contact_actions_ && contact_actions_->set_manual_add && si) {
    snprintf(buf, sizeof(buf), "%s %s", strings::label_manual_add,
             si->manual_add_contacts ? strings::manual_add_manual : strings::manual_add_auto);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
    uint8_t cfg = 0, hops = 0;
    if (contact_actions_->autoadd && contact_actions_->autoadd(&cfg, &hops)) {
      if (si->manual_add_contacts) {  // which types still get added automatically
        static const char* const labels[4] = {strings::label_aa_chat, strings::label_aa_rpt,
                                              strings::label_aa_room, strings::label_aa_sensor};
        static const uint8_t bits[4] = {proto::AUTOADD_CHAT, proto::AUTOADD_REPEATER,
                                        proto::AUTOADD_ROOM, proto::AUTOADD_SENSOR};
        for (int k = 0; k < 4; k++) {
          snprintf(buf, sizeof(buf), "%s %s", labels[k], (cfg & bits[k]) ? strings::on_text : strings::off_text);
          copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
        }
      }
      char h[24];
      if (hops == 0) copyTrunc(h, sizeof(h), strings::aa_hops_any);
      else if (hops == 1) copyTrunc(h, sizeof(h), strings::aa_hops_direct);
      else snprintf(h, sizeof(h), hops == 2 ? strings::aa_hops_one : strings::aa_hops_fmt, (unsigned)(hops - 1));
      snprintf(buf, sizeof(buf), "%s %s", strings::label_aa_hops, h);
      copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
      snprintf(buf, sizeof(buf), "%s %s", strings::label_when_full,
               (cfg & proto::AUTOADD_OVERWRITE_OLDEST) ? strings::when_full_overwrite : strings::when_full_stop);
      copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
    }
  }
  if (pet_) {
    snprintf(buf, sizeof(buf), "%s %s", strings::label_fox_food, pet_->food_enabled ? strings::on_text : strings::off_text);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
  }
  if (power_) {
    const char* gm = power_->gps_mode == power::GpsAlwaysOn ? strings::gps_mode_always
                     : power_->gps_mode == power::GpsOff     ? strings::gps_mode_off
                                                             : strings::gps_mode_save;
    snprintf(buf, sizeof(buf), "%s %s", strings::label_gps_power, gm);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
    char v[16];
    if (power_->screen_off_min == 0) copyTrunc(v, sizeof(v), strings::screen_off_never);
    else snprintf(v, sizeof(v), strings::screen_off_fmt, (unsigned)power_->screen_off_min);
    snprintf(buf, sizeof(buf), "%s %s", strings::label_screen_off, v);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
  }
  if (batt_mv_ >= 0) {  // live, information only: "Battery: 3982mV +45 chg"
    snprintf(buf, sizeof(buf), "%s %dmV %+d %s", strings::label_battery, batt_mv_, batt_step_,
             batt_charge_ == 1 ? strings::batt_state_chg
             : batt_charge_ == 2 ? strings::batt_state_usb
                                 : strings::batt_state_on);
    copyTrunc(rows[n++].title, sizeof(rows[0].title), buf);
  }
  copyTrunc(rows[n++].title, sizeof(rows[0].title), strings::row_rerun_setup);
  for (size_t i = 0; i < n; i++) {
    rows[i].unread = 0;
    rows[i].preview[0] = 0;
    rows[i].icon = RowIcon::Setting;
    rows[i].last_ts = 0;
    row_conv[i] = model::ConvId{};
    row_actionable[i] = true;
  }
  row_count = n;
}

void App::openHighlighted() {
  if (row_count > 0 && row_actionable[highlight_]) pending_sound_ = Sound::Select;
  if (row_count == 0 || !row_actionable[highlight_]) return;
  if (tab_ == 4) {
    setupOpen(highlight_);
    return;
  }
  if (tab_ == 3) {
    gpsOpen(highlight_);
    return;
  }
  if (tab_ == 1) {
    if (cp_open_) {
      contactPageOpen(highlight_);
      return;
    }
    if (hd_open_) {
      heardPageOpen(highlight_);
      return;
    }
    if ((int)highlight_ == cl_heard_row_) {
      hd_open_ = true;
      highlight_ = 0;
      rebuild();
      return;
    }
    const model::Contact* c = store_.contactByPrefix(row_conv[highlight_].prefix);
    if (!c) return;
    memcpy(cp_key_, c->pub_key, 32);
    cp_open_ = true;
    highlight_ = CpMain;
    rebuild();
    return;
  }
  if (tab_ == 2) {
    if (rpt_open_) {
      repeaterPageOpen(highlight_);
      return;
    }
    const model::Contact* c = store_.contactByPrefix(row_conv[highlight_].prefix);
    if (!c) return;
    openRepeaterPage(*c);
    rebuild();
    return;
  }
  openChat(row_conv[highlight_]);
}

void App::handleSetupOpen() {
  if (transmit_on_) {
    transmit_on_ = false;
    transmit_confirm_ = false;
    return;
  }
  if (!transmit_confirm_) {
    transmit_confirm_ = true;
    setStatus(strings::confirm_transmit);
    return;
  }
  transmit_confirm_ = false;
  transmit_on_ = true;
  setStatus("");
}

// ---------------------------------------------------------------------------
// Chat view
// ---------------------------------------------------------------------------

void App::openChat(const model::ConvId& conv) {
  in_chat_ = true;
  // Keep the saved draft only when reopening the chat it was typed in.
  if (!has_draft_conv_ || !sameConv(draft_conv_, conv)) {
    draft_len_ = 0;
    draft_[0] = 0;
  }
  draft_conv_ = conv;
  has_draft_conv_ = true;
  typing_ = draft_len_ > 0;
  chat_conv_ = conv;
  convTitle(conv, store_, chat_title, sizeof(chat_title));
  store_.markRead(conv);
  refreshChat();
  chat_top_ = (chat_count_ > 0) ? chat_count_ - 1 : 0;  // newest at the bottom
}

void App::refreshChat() {
  // messagesFor returns NEWEST first; the chat shows oldest first with the
  // newest at the bottom of the screen, so reverse into display order.
  const model::Message* newest[model::kMaxMessages];
  size_t n = store_.messagesFor(chat_conv_, newest, model::kMaxMessages);
  for (size_t i = 0; i < n; i++) chat_[i] = newest[n - 1 - i];
  chat_count_ = n;
  if (chat_top_ >= chat_count_) chat_top_ = (chat_count_ > 0) ? chat_count_ - 1 : 0;
}

void App::sendDraft() {
  if (draft_len_ == 0) return;
  if (!transmit_on_) {
    setStatus(strings::send_off_status);
    return;
  }
  bool ok = send_ ? send_(chat_conv_, draft_) : false;
  if (ok) {
    pending_sound_ = Sound::Send;
    draft_len_ = 0;
    draft_[0] = 0;
    setStatus("");
    refreshChat();
    chat_top_ = (chat_count_ > 0) ? chat_count_ - 1 : 0;  // stay at the newest
  } else {
    pending_sound_ = Sound::Fail;
    setStatus(strings::send_failed);
  }
}

void App::appendChar(char c) {
  if (draft_len_ >= kDraftMax) return;
  draft_[draft_len_++] = c;
  draft_[draft_len_] = 0;
}

void App::eraseChar() {
  if (draft_len_ == 0) return;
  draft_len_ = utf8::prevBoundary(draft_, draft_len_);  // a whole emoji at once
  draft_[draft_len_] = 0;
}

void App::setStatus(const char* s) {
  status_ = s;
  status_ms_ = now_ms_;
}

void App::tick(uint32_t now_ms) {
  now_ms_ = now_ms;
  if (pet_ && !fox_idle_ && mode_ == Mode::Normal && now_ms - last_key_ms_ >= kIdleMs) {
    fox_idle_ = true;  // screensaver: the fox until a key is pressed
    dirty_ = true;
  }
  if (!status_[0] || waiting_ || transmit_confirm_) return;
  if (now_ms - status_ms_ >= kStatusMs) {
    status_ = "";
    dirty_ = true;
  }
}

// ---------------------------------------------------------------------------
// Channel management (Menu / Input / Confirm / Share overlays)
// ---------------------------------------------------------------------------

void App::handleNew() {
  if (tab_ == 1 && !cp_open_ && !hd_open_) {
    if (!contact_actions_) {
      setStatus(strings::not_available);
      return;
    }
    menu_kind_ = MenuNewContact;
    copyTrunc(menu_title_, sizeof(menu_title_), strings::menu_new_contact);
    menu_items_[0] = strings::menu_add_link;
    menu_items_[1] = strings::menu_my_qr;
    menu_count_ = 2;
    menu_index_ = 0;
    mode_ = Mode::Menu;
    return;
  }
  if (tab_ != 0) {
    setStatus(strings::not_available);
    return;
  }
  if (!actions_) {
    setStatus(strings::not_available);
    return;
  }
  if (waiting_) {
    setStatus(strings::status_busy);
    return;
  }
  menu_kind_ = MenuNewChannel;
  copyTrunc(menu_title_, sizeof(menu_title_), strings::menu_new_channel);
  menu_items_[0] = strings::menu_join_hashtag;
  menu_items_[1] = strings::menu_create_private;
  menu_items_[2] = strings::menu_join_link;
  menu_items_[3] = strings::menu_join_key;
  menu_items_[4] = strings::menu_join_message;
  menu_count_ = 5;
  menu_index_ = 0;
  mode_ = Mode::Menu;
}

void App::handleOptions() {
  if (tab_ != 0 || row_count == 0 || !row_actionable[highlight_]) {
    setStatus(strings::not_available);
    return;
  }
  const model::ConvId& conv = row_conv[highlight_];
  if (conv.kind != model::ConvChannel) {
    setStatus(strings::options_channels_only);
    return;
  }
  if (!actions_) {
    setStatus(strings::not_available);
    return;
  }
  if (waiting_) {
    setStatus(strings::status_busy);
    return;
  }
  openChannelMenu(conv.idx);
}

void App::openChannelMenu(uint8_t idx) {
  menu_kind_ = MenuChannelOps;
  menu_channel_idx_ = idx;
  copyTrunc(menu_title_, sizeof(menu_title_), store_.channel(idx).name);
  menu_items_[0] = strings::menu_share_channel;
  menu_items_[1] = strings::menu_leave_channel;
  menu_items_[2] = strings::menu_cancel;
  menu_count_ = 3;
  menu_index_ = 0;
  mode_ = Mode::Menu;
}

void App::handleOverlay(input::Action a, const input::KeyEvent& key) {
  switch (mode_) {
    case Mode::Menu:
      if (a == input::Action::Up) {
        if (menu_index_ > 0) menu_index_--;
      } else if (a == input::Action::Down) {
        if (menu_index_ + 1 < menu_count_) menu_index_++;
      } else if (a == input::Action::Open) {
        pickMenuItem();
      } else if (a == input::Action::Back) {
        closeOverlay();
      }
      break;
    case Mode::Input:
      if (a == input::Action::Char) {
        appendInputChar(key.ch);
      } else if (a == input::Action::Backspace) {
        eraseInputChar();
      } else if (a == input::Action::Send) {
        confirmInput();
      } else if (a == input::Action::Back) {
        closeOverlay();
      }
      break;
    case Mode::Confirm:
      if (a == input::Action::Open) {
        confirmYes();
      } else if (a == input::Action::Back) {
        closeOverlay();
      }
      break;
    case Mode::Share:
      if (a == input::Action::Back) closeOverlay();
      break;
    case Mode::ColorEdit:
      if (a == input::Action::Up) {
        edit_role_ = (edit_role_ + roleCount() - 1) % roleCount();
      } else if (a == input::Action::Down) {
        edit_role_ = (edit_role_ + 1) % roleCount();
      } else if (a == input::Action::PrevTab) {
        stepEditColor(-1);
      } else if (a == input::Action::NextTab) {
        stepEditColor(1);
      } else if (a == input::Action::Back || a == input::Action::Open) {
        closeOverlay();
        displayChanged();
        rebuild();
      }
      break;
    default:
      break;
  }
}

void App::pickMenuItem() {
  pending_sound_ = Sound::Select;
  if (menu_kind_ == MenuNewContact) {
    if (menu_index_ == 0) {
      input_kind_ = InContactLink;
      input_prompt_ = strings::prompt_contact_link;
      input_len_ = 0;
      input_text_[0] = 0;
      mode_ = Mode::Input;
    } else {
      share_text_[0] = 0;
      if (!contact_actions_ || !contact_actions_->link_for ||
          !contact_actions_->link_for(nullptr, share_text_, sizeof(share_text_))) {
        closeOverlay();
        setStatus(strings::not_available);
        return;
      }
      copyTrunc(share_name_, sizeof(share_name_), selfName()[0] ? selfName() : strings::my_contact_title);
      mode_ = Mode::Share;
    }
    return;
  }
  if (menu_kind_ == MenuNewChannel) {
    if (menu_index_ == 4) {  // look for a link or key in received messages
      joinFromMessage();
      return;
    }
    if (menu_index_ == 3) {  // name first, then the key
      key_known_ = false;
      input_kind_ = InKeyName;
      input_prompt_ = strings::prompt_key_name;
      input_len_ = 0;
      input_text_[0] = 0;
      mode_ = Mode::Input;
      return;
    }
    // 0 hashtag, 1 private, 2 link; each opens the Input overlay.
    input_kind_ = (uint8_t)menu_index_;
    input_prompt_ = (menu_index_ == 0) ? strings::prompt_hashtag
                    : (menu_index_ == 1) ? strings::prompt_private
                                         : strings::prompt_link;
    input_len_ = 0;
    input_text_[0] = 0;
    mode_ = Mode::Input;
    return;
  }
  if (menu_kind_ == MenuChannelOps) {
    if (menu_index_ == 0) {  // Share: fill the link text from the actions
      copyTrunc(share_name_, sizeof(share_name_), store_.channel(menu_channel_idx_).name);
      share_text_[0] = 0;
      if (actions_ && actions_->share) {
        actions_->share(menu_channel_idx_, share_text_, sizeof(share_text_));
      }
      mode_ = Mode::Share;
      return;
    }
    if (menu_index_ == 1) {  // Leave: ask first
      snprintf(confirm_text_, sizeof(confirm_text_), strings::confirm_leave_fmt,
               store_.channel(menu_channel_idx_).name);
      confirm_kind_ = ConfirmLeave;
      mode_ = Mode::Confirm;
      return;
    }
  }
  if (menu_kind_ == MenuRadioPreset) {
    if (menu_index_ == 0) {  // USA/Canada (Recommended): 910.525 MHz, 62.5 kHz, SF7, CR5
      pend_freq_khz_ = 910525;
      pend_bw_hz_ = 62500;
      pend_sf_ = 7;
      pend_cr_ = 5;
      copyTrunc(confirm_text_, sizeof(confirm_text_), strings::confirm_radio);
      confirm_kind_ = ConfirmRadio;
      mode_ = Mode::Confirm;
    } else {  // Custom...
      input_kind_ = InRadio;
      input_prompt_ = strings::prompt_radio_custom;
      input_len_ = 0;
      input_text_[0] = 0;
      mode_ = Mode::Input;
    }
    return;
  }
  if (menu_kind_ == MenuPathHash) {
    uint8_t mode = (uint8_t)menu_index_;  // 0 = 1-byte, 1 = 2-byte, 2 = 3-byte
    closeOverlay();
    startSetting(settings_->set_path_hash && settings_->set_path_hash(mode));
    return;
  }
  if (menu_kind_ == MenuAdvert) {
    bool flood = menu_index_ == 1;
    closeOverlay();
    startSetting(settings_->send_advert && settings_->send_advert(flood));
    if (waiting_) setStatus(strings::status_advert_sent);
    return;
  }
  closeOverlay();  // Cancel (or anything unknown) just closes the menu
}

App::TimeRow App::timeRowAt(size_t row) const {
  if (!time_ || row < timeBase()) return TrNone;
  size_t k = row - timeBase();
  const bool manual = time_->source == tz::ClockManual;
  static const TimeRow kGps[] = {TrClock, TrZone, TrDst, TrFormat};
  static const TimeRow kManual[] = {TrClock, TrSetTime, TrZone, TrDst, TrFormat};
  if (manual) return k < 5 ? kManual[k] : TrNone;
  return k < 4 ? kGps[k] : TrNone;
}

void App::timeOpen(TimeRow r) {
  auto changed = [this]() {
    if (time_hooks_ && time_hooks_->on_change) time_hooks_->on_change();
    rebuild();
  };
  switch (r) {
    case TrClock:
      time_->source = time_->source == tz::ClockManual ? tz::ClockGps : tz::ClockManual;
      if (time_->source == tz::ClockGps) setStatus(strings::status_gps_clock);
      changed();
      break;
    case TrSetTime: {
      input_kind_ = InDateTime;
      input_prompt_ = strings::prompt_datetime;
      input_text_[0] = 0;
      uint32_t now = (time_hooks_ && time_hooks_->now_utc) ? time_hooks_->now_utc() : 0;
      if (now) {  // start from the current local time, easy to adjust
        int64_t local = (int64_t)now + tz::localOffsetSec(*time_, now);
        int y;
        unsigned mo, d;
        tz::civilFromDays(local / 86400, y, mo, d);
        uint32_t secs = (uint32_t)(local % 86400);
        snprintf(input_text_, sizeof(input_text_), "%04d-%02u-%02u %02u:%02u", y, mo, d,
                 (unsigned)(secs / 3600), (unsigned)((secs / 60) % 60));
      }
      input_len_ = strlen(input_text_);
      mode_ = Mode::Input;
      break;
    }
    case TrZone:
      input_kind_ = InZone;
      input_prompt_ = strings::prompt_zone;
      if (time_->zone_auto) {
        snprintf(input_text_, sizeof(input_text_), "A");
      } else {
        tz::formatOffset(time_->manual_offset_min, input_text_, sizeof(input_text_));
      }
      input_len_ = strlen(input_text_);
      mode_ = Mode::Input;
      break;
    case TrDst:
      time_->dst = (uint8_t)((time_->dst + 1) % 3);  // Auto -> On -> Off
      changed();
      break;
    case TrFormat:
      time_->hour24 = !time_->hour24;
      changed();
      break;
    default:
      break;
  }
}

void App::confirmInput() {
  if (input_kind_ == InContactLink) {
    const uint8_t r = (contact_actions_ && contact_actions_->add_link) ? contact_actions_->add_link(input_text_) : 2;
    if (r == 1) {
      setStatus(strings::status_bad_contact_link);  // keep the box open to fix it
      return;
    }
    closeOverlay();
    if (r == 0) {
      setStatus(strings::status_working);
      waiting_ = true;
      waiting_settings_ = true;
    } else {
      setStatus(strings::status_busy);
    }
    return;
  }
  if (input_kind_ == InLogin || input_kind_ == InCommand) {
    const bool login = input_kind_ == InLogin;
    if (!login && input_len_ == 0) return;  // nothing to send: keep the field open
    bool ok = rpt_actions_ && (login ? (rpt_actions_->login && rpt_actions_->login(rpt_key_, input_text_))
                                     : (rpt_actions_->command && rpt_actions_->command(rpt_key_, input_text_)));
    input_text_[0] = 0;  // never keep a password around
    input_len_ = 0;
    closeOverlay();
    if (!ok) setStatus(strings::rpt_busy);
    rebuild();
    return;
  }
  if (input_kind_ == InZone) {
    const char* t = input_text_;
    while (*t == ' ') t++;
    if (*t == 0 || ((*t == 'a' || *t == 'A') && (t[1] == 0 || t[1] == ' '))) {
      time_->zone_auto = true;
    } else {
      int16_t m = 0;
      if (!tz::parseOffset(t, m)) {
        setStatus(strings::status_bad_zone);
        return;
      }
      time_->zone_auto = false;
      time_->manual_offset_min = m;
    }
    closeOverlay();
    if (time_hooks_ && time_hooks_->on_change) time_hooks_->on_change();
    rebuild();
    return;
  }
  if (input_kind_ == InDateTime) {
    uint32_t now = (time_hooks_ && time_hooks_->now_utc) ? time_hooks_->now_utc() : 0;
    // The offset depends on the date (DST); evaluate it near the typed time.
    uint32_t utc = 0;
    if (!tz::parseLocalDateTime(input_text_, tz::localOffsetSec(*time_, now), utc)) {
      setStatus(strings::status_bad_datetime);
      return;
    }
    uint32_t utc2 = utc;
    tz::parseLocalDateTime(input_text_, tz::localOffsetSec(*time_, utc), utc2);
    closeOverlay();
    if (!time_hooks_ || !time_hooks_->set_clock || !settings_ || waiting_) {
      setStatus(waiting_ ? strings::status_busy : strings::not_available);
      return;
    }
    startSetting(time_hooks_->set_clock(utc2));
    return;
  }
  if (input_kind_ == InName) {
    if (input_len_ == 0) {
      setStatus(strings::status_bad_name);
      return;  // keep the field open
    }
    copyTrunc(pend_name_, sizeof(pend_name_), input_text_);
    snprintf(confirm_text_, sizeof(confirm_text_), strings::confirm_name_fmt, pend_name_);
    confirm_kind_ = ConfirmName;
    mode_ = Mode::Confirm;
    return;
  }
  if (input_kind_ == InRadio) {
    if (!parseRadioText(input_text_, &pend_freq_khz_, &pend_bw_hz_, &pend_sf_, &pend_cr_)) {
      setStatus(strings::status_bad_radio);
      return;
    }
    copyTrunc(confirm_text_, sizeof(confirm_text_), strings::confirm_radio);
    confirm_kind_ = ConfirmRadio;
    mode_ = Mode::Confirm;
    return;
  }
  if (input_kind_ == InTxPower) {
    int v = 0;
    bool ok = input_len_ > 0 && input_len_ <= 2;
    for (size_t i = 0; ok && i < input_len_; i++) {
      if (input_text_[i] < '0' || input_text_[i] > '9') ok = false;
      else v = v * 10 + (input_text_[i] - '0');
    }
    if (!ok || v < 1 || v > 22) {
      setStatus(strings::status_bad_power);
      return;
    }
    closeOverlay();
    startSetting(settings_->set_tx_power && settings_->set_tx_power((int8_t)v));
    return;
  }
  if (input_kind_ == InKeyName) {
    if (!isValidChannelName(input_text_)) {
      setStatus(strings::status_add_bad_name);  // keep the box open to fix it
      return;
    }
    copyTrunc(key_name_, sizeof(key_name_), input_text_);
    if (!key_known_) {  // now ask for the key
      input_kind_ = InKey;
      input_prompt_ = strings::prompt_key;
      input_len_ = 0;
      input_text_[0] = 0;
      return;
    }
    const int r = (actions_ && actions_->join_key) ? actions_->join_key(key_name_, key_) : -4;
    closeOverlay();
    finishChannelAdd(r, InKeyName);
    return;
  }
  if (input_kind_ == InKey) {
    if (!fromHex(input_text_, key_, sizeof(key_))) {
      setStatus(strings::status_add_bad_key);  // keep the box open to fix it
      return;
    }
    const int r = (actions_ && actions_->join_key) ? actions_->join_key(key_name_, key_) : -4;
    closeOverlay();
    finishChannelAdd(r, InKey);
    return;
  }
  int r = -1;
  if (actions_) {
    if (input_kind_ == 0 && actions_->join_hashtag) r = actions_->join_hashtag(input_text_);
    else if (input_kind_ == 1 && actions_->add_private) r = actions_->add_private(input_text_);
    else if (input_kind_ == 2 && actions_->join_link) r = actions_->join_link(input_text_);
  }
  const uint8_t kind = input_kind_;
  closeOverlay();
  finishChannelAdd(r, kind);
}

// Status after an add/join; r is a slot index, or a code from model/channels.h.
void App::finishChannelAdd(int r, uint8_t kind) {
  if (r < 0) {
    // Codes from model/channels.h: -2 duplicate, -3 full, -4 busy, else bad input.
    setStatus(r == -2   ? strings::status_add_duplicate
              : r == -3 ? strings::status_add_full
              : r == -4 ? strings::status_add_busy
              : kind == InLink ? strings::status_add_bad_link
                          : strings::status_add_bad_name);
  } else {
    setStatus(strings::status_adding);
    waiting_ = true;
  }
}

// Newest received message with a share link (joins it) or a 32-hex secret key
// (asks for a name, then joins). No copy and paste needed.
void App::joinFromMessage() {
  static const model::Message* msgs[128];
  const size_t n = store_.messagesAll(msgs, 128);
  for (size_t i = 0; i < n; i++) {
    const model::Message* m = msgs[i];
    if (m->outgoing) continue;
    size_t at = 0;
    if (findShareLink(m->text, &at)) {
      const int r = (actions_ && actions_->join_link) ? actions_->join_link(m->text) : -4;
      closeOverlay();
      finishChannelAdd(r, InLink);
      return;
    }
    if (findSecretKey(m->text, key_)) {
      key_known_ = true;
      snprintf(key_prompt_, sizeof(key_prompt_), strings::prompt_key_name_from_fmt,
               m->sender[0] ? m->sender : "?");
      input_kind_ = InKeyName;
      input_prompt_ = key_prompt_;
      input_len_ = 0;
      input_text_[0] = 0;
      mode_ = Mode::Input;
      return;
    }
  }
  closeOverlay();
  setStatus(strings::status_no_key_found);
}

void App::confirmLeave() {
  uint8_t idx = menu_channel_idx_;
  closeOverlay();
  if (actions_ && actions_->leave) actions_->leave(idx);
  setStatus(strings::status_leaving);
  waiting_ = true;
}

void App::confirmYes() {
  pending_sound_ = Sound::Select;
  if (confirm_kind_ == ConfirmRemoveContact) {
    closeOverlay();
    if (waiting_) {
      setStatus(strings::status_busy);
      return;
    }
    startSetting(contact_actions_ && contact_actions_->remove && contact_actions_->remove(cp_key_));
    return;
  }
  if (confirm_kind_ == ConfirmName) {
    closeOverlay();
    startSetting(settings_ && settings_->set_name && settings_->set_name(pend_name_));
    return;
  }
  if (confirm_kind_ == ConfirmRadio) {
    closeOverlay();
    startSetting(settings_ && settings_->set_radio &&
                 settings_->set_radio(pend_freq_khz_, pend_bw_hz_, pend_sf_, pend_cr_));
    return;
  }
  confirmLeave();
}

// Enter on a Setup row: 0 name, 1 radio, 2 TX power, 3 path hash, 4 advert,
// 5 Transmit (the two-step toggle, works without SettingsActions).
void App::setupOpen(size_t row) {
  if (row < row_count && strcmp(rows[row].title, strings::row_rerun_setup) == 0) {
    startWizard();
    return;
  }
  if (power_ && row < row_count && strncmp(rows[row].title, strings::label_gps_power, strlen(strings::label_gps_power)) == 0) {
    // Power save -> Always on -> Off -> Power save
    power_->gps_mode = power_->gps_mode == power::GpsPowerSave ? power::GpsAlwaysOn
                       : power_->gps_mode == power::GpsAlwaysOn ? power::GpsOff
                                                                : power::GpsPowerSave;
    if (power_changed_) power_changed_();
    rebuild();
    return;
  }
  if (power_ && row < row_count && strncmp(rows[row].title, strings::label_screen_off, strlen(strings::label_screen_off)) == 0) {
    static const uint8_t kSteps[] = {1, 2, 5, 10, 0};
    size_t i = 0;
    while (i < sizeof(kSteps) && kSteps[i] != power_->screen_off_min) i++;
    power_->screen_off_min = kSteps[(i + 1) % sizeof(kSteps)];
    if (power_changed_) power_changed_();
    rebuild();
    return;
  }
  if (pet_ && row < row_count && strncmp(rows[row].title, strings::label_fox_food, strlen(strings::label_fox_food)) == 0) {
    pet_->food_enabled = !pet_->food_enabled;
    if (pet_changed_) pet_changed_();
    rebuild();
    return;
  }
  if (row < row_count && strncmp(rows[row].title, strings::label_manual_add, strlen(strings::label_manual_add)) == 0) {
    if (waiting_) {
      setStatus(strings::status_busy);
      return;
    }
    const bool manual = self_info_ && self_info_->manual_add_contacts;
    startSetting(contact_actions_->set_manual_add(!manual));
    return;
  }
  if (row < row_count) {
    auto starts = [&](const char* label) { return strncmp(rows[row].title, label, strlen(label)) == 0; };
    if (starts(strings::label_aa_chat)) return autoaddToggle(proto::AUTOADD_CHAT);
    if (starts(strings::label_aa_rpt)) return autoaddToggle(proto::AUTOADD_REPEATER);
    if (starts(strings::label_aa_room)) return autoaddToggle(proto::AUTOADD_ROOM);
    if (starts(strings::label_aa_sensor)) return autoaddToggle(proto::AUTOADD_SENSOR);
    if (starts(strings::label_when_full)) return autoaddToggle(proto::AUTOADD_OVERWRITE_OLDEST);
    if (starts(strings::label_aa_hops)) {
      uint8_t cfg = 0, hops = 0;
      if (!contact_actions_->autoadd(&cfg, &hops) || !contact_actions_->set_autoadd || !settings_) {
        setStatus(strings::not_available);
        return;
      }
      if (waiting_) {
        setStatus(strings::status_busy);
        return;
      }
      // Any, direct only, then up to 1..4 and 7 hops (engine value = hops + 1).
      static const uint8_t steps[] = {0, 1, 2, 3, 4, 5, 8};
      size_t at = 0;
      for (size_t k = 0; k < sizeof(steps); k++)
        if (steps[k] == hops) at = k;
      startSetting(contact_actions_->set_autoadd(cfg, steps[(at + 1) % sizeof(steps)]));
      return;
    }
  }
  if (row == 5) {
    handleSetupOpen();
    return;
  }
  if (TimeRow tr = timeRowAt(row)) {
    timeOpen(tr);
    return;
  }
  if (metric_ && row == unitsRow()) {
    *metric_ = *metric_ ? 0 : 1;
    if (units_changed_) units_changed_();
    rebuild();
    return;
  }
  if (sound_level_ && row == soundRow()) {  // cycle Off, Low, High
    *sound_level_ = (uint8_t)((*sound_level_ + 1) % 3);
    if (sound_changed_) sound_changed_();
    pending_sound_ = Sound::Select;  // a sample at the new level (silent when Off)
    rebuild();
    return;
  }
  if (row >= 6 && row <= 8 && display_) {
    if (row == 6) {  // cycle Midnight, High contrast, Amber, Day, Custom
      display_->theme = (uint8_t)((display_->theme + 1) % (builtinCount() + 1));
    } else if (row == 7) {
      display_->text_size = display_->text_size == kTextLarge ? kTextCompact : kTextLarge;
    } else {  // Edit custom colors: switch to the Custom theme while editing
      display_->theme = kThemeCustom;
      edit_role_ = 0;
      mode_ = Mode::ColorEdit;
    }
    displayChanged();
    rebuild();
    return;
  }
  if (!settings_) {
    setStatus(strings::not_available);
    return;
  }
  if (waiting_) {
    setStatus(strings::status_busy);
    return;
  }
  switch (row) {
    case 0:
      input_kind_ = InName;
      input_prompt_ = strings::prompt_name;
      input_len_ = 0;
      input_text_[0] = 0;
      mode_ = Mode::Input;
      break;
    case 1:
      menu_kind_ = MenuRadioPreset;
      copyTrunc(menu_title_, sizeof(menu_title_), strings::menu_radio_preset);
      menu_items_[0] = strings::preset_us;
      menu_items_[1] = strings::preset_custom;
      menu_count_ = 2;
      menu_index_ = 0;
      mode_ = Mode::Menu;
      break;
    case 2:
      input_kind_ = InTxPower;
      input_prompt_ = strings::prompt_tx_power;
      input_len_ = 0;
      input_text_[0] = 0;
      mode_ = Mode::Input;
      break;
    case 3: {
      menu_kind_ = MenuPathHash;
      copyTrunc(menu_title_, sizeof(menu_title_), strings::menu_path_hash);
      menu_items_[0] = strings::hash_1;
      menu_items_[1] = strings::hash_2;
      menu_items_[2] = strings::hash_3;
      menu_count_ = 3;
      const proto::DeviceInfo* di = settings_->device_info ? settings_->device_info() : nullptr;
      menu_index_ = (di && di->has_path_hash_mode && di->path_hash_mode < 3) ? di->path_hash_mode : 0;
      mode_ = Mode::Menu;
      break;
    }
    case 4:
      if (!transmit_on_) {
        setStatus(strings::send_off_status);
        return;
      }
      menu_kind_ = MenuAdvert;
      copyTrunc(menu_title_, sizeof(menu_title_), strings::menu_advert);
      menu_items_[0] = strings::advert_zero;
      menu_items_[1] = strings::advert_flood;
      menu_count_ = 2;
      menu_index_ = 0;
      mode_ = Mode::Menu;
      break;
    default:
      break;
  }
}

void App::startSetting(bool ok) {
  if (!ok) {
    setStatus(strings::status_op_failed);
    return;
  }
  setStatus(strings::status_working);
  waiting_ = true;
  waiting_settings_ = true;
}

void App::closeOverlay() { mode_ = Mode::Normal; }

void App::displayChanged() {
  if (display_changed_) display_changed_();
  dirty_ = true;
}

// Step the current role's color through kPalette. A color that is not in the
// palette (a built-in theme's exact shade) starts from the nearest end.
void App::stepEditColor(int dir) {
  if (!display_) return;
  uint16_t& c = role(display_->custom, edit_role_);
  int at = -1;
  for (int i = 0; i < paletteCount(); i++) {
    if (kPalette[i] == c) {
      at = i;
      break;
    }
  }
  if (at < 0) at = dir > 0 ? -1 : 0;
  at = (at + dir + paletteCount()) % paletteCount();
  c = kPalette[at];
}

void App::pollOpResult() {
  if (!waiting_) return;
  uint8_t (*poll)() = waiting_settings_ ? (settings_ ? settings_->op_result : nullptr)
                                        : (actions_ ? actions_->op_result : nullptr);
  if (!poll) return;
  uint8_t r = poll();
  if (r == (uint8_t)OpResult::Ok) {
    waiting_ = false;
    waiting_settings_ = false;
    if ((tab_ == 4 || tab_ == 1) && !in_chat_) rebuild();  // show the new values
    setStatus(strings::status_op_done);
  } else if (r == (uint8_t)OpResult::Failed) {
    waiting_ = false;
    waiting_settings_ = false;
    pending_sound_ = Sound::Fail;
    setStatus(strings::status_op_failed);
  }
}

void App::appendInputChar(char c) {
  if (input_len_ >= kInputMax) return;
  input_text_[input_len_++] = c;
  input_text_[input_len_] = 0;
}

void App::eraseInputChar() {
  if (input_len_ == 0) return;
  input_len_ = utf8::prevBoundary(input_text_, input_len_);
  input_text_[input_len_] = 0;
}

// ---------------------------------------------------------------------------
// First-run setup wizard
// ---------------------------------------------------------------------------

void App::startWizard() {
  wz_count_ = 0;
  const bool radio = settings_ != nullptr;
  wz_steps_[wz_count_++] = WzWelcome;
  if (radio) wz_steps_[wz_count_++] = WzName;
  if (radio) wz_steps_[wz_count_++] = WzRadio;
  if (time_) wz_steps_[wz_count_++] = WzTime;
  if (radio) wz_steps_[wz_count_++] = WzTransmit;
  wz_steps_[wz_count_++] = WzTutKeys;
  wz_steps_[wz_count_++] = WzTutChats;
  wz_steps_[wz_count_++] = WzTutMore;
  wz_steps_[wz_count_++] = WzDone;
  wz_index_ = 0;
  wz_opt_ = 0;
  copyTrunc(wz_name_, sizeof(wz_name_), selfName());
  wz_name_len_ = strlen(wz_name_);
  in_chat_ = in_console_ = in_radar_ = rpt_open_ = false;
  typing_ = false;
  help_ = false;
  mode_ = Mode::Wizard;
}

size_t App::wizardOptionCount() const {
  switch (wizardStep()) {
    case WzRadio:
    case WzTime:
    case WzTransmit: return 2;
    default: return 0;
  }
}

const char* App::wizardOptionText(size_t i) const {
  switch (wizardStep()) {
    case WzRadio: return i == 0 ? strings::wiz_radio_us : strings::wiz_radio_keep;
    case WzTime: return i == 0 ? strings::wiz_time_12 : strings::wiz_time_24;
    case WzTransmit: return i == 0 ? strings::wiz_tx_on : strings::wiz_tx_off;
    default: return "";
  }
}

void App::wizardApply() {
  switch (wizardStep()) {
    case WzName:
      // Only when it changed; the radio confirms in the background.
      if (wz_name_len_ && strcmp(wz_name_, selfName()) != 0 && settings_ && settings_->set_name)
        settings_->set_name(wz_name_);
      break;
    case WzRadio:
      if (wz_opt_ == 0 && settings_ && settings_->set_radio) settings_->set_radio(910525, 62500, 7, 5);
      break;
    case WzTime:
      if (time_) {
        time_->source = tz::ClockGps;
        time_->zone_auto = true;
        time_->hour24 = wz_opt_ == 1;
        if (time_hooks_ && time_hooks_->on_change) time_hooks_->on_change();
      }
      break;
    case WzTransmit:
      transmit_on_ = wz_opt_ == 0;
      break;
    default:
      break;
  }
}

void App::handleWizardKey(const input::KeyEvent& key) {
  const WizStep step = wizardStep();
  const bool back = key.esc || key.ch == '`';
  if (step == WzName && !back && !key.enter) {  // the name field types
    if (key.backspace) {
      if (wz_name_len_) {
        wz_name_len_ = utf8::prevBoundary(wz_name_, wz_name_len_);
        wz_name_[wz_name_len_] = 0;
      }
    } else if (key.ch >= 0x20 && key.ch < 0x7F && wz_name_len_ + 1 < sizeof(wz_name_)) {
      wz_name_[wz_name_len_++] = key.ch;
      wz_name_[wz_name_len_] = 0;
    }
    return;
  }
  if (back) {
    if (wz_index_ > 0) {
      wz_index_--;
      wz_opt_ = 0;
    }
    return;
  }
  const size_t nopt = wizardOptionCount();
  if (nopt && (key.ch == ';' || key.ch == ',')) {
    wz_opt_ = (wz_opt_ + nopt - 1) % nopt;
    return;
  }
  if (nopt && (key.ch == '.' || key.ch == '/')) {
    wz_opt_ = (wz_opt_ + 1) % nopt;
    return;
  }
  if (!key.enter) return;
  if (step == WzName && wz_name_len_ == 0) {
    setStatus(strings::status_need_name);
    return;
  }
  wizardApply();
  pending_sound_ = Sound::Select;
  if (wz_index_ + 1 < wz_count_) {
    wz_index_++;
    wz_opt_ = 0;
    return;
  }
  // Finished.
  mode_ = Mode::Normal;
  tab_ = 0;
  highlight_ = 0;
  rebuild();
  if (wz_on_done_) wz_on_done_();
}

// ---------------------------------------------------------------------------
// Mentions
// ---------------------------------------------------------------------------

bool App::mentionsMe(const model::Message& m) const {
  return !m.outgoing && mention::mentions(m.text, selfName());
}

// A new incoming message that mentions us gets the Mention sound.
void App::checkNewMentions() {
  const uint32_t now = store_.incoming_counter;
  if (!seen_incoming_init_) {  // messages from before we started don't ring
    seen_incoming_ = now;
    seen_incoming_init_ = true;
    return;
  }
  if (now == seen_incoming_) return;
  uint32_t fresh = now - seen_incoming_;
  seen_incoming_ = now;
  if (fresh > 16) fresh = 16;
  const model::Message* msgs[model::kMaxMessages];
  size_t n = store_.messagesAll(msgs, model::kMaxMessages);
  for (size_t i = 0; i < n && fresh > 0; i++) {
    if (msgs[i]->outgoing) continue;
    fresh--;
    if (mentionsMe(*msgs[i])) {
      pending_sound_ = Sound::Mention;
      return;
    }
  }
}

// ---------------------------------------------------------------------------
// Emoji picker
// ---------------------------------------------------------------------------

void App::openPicker() {
  // "@" group: recent senders in this channel (newest first), for mentions.
  mention_count_ = 0;
  if (picker_target_ == PtDraft && in_chat_ && chat_conv_.kind == model::ConvChannel) {
    for (size_t k = chat_count_; k-- > 0 && mention_count_ < kMentionMax;) {
      const model::Message* m = chat_[k];
      if (!m || m->outgoing || !m->sender[0]) continue;
      bool dup = false;
      for (size_t j = 0; j < mention_count_; j++) dup = dup || strcmp(mention_names_[j], m->sender) == 0;
      if (dup) continue;
      copyTrunc(mention_names_[mention_count_++], kNameMaxUi, m->sender);
    }
  }
  picker_group_count_ = 0;
  if (mention_count_) picker_groups_[picker_group_count_++] = PickGroup{PkMentions, 0};
  if (recent_count_) picker_groups_[picker_group_count_++] = PickGroup{PkRecent, 0};
  for (uint8_t g = 0; g < emoji::kGroupCount && picker_group_count_ < 12; g++)
    picker_groups_[picker_group_count_++] = PickGroup{PkEmoji, g};
  // Start on Recent when there is one, else the first emoji group (the "@"
  // group is one Shift+Tab away).
  picker_group_ = 0;
  for (size_t g = 0; g < picker_group_count_; g++) {
    if (picker_groups_[g].kind != PkMentions) {
      picker_group_ = g;
      break;
    }
  }
  picker_pos_ = 0;
  picker_prev_mode_ = mode_;
  mode_ = Mode::Emoji;
  help_ = false;
}

const char* App::pickerGroupName(size_t g) const {
  if (g >= picker_group_count_) return "";
  switch (picker_groups_[g].kind) {
    case PkMentions: return "@";
    case PkRecent: return strings::emoji_recent;
    default: return emoji::kGroups[picker_groups_[g].idx].name;
  }
}

bool App::pickerIsMentions(size_t g) const {
  return g < picker_group_count_ && picker_groups_[g].kind == PkMentions;
}

size_t App::pickerItemCount(size_t g) const {
  if (g >= picker_group_count_) return 0;
  switch (picker_groups_[g].kind) {
    case PkMentions: return mention_count_;
    case PkRecent: return recent_count_;
    default: return emoji::kGroups[picker_groups_[g].idx].count;
  }
}

uint32_t App::pickerEmoji(size_t g, size_t i) const {
  if (g >= picker_group_count_ || i >= pickerItemCount(g)) return 0;
  switch (picker_groups_[g].kind) {
    case PkRecent: return recent_[i];
    case PkEmoji: return emoji::kCodepoints[emoji::kOrder[emoji::kGroups[picker_groups_[g].idx].first + i]];
    default: return 0;
  }
}

bool App::insertText(const char* s) {
  const size_t n = strlen(s);
  char* buf;
  size_t* len;
  size_t cap;
  switch (picker_target_) {
    case PtInput: buf = input_text_; len = &input_len_; cap = kInputMax; break;
    case PtConsole: buf = console_draft_; len = &console_len_; cap = kConsoleMax; break;
    default: buf = draft_; len = &draft_len_; cap = kDraftMax; break;
  }
  if (*len + n > cap) return false;
  memcpy(buf + *len, s, n);
  *len += n;
  buf[*len] = 0;
  if (picker_target_ == PtDraft) typing_ = true;
  return true;
}

void App::pickerInsert() {
  const size_t g = picker_group_;
  if (picker_pos_ >= pickerItemCount(g)) return;
  char tmp[48];
  if (pickerIsMentions(g)) {
    if (!mention::format(mention_names_[picker_pos_], tmp, sizeof(tmp))) return;
  } else {
    const uint32_t cp = pickerEmoji(g, picker_pos_);
    if (!cp) return;
    tmp[utf8::encode(cp, tmp)] = 0;
    // Remember it in Recent (most recent first, no duplicates).
    size_t k = 0;
    while (k < recent_count_ && recent_[k] != cp) k++;
    if (k == recent_count_) k = recent_count_ < kRecentMax ? recent_count_++ : kRecentMax - 1;
    memmove(&recent_[1], &recent_[0], k * sizeof(recent_[0]));
    recent_[0] = cp;
  }
  if (!insertText(tmp)) setStatus(strings::status_text_full);
}

void App::handlePickerKey(const input::KeyEvent& key) {
  const size_t g = picker_group_;
  const size_t n = pickerItemCount(g);
  const size_t cols = pickerIsMentions(g) ? 1 : kEmojiCols;
  auto close = [this]() { mode_ = picker_prev_mode_; };
  if (key.esc || key.ch == '`' || key.backspace || isEmojiKey(key)) {
    close();
    return;
  }
  if (key.tab) {  // Tab: next group, Shift+Tab: previous
    picker_group_ = key.shift ? (picker_group_ + picker_group_count_ - 1) % picker_group_count_
                              : (picker_group_ + 1) % picker_group_count_;
    picker_pos_ = 0;
    return;
  }
  if (key.enter) {  // insert and close
    pickerInsert();
    close();
    return;
  }
  if (key.ch == '?') {
    help_ = !help_;
    return;
  }
  if (key.ch == ' ') {  // insert and keep picking
    pickerInsert();
    return;
  }
  if (!n) return;
  switch (key.ch) {
    case ';': if (picker_pos_ >= cols) picker_pos_ -= cols; break;
    case '.': if (picker_pos_ + cols < n) picker_pos_ += cols; else picker_pos_ = n - 1; break;
    case ',':
      if (picker_pos_ > 0) picker_pos_--;
      break;
    case '/':
      if (picker_pos_ + 1 < n) picker_pos_++;
      break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// Help and hints
// ---------------------------------------------------------------------------

const char* App::helpText() const {
  switch (mode_) {
    case Mode::Menu: return strings::help_menu;
    case Mode::Input: return strings::help_input;
    case Mode::Emoji: return strings::help_emoji;
    case Mode::Confirm: return strings::help_confirm;
    case Mode::Share: return strings::help_share;
    case Mode::ColorEdit: return strings::help_color_edit;
    default: break;
  }
  if (in_fox_) return strings::help_fox;
  if (in_radar_) return strings::help_radar;
  if (in_console_) return strings::help_console;
  if (in_chat_) return typing_ ? strings::help_chat_typing : strings::help_chat_view;
  switch (tab_) {
    case 0: return strings::help_chats;
    case 1: return cp_open_ ? strings::help_contact_page : strings::help_contacts;
    case 2: return rpt_open_ ? strings::help_rpt_page : strings::help_repeaters;
    case 3: return strings::help_gps;
    case 4: return strings::help_setup;
    default: return strings::none;
  }
}

// ---------------------------------------------------------------------------
// MeshFox companion
// ---------------------------------------------------------------------------

uint32_t App::petNow() const {
  return (time_hooks_ && time_hooks_->now_utc) ? time_hooks_->now_utc() : 0;
}

int App::localHour() const {
  const uint32_t now = petNow();
  if (now == 0) return 12;  // clock unknown: daytime
  const int32_t off = time_ ? tz::localOffsetSec(*time_, now) : 0;
  return (int)(((int64_t)now + off) / 3600 % 24);
}

pet::Mood App::foxMood() const {
  if (!pet_) return pet::Mood::Content;
  return pet_->mood(petNow(), localHour());
}

void App::handleFoxKey(const input::KeyEvent& key) {
  const input::Action a = input::mapKey(key, false);
  if (help_) {  // any key closes the help box
    help_ = false;
    return;
  }
  if (a == input::Action::Help) {
    help_ = true;
    return;
  }
  if (a == input::Action::Back) {
    if (fox_stats_) fox_stats_ = false;
    else in_fox_ = false;
    return;
  }
  if (a == input::Action::JumpTab) {
    in_fox_ = false;
    tab_ = key.ch - '1';
    highlight_ = 0;
    rebuild();
    return;
  }
  if (!pet_) return;
  if (a == input::Action::Open) {
    pet_->event(pet::Event::Pat, petNow());
    fox_action_ = FoxAction::Pat;
    fox_action_ms_ = now_ms_;
    setStatus(strings::fox_patted);
    pending_sound_ = Sound::Select;
    if (pet_changed_) pet_changed_();
    return;
  }
  if (key.ch == 'f' || key.ch == 'F') {
    if (!pet_->food_enabled) {
      setStatus(strings::fox_food_off);
      return;
    }
    if (!pet_->event(pet::Event::Feed, petNow())) {
      setStatus(strings::fox_full);
      return;
    }
    fox_action_ = FoxAction::Eat;
    fox_action_ms_ = now_ms_;
    setStatus(strings::fox_fed);
    pending_sound_ = Sound::Select;
    if (pet_changed_) pet_changed_();
    return;
  }
  if (key.ch == 'i' || key.ch == 'I' || key.tab) fox_stats_ = !fox_stats_;
}

static char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

const char* App::mentionSuggestion() const {
  suggest_[0] = 0;
  if (!in_chat_ || chat_conv_.kind != model::ConvChannel || draft_len_ == 0) return nullptr;
  // The word being typed must be "@" + letters, with the '@' starting a word.
  size_t at = draft_len_;
  while (at > 0) {
    const char ch = draft_[at - 1];
    if (ch == '@') break;
    if (ch == ' ' || ch == '[' || ch == ']') return nullptr;
    at--;
  }
  if (at == 0) return nullptr;
  at--;  // index of the '@'
  if (at > 0 && draft_[at - 1] != ' ') return nullptr;
  const char* typed = draft_ + at + 1;
  const size_t tl = draft_len_ - at - 1;
  const char* me = selfName();
  auto fits = [&](const char* name) {
    if (!name || !name[0] || strlen(name) < tl || strcmp(name, me) == 0) return false;
    for (size_t i = 0; i < tl; i++)
      if (lowerAscii(name[i]) != lowerAscii(typed[i])) return false;
    return true;
  };
  const char* pick = nullptr;
  for (size_t k = chat_count_; k-- > 0 && !pick;) {
    const model::Message* m = chat_[k];
    if (m && !m->outgoing && fits(m->sender)) pick = m->sender;
  }
  for (size_t i = 0; i < model::kMaxContacts && !pick; i++) {
    const model::Contact& c = store_.contact(i);
    if (c.used && fits(c.name)) pick = c.name;
  }
  if (!pick) return nullptr;
  copyTrunc(suggest_, sizeof(suggest_), pick);
  suggest_from_ = at;
  return suggest_;
}

void App::completeMention() {
  char tmp[kNameMaxUi + 8];
  const size_t n = mention::format(suggest_, tmp, sizeof(tmp));
  if (n == 0 || suggest_from_ + n > kDraftMax) {
    setStatus(strings::status_text_full);
    return;
  }
  memcpy(draft_ + suggest_from_, tmp, n);
  draft_len_ = suggest_from_ + n;
  draft_[draft_len_] = 0;
  typing_ = true;
}

const char* App::hint() const {
  if (fox_idle_) return strings::hint_fox_idle;
  if (in_fox_ && mode_ == Mode::Normal) return (pet_ && pet_->food_enabled) ? strings::hint_fox : strings::hint_fox_nofood;
  if (mode_ == Mode::Normal && in_chat_ && mentionSuggestion()) {
    snprintf(hint_buf_, sizeof(hint_buf_), strings::hint_mention_fmt, suggest_);
    return hint_buf_;
  }
  switch (mode_) {
    case Mode::Menu: return strings::hint_menu;
    case Mode::Input: return strings::hint_input;
    case Mode::Wizard: return wizardStep() == WzName ? strings::hint_wizard_name : strings::hint_wizard;
    case Mode::Emoji: return strings::hint_emoji;
    case Mode::Confirm: return strings::hint_confirm;
    case Mode::Share: return strings::hint_share;
    case Mode::ColorEdit: return strings::hint_color_edit;
    default: break;
  }
  if (in_radar_) return strings::hint_radar;
  if (in_console_) return strings::hint_console;
  if (in_chat_) return typing_ ? strings::hint_chat_list : strings::hint_chat_view;
  switch (tab_) {
    case 0: return strings::hint_list;
    case 1: return cp_open_ ? strings::hint_contact_page : hd_open_ ? strings::hint_heard : strings::hint_contacts;
    case 2: return rpt_open_ ? strings::hint_rpt_page : strings::hint_repeaters;
    case 3: return strings::hint_gps;
    case 4: return strings::hint_setup;
    default: return strings::none;
  }
}

}  // namespace ui
}  // namespace cm
