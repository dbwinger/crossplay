#include "HwKeyboard.h"

#include <Utf8.h>

namespace hwkb {

Edit editText(const Press& press, std::string& text, const size_t maxBytes) {
  switch (press.key) {
    case Key::Char:
      if (text.size() + 1 > maxBytes) return Edit::Refused;
      text += press.ch;
      return Edit::Edited;
    case Key::Backspace:
      if (text.empty()) return Edit::None;
      utf8RemoveLastChar(text);
      return Edit::Edited;
    case Key::Enter:
      return Edit::Submit;
    case Key::Tab:
      return Edit::NextField;
    case Key::Escape:
      return Edit::Cancel;
    default:
      return Edit::None;
  }
}

}  // namespace hwkb
