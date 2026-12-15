#include "input/keymap.h"

namespace cm {
namespace input {

Action mapKey(const KeyEvent& e, bool typing) {
  if (!typing) {
    // Special keys first; Fn changes nothing outside a text box.
    if (e.esc || e.backspace) return Action::Back;
    if (e.tab) return Action::NextTab;
    if (e.enter) return Action::Open;
    // The arrow keys are ; . , / (up, down, left, right). Left and right
    // switch tabs; with Fn held, up and down page through long lists.
    if (e.fn && e.ch == ';') return Action::PrevPage;
    if (e.fn && e.ch == '.') return Action::NextPage;
    switch (e.ch) {
      case ';': return Action::Up;
      case '.': return Action::Down;
      case ',': return Action::PrevTab;
      case '/': return Action::NextTab;
      case '`': return Action::Back;
      case 'o': return Action::Options;
      case '?': return Action::Help;
      case 'n': return Action::New;
      case '1':
      case '2':
      case '3':
      case '4':
      case '5': return Action::JumpTab;
      default: return Action::None;
    }
  }
  // Typing mode.
  if (e.esc) return Action::Back;
  if (e.backspace) return Action::Backspace;
  if (e.tab) return Action::NextTab;
  if (e.enter) return Action::Send;
  if (e.fn) {
    switch (e.ch) {
      case ';': return Action::Up;
      case '.': return Action::Down;
      case ',': return Action::CursorLeft;
      case '/': return Action::CursorRight;
      default: return Action::None;
    }
  }
  if (e.ch == '`') return Action::Back;
  // Printable characters type as-is, including ; . , / and '?'.
  if (e.ch >= 0x20 && e.ch < 0x7F) return Action::Char;
  return Action::None;
}

}  // namespace input
}  // namespace cm
