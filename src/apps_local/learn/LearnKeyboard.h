#pragma once

// LEARN's keyboard: the search keyboard's QWERTY letters and symbols, plus an
// accent page for Dutch and French reached by an "ÁÉ" key beside "?123".
// Layouts and key handling only; drawing goes through
// toybox::drawSearchKeyboard, so this file needs no renderer and is tested in
// host-tests/ui.

#include <FreeInkUI.h>

#include <cstddef>
#include <string>

namespace learnkb {

enum class Page : uint8_t { Letters, Symbols, Accents };

// The key that flips between the letters and the accent page. A plain key
// with no text of its own, so keyboardOutputFor reports nothing for it.
constexpr int16_t kKeyAccents = -20;
// Accent letters report kAccentKeyBase + their place on the page.
constexpr int16_t kAccentKeyBase = 2000;

struct KeyboardState {
  Page page = Page::Letters;
  bool shifted = false;
  freeink::ui::KeyboardLayoutBuffer buffer;
  freeink::ui::KeyboardRow rows[freeink::ui::KeyboardLayoutBuffer::MAX_ROWS];
  freeink::ui::KeyboardLayout layout;
};

// The layout for the state's page and shift, valid until the next call.
const freeink::ui::KeyboardLayout& layoutFor(KeyboardState& s);

enum class KeyResult : uint8_t { Edited, Ignored, Submit, Relayout };

// Applies one key press to `text`, never letting it pass `maxBytes`.
KeyResult applyKey(KeyboardState& s, std::string& text, int value, size_t maxBytes);

}  // namespace learnkb
