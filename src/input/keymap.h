#pragma once
// Shared keymap: turns one key event from either keyboard (74HC138 matrix or
// TCA8418) into the UI action for the current screen. Pure C++17: no Arduino,
// no heap. Rules live in docs/DESIGN.md ("Keys") and src/ui/app.cpp.

#include <stdint.h>

namespace cm {
namespace input {

// One key press. `ch` is the resolved character (the keyboard driver applies
// shift, so Shift+/ arrives as '?'); ch is 0 for keys without a character.
// The flags say which special key was pressed, possibly together with ch.
struct KeyEvent {
  char ch;
  bool fn;
  bool shift;
  bool enter;
  bool backspace;
  bool tab;
  bool esc;
  bool opt;  // the Opt key (opens the emoji picker in text fields)
};

enum class Action : uint8_t {
  None,
  Up,
  Down,
  PrevPage,
  NextPage,
  Open,
  Back,
  NextTab,
  Options,
  Help,
  New,
  Char,
  Backspace,
  Send,
  CursorLeft,
  CursorRight,
  PrevTab,
  JumpTab,  // digits '1'..'5' outside a text box: jump to that tab (key.ch)
};

// Maps a key event to an action. `typing` is true while a text box has focus:
// printable characters type, arrows need Fn, Enter sends. Outside typing,
// arrows and paging need no Fn (DESIGN.md: "if no text box is focused, arrows
// need no Fn").
Action mapKey(const KeyEvent& e, bool typing);

}  // namespace input
}  // namespace cm
