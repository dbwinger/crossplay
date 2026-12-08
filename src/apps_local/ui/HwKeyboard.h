#pragma once

// A hardware (Bluetooth) keyboard, for any app that takes typing.
//
// How an app plugs in (docs/apps/hw-keyboard.md):
//   1. Override Activity::acceptsTyping() to return true. While the app is in front with its frame
//      painted, lib/BlePageTurner starts the radio (same heap rules as the reader), reconnects any
//      bonded device, and stops it when the app leaves, before sleep, and when Wi-Fi is on.
//   2. Override Activity::onTypedKey(): convert with hwkb::pressFor (HwKeyboardLink.h), feed a
//      Presence, and send text-field keys through editText. It runs on the main loop with no lock
//      held: take RenderLock before changing what render() reads.
//   3. In loop(), call presence.update(hwkb::linked()) and repaint when it changes, if the app
//      lays out differently while a keyboard is typing (LEARN hides its on-screen keyboard).
//
// This header is freestanding (no radio, no renderer) so apps' rules and host tests can use it.

#include <cstddef>
#include <cstdint>
#include <string>

namespace hwkb {

enum class Key : uint8_t { Char, Enter, Backspace, Tab, Escape, Left, Right, Up, Down, Other };

// One key press. `ch` is set only for Key::Char: printable ASCII with Shift applied.
struct Press {
  Key key = Key::Other;
  char ch = 0;
};

// Whether a hardware keyboard is typing on the current link: a printable key other than Space marks
// it, a dropped link clears it. A page-turner remote sends arrows, Space, Enter and volume keys, so it
// never counts; one with a button table never reaches an app at all (lib/BlePageTurner drops it).
class Presence {
 public:
  void saw(const Press& press) {
    if (press.key == Key::Char && press.ch != ' ') typing = true;
  }
  // True when active() changed.
  bool update(const bool linked) {
    if (linked || !typing) return false;
    typing = false;
    return true;
  }
  bool active() const { return typing; }

 private:
  bool typing = false;
};

enum class Edit : uint8_t { None, Edited, Refused, Submit, NextField, Cancel };

// One key applied to a text field: Char appends within maxBytes (Refused past it), Backspace erases
// one UTF-8 character (None on empty), Enter is Submit, Tab NextField, Escape Cancel, the rest None.
Edit editText(const Press& press, std::string& text, size_t maxBytes);

}  // namespace hwkb
