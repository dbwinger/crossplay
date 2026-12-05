#pragma once

// The radio's side of the hardware keyboard (HwKeyboard.h): what lib/BlePageTurner hands an app,
// as hwkb's plain keys.

#include <BlePageTurner.h>

#include "HwKeyboard.h"

namespace hwkb {

// The keys an app acts on; Delete, Home, End and the page keys are Other.
inline Press pressFor(const bleturner::TypedKey& key) {
  if (key.ch != 0) return Press{Key::Char, key.ch};
  switch (key.special) {
    case bleturner::TypedSpecial::Enter:
      return Press{Key::Enter, 0};
    case bleturner::TypedSpecial::Backspace:
      return Press{Key::Backspace, 0};
    case bleturner::TypedSpecial::Tab:
      return Press{Key::Tab, 0};
    case bleturner::TypedSpecial::Escape:
      return Press{Key::Escape, 0};
    case bleturner::TypedSpecial::Left:
      return Press{Key::Left, 0};
    case bleturner::TypedSpecial::Right:
      return Press{Key::Right, 0};
    case bleturner::TypedSpecial::Up:
      return Press{Key::Up, 0};
    case bleturner::TypedSpecial::Down:
      return Press{Key::Down, 0};
    default:
      return Press{};
  }
}

// A device is linked over Bluetooth (a keyboard, or a page-turner remote).
inline bool linked() { return bleturner::status().connected; }

}  // namespace hwkb
