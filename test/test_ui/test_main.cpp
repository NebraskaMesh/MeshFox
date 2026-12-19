// Unity tests for the UI logic (src/ui/app.cpp) and the shared keymap
// (src/input/keymap.cpp). Placeholders only: Alice, Bob, N0CALL.
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "input/keymap.h"
#include "model/store.h"
#include "ui/app.h"
#include "ui/strings.h"

using namespace cm;
using namespace cm::model;
using namespace cm::input;
using namespace cm::ui;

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

static proto::Contact makeContact(const char* name, uint8_t p0, uint8_t p1) {
  proto::Contact c;
  memset(&c, 0, sizeof(c));
  c.pub_key[0] = p0;
  c.pub_key[1] = p1;
  copyStr(c.name, sizeof(c.name), name);
  return c;
}

static proto::ChannelInfo makeChannel(uint8_t idx, const char* name) {
  proto::ChannelInfo ci;
  memset(&ci, 0, sizeof(ci));
  ci.idx = idx;
  copyStr(ci.name, sizeof(ci.name), name);
  return ci;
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

// Fake send: records the call and returns send_result.
static bool send_result = true;
static int send_calls = 0;
static ConvId last_conv = {};
static char last_text[176] = {0};

static bool fakeSend(const ConvId& conv, const char* text) {
  send_calls++;
  last_conv = conv;
  copyStr(last_text, sizeof(last_text), text);
  return send_result;
}

static void resetSend() {
  send_result = true;
  send_calls = 0;
  memset(&last_conv, 0, sizeof(last_conv));
  last_text[0] = 0;
}

static KeyEvent plain(char ch) {
  KeyEvent e;
  memset(&e, 0, sizeof(e));
  e.ch = ch;
  return e;
}

static KeyEvent special(bool enter, bool backspace, bool tab, bool esc) {
  KeyEvent e;
  memset(&e, 0, sizeof(e));
  e.enter = enter;
  e.backspace = backspace;
  e.tab = tab;
  e.esc = esc;
  return e;
}

static KeyEvent fnKey(char ch) {
  KeyEvent e = plain(ch);
  e.fn = true;
  return e;
}

// Types a string one Char key at a time.
static void typeText(App& app, const char* s) {
  for (const char* p = s; *p; p++) app.handleKey(plain(*p));
}

// ---------------------------------------------------------------------------
// Keymap
// ---------------------------------------------------------------------------

void test_keymap_not_typing(void) {
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Up, (unsigned)mapKey(plain(';'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Down, (unsigned)mapKey(plain('.'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::PrevTab, (unsigned)mapKey(plain(','), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::NextTab, (unsigned)mapKey(plain('/'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::PrevPage, (unsigned)mapKey(fnKey(';'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::NextPage, (unsigned)mapKey(fnKey('.'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Open, (unsigned)mapKey(special(true, false, false, false), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Back, (unsigned)mapKey(plain('`'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Back, (unsigned)mapKey(special(false, false, false, true), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::NextTab, (unsigned)mapKey(special(false, false, true, false), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Options, (unsigned)mapKey(plain('o'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Help, (unsigned)mapKey(plain('?'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::New, (unsigned)mapKey(plain('n'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Back, (unsigned)mapKey(special(false, true, false, false), false));
  // Digits jump straight to a tab outside a text box.
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::JumpTab, (unsigned)mapKey(plain('1'), false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::JumpTab, (unsigned)mapKey(plain('5'), false));
  // Unmapped characters do nothing outside a text box.
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::None, (unsigned)mapKey(plain('a'), false));
}

void test_keymap_typing(void) {
  // Printable characters type as-is, including the navigation keys.
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Char, (unsigned)mapKey(plain('a'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Char, (unsigned)mapKey(plain(';'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Char, (unsigned)mapKey(plain('.'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Char, (unsigned)mapKey(plain('/'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Char, (unsigned)mapKey(plain('?'), true));
  // Arrows and the cursor need Fn while typing.
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Up, (unsigned)mapKey(fnKey(';'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Down, (unsigned)mapKey(fnKey('.'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::CursorLeft, (unsigned)mapKey(fnKey(','), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::CursorRight, (unsigned)mapKey(fnKey('/'), true));
  // Digits type while a text box has focus.
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Char, (unsigned)mapKey(plain('1'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Send, (unsigned)mapKey(special(true, false, false, false), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Backspace, (unsigned)mapKey(special(false, true, false, false), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::NextTab, (unsigned)mapKey(special(false, false, true, false), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Back, (unsigned)mapKey(plain('`'), true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Action::Back, (unsigned)mapKey(special(false, false, false, true), true));
}

// ---------------------------------------------------------------------------
// Chats list
// ---------------------------------------------------------------------------

// Fills a store with: channel 2 (msgs ts 5 and 10), channel 3 (ts 20),
// direct chat with Alice prefix A1 B2 (ts 15), and an empty used channel 7.
static void fillStore(Store& store) {
  store.upsertContact(makeContact("Alice", 0xA1, 0xB2));
  store.upsertChannel(makeChannel(2, "Local"));
  store.upsertChannel(makeChannel(3, "Ops"));
  store.upsertChannel(makeChannel(7, "Empty"));
  store.addChannelMsg(makeChannelMsg(2, "Bob: hello", 5));
  store.addChannelMsg(makeChannelMsg(2, "Alice: hi there", 10));
  store.addChannelMsg(makeChannelMsg(3, "Bob: ops msg", 20));
  uint8_t alice[6] = {0xA1, 0xB2, 0, 0, 0, 0};
  store.addContactMsg(makeContactMsg(alice, "alice dm", 15));
}

void test_chats_order_and_unread(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  // Newest message first: Ops (20), Alice (15), Local (10), then the empty
  // channel 7 last.
  TEST_ASSERT_EQUAL_UINT(4, app.rowCount());
  TEST_ASSERT_EQUAL_STRING("Ops", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING("Alice", app.row(1).title);
  TEST_ASSERT_EQUAL_STRING("Local", app.row(2).title);
  TEST_ASSERT_EQUAL_STRING("Empty", app.row(3).title);

  // Preview is the newest message text.
  TEST_ASSERT_EQUAL_STRING("Bob: ops msg", app.row(0).preview);
  TEST_ASSERT_EQUAL_STRING("alice dm", app.row(1).preview);
  TEST_ASSERT_EQUAL_STRING("Alice: hi there", app.row(2).preview);
  TEST_ASSERT_EQUAL_STRING("", app.row(3).preview);

  // Unread badges: 1 for Ops, 1 for Alice, 2 for Local, none for Empty.
  TEST_ASSERT_EQUAL_UINT(1, app.row(0).unread);
  TEST_ASSERT_EQUAL_UINT(1, app.row(1).unread);
  TEST_ASSERT_EQUAL_UINT(2, app.row(2).unread);
  TEST_ASSERT_EQUAL_UINT(0, app.row(3).unread);
}

void test_open_marks_read(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  app.handleKey(plain('.'));  // Down to Alice
  TEST_ASSERT_EQUAL_STRING("Alice", app.row(app.highlight()).title);
  app.handleKey(special(true, false, false, false));  // Enter opens the chat
  TEST_ASSERT_TRUE(app.inChat());
  TEST_ASSERT_EQUAL_UINT(0, store.unreadFor(app.chatConv()));
  // Chat messages are in display order, oldest first, newest at the bottom.
  TEST_ASSERT_EQUAL_UINT(1, app.chatCount());
  TEST_ASSERT_EQUAL_STRING("alice dm", app.chatMsg(0)->text);
}

// ---------------------------------------------------------------------------
// Typing and sending
// ---------------------------------------------------------------------------

void test_typing_and_send(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetSend();

  // Enable transmit first (two-step), otherwise send is blocked.
  for (int i = 0; i < 4; i++) app.handleKey(special(false, false, true, false));  // to Setup
  for (int i = 0; i < 5; i++) app.handleKey(plain('.'));                          // to Transmit row
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.transmitOn());
  app.handleKey(special(false, false, true, false));  // back to Chats (5 tabs wrap)

  // Open the Local channel chat (highlight 0 after the tab cycle... rebuild
  // put it back on Chats; find Local by moving down to it).
  TEST_ASSERT_EQUAL_INT(0, app.tab());
  while (strcmp(app.row(app.highlight()).title, "Local") != 0) {
    app.handleKey(plain('.'));
  }
  app.handleKey(special(true, false, false, false));  // Enter
  TEST_ASSERT_TRUE(app.inChat());
  TEST_ASSERT_FALSE(app.typing());

  typeText(app, "hey");
  TEST_ASSERT_TRUE(app.typing());
  TEST_ASSERT_EQUAL_STRING("hey", app.draft());
  app.handleKey(special(true, false, false, false));  // Enter sends

  TEST_ASSERT_EQUAL_INT(1, send_calls);
  TEST_ASSERT_EQUAL_UINT(ConvChannel, last_conv.kind);
  TEST_ASSERT_EQUAL_UINT(2, last_conv.idx);
  TEST_ASSERT_EQUAL_STRING("hey", last_text);
  TEST_ASSERT_EQUAL_STRING("", app.draft());  // draft cleared on success
}

void test_send_failed_keeps_draft(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetSend();
  send_result = false;

  for (int i = 0; i < 4; i++) app.handleKey(special(false, false, true, false));
  for (int i = 0; i < 5; i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(false, false, true, false));  // back to Chats (5 tabs wrap)
  app.handleKey(special(true, false, false, false));  // open first row
  typeText(app, "keep");
  app.handleKey(special(true, false, false, false));

  TEST_ASSERT_EQUAL_INT(1, send_calls);
  TEST_ASSERT_EQUAL_STRING("keep", app.draft());
  TEST_ASSERT_EQUAL_STRING(strings::send_failed, app.status());
}

void test_send_blocked_while_off(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetSend();

  app.handleKey(special(true, false, false, false));  // open first row (Ops)
  typeText(app, "blocked");
  app.handleKey(special(true, false, false, false));  // Enter = Send

  TEST_ASSERT_EQUAL_INT(0, send_calls);
  TEST_ASSERT_EQUAL_STRING("blocked", app.draft());
  TEST_ASSERT_EQUAL_STRING(strings::send_off_status, app.status());
}

void test_transmit_two_step(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  for (int i = 0; i < 4; i++) app.handleKey(special(false, false, true, false));  // to Setup
  TEST_ASSERT_EQUAL_INT(4, app.tab());
  for (int i = 0; i < 5; i++) app.handleKey(plain('.'));  // to Transmit row
  TEST_ASSERT_EQUAL_STRING(strings::transmit_off, app.row(app.highlight()).title);

  app.handleKey(special(true, false, false, false));  // first Enter: confirm
  TEST_ASSERT_FALSE(app.transmitOn());
  TEST_ASSERT_EQUAL_STRING(strings::confirm_transmit, app.status());

  app.handleKey(special(true, false, false, false));  // second Enter: on
  TEST_ASSERT_TRUE(app.transmitOn());
  TEST_ASSERT_EQUAL_STRING(strings::transmit_on, app.row(app.highlight()).title);

  // One more Enter turns it off again.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_FALSE(app.transmitOn());
}

void test_back_keeps_draft(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  app.handleKey(special(true, false, false, false));  // open first row
  typeText(app, "abc");
  TEST_ASSERT_TRUE(app.typing());

  app.handleKey(plain('`'));  // one Back leaves the chat view
  TEST_ASSERT_FALSE(app.inChat());
  TEST_ASSERT_FALSE(app.typing());

  // Reopening the same chat brings the draft back.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inChat());
  TEST_ASSERT_EQUAL_STRING("abc", app.draft());

  // Opening a different chat starts empty.
  app.handleKey(plain('`'));
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("", app.draft());
}

void test_draft_cap(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  app.handleKey(special(true, false, false, false));
  char long_text[200];
  for (int i = 0; i < 199; i++) long_text[i] = 'x';
  long_text[199] = 0;
  typeText(app, long_text);
  TEST_ASSERT_EQUAL_UINT((unsigned)kDraftMax, (unsigned)strlen(app.draft()));
}

// ---------------------------------------------------------------------------
// Help, hints and tabs
// ---------------------------------------------------------------------------

void test_help_toggle(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  TEST_ASSERT_FALSE(app.helpVisible());
  app.handleKey(plain('?'));
  TEST_ASSERT_TRUE(app.helpVisible());
  TEST_ASSERT_EQUAL_STRING(strings::help_chats, app.helpText());
  app.handleKey(plain('?'));
  TEST_ASSERT_FALSE(app.helpVisible());

  // Help text follows the screen: in a chat it differs from the list.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::help_chat_view, app.helpText());
}

void test_hint_changes_with_screen(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  TEST_ASSERT_EQUAL_STRING(strings::hint_list, app.hint());
  app.handleKey(special(true, false, false, false));  // into a chat
  TEST_ASSERT_EQUAL_STRING(strings::hint_chat_view, app.hint());
  app.handleKey(plain('a'));  // start typing
  TEST_ASSERT_EQUAL_STRING(strings::hint_chat_list, app.hint());
}

void test_tab_cycling(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  TEST_ASSERT_EQUAL_INT(0, app.tab());
  TEST_ASSERT_EQUAL_STRING(strings::tab_chats, app.tabName());
  app.handleKey(special(false, false, true, false));
  TEST_ASSERT_EQUAL_INT(1, app.tab());
  TEST_ASSERT_EQUAL_STRING(strings::tab_contacts, app.tabName());
  app.handleKey(special(false, false, true, false));
  TEST_ASSERT_EQUAL_INT(2, app.tab());
  TEST_ASSERT_EQUAL_STRING(strings::rpt_none, app.row(0).title);
  app.handleKey(special(false, false, true, false));
  TEST_ASSERT_EQUAL_INT(3, app.tab());
  TEST_ASSERT_EQUAL_STRING(strings::gps_no_data, app.row(0).title);
  app.handleKey(special(false, false, true, false));
  TEST_ASSERT_EQUAL_INT(4, app.tab());
  TEST_ASSERT_EQUAL_STRING(strings::tab_setup, app.tabName());
  app.handleKey(special(false, false, true, false));  // wraps to Chats
  TEST_ASSERT_EQUAL_INT(0, app.tab());
}

void test_contacts_sorted_by_name(void) {
  Store store;
  store.upsertContact(makeContact("Bob", 0xC3, 0xD4));
  store.upsertContact(makeContact("Alice", 0xA1, 0xB2));
  store.upsertContact(makeContact("Mallory", 0xE5, 0xF6));
  App app(store, fakeSend);

  app.handleKey(special(false, false, true, false));  // to Contacts
  TEST_ASSERT_EQUAL_UINT(4, app.rowCount());  // + the "3 of 100 contacts" footer
  TEST_ASSERT_FALSE(app.row(3).unread);
  TEST_ASSERT_EQUAL_STRING("Alice", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING("Bob", app.row(1).title);
  TEST_ASSERT_EQUAL_STRING("Mallory", app.row(2).title);

  // Enter opens the contact's page; Enter on "Send message" starts the chat.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.contactPageOpen());
  TEST_ASSERT_EQUAL_STRING("Alice", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING(strings::cp_send, app.row(1).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inChat());
  TEST_ASSERT_EQUAL_UINT(ConvDirect, app.chatConv().kind);
  TEST_ASSERT_EQUAL_UINT8(0xA1, app.chatConv().prefix[0]);
  TEST_ASSERT_EQUAL_UINT8(0xB2, app.chatConv().prefix[1]);
}

void test_dirty_flag(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);

  TEST_ASSERT_TRUE(app.dirty());  // ctor set it for the first draw
  app.clearDirty();
  TEST_ASSERT_FALSE(app.dirty());
  app.handleKey(plain('.'));
  TEST_ASSERT_TRUE(app.dirty());
  app.clearDirty();
  app.handleKey(plain('z'));  // unmapped outside a text box
  TEST_ASSERT_FALSE(app.dirty());
}

// A channel loaded after start must show up once refresh() runs, without a
// key press, and opening it with no messages must leave an empty chat.
void test_refresh_and_empty_chat(void) {
  Store store;
  App app(store, fakeSend);
  TEST_ASSERT_EQUAL_UINT(0, app.rowCount());
  proto::ChannelInfo ci = {};
  ci.idx = 0;
  strcpy(ci.name, "Public");
  const uint8_t pub[16] = {0x8b,0x33,0x87,0xe9,0xc5,0xcd,0xea,0x6a,0xc9,0xe5,0xed,0xba,0xa1,0x15,0xcd,0x72};
  memcpy(ci.secret, pub, 16);
  store.upsertChannel(ci);
  app.refresh();
  TEST_ASSERT_EQUAL_UINT(1, app.rowCount());
  TEST_ASSERT_EQUAL_STRING("Public", app.row(0).title);
  app.handleKey(special(true, false, false, false));  // Enter
  TEST_ASSERT_TRUE(app.inChat());
  TEST_ASSERT_EQUAL_UINT(0, app.chatCount());
}

// Left / right arrows (, and /) move between tabs and wrap.
void test_arrow_tabs(void) {
  Store store;
  App app(store, fakeSend);
  app.handleKey(plain('/'));
  TEST_ASSERT_EQUAL_INT(1, app.tab());
  app.handleKey(plain(','));
  app.handleKey(plain(','));
  TEST_ASSERT_EQUAL_INT(4, app.tab());  // wrapped Chats -> Setup
}

// ---------------------------------------------------------------------------
// Phase 2b: channel management overlays
// ---------------------------------------------------------------------------

// Fake channel actions that record calls.
static int add_result = 0;
static int add_private_calls = 0;
static int join_hashtag_calls = 0;
static int join_link_calls = 0;
static int leave_calls = 0;
static uint8_t leave_idx = 0;
static int share_calls = 0;
static uint8_t op_result_val = 0;
static char last_name_arg[64] = {0};

static int fakeAddPrivate(const char* name) {
  add_private_calls++;
  copyStr(last_name_arg, sizeof(last_name_arg), name);
  return add_result;
}

static int fakeJoinHashtag(const char* name) {
  join_hashtag_calls++;
  copyStr(last_name_arg, sizeof(last_name_arg), name);
  return add_result;
}

static int join_key_calls = 0;
static uint8_t last_key_arg[16] = {0};
static int fakeJoinKey(const char* name, const uint8_t key[16]) {
  join_key_calls++;
  copyStr(last_name_arg, sizeof(last_name_arg), name);
  memcpy(last_key_arg, key, 16);
  return add_result;
}

static int fakeJoinLink(const char* text) {
  join_link_calls++;
  copyStr(last_name_arg, sizeof(last_name_arg), text);
  return add_result;
}

static bool fakeLeave(uint8_t idx) {
  leave_calls++;
  leave_idx = idx;
  return true;
}

static size_t fakeShare(uint8_t idx, char* out, size_t cap) {
  share_calls++;
  copyStr(out, cap, "meshcore://share?c=TEST");
  return strlen("meshcore://share?c=TEST");
}

static uint8_t fakeOpResult() { return op_result_val; }

static const ChannelActions kActions = {fakeAddPrivate, fakeJoinHashtag, fakeJoinLink,
                                        fakeLeave, fakeShare, fakeOpResult, fakeJoinKey};

static void resetActions() {
  add_result = 0;
  add_private_calls = 0;
  join_hashtag_calls = 0;
  join_link_calls = 0;
  join_key_calls = 0;
  leave_calls = 0;
  leave_idx = 0;
  share_calls = 0;
  op_result_val = 0;
  last_name_arg[0] = 0;
}

void test_digit_jumps_to_tab(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  app.handleKey(plain('3'));
  TEST_ASSERT_EQUAL_INT(2, app.tab());
  app.handleKey(plain('5'));
  TEST_ASSERT_EQUAL_INT(4, app.tab());
  app.handleKey(plain('1'));
  TEST_ASSERT_EQUAL_INT(0, app.tab());
}

void test_no_actions_shows_not_available(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);  // no setChannelActions
  app.handleKey(plain('n'));
  TEST_ASSERT_EQUAL_STRING(strings::not_available, app.status());
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  app.handleKey(plain('o'));
  TEST_ASSERT_EQUAL_STRING(strings::not_available, app.status());
}

void test_join_hashtag_flow(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  app.handleKey(plain('n'));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Menu, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::menu_new_channel, app.menuTitle());
  TEST_ASSERT_EQUAL_UINT(5, app.menuCount());
  TEST_ASSERT_EQUAL_STRING(strings::menu_join_key, app.menuItem(3));
  TEST_ASSERT_EQUAL_STRING(strings::menu_join_message, app.menuItem(4));
  TEST_ASSERT_EQUAL_STRING(strings::menu_join_hashtag, app.menuItem(0));
  TEST_ASSERT_EQUAL_STRING(strings::menu_create_private, app.menuItem(1));
  TEST_ASSERT_EQUAL_STRING(strings::menu_join_link, app.menuItem(2));
  TEST_ASSERT_EQUAL_STRING(strings::hint_menu, app.hint());

  app.handleKey(plain(';'));  // Up at index 0 does not move
  TEST_ASSERT_EQUAL_UINT(0, app.menuIndex());
  app.handleKey(special(true, false, false, false));  // Enter picks Join #hashtag
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Input, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::prompt_hashtag, app.inputPrompt());

  typeText(app, "mesh");
  TEST_ASSERT_EQUAL_STRING("mesh", app.inputText());
  app.handleKey(special(true, false, false, false));  // Enter confirms

  TEST_ASSERT_EQUAL_INT(1, join_hashtag_calls);
  TEST_ASSERT_EQUAL_STRING("mesh", last_name_arg);
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::status_adding, app.status());

  // The radio answers later: refresh() polls op_result().
  op_result_val = (uint8_t)OpResult::Ok;
  app.refresh();
  TEST_ASSERT_EQUAL_STRING(strings::status_op_done, app.status());
}

void test_private_and_link_flows(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  app.handleKey(plain('n'));
  app.handleKey(plain('.'));  // Down to Create private channel
  TEST_ASSERT_EQUAL_UINT(1, app.menuIndex());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::prompt_private, app.inputPrompt());
  typeText(app, "Secret");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, add_private_calls);
  TEST_ASSERT_EQUAL_STRING("Secret", last_name_arg);
  TEST_ASSERT_EQUAL_STRING(strings::status_adding, app.status());

  // The radio is done, so the next change may start.
  op_result_val = (uint8_t)OpResult::Ok;
  app.refresh();
  app.handleKey(plain('n'));
  app.handleKey(plain('.'));
  app.handleKey(plain('.'));  // Down to Join from a share link
  TEST_ASSERT_EQUAL_UINT(2, app.menuIndex());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::prompt_link, app.inputPrompt());
  typeText(app, "meshcore://share?c=XYZ");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, join_link_calls);
  TEST_ASSERT_EQUAL_STRING("meshcore://share?c=XYZ", last_name_arg);
}

static const uint8_t kKey16[16] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
                                   0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10};

void test_join_with_secret_key_typed(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);
  app.handleKey(plain('n'));
  for (int i = 0; i < 3; i++) app.handleKey(plain('.'));  // Join with a secret key
  TEST_ASSERT_EQUAL_UINT(3, app.menuIndex());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::prompt_key_name, app.inputPrompt());
  typeText(app, "Ops");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::prompt_key, app.inputPrompt());
  typeText(app, "0123 4567");  // too short: the box stays open
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::status_add_bad_key, app.status());
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Input, (unsigned)app.mode());
  for (int i = 0; i < 9; i++) app.handleKey(special(false, true, false, false));
  typeText(app, "0123456789ABCDEF fedcba9876543210");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, join_key_calls);
  TEST_ASSERT_EQUAL_STRING("Ops", last_name_arg);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kKey16, last_key_arg, 16);
  TEST_ASSERT_EQUAL_STRING(strings::status_adding, app.status());
}

void test_join_from_received_message(void) {
  Store store;
  fillStore(store);
  store.addChannelMsg(makeChannelMsg(2, "Dave: ops key 0123456789abcdeffedcba9876543210 see you", 40));
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);
  app.handleKey(plain('n'));
  for (int i = 0; i < 4; i++) app.handleKey(plain('.'));  // Join from a received message
  TEST_ASSERT_EQUAL_UINT(4, app.menuIndex());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Input, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING("Name the channel (key from Dave):", app.inputPrompt());
  typeText(app, "Ops");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, join_key_calls);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kKey16, last_key_arg, 16);

  // No key or link anywhere: says so.
  Store plain_store;
  fillStore(plain_store);
  App app2(plain_store, fakeSend);
  app2.setChannelActions(&kActions);
  app2.handleKey(plain('n'));
  for (int i = 0; i < 4; i++) app2.handleKey(plain('.'));
  app2.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::status_no_key_found, app2.status());
}

void test_add_rejected_shows_error(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  add_result = -1;
  app.setChannelActions(&kActions);

  app.handleKey(plain('n'));
  app.handleKey(special(true, false, false, false));  // Join #hashtag
  typeText(app, "bad");
  app.handleKey(special(true, false, false, false));  // Enter

  TEST_ASSERT_EQUAL_INT(1, join_hashtag_calls);
  TEST_ASSERT_EQUAL_STRING(strings::status_add_bad_name, app.status());
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  // Not waiting: 'n' opens the menu again instead of saying Busy.
  app.handleKey(plain('n'));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Menu, (unsigned)app.mode());
}

void test_add_rejected_says_why(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);
  const int codes[] = {-2, -3, -4};
  const char* want[] = {strings::status_add_duplicate, strings::status_add_full,
                        strings::status_add_busy};
  for (int k = 0; k < 3; k++) {
    add_result = codes[k];
    app.handleKey(plain('n'));
    app.handleKey(special(true, false, false, false));  // Join #hashtag
    typeText(app, "chan");
    app.handleKey(special(true, false, false, false));
    TEST_ASSERT_EQUAL_STRING(want[k], app.status());
  }
  // A link that is not a channel link says so.
  add_result = -1;
  app.handleKey(plain('n'));
  app.handleKey(plain('.'));
  app.handleKey(plain('.'));  // Down to Join from a share link
  app.handleKey(special(true, false, false, false));
  typeText(app, "hello");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::status_add_bad_link, app.status());
}

void test_options_share_fills_text(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  // Row 0 is the Ops channel (newest message first).
  app.handleKey(plain('o'));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Menu, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING("Ops", app.menuTitle());
  TEST_ASSERT_EQUAL_STRING(strings::menu_share_channel, app.menuItem(0));
  TEST_ASSERT_EQUAL_STRING(strings::menu_leave_channel, app.menuItem(1));
  TEST_ASSERT_EQUAL_STRING(strings::menu_cancel, app.menuItem(2));

  app.handleKey(special(true, false, false, false));  // Share channel
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Share, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING("Ops", app.shareName());
  TEST_ASSERT_EQUAL_INT(1, share_calls);
  TEST_ASSERT(strlen(app.shareText()) > 0);
  TEST_ASSERT_EQUAL_STRING(strings::hint_share, app.hint());

  app.handleKey(special(false, false, false, true));  // Esc closes
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
}

void test_options_on_direct_chat(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);
  app.handleKey(plain('.'));  // Down to the Alice direct chat
  app.handleKey(plain('o'));
  TEST_ASSERT_EQUAL_STRING(strings::options_channels_only, app.status());
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
}

void test_leave_needs_confirm(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  app.handleKey(plain('o'));  // Ops channel menu
  app.handleKey(plain('.'));  // Leave channel
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Confirm, (unsigned)app.mode());
  TEST_ASSERT(strstr(app.confirmText(), "Ops") != NULL);
  TEST_ASSERT(strstr(app.confirmText(), "Enter = yes") != NULL);
  TEST_ASSERT_EQUAL_INT(0, leave_calls);

  app.handleKey(special(false, false, false, true));  // Esc cancels
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_INT(0, leave_calls);

  // Confirming calls leave() and sets the Leaving status.
  app.handleKey(plain('o'));
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));  // Enter = yes
  TEST_ASSERT_EQUAL_INT(1, leave_calls);
  TEST_ASSERT_EQUAL_UINT(3, leave_idx);  // Ops is channel slot 3
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::status_leaving, app.status());
}

void test_busy_while_waiting(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  // Start an add and leave it pending (op_result stays Pending).
  app.handleKey(plain('n'));
  app.handleKey(special(true, false, false, false));
  typeText(app, "mesh");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::status_adding, app.status());

  app.handleKey(plain('n'));  // 'n' while busy
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::status_busy, app.status());
  app.handleKey(plain('o'));  // Leave while busy
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::status_busy, app.status());

  // A failed op also ends the wait.
  op_result_val = (uint8_t)OpResult::Failed;
  app.refresh();
  TEST_ASSERT_EQUAL_STRING(strings::status_op_failed, app.status());
  app.handleKey(plain('n'));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Menu, (unsigned)app.mode());
}

void test_overlay_ignores_tab_keys(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  app.handleKey(plain('n'));  // Menu open
  app.handleKey(plain('/'));  // NextTab must do nothing
  TEST_ASSERT_EQUAL_INT(0, app.tab());
  app.handleKey(plain('4'));  // JumpTab must do nothing
  TEST_ASSERT_EQUAL_INT(0, app.tab());
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Menu, (unsigned)app.mode());
  app.handleKey(plain('`'));  // Back closes the menu
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
}

void test_esc_closes_each_mode(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  resetActions();
  app.setChannelActions(&kActions);

  // Menu.
  app.handleKey(plain('n'));
  app.handleKey(plain('`'));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());

  // Input: Esc cancels without calling any action.
  app.handleKey(plain('n'));
  app.handleKey(special(true, false, false, false));
  typeText(app, "half");
  app.handleKey(special(false, false, false, true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_INT(0, join_hashtag_calls);
  TEST_ASSERT_EQUAL_INT(0, add_private_calls);
  TEST_ASSERT_EQUAL_INT(0, join_link_calls);
  TEST_ASSERT_EQUAL_STRING("", app.status());

  // Share.
  app.handleKey(plain('o'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Share, (unsigned)app.mode());
  app.handleKey(special(false, false, false, true));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
}

// Status messages clear themselves after a few seconds.
void test_status_times_out(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  app.tick(1000);
  app.handleKey(plain('n'));  // no channel actions set: "not available"
  TEST_ASSERT_TRUE(app.status()[0] != 0);
  app.tick(1000 + App::kStatusMs - 1);
  TEST_ASSERT_TRUE(app.status()[0] != 0);
  app.clearDirty();
  app.tick(1000 + App::kStatusMs);
  TEST_ASSERT_EQUAL_STRING("", app.status());
  TEST_ASSERT_TRUE(app.dirty());
}


// ---------------------------------------------------------------------------
// Editable Setup (Phase 5b)
// ---------------------------------------------------------------------------

static int s_name_calls, s_radio_calls, s_power_calls, s_hash_calls, s_advert_calls;
static char s_name[40];
static uint32_t s_freq, s_bw;
static uint8_t s_sf, s_cr, s_hash, s_op = 0;
static int8_t s_power;
static bool s_flood;
static proto::DeviceInfo s_dev;
static bool fsName(const char* n) { s_name_calls++; snprintf(s_name, sizeof(s_name), "%s", n); return true; }
static bool fsRadio(uint32_t f, uint32_t b, uint8_t sf, uint8_t cr) { s_radio_calls++; s_freq = f; s_bw = b; s_sf = sf; s_cr = cr; return true; }
static bool fsPower(int8_t d) { s_power_calls++; s_power = d; return true; }
static bool fsHash(uint8_t m) { s_hash_calls++; s_hash = m; return true; }
static bool fsAdvert(bool fl) { s_advert_calls++; s_flood = fl; return true; }
static uint8_t fsOp() { return s_op; }
static const proto::DeviceInfo* fsDev() { return &s_dev; }
static const SettingsActions kSettings = {fsName, fsRadio, fsPower, fsHash, fsAdvert, fsOp, fsDev};

static void resetSettings() {
  s_name_calls = s_radio_calls = s_power_calls = s_hash_calls = s_advert_calls = 0;
  s_op = 0;
  memset(&s_dev, 0, sizeof(s_dev));
  s_dev.has_path_hash_mode = true;
  s_dev.path_hash_mode = 1;
}

static void toSetupRow(App& app, int row) {
  app.handleKey(plain('5'));
  for (int i = 0; i < row; i++) app.handleKey(plain('.'));
}

void test_parse_radio_text(void) {
  uint32_t f, b; uint8_t sf, cr;
  TEST_ASSERT_TRUE(parseRadioText("910.525 62.5 7 5", &f, &b, &sf, &cr));
  TEST_ASSERT_EQUAL_UINT(910525, f); TEST_ASSERT_EQUAL_UINT(62500, b);
  TEST_ASSERT_EQUAL_UINT(7, sf); TEST_ASSERT_EQUAL_UINT(5, cr);
  TEST_ASSERT_TRUE(parseRadioText("869.618 62.5 8 8", &f, &b, &sf, &cr));
  TEST_ASSERT_EQUAL_UINT(869618, f); TEST_ASSERT_EQUAL_UINT(8, sf);
  TEST_ASSERT_TRUE(parseRadioText("915 250 10 5", &f, &b, &sf, &cr));
  TEST_ASSERT_EQUAL_UINT(915000, f); TEST_ASSERT_EQUAL_UINT(250000, b);
  TEST_ASSERT_FALSE(parseRadioText("9999 62.5 7 5", &f, &b, &sf, &cr));
  TEST_ASSERT_FALSE(parseRadioText("910.5 62.5 13 5", &f, &b, &sf, &cr));
  TEST_ASSERT_FALSE(parseRadioText("910.5 62.5 7", &f, &b, &sf, &cr));
  TEST_ASSERT_FALSE(parseRadioText("910.5 62.5 7 5 9", &f, &b, &sf, &cr));
  TEST_ASSERT_FALSE(parseRadioText("abc 62.5 7 5", &f, &b, &sf, &cr));
  TEST_ASSERT_FALSE(parseRadioText("910.5 62.5 7.5 5", &f, &b, &sf, &cr));
}

void test_setup_rename_flow(void) {
  Store store; App app(store, fakeSend); resetSettings(); app.setSettingsActions(&kSettings);
  toSetupRow(app, 0);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Input, (unsigned)app.mode());
  typeText(app, "N0CALL-2");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Confirm, (unsigned)app.mode());
  app.handleKey(plain('`'));  // Esc cancels
  TEST_ASSERT_EQUAL_INT(0, s_name_calls);
  toSetupRow(app, 0);
  app.handleKey(special(true, false, false, false));
  typeText(app, "N0CALL-2");
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));  // yes
  TEST_ASSERT_EQUAL_INT(1, s_name_calls);
  TEST_ASSERT_EQUAL_STRING("N0CALL-2", s_name);
  TEST_ASSERT_TRUE(app.waiting());
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  TEST_ASSERT_FALSE(app.waiting());
  TEST_ASSERT_EQUAL_STRING(strings::status_op_done, app.status());
}

void test_setup_radio_preset_and_custom(void) {
  Store store; App app(store, fakeSend); resetSettings(); app.setSettingsActions(&kSettings);
  toSetupRow(app, 1);
  app.handleKey(special(true, false, false, false));  // menu
  app.handleKey(special(true, false, false, false));  // USA/Canada
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Confirm, (unsigned)app.mode());
  app.handleKey(special(true, false, false, false));  // yes
  TEST_ASSERT_EQUAL_INT(1, s_radio_calls);
  TEST_ASSERT_EQUAL_UINT(910525, s_freq); TEST_ASSERT_EQUAL_UINT(62500, s_bw);
  TEST_ASSERT_EQUAL_UINT(7, s_sf); TEST_ASSERT_EQUAL_UINT(5, s_cr);
  s_op = (uint8_t)OpResult::Ok; app.refresh();
  // Custom with a bad value keeps the field open, then a good one.
  app.handleKey(special(true, false, false, false));
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));  // Custom...
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Input, (unsigned)app.mode());
  typeText(app, "910 62.5 99 5");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Input, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::status_bad_radio, app.status());
  for (int i = 0; i < 20; i++) app.handleKey(special(false, true, false, false));  // erase
  typeText(app, "869.618 62.5 8 8");
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));  // confirm yes
  TEST_ASSERT_EQUAL_INT(2, s_radio_calls);
  TEST_ASSERT_EQUAL_UINT(869618, s_freq); TEST_ASSERT_EQUAL_UINT(8, s_cr);
}

void test_setup_tx_power(void) {
  Store store; App app(store, fakeSend); resetSettings(); app.setSettingsActions(&kSettings);
  toSetupRow(app, 2);
  app.handleKey(special(true, false, false, false));
  typeText(app, "25");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(0, s_power_calls);
  TEST_ASSERT_EQUAL_STRING(strings::status_bad_power, app.status());
  app.handleKey(special(false, true, false, false));
  app.handleKey(special(false, true, false, false));
  typeText(app, "20");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_power_calls);
  TEST_ASSERT_EQUAL_INT(20, s_power);
}

void test_setup_path_hash(void) {
  Store store; App app(store, fakeSend); resetSettings(); app.setSettingsActions(&kSettings);
  toSetupRow(app, 3);
  TEST_ASSERT_EQUAL_STRING("Path hash: 2-byte", app.row(3).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(1, app.menuIndex());  // starts on the current mode
  app.handleKey(plain('.'));                    // 3-byte
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_hash_calls);
  TEST_ASSERT_EQUAL_UINT(2, s_hash);
}

void test_setup_advert_needs_transmit(void) {
  Store store; App app(store, fakeSend); resetSettings(); app.setSettingsActions(&kSettings);
  toSetupRow(app, 4);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::send_off_status, app.status());
  app.handleKey(plain('.'));                            // Transmit row
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));    // ON
  TEST_ASSERT_TRUE(app.transmitOn());
  app.handleKey(plain(';'));                            // back to Send advert
  app.handleKey(special(true, false, false, false));
  app.handleKey(plain('.'));                            // Whole mesh
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_advert_calls);
  TEST_ASSERT_TRUE(s_flood);
  // One change at a time.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::status_busy, app.status());
}


// ---------------------------------------------------------------------------
// Display settings (theme, text size, custom colors)
// ---------------------------------------------------------------------------
static int s_display_saves = 0;
static void onDisplay() { s_display_saves++; }

void test_display_rows_cycle_and_save(void) {
  Store store; App app(store, fakeSend);
  DisplaySettings ds = defaults();
  s_display_saves = 0;
  app.setDisplay(&ds, onDisplay);
  toSetupRow(app, 6);
  TEST_ASSERT_EQUAL_STRING("Theme: Midnight", app.row(6).title);
  for (int i = 0; i < 4; i++) app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(kThemeCustom, ds.theme);
  TEST_ASSERT_EQUAL_STRING("Theme: Custom", app.row(6).title);
  app.handleKey(special(true, false, false, false));  // wraps to Midnight
  TEST_ASSERT_EQUAL_UINT(kThemeMidnight, ds.theme);
  app.handleKey(plain('.'));                          // Text row
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(kTextCompact, ds.text_size);
  TEST_ASSERT_EQUAL_STRING("Text: Compact", app.row(7).title);
  TEST_ASSERT_EQUAL_INT(6, s_display_saves);
}

void test_color_editor(void) {
  Store store; App app(store, fakeSend);
  DisplaySettings ds = defaults();
  s_display_saves = 0;
  app.setDisplay(&ds, onDisplay);
  toSetupRow(app, 8);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::ColorEdit, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_UINT(kThemeCustom, ds.theme);
  TEST_ASSERT_EQUAL_INT(0, app.editRole());
  app.handleKey(plain(';'));                          // wraps to the last role
  TEST_ASSERT_EQUAL_INT(roleCount() - 1, app.editRole());
  app.handleKey(plain('.'));
  TEST_ASSERT_EQUAL_INT(0, app.editRole());
  app.handleKey(plain('/'));                          // background -> first palette color
  TEST_ASSERT_EQUAL_UINT(kPalette[0], ds.custom.bg);
  app.handleKey(plain('/'));
  TEST_ASSERT_EQUAL_UINT(kPalette[1], ds.custom.bg);
  app.handleKey(plain(','));
  app.handleKey(plain(','));                          // wraps backwards
  TEST_ASSERT_EQUAL_UINT(kPalette[paletteCount() - 1], ds.custom.bg);
  TEST_ASSERT_EQUAL_INT(0, app.tab() == 4 ? 0 : 1);   // , / did not switch tabs
  app.handleKey(plain('`'));
  TEST_ASSERT_EQUAL_UINT((unsigned)Mode::Normal, (unsigned)app.mode());
  TEST_ASSERT_EQUAL_INT(2, s_display_saves);          // on open and on close
}


// --- GPS tab -------------------------------------------------------------------
static uint32_t g_gps_clock = 0;
static int32_t g_gps_lat = 0, g_gps_lon = 0;
static bool gpsSetClock(uint32_t t) { g_gps_clock = t; return true; }
static bool gpsSetLoc(int32_t la, int32_t lo) { g_gps_lat = la; g_gps_lon = lo; return true; }

static size_t findRow(App& app, const char* title) {
  for (size_t i = 0; i < app.rowCount(); i++)
    if (strcmp(app.row(i).title, title) == 0) return i;
  return 999;
}

void test_format_utc(void) {
  char buf[24];
  cm::ui::formatUtc(1797226200u, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("2026-12-14 05:30:00", buf);
  cm::ui::formatUtc(951782400u, buf, sizeof(buf));  // leap day 2000-02-29
  TEST_ASSERT_EQUAL_STRING("2000-02-29 00:00:00", buf);
}

void test_gps_tab_rows_and_actions(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  cm::gps::Fix fix{};
  cm::ui::GpsActions ga{gpsSetClock, gpsSetLoc};
  app.setGps(&fix, &ga);
  app.handleKey(plain('4'));
  TEST_ASSERT_EQUAL_INT(3, app.tab());
  TEST_ASSERT_EQUAL_STRING(strings::gps_no_data, app.row(0).title);
  // Without settings actions wired, actions report not available.
  size_t r = findRow(app, strings::gps_set_clock);
  TEST_ASSERT_TRUE(r < app.rowCount());

  fix.valid = true; fix.sats = 9; fix.lat_e6 = 40812345; fix.lon_e6 = -106612345;
  fix.alt_dm = 3456; fix.hdop_x10 = 9; fix.unix_time = 1797226200u;
  app.refresh();
  app.handleKey(plain('4'));
  TEST_ASSERT_EQUAL_STRING("GPS: fix, 9 sats", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING("Lat: 40.812345", app.row(1).title);
  TEST_ASSERT_EQUAL_STRING("Lon: -106.612345", app.row(2).title);
  TEST_ASSERT_EQUAL_STRING("Alt: 345 m  HDOP 0.9", app.row(3).title);
  TEST_ASSERT_EQUAL_STRING("UTC: 2026-12-14 05:30:00", app.row(4).title);
  TEST_ASSERT_EQUAL_STRING(strings::gps_radar, app.row(5).title);
  TEST_ASSERT_EQUAL_STRING(strings::gps_set_clock, app.row(6).title);
  TEST_ASSERT_EQUAL_STRING(strings::gps_use_position, app.row(7).title);
}


// --- Repeaters tab -------------------------------------------------------------
void test_repeaters_tab_lists_newest_first(void) {
  Store store;
  fillStore(store);  // Alice is a chat contact (type 0): not listed
  proto::Contact r1 = makeContact("Hill", 0x11, 0x01);
  r1.type = 2; r1.out_path_len = 0xFF; r1.last_advert_timestamp = 100;
  proto::Contact r2 = makeContact("Tower", 0x22, 0x02);
  r2.type = 2; r2.out_path_len = 0x42; r2.last_advert_timestamp = 300;  // 2-byte hash, 2 hops
  proto::Contact r3 = makeContact("Barn", 0x33, 0x03);
  r3.type = 2; r3.out_path_len = 0; r3.last_advert_timestamp = 200;
  store.upsertContact(r1);
  store.upsertContact(r2);
  store.upsertContact(r3);
  App app(store, fakeSend);
  app.handleKey(plain('3'));
  TEST_ASSERT_EQUAL_INT(2, app.tab());
  TEST_ASSERT_EQUAL_UINT(3, app.rowCount());
  TEST_ASSERT_EQUAL_STRING("Tower", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING("2 hops away", app.row(0).preview);
  TEST_ASSERT_EQUAL_UINT32(300u, app.row(0).last_ts);
  TEST_ASSERT_EQUAL_STRING("Barn", app.row(1).title);
  TEST_ASSERT_EQUAL_STRING(strings::rpt_direct, app.row(1).preview);
  TEST_ASSERT_EQUAL_STRING("Hill", app.row(2).title);
  TEST_ASSERT_EQUAL_STRING(strings::rpt_no_path, app.row(2).preview);
  // Enter opens the repeater's page (not a chat).
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_FALSE(app.inChat());
  TEST_ASSERT_TRUE(app.repeaterOpen());
  TEST_ASSERT_EQUAL_STRING("Tower", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING(strings::rpt_state_idle, app.row(0).preview);
  TEST_ASSERT_EQUAL_STRING(strings::rpt_login, app.row(1).title);
  TEST_ASSERT_EQUAL_UINT(1, app.highlight());
  app.handleKey(special(false, false, false, true));  // Esc: back to the list
  TEST_ASSERT_FALSE(app.repeaterOpen());
  TEST_ASSERT_EQUAL_UINT(3, app.rowCount());
}

// --- Repeater page ----------------------------------------------------------------
static int s_login_calls, s_status_calls, s_cmd_calls;
static char s_last_pw[32], s_last_cmd[64];
static uint8_t s_last_key0;
static bool raLogin(const uint8_t k[32], const char* pw) { s_login_calls++; s_last_key0 = k[0]; snprintf(s_last_pw, sizeof(s_last_pw), "%s", pw); return true; }
static bool raStatus(const uint8_t k[32]) { s_status_calls++; s_last_key0 = k[0]; return true; }
static bool raCmd(const uint8_t k[32], const char* c) { s_cmd_calls++; (void)k; snprintf(s_last_cmd, sizeof(s_last_cmd), "%s", c); return true; }
static const char* raSaved(const uint8_t k[32]) { return k[0] == 0x22 ? "hunter2" : nullptr; }
static const RepeaterActions kRpt = {raLogin, raStatus, raCmd, nullptr};
static const RepeaterActions kRptSaved = {raLogin, raStatus, raCmd, raSaved};

void test_repeater_saved_password_prefills(void) {
  Store store;
  proto::Contact r = makeContact("Tower", 0x22, 0x02);
  r.type = 2;
  store.upsertContact(r);
  App app(store, fakeSend);
  app.setRepeaterActions(&kRptSaved);
  s_login_calls = 0;
  app.handleKey(plain('3'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::rpt_login_saved, app.row(1).preview);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("hunter2", app.inputText());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_login_calls);
  TEST_ASSERT_EQUAL_STRING("hunter2", s_last_pw);
}

void test_repeater_page_flow(void) {
  Store store;
  proto::Contact r = makeContact("Tower", 0x22, 0x02);
  r.type = 2; r.last_advert_timestamp = 300;
  store.upsertContact(r);
  App app(store, fakeSend);
  app.setRepeaterActions(&kRpt);
  s_login_calls = s_status_calls = s_cmd_calls = 0;
  app.handleKey(plain('3'));
  app.handleKey(special(true, false, false, false));  // open page, highlight Log in
  // Log in with a password.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());
  typeText(app, "pw1");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_login_calls);
  TEST_ASSERT_EQUAL_STRING("pw1", s_last_pw);
  TEST_ASSERT_EQUAL_UINT8(0x22, s_last_key0);
  TEST_ASSERT_EQUAL_STRING("", app.inputText());  // password not kept
  // Commands need admin.
  app.handleKey(plain('.'));
  app.handleKey(plain('.'));  // Send command
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::rpt_need_admin, app.status());
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  // The client logs in (as admin) and a status arrives.
  Session& se = store.session;
  se.begin(r.pub_key);
  se.state = Session::LoggedIn;
  se.admin = true;
  se.has_status = true;
  se.status.batt_mv = 4050;
  se.status.uptime_secs = 3 * 86400 + 4 * 3600;
  se.status.noise_floor = -112;
  se.status.has_ext = true;
  se.status.last_snr_q4 = 29;  // 7.25 dB
  se.addCli("> ver");
  se.addCli("v1.11.0-abcdef (Build: 1-Jan-2026)");
  store.touch();
  app.refresh();
  TEST_ASSERT_EQUAL_STRING(strings::rpt_state_admin, app.row(0).preview);
  TEST_ASSERT_EQUAL_STRING("Battery 4.05 V", app.row(8).title);
  TEST_ASSERT_EQUAL_STRING("Up 3d 4h", app.row(8).preview);
  TEST_ASSERT_EQUAL_STRING("Noise -112 dBm", app.row(9).title);
  TEST_ASSERT_EQUAL_STRING("Last RSSI 0  SNR 7.2", app.row(9).preview);
  TEST_ASSERT_EQUAL_STRING(strings::rpt_log_header, app.row(14).title);
  TEST_ASSERT_EQUAL_STRING("> ver", app.row(15).title);
  // Command line as admin: a console, typing goes straight to the prompt.
  TEST_ASSERT_EQUAL_UINT(3, app.highlight());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inConsole());
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  TEST_ASSERT_EQUAL_UINT(2, app.consoleCount());
  TEST_ASSERT_EQUAL_UINT(1, app.consoleScroll());  // follows the newest line
  app.handleKey(special(true, false, false, false));  // empty line: nothing sent
  TEST_ASSERT_EQUAL_INT(0, s_cmd_calls);
  typeText(app, "  set name Hill;2 ");  // ; and . type as text here
  TEST_ASSERT_EQUAL_STRING("  set name Hill;2 ", app.consoleDraft());
  app.handleKey(special(false, true, false, false));  // backspace
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_cmd_calls);
  TEST_ASSERT_EQUAL_STRING("set name Hill;2", s_last_cmd);  // trimmed
  TEST_ASSERT_EQUAL_STRING("", app.consoleDraft());
  TEST_ASSERT_EQUAL(Sound::Send, app.takeSound());
  // Fn+; scrolls back, Fn+. forward.
  input::KeyEvent up = plain(';'); up.fn = true;
  input::KeyEvent dn = plain('.'); dn.fn = true;
  app.handleKey(up);
  TEST_ASSERT_EQUAL_UINT(0, app.consoleScroll());
  app.handleKey(dn);
  TEST_ASSERT_EQUAL_UINT(1, app.consoleScroll());
  // A reply arrives: the console follows it.
  store.session.addCli("> set name Hill;2");
  store.session.addCli("OK");
  store.touch();
  app.refresh();
  TEST_ASSERT_EQUAL_UINT(3, app.consoleScroll());
  // Tab does not leave; ` goes back to the page.
  app.handleKey(special(false, false, true, false));
  TEST_ASSERT_TRUE(app.inConsole());
  app.handleKey(plain('`'));
  TEST_ASSERT_FALSE(app.inConsole());
  TEST_ASSERT_TRUE(app.repeaterOpen());
  TEST_ASSERT_EQUAL_UINT(3, app.highlight());
  // Quick command: Sync repeater clock (row 4).
  TEST_ASSERT_EQUAL_STRING(strings::rpt_quick_label[0], app.row(4).title);
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(2, s_cmd_calls);
  TEST_ASSERT_EQUAL_STRING("clock sync", s_last_cmd);
  app.takeSound();
  // Status.
  app.handleKey(plain(';'));
  app.handleKey(plain(';'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_status_calls);
}


// --- Sounds --------------------------------------------------------------------
static int s_sound_saves = 0;
static void onSound() { s_sound_saves++; }

void test_sound_row_cycles_and_events(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  DisplaySettings ds = defaults();
  uint8_t level = 1;
  s_sound_saves = 0;
  app.setDisplay(&ds, onDisplay);
  app.setSoundLevel(&level, onSound);
  TEST_ASSERT_EQUAL(Sound::None, app.takeSound());
  toSetupRow(app, 9);
  TEST_ASSERT_EQUAL_STRING("Sound: Low", app.row(9).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(2, level);
  TEST_ASSERT_EQUAL_STRING("Sound: High", app.row(9).title);
  TEST_ASSERT_EQUAL(Sound::Select, app.takeSound());
  TEST_ASSERT_EQUAL(Sound::None, app.takeSound());  // taken once
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(0, level);
  TEST_ASSERT_EQUAL_STRING("Sound: Off", app.row(9).title);
  TEST_ASSERT_EQUAL_INT(2, s_sound_saves);

  // Transmit on (two-step), then: opening a chat is a Select; sending is a Send.
  toSetupRow(app, 5);
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.transmitOn());
  app.handleKey(plain('1'));
  app.takeSound();
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inChat());
  TEST_ASSERT_EQUAL(Sound::Select, app.takeSound());  app.handleKey(plain('h'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL(Sound::Send, app.takeSound());
}

void test_sound_row_without_display_is_row_6(void) {
  Store store; App app(store, fakeSend);
  uint8_t level = 0;
  app.setSoundLevel(&level, onSound);
  toSetupRow(app, 6);
  TEST_ASSERT_EQUAL_STRING("Sound: Off", app.row(6).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(1, level);
}


// --- Time rows -----------------------------------------------------------------
static int s_time_saves = 0;
static uint32_t s_clock_set = 0;
static uint32_t s_now_utc = 0;
static void onTime() { s_time_saves++; }
static bool fsSetClock(uint32_t u) { s_clock_set = u; return true; }
static uint32_t fsNow() { return s_now_utc; }
static const TimeHooks kTimeHooks = {onTime, fsSetClock, fsNow};

static void clearInput(App& app) {
  for (int i = 0; i < 40; i++) app.handleKey(special(false, true, false, false));
}

void test_time_rows(void) {
  Store store; App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  cm::tz::TimeSettings ts = cm::tz::defaults();
  s_time_saves = 0; s_clock_set = 0;
  s_now_utc = 1797228480u;  // 2026-12-14 06:08 UTC
  app.setTime(&ts, &kTimeHooks);
  // No display/sound wired: time rows start at 6.
  toSetupRow(app, 6);
  TEST_ASSERT_EQUAL_STRING("Clock: GPS (auto)", app.row(6).title);
  TEST_ASSERT_EQUAL_STRING("Time zone: Auto - no fix yet", app.row(7).title);
  TEST_ASSERT_EQUAL_STRING("Daylight saving: Auto", app.row(8).title);
  TEST_ASSERT_EQUAL_STRING("Time format: 12-hour", app.row(9).title);

  // Zone: manual -6.
  app.handleKey(plain('.'));  // row 7
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());
  clearInput(app);
  typeText(app, "-6");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_FALSE(ts.zone_auto);
  TEST_ASSERT_EQUAL_INT16(-360, ts.manual_offset_min);
  TEST_ASSERT_EQUAL_STRING("Time zone: UTC-6", app.row(7).title);
  // Bad entry keeps the field open.
  app.handleKey(special(true, false, false, false));
  clearInput(app);
  typeText(app, "x");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());
  TEST_ASSERT_EQUAL_STRING(strings::status_bad_zone, app.status());
  clearInput(app);
  typeText(app, "a");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(ts.zone_auto);

  // DST cycles, format toggles.
  app.handleKey(plain('.'));  // row 8
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(cm::tz::DstOn, ts.dst);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(cm::tz::DstOff, ts.dst);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(cm::tz::DstAuto, ts.dst);
  app.handleKey(plain('.'));  // row 9
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(ts.hour24);
  TEST_ASSERT_EQUAL_STRING("Time format: 24-hour", app.row(9).title);

  // Manual clock: a "Set date & time" row appears at 7, prefilled in local time.
  ts.zone_auto = false; ts.manual_offset_min = -360;
  toSetupRow(app, 6);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(cm::tz::ClockManual, ts.source);
  TEST_ASSERT_EQUAL_STRING("Set date & time", app.row(7).title);
  TEST_ASSERT_EQUAL_STRING("Time zone: UTC-6", app.row(8).title);
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("2026-12-14 00:08", app.inputText());
  clearInput(app);
  typeText(app, "2026-12-14 00:30");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT32(1797229800u, s_clock_set);  // 06:30 UTC
  TEST_ASSERT_TRUE(app.waiting());
  TEST_ASSERT_TRUE(s_time_saves >= 6);
}


// --- Radar ---------------------------------------------------------------------
static int32_t E6(double d) { return (int32_t)(d * 1e6 + (d < 0 ? -0.5 : 0.5)); }

static void addNode(Store& st, const char* name, uint8_t k, uint8_t type, double lat, double lon) {
  proto::Contact c = makeContact(name, k, k);
  c.type = type;
  c.gps_lat = E6(lat);
  c.gps_lon = E6(lon);
  c.last_advert_timestamp = 1797000000u;
  st.upsertContact(c);
}

static size_t radarIndexOf(App& app, const Store& st, const char* name) {
  for (size_t i = 0; i < app.radarCount(); i++)
    if (strcmp(st.contact(app.radarTarget(i).contact).name, name) == 0) return i;
  return 999;
}

void test_radar_list_filter_zoom_open(void) {
  Store st;
  addNode(st, "Hilltop RPT", 0x31, 2, 41.2565, -105.9345);   // ~81 km NE
  addNode(st, "Near Bob", 0x32, 1, 40.8136, -106.7126);    // ~840 m W
  addNode(st, "Room", 0x33, 3, 40.82, -106.70);            // ~0.7 km N
  addNode(st, "NoLoc", 0x34, 1, 0, 0);                    // no position: skipped
  App app(st, fakeSend);
  cm::gps::Fix fix{};
  cm::ui::GpsActions ga{gpsSetClock, gpsSetLoc};
  app.setGps(&fix, &ga);
  int32_t self[2] = {0, 0};
  app.setSelfPosition(self);
  uint8_t metric = 0;
  app.setUnits(&metric, nullptr);

  app.handleKey(plain('4'));
  size_t r = findRow(app, strings::gps_radar);
  for (size_t i = 0; i < r; i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inRadar());
  TEST_ASSERT_EQUAL_UINT(0, app.radarCount());  // no origin yet
  // Advert position as origin (no GPS fix).
  self[0] = E6(40.8136); self[1] = E6(-106.7026);
  app.refresh();
  int32_t la, lo; bool gps;
  TEST_ASSERT_TRUE(app.radarOrigin(la, lo, gps));
  TEST_ASSERT_FALSE(gps);
  TEST_ASSERT_EQUAL_UINT(3, app.radarCount());
  TEST_ASSERT_EQUAL_STRING("Room", st.contact(app.radarTarget(0).contact).name);
  TEST_ASSERT_EQUAL_STRING("Near Bob", st.contact(app.radarTarget(1).contact).name);
  TEST_ASSERT_EQUAL_STRING("Hilltop RPT", st.contact(app.radarTarget(2).contact).name);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 270.0f, app.radarTarget(1).bearing);
  // Auto range: 80th percentile of 3 nodes = the 3rd (Hilltop, ~53 mi with margin) -> 100 mi.
  TEST_ASSERT_TRUE(app.radarAuto());
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 100.0f * 1609.344f, app.radarRange());
  // GPS fix wins over the advert position.
  fix.valid = true; fix.lat_e6 = E6(41.2565); fix.lon_e6 = E6(-105.9345);
  app.refresh();
  TEST_ASSERT_TRUE(app.radarOrigin(la, lo, gps));
  TEST_ASSERT_TRUE(gps);
  TEST_ASSERT_EQUAL_STRING("Hilltop RPT", st.contact(app.radarTarget(0).contact).name);
  fix.valid = false;
  app.refresh();
  // Selection follows the node across rebuilds.
  app.handleKey(plain('.'));
  app.handleKey(plain('.'));
  TEST_ASSERT_EQUAL_UINT(radarIndexOf(app, st, "Hilltop RPT"), app.radarSelected());
  // Manual zoom.
  app.handleKey(plain(','));
  TEST_ASSERT_FALSE(app.radarAuto());
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 50.0f * 1609.344f, app.radarRange());
  app.handleKey(plain('a'));
  TEST_ASSERT_TRUE(app.radarAuto());
  // Filter: repeaters only.
  app.handleKey(plain('f'));
  TEST_ASSERT_EQUAL_UINT8(App::RfRepeaters, app.radarFilter());
  TEST_ASSERT_EQUAL_UINT(1, app.radarCount());
  // Enter on a repeater opens its page.
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_FALSE(app.inRadar());
  TEST_ASSERT_EQUAL_INT(2, app.tab());
  TEST_ASSERT_TRUE(app.repeaterOpen());
  TEST_ASSERT_EQUAL_STRING("Hilltop RPT", app.row(0).title);
}

void test_radar_open_companion_chat_and_back(void) {
  Store st;
  addNode(st, "Near Bob", 0x32, 1, 40.8136, -106.7126);
  App app(st, fakeSend);
  int32_t self[2] = {E6(40.8136), E6(-106.7026)};
  app.setSelfPosition(self);
  cm::gps::Fix fix{};
  cm::ui::GpsActions ga{gpsSetClock, gpsSetLoc};
  app.setGps(&fix, &ga);
  app.handleKey(plain('4'));
  size_t r = findRow(app, strings::gps_radar);
  for (size_t i = 0; i < r; i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT(1, app.radarCount());
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 1609.344f, app.radarRange());  // 840 m -> 1 mi ring
  app.handleKey(plain('`'));
  TEST_ASSERT_FALSE(app.inRadar());
  TEST_ASSERT_EQUAL_INT(3, app.tab());
  TEST_ASSERT_EQUAL_UINT(r, app.highlight());  // back on the Radar row
  app.handleKey(special(true, false, false, false));
  app.handleKey(special(true, false, false, false));  // open Bob's chat
  TEST_ASSERT_TRUE(app.inChat());
}

void test_units_row(void) {
  Store st; App app(st, fakeSend);
  uint8_t metric = 0; int saves = 0;
  static int* sp; sp = &saves;
  app.setUnits(&metric, []() { (*sp)++; });
  toSetupRow(app, 6);
  TEST_ASSERT_EQUAL_STRING("Units: Miles / feet", app.row(6).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(1, metric);
  TEST_ASSERT_EQUAL_INT(1, saves);
  TEST_ASSERT_EQUAL_STRING("Units: Kilometers / meters", app.row(6).title);
}


// --- Mentions and emoji -----------------------------------------------------------
static proto::SelfInfo selfNamed(const char* name) {
  proto::SelfInfo si = {};
  snprintf(si.node_name, sizeof(si.node_name), "%s", name);
  return si;
}

static input::KeyEvent optKey() { input::KeyEvent k = {}; k.opt = true; return k; }

void test_mention_badge_and_sound(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  proto::SelfInfo si = selfNamed("Carol");
  app.setSelfInfo(&si);
  app.refresh();
  TEST_ASSERT_EQUAL(Sound::None, app.takeSound());  // old messages don't ring
  store.addChannelMsg(makeChannelMsg(3, "Bob: @[Carol] check the tower", 30));
  app.refresh();
  TEST_ASSERT_EQUAL(Sound::Mention, app.takeSound());
  TEST_ASSERT_EQUAL_STRING("Ops", app.row(0).title);
  TEST_ASSERT_TRUE(app.row(0).mention);
  TEST_ASSERT_FALSE(app.row(1).mention);
  // A message that doesn't mention us: no Mention sound.
  store.addChannelMsg(makeChannelMsg(2, "Bob: @[Someone] hi", 31));
  app.refresh();
  TEST_ASSERT_EQUAL(Sound::None, app.takeSound());
  // Reading the chat clears the badge; the message still shows as a mention.
  app.handleKey(plain('1'));
  for (size_t i = 0; i < app.rowCount() && strcmp(app.row(app.highlight()).title, "Ops"); i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inChat());
  const model::Message* last = app.chatMsg(app.chatCount() - 1);
  TEST_ASSERT_TRUE(app.mentionsMe(*last));
  app.handleKey(plain('`'));
  for (size_t i = 0; i < app.rowCount(); i++)
    if (!strcmp(app.row(i).title, "Ops")) TEST_ASSERT_FALSE(app.row(i).mention);
}

void test_picker_inserts_emoji_and_mentions(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  // Open the Local channel (Bob and Alice have written there).
  for (size_t i = 0; i < app.rowCount() && strcmp(app.row(app.highlight()).title, "Local"); i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inChat());
  typeText(app, "hi ");
  app.handleKey(optKey());
  TEST_ASSERT_EQUAL_INT((int)Mode::Emoji, (int)app.mode());
  // Groups: "@" first (but we start on the first emoji group), no Recent yet.
  TEST_ASSERT_TRUE(app.pickerIsMentions(0));
  TEST_ASSERT_EQUAL_UINT(1, app.pickerGroup());
  TEST_ASSERT_EQUAL_STRING("Smileys", app.pickerGroupName(1));
  TEST_ASSERT_EQUAL_HEX32(0x1F600, app.pickerEmoji(1, 0));  // grinning face first
  // Move right twice and add with Space (stays open), then Enter (closes).
  app.handleKey(plain('/'));
  app.handleKey(plain('/'));
  uint32_t cp = app.pickerEmoji(1, 2);
  app.handleKey(plain(' '));
  TEST_ASSERT_EQUAL_INT((int)Mode::Emoji, (int)app.mode());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  char e[5] = {};
  utf8::encode(cp, e);
  char want[32];
  snprintf(want, sizeof(want), "hi %s%s", e, e);
  TEST_ASSERT_EQUAL_STRING(want, app.draft());
  // Backspace removes a whole emoji.
  app.handleKey(special(false, true, false, false));
  snprintf(want, sizeof(want), "hi %s", e);
  TEST_ASSERT_EQUAL_STRING(want, app.draft());
  // Recent now exists and holds it.
  app.handleKey(optKey());
  TEST_ASSERT_EQUAL_STRING(strings::emoji_recent, app.pickerGroupName(app.pickerGroup()));
  TEST_ASSERT_EQUAL_HEX32(cp, app.pickerEmoji(app.pickerGroup(), 0));
  // Shift+Tab back to "@": newest sender first (Alice), insert a mention.
  input::KeyEvent st = {}; st.tab = true; st.shift = true;
  app.handleKey(st);
  TEST_ASSERT_TRUE(app.pickerIsMentions(app.pickerGroup()));
  TEST_ASSERT_EQUAL_STRING("Alice", app.pickerName(0));
  TEST_ASSERT_EQUAL_STRING("Bob", app.pickerName(1));
  app.handleKey(special(true, false, false, false));
  snprintf(want, sizeof(want), "hi %s@[Alice] ", e);
  TEST_ASSERT_EQUAL_STRING(want, app.draft());
  // Esc closes without inserting.
  app.handleKey(optKey());
  app.handleKey(plain('`'));
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  TEST_ASSERT_EQUAL_STRING(want, app.draft());
}

void test_picker_in_text_box_and_full(void) {
  Store store;
  App app(store, fakeSend);
  app.setChannelActions(&kActions);
  app.handleKey(plain('1'));
  app.handleKey(plain('n'));  // New menu
  app.handleKey(special(true, false, false, false));  // first item -> a text box
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());
  app.handleKey(optKey());
  TEST_ASSERT_EQUAL_INT((int)Mode::Emoji, (int)app.mode());
  TEST_ASSERT_FALSE(app.pickerIsMentions(0));  // no "@" group outside a channel chat
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());  // back to the text box
  TEST_ASSERT_EQUAL_STRING("\xF0\x9F\x98\x80", app.inputText());
}


// --- First-run wizard ----------------------------------------------------------------
static int s_wiz_done = 0;
static void wizDone() { s_wiz_done++; }

void test_wizard_full_run(void) {
  Store store;
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  cm::tz::TimeSettings ts = cm::tz::defaults();
  s_time_saves = 0;
  app.setTime(&ts, &kTimeHooks);
  proto::SelfInfo si = selfNamed("MeshFox-1A2B");
  app.setSelfInfo(&si);
  app.setWizardDone(wizDone);
  s_wiz_done = 0;
  app.startWizard();
  TEST_ASSERT_EQUAL_INT((int)Mode::Wizard, (int)app.mode());
  TEST_ASSERT_EQUAL_UINT(9, app.wizardCount());
  TEST_ASSERT_EQUAL(App::WzWelcome, app.wizardStep());
  app.handleKey(special(true, false, false, false));
  // Name: prefilled; erase two characters, type, Enter.
  TEST_ASSERT_EQUAL(App::WzName, app.wizardStep());
  TEST_ASSERT_EQUAL_STRING("MeshFox-1A2B", app.wizardName());
  for (int i = 0; i < 4; i++) app.handleKey(special(false, true, false, false));
  typeText(app, "Fox;.");  // ; and . type here
  TEST_ASSERT_EQUAL_STRING("MeshFox-Fox;.", app.wizardName());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_name_calls);
  TEST_ASSERT_EQUAL_STRING("MeshFox-Fox;.", s_name);
  // Radio: the preset (first choice).
  TEST_ASSERT_EQUAL(App::WzRadio, app.wizardStep());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_radio_calls);
  TEST_ASSERT_EQUAL_UINT32(910525, s_freq);
  // Time: 24-hour (second choice).
  TEST_ASSERT_EQUAL(App::WzTime, app.wizardStep());
  app.handleKey(plain('.'));
  TEST_ASSERT_EQUAL_UINT(1, app.wizardOption());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(ts.hour24);
  TEST_ASSERT_TRUE(ts.zone_auto);
  // Back goes to the previous step; Enter again (choice 0 = 12-hour this time).
  app.handleKey(plain('`'));
  TEST_ASSERT_EQUAL(App::WzTime, app.wizardStep());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_FALSE(ts.hour24);
  // Transmit ON.
  TEST_ASSERT_EQUAL(App::WzTransmit, app.wizardStep());
  TEST_ASSERT_FALSE(app.transmitOn());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.transmitOn());
  // Three tutorial pages, then Done.
  for (int i = 0; i < 3; i++) app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL(App::WzDone, app.wizardStep());
  TEST_ASSERT_EQUAL_INT(0, s_wiz_done);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  TEST_ASSERT_EQUAL_INT(0, app.tab());
  TEST_ASSERT_EQUAL_INT(1, s_wiz_done);
}

void test_wizard_without_radio_and_rerun(void) {
  Store store;
  App app(store, fakeSend);
  app.startWizard();  // no radio: welcome + tutorial + done only
  TEST_ASSERT_EQUAL_UINT(5, app.wizardCount());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL(App::WzTutKeys, app.wizardStep());
  for (int i = 0; i < 4; i++) app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  // Setup's last row runs it again.
  app.handleKey(plain('5'));
  size_t last = app.rowCount() - 1;
  TEST_ASSERT_EQUAL_STRING(strings::row_rerun_setup, app.row(last).title);
  for (size_t i = 0; i < last; i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Wizard, (int)app.mode());
}

void test_wizard_empty_name_blocked(void) {
  Store store;
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  app.startWizard();
  app.handleKey(special(true, false, false, false));
  for (int i = 0; i < 40; i++) app.handleKey(special(false, true, false, false));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL(App::WzName, app.wizardStep());
  TEST_ASSERT_EQUAL_STRING(strings::status_need_name, app.status());
  TEST_ASSERT_EQUAL_INT(0, s_name_calls);
}


// --- Contact management ---------------------------------------------------------------
static int s_rm = 0, s_reset = 0, s_share = 0, s_manual = -1;
static char s_link_in[200];
static uint8_t s_last_pub0 = 0;
static bool caRemove(const uint8_t k[32]) { s_rm++; s_last_pub0 = k[0]; return true; }
static bool caReset(const uint8_t k[32]) { s_reset++; s_last_pub0 = k[0]; return true; }
static bool caShare(const uint8_t k[32]) { s_share++; s_last_pub0 = k[0]; return true; }
static uint8_t caAddLink(const char* url) {
  snprintf(s_link_in, sizeof(s_link_in), "%s", url);
  return strncmp(url, "meshcore://contact/add?", 23) == 0 ? 0 : 1;
}
static bool caLinkFor(const uint8_t* k, char* out, size_t cap) {
  snprintf(out, cap, "meshcore://contact/add?name=%s&public_key=00&type=1", k ? "them" : "me");
  return true;
}
static bool caManual(bool m) { s_manual = m ? 1 : 0; return true; }
static Store* s_fav_store = nullptr;  // the store caFavorite flips (what the client does on OK)
static int s_fav_calls = 0;
static bool caFavorite(const uint8_t k[32], bool on) {
  s_fav_calls++;
  if (s_fav_store) s_fav_store->setContactFlags(k, on ? 1 : 0);
  return true;
}
static uint8_t s_aa_cfg = 0, s_aa_hops = 0;
static bool s_aa_supported = true;
static bool caAutoadd(uint8_t* c, uint8_t* h) {
  if (!s_aa_supported) return false;
  *c = s_aa_cfg;
  *h = s_aa_hops;
  return true;
}
static bool caSetAutoadd(uint8_t c, uint8_t h) {
  s_aa_cfg = c;
  s_aa_hops = h;
  return true;
}
static int s_add_calls = 0;
static uint8_t s_add_type = 0;
static char s_add_name[33];
static bool caAdd(const uint8_t k[32], uint8_t type, const char* name) {
  s_add_calls++;
  s_add_type = type;
  snprintf(s_add_name, sizeof(s_add_name), "%s", name);
  return true;
}
static const ContactActions kContactActs = {caRemove, caReset, caShare, caAddLink, caLinkFor, caManual,
                                            caFavorite, caAutoadd, caSetAutoadd, caAdd};

static proto::Contact typedContact(const char* name, uint8_t k, uint8_t type, uint32_t heard) {
  proto::Contact c = makeContact(name, k, k);
  c.type = type;
  c.last_advert_timestamp = heard;
  c.out_path_len = 0xFF;
  return c;
}

void test_contacts_order_filter_and_favorites(void) {
  Store store;
  store.upsertContact(typedContact("Alice", 0x11, 1, 100));
  store.upsertContact(typedContact("Tower", 0x22, 2, 300));
  store.upsertContact(typedContact("Club", 0x33, 3, 200));
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  app.setContactActions(&kContactActs);
  s_fav_store = &store;
  s_fav_calls = 0;
  app.handleKey(plain('2'));
  // Most recently heard first.
  TEST_ASSERT_EQUAL_STRING("Tower", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING("Club", app.row(1).title);
  TEST_ASSERT_EQUAL_STRING("Alice", app.row(2).title);
  TEST_ASSERT_EQUAL_STRING("Repeater, route unknown", app.row(0).preview);
  TEST_ASSERT_EQUAL_UINT8(RowIcon::Room, app.row(1).icon);
  // Favorite Alice from her page: she moves to the top with a star.
  app.handleKey(plain('.'));
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.contactPageOpen());
  app.handleKey(plain('.'));  // Favorite row
  TEST_ASSERT_EQUAL_STRING(strings::cp_fav_off, app.row(app.highlight()).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_fav_calls);
  TEST_ASSERT_TRUE(app.waiting());
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  s_op = 0;
  TEST_ASSERT_EQUAL_STRING(strings::cp_fav_on, app.row(2).title);
  s_fav_store = nullptr;
  app.handleKey(plain('`'));
  TEST_ASSERT_FALSE(app.contactPageOpen());
  TEST_ASSERT_EQUAL_STRING("\xE2\xAD\x90 Alice", app.row(0).title);
  // Filter: f cycles; Repeaters shows only Tower.
  // (the last row is the "n of 100 contacts" footer)
  app.handleKey(plain('f'));
  TEST_ASSERT_EQUAL_UINT8(App::CfCompanions, app.contactFilter());
  TEST_ASSERT_EQUAL_UINT(2, app.rowCount());
  app.handleKey(plain('f'));
  TEST_ASSERT_EQUAL_UINT(2, app.rowCount());
  TEST_ASSERT_EQUAL_STRING("Tower", app.row(0).title);
  app.handleKey(plain('f'));
  app.handleKey(plain('f'));  // Sensors: none
  TEST_ASSERT_EQUAL_STRING(strings::contacts_none_filter, app.row(0).title);
  app.handleKey(plain('f'));  // back to All
  TEST_ASSERT_EQUAL_UINT(4, app.rowCount());
  TEST_ASSERT_EQUAL_STRING("3 of 100 contacts", app.row(3).title);
}

void test_contact_page_actions(void) {
  Store store;
  store.upsertContact(typedContact("Tower", 0x22, 2, 300));
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  app.setContactActions(&kContactActs);
  s_rm = s_reset = s_share = 0;
  app.handleKey(plain('2'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::cp_open_rpt, app.row(1).title);
  // Share nearby, reset path: queued ops.
  for (int i = 0; i < 3; i++) app.handleKey(plain('.'));  // row 4: share nearby
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_share);
  TEST_ASSERT_TRUE(app.waiting());
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  TEST_ASSERT_FALSE(app.waiting());
  app.handleKey(plain('.'));  // reset path
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_reset);
  app.refresh();
  // QR code.
  app.handleKey(plain(';'));
  app.handleKey(plain(';'));  // share QR row
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Share, (int)app.mode());
  TEST_ASSERT_EQUAL_STRING("meshcore://contact/add?name=them&public_key=00&type=1", app.shareText());
  app.handleKey(plain('`'));
  // Remove: confirm, then the page closes once the contact is gone.
  for (int i = 0; i < 3; i++) app.handleKey(plain('.'));
  TEST_ASSERT_EQUAL_STRING(strings::cp_remove, app.row(app.highlight()).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Confirm, (int)app.mode());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_rm);
  TEST_ASSERT_EQUAL_UINT8(0x22, s_last_pub0);
  uint8_t key[32] = {0x22, 0x22};
  store.removeContact(key);  // what the client does on OK
  app.refresh();
  TEST_ASSERT_FALSE(app.contactPageOpen());
  TEST_ASSERT_EQUAL_STRING(strings::contacts_none, app.row(0).title);
  s_op = 0;
}

void test_add_contact_link_and_my_qr(void) {
  Store store;
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  app.setContactActions(&kContactActs);
  app.handleKey(plain('2'));
  app.handleKey(plain('n'));
  TEST_ASSERT_EQUAL_INT((int)Mode::Menu, (int)app.mode());
  app.handleKey(special(true, false, false, false));  // Add from link
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());
  typeText(app, "hello");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING(strings::status_bad_contact_link, app.status());
  TEST_ASSERT_EQUAL_INT((int)Mode::Input, (int)app.mode());
  for (int i = 0; i < 5; i++) app.handleKey(special(false, true, false, false));
  typeText(app, "meshcore://contact/add?name=Bob&public_key=ab&type=1");
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Normal, (int)app.mode());
  TEST_ASSERT_TRUE(app.waiting());
  // My contact QR.
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  s_op = 0;
  app.handleKey(plain('n'));
  app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT((int)Mode::Share, (int)app.mode());
  TEST_ASSERT_EQUAL_STRING("meshcore://contact/add?name=me&public_key=00&type=1", app.shareText());
}


void test_heard_list_and_full_banner(void) {
  Store store;
  store.upsertContact(typedContact("Alice", 0x11, 1, 100));
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  app.setContactActions(&kContactActs);
  proto::Contact h = typedContact("Hilltop", 0x44, 2, 0);
  h.out_path_len = 2;
  store.addDiscovered(h);
  store.addDiscovered(typedContact("Rover", 0x55, 1, 0));
  app.handleKey(plain('2'));
  // "Heard, not added (2)" on top, then Alice, then the footer.
  TEST_ASSERT_EQUAL_STRING("Heard, not added (2)", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING("Alice", app.row(1).title);
  TEST_ASSERT_EQUAL_UINT(3, app.rowCount());
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.heardPageOpen());
  TEST_ASSERT_EQUAL_STRING("Rover", app.row(0).title);  // most recently heard first
  TEST_ASSERT_EQUAL_STRING("Hilltop", app.row(1).title);
  TEST_ASSERT_EQUAL_STRING("Repeater, 2 hops", app.row(1).preview);
  TEST_ASSERT_EQUAL_STRING(strings::hint_heard, app.hint());
  app.handleKey(plain('.'));
  s_add_calls = 0;
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_INT(1, s_add_calls);
  TEST_ASSERT_EQUAL_UINT8(2, s_add_type);
  TEST_ASSERT_EQUAL_STRING("Hilltop", s_add_name);
  TEST_ASSERT_TRUE(app.waiting());
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  s_op = 0;
  store.upsertContact(h);  // what the client does on OK: it leaves the heard list
  app.refresh();
  TEST_ASSERT_EQUAL_UINT(1, app.rowCount());
  TEST_ASSERT_EQUAL_STRING("Rover", app.row(0).title);
  app.handleKey(plain('`'));
  TEST_ASSERT_FALSE(app.heardPageOpen());
  // List full: a banner row on top that says what happens next.
  store.contacts_full = true;
  s_aa_cfg = 0;
  app.refresh();
  TEST_ASSERT_EQUAL_STRING("Contact list full (2/100)", app.row(0).title);
  TEST_ASSERT_EQUAL_STRING(strings::cl_full_hint_stop, app.row(0).preview);
  s_aa_cfg = proto::AUTOADD_OVERWRITE_OLDEST;
  app.refresh();
  TEST_ASSERT_EQUAL_STRING(strings::cl_full_hint_over, app.row(0).preview);
  s_aa_cfg = 0;
}

static int findRowPrefix(App& app, const char* prefix) {
  for (size_t i = 0; i < app.rowCount(); i++)
    if (strncmp(app.row(i).title, prefix, strlen(prefix)) == 0) return (int)i;
  return -1;
}

void test_setup_autoadd_rows(void) {
  Store store;
  App app(store, fakeSend);
  resetSettings();
  app.setSettingsActions(&kSettings);
  app.setContactActions(&kContactActs);
  proto::SelfInfo si = {};
  snprintf(si.node_name, sizeof(si.node_name), "N0CALL");
  si.manual_add_contacts = 0;
  app.setSelfInfo(&si);
  s_aa_supported = true;
  s_aa_cfg = 0;
  s_aa_hops = 0;
  app.handleKey(plain('5'));
  // Automatic: no per-type rows, but range and when-full are there.
  TEST_ASSERT_EQUAL_INT(-1, findRowPrefix(app, strings::label_aa_chat));
  int r = findRowPrefix(app, strings::label_when_full);
  TEST_ASSERT_TRUE(r >= 0);
  TEST_ASSERT_EQUAL_STRING("When full: Stop adding", app.row((size_t)r).title);
  while ((int)app.highlight() != r) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(proto::AUTOADD_OVERWRITE_OLDEST, s_aa_cfg);
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  s_op = 0;
  TEST_ASSERT_EQUAL_STRING("When full: Overwrite oldest", app.row((size_t)r).title);
  // Range cycles Any -> Direct only -> Up to 1 hops ...
  r = findRowPrefix(app, strings::label_aa_hops);
  TEST_ASSERT_EQUAL_STRING("Auto-add range: Any", app.row((size_t)r).title);
  while ((int)app.highlight() != r) app.handleKey(plain(';'));
  app.handleKey(special(true, false, false, false));
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  TEST_ASSERT_EQUAL_STRING("Auto-add range: Direct only", app.row((size_t)r).title);
  app.handleKey(special(true, false, false, false));
  app.refresh();
  TEST_ASSERT_EQUAL_STRING("Auto-add range: Up to 1 hop", app.row((size_t)r).title);
  TEST_ASSERT_EQUAL_UINT8(proto::AUTOADD_OVERWRITE_OLDEST, s_aa_cfg);  // other bits kept
  s_op = 0;
  // Manual: the four type rows appear and toggle their own bit.
  si.manual_add_contacts = 1;
  app.setSelfInfo(&si);
  app.refresh();
  r = findRowPrefix(app, strings::label_aa_rpt);
  TEST_ASSERT_TRUE(r >= 0);
  TEST_ASSERT_EQUAL_STRING("  Auto-add repeaters: Off", app.row((size_t)r).title);
  while ((int)app.highlight() != r) app.handleKey(plain(';'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT8(proto::AUTOADD_OVERWRITE_OLDEST | proto::AUTOADD_REPEATER, s_aa_cfg);
  s_op = (uint8_t)OpResult::Ok;
  app.refresh();
  s_op = 0;
  TEST_ASSERT_EQUAL_STRING("  Auto-add repeaters: On", app.row((size_t)r).title);
  // Radio without auto-add support: only the Automatic/Manual row.
  s_aa_supported = false;
  app.refresh();
  TEST_ASSERT_EQUAL_INT(-1, findRowPrefix(app, strings::label_when_full));
  TEST_ASSERT_TRUE(findRowPrefix(app, strings::label_manual_add) >= 0);
  s_aa_supported = true;
  s_aa_cfg = s_aa_hops = 0;
}


static input::KeyEvent tabKey() {
  input::KeyEvent k = {};
  k.tab = true;
  return k;
}

void test_mention_suggestion_tab_completes(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  for (size_t i = 0; i < app.rowCount() && strcmp(app.row(app.highlight()).title, "Local"); i++) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_TRUE(app.inChat());
  typeText(app, "hey @a");
  TEST_ASSERT_EQUAL_STRING("Alice", app.mentionSuggestion());
  TEST_ASSERT_EQUAL_STRING("Tab @Alice  Enter Send", app.hint());
  app.handleKey(tabKey());
  TEST_ASSERT_EQUAL_STRING("hey @[Alice] ", app.draft());
  TEST_ASSERT_TRUE(app.inChat());       // Tab did not switch tabs
  TEST_ASSERT_NULL(app.mentionSuggestion());
  // No '@' word, or an '@' inside a word: no suggestion.
  typeText(app, "mail@b");
  TEST_ASSERT_NULL(app.mentionSuggestion());
  typeText(app, " @zz");
  TEST_ASSERT_NULL(app.mentionSuggestion());
}


static uint32_t s_fox_now = 1797300000u + 12 * 3600;  // UTC noon-ish
static uint32_t foxNow() { return s_fox_now; }
static const TimeHooks kFoxTime = {nullptr, nullptr, foxNow};
static int s_pet_saves = 0;
static void petSaved() { s_pet_saves++; }

void test_fox_screen_open_pat_feed_stats(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  cm::pet::Pet fox;
  tz::TimeSettings ts = tz::defaults();
  app.setTime(&ts, &kFoxTime);
  app.setPet(&fox, petSaved);
  s_pet_saves = 0;
  // `0` only opens it from a main tab list, not from a chat.
  app.handleKey(special(true, false, false, false));  // open a chat
  TEST_ASSERT_TRUE(app.inChat());
  app.handleKey(plain('0'));
  TEST_ASSERT_FALSE(app.inFox());
  TEST_ASSERT_EQUAL_STRING("0", app.draft());  // typed into the message instead
  app.handleKey(special(false, true, false, false));
  app.handleKey(plain('`'));
  app.handleKey(plain('0'));
  TEST_ASSERT_TRUE(app.inFox());
  TEST_ASSERT_EQUAL_STRING(strings::hint_fox, app.hint());
  // Pat: XP and the pat animation.
  app.tick(1000);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_UINT32(1, fox.stats().pats);
  TEST_ASSERT_EQUAL(App::FoxAction::Pat, app.foxAction());
  TEST_ASSERT_EQUAL_INT(1, s_pet_saves);
  app.tick(4000);
  TEST_ASSERT_EQUAL(App::FoxAction::None, app.foxAction());
  // Feed: full at 80 + 35 -> next one is refused.
  app.handleKey(plain('f'));
  TEST_ASSERT_EQUAL_UINT32(1, fox.stats().feeds);
  app.handleKey(plain('f'));
  TEST_ASSERT_EQUAL_STRING(strings::fox_full, app.status());
  // Stats page toggles with i; Back closes it first, then the fox screen.
  app.handleKey(plain('i'));
  TEST_ASSERT_TRUE(app.foxStats());
  app.handleKey(plain('`'));
  TEST_ASSERT_FALSE(app.foxStats());
  TEST_ASSERT_TRUE(app.inFox());
  app.handleKey(plain('`'));
  TEST_ASSERT_FALSE(app.inFox());
  // Food off in Setup: the row flips it, feeding is refused.
  app.handleKey(plain('5'));
  size_t r = 999;
  for (size_t i = 0; i < app.rowCount(); i++)
    if (strncmp(app.row(i).title, strings::label_fox_food, strlen(strings::label_fox_food)) == 0) r = i;
  TEST_ASSERT_TRUE(r != 999);
  TEST_ASSERT_EQUAL_STRING("Fox food: On", app.row(r).title);
  while (app.highlight() != r) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_FALSE(fox.food_enabled);
  TEST_ASSERT_EQUAL_STRING("Fox food: Off", app.row(r).title);
  app.handleKey(plain('0'));
  TEST_ASSERT_EQUAL_STRING(strings::hint_fox_nofood, app.hint());
  app.handleKey(plain('f'));
  TEST_ASSERT_EQUAL_STRING(strings::fox_food_off, app.status());
  // A digit jumps to that tab and leaves the fox.
  app.handleKey(plain('2'));
  TEST_ASSERT_FALSE(app.inFox());
  TEST_ASSERT_EQUAL_INT(1, app.tab());
}

static int s_power_saves = 0;
static void powerSaved() { s_power_saves++; }
static size_t findPrefix(App& app, const char* prefix) {
  for (size_t i = 0; i < app.rowCount(); i++)
    if (strncmp(app.row(i).title, prefix, strlen(prefix)) == 0) return i;
  return 999;
}

void test_setup_power_rows_cycle(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  cm::power::Settings ps = cm::power::defaults();
  app.setPower(&ps, powerSaved);
  s_power_saves = 0;
  app.handleKey(plain('5'));
  size_t g = findPrefix(app, strings::label_gps_power);
  size_t sc = findPrefix(app, strings::label_screen_off);
  TEST_ASSERT_TRUE(g != 999 && sc != 999);
  TEST_ASSERT_EQUAL_STRING("GPS power: Power save", app.row(g).title);
  TEST_ASSERT_EQUAL_STRING("Screen off: 10 min", app.row(sc).title);
  while (app.highlight() != g) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("GPS power: Always on", app.row(g).title);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("GPS power: Off", app.row(g).title);
  TEST_ASSERT_EQUAL_UINT8(cm::power::GpsOff, ps.gps_mode);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("GPS power: Power save", app.row(g).title);
  while (app.highlight() != sc) app.handleKey(plain('.'));
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("Screen off: Never", app.row(sc).title);
  TEST_ASSERT_EQUAL_UINT8(0, ps.screen_off_min);
  app.handleKey(special(true, false, false, false));
  TEST_ASSERT_EQUAL_STRING("Screen off: 1 min", app.row(sc).title);
  TEST_ASSERT_EQUAL_INT(5, s_power_saves);
}

void test_setup_battery_line(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  app.handleKey(plain('5'));
  TEST_ASSERT_EQUAL_UINT(999, findPrefix(app, strings::label_battery));  // not measured yet
  app.setBattery(3982, 45, 1);
  app.refresh();
  const size_t i = findPrefix(app, strings::label_battery);
  TEST_ASSERT_TRUE(i != 999);
  TEST_ASSERT_EQUAL_STRING("Battery: 3982mV +45 chg", app.row(i).title);
}

void test_gps_tab_power_states(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  cm::gps::Fix fix{};
  cm::ui::GpsActions ga{gpsSetClock, gpsSetLoc};
  app.setGps(&fix, &ga);
  cm::power::Settings ps = cm::power::defaults();
  app.setPower(&ps, powerSaved);
  app.setGpsSleeping(true);
  app.handleKey(plain('4'));
  TEST_ASSERT_EQUAL_STRING(strings::gps_sleeping, app.row(0).title);
  TEST_ASSERT_TRUE(findRow(app, strings::gps_radar) < app.rowCount());
  ps.gps_mode = cm::power::GpsOff;
  app.setGpsSleeping(false);
  app.refresh();
  TEST_ASSERT_EQUAL_STRING(strings::gps_off_setup, app.row(0).title);
  ps.gps_mode = cm::power::GpsPowerSave;
  app.refresh();
  TEST_ASSERT_EQUAL_STRING(strings::gps_no_data, app.row(0).title);
}

void test_fox_idle_after_five_minutes(void) {
  Store store;
  fillStore(store);
  App app(store, fakeSend);
  app.tick(0);
  app.tick(App::kIdleMs + 10);
  TEST_ASSERT_FALSE(app.foxIdle());  // no fox wired: no idle screen
  cm::pet::Pet fox;
  app.setPet(&fox, nullptr);
  app.handleKey(plain('.'));
  const size_t hl = app.highlight();
  app.tick(App::kIdleMs + 10 + App::kIdleMs - 1);
  TEST_ASSERT_FALSE(app.foxIdle());
  app.tick(App::kIdleMs + 10 + App::kIdleMs + 100);
  TEST_ASSERT_TRUE(app.foxIdle());
  TEST_ASSERT_EQUAL_STRING(strings::hint_fox_idle, app.hint());
  // Any key only wakes it: the list is where it was.
  app.handleKey(plain('.'));
  TEST_ASSERT_FALSE(app.foxIdle());
  TEST_ASSERT_EQUAL_UINT(hl, app.highlight());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_keymap_not_typing);
  RUN_TEST(test_keymap_typing);
  RUN_TEST(test_chats_order_and_unread);
  RUN_TEST(test_open_marks_read);
  RUN_TEST(test_typing_and_send);
  RUN_TEST(test_send_failed_keeps_draft);
  RUN_TEST(test_send_blocked_while_off);
  RUN_TEST(test_transmit_two_step);
  RUN_TEST(test_back_keeps_draft);
  RUN_TEST(test_draft_cap);
  RUN_TEST(test_help_toggle);
  RUN_TEST(test_hint_changes_with_screen);
  RUN_TEST(test_tab_cycling);
  RUN_TEST(test_contacts_sorted_by_name);
  RUN_TEST(test_dirty_flag);
  RUN_TEST(test_refresh_and_empty_chat);
  RUN_TEST(test_arrow_tabs);
  RUN_TEST(test_digit_jumps_to_tab);
  RUN_TEST(test_no_actions_shows_not_available);
  RUN_TEST(test_join_hashtag_flow);
  RUN_TEST(test_private_and_link_flows);
  RUN_TEST(test_add_rejected_shows_error);
  RUN_TEST(test_add_rejected_says_why);
  RUN_TEST(test_join_with_secret_key_typed);
  RUN_TEST(test_join_from_received_message);
  RUN_TEST(test_options_share_fills_text);
  RUN_TEST(test_options_on_direct_chat);
  RUN_TEST(test_leave_needs_confirm);
  RUN_TEST(test_busy_while_waiting);
  RUN_TEST(test_overlay_ignores_tab_keys);
  RUN_TEST(test_esc_closes_each_mode);
  RUN_TEST(test_status_times_out);
  RUN_TEST(test_parse_radio_text);
  RUN_TEST(test_setup_rename_flow);
  RUN_TEST(test_setup_radio_preset_and_custom);
  RUN_TEST(test_setup_tx_power);
  RUN_TEST(test_setup_path_hash);
  RUN_TEST(test_setup_advert_needs_transmit);
  RUN_TEST(test_display_rows_cycle_and_save);
  RUN_TEST(test_color_editor);
  RUN_TEST(test_format_utc);
  RUN_TEST(test_gps_tab_rows_and_actions);
  RUN_TEST(test_repeaters_tab_lists_newest_first);
  RUN_TEST(test_repeater_page_flow);
  RUN_TEST(test_repeater_saved_password_prefills);
  RUN_TEST(test_sound_row_cycles_and_events);
  RUN_TEST(test_sound_row_without_display_is_row_6);
  RUN_TEST(test_time_rows);
  RUN_TEST(test_radar_list_filter_zoom_open);
  RUN_TEST(test_radar_open_companion_chat_and_back);
  RUN_TEST(test_units_row);
  RUN_TEST(test_mention_badge_and_sound);
  RUN_TEST(test_picker_inserts_emoji_and_mentions);
  RUN_TEST(test_mention_suggestion_tab_completes);
  RUN_TEST(test_fox_screen_open_pat_feed_stats);
  RUN_TEST(test_fox_idle_after_five_minutes);
  RUN_TEST(test_picker_in_text_box_and_full);
  RUN_TEST(test_wizard_full_run);
  RUN_TEST(test_wizard_without_radio_and_rerun);
  RUN_TEST(test_wizard_empty_name_blocked);
  RUN_TEST(test_contacts_order_filter_and_favorites);
  RUN_TEST(test_heard_list_and_full_banner);
  RUN_TEST(test_setup_autoadd_rows);
  RUN_TEST(test_setup_power_rows_cycle);
  RUN_TEST(test_gps_tab_power_states);
  RUN_TEST(test_setup_battery_line);
  RUN_TEST(test_contact_page_actions);
  RUN_TEST(test_add_contact_link_and_my_qr);
  return UNITY_END();
}