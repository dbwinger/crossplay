#include "LearnKeyboard.h"

#include "LearnCore.h"

namespace fui = freeink::ui;

namespace learnkb {
namespace {

// Width units as the SDK counts them: a letter is 2, a wide control 3.
constexpr uint8_t kLetter = 2;
constexpr uint8_t kWide = 3;

constexpr fui::KeyboardKey key(const char* text, const int16_t id) {
  return fui::KeyboardKey{text, text, fui::KeyKind::Normal, fui::StateNormal, id, kLetter, true};
}
constexpr fui::KeyboardKey control(const char* label, const fui::KeyKind kind, const int16_t id,
                                   const uint8_t units) {
  return fui::KeyboardKey{label, nullptr, kind, fui::StateNormal, id, units, true};
}

#define A(i, text) key(text, static_cast<int16_t>(kAccentKeyBase + (i)))

// The most used across Dutch and French on the first row.
constexpr fui::KeyboardKey kAccentRow1[] = {A(0, "é"), A(1, "è"), A(2, "ê"), A(3, "ë"), A(4, "à"),
                                            A(5, "ç"), A(6, "ï"), A(7, "ö"), A(8, "ü"), A(9, "ô")};
constexpr fui::KeyboardKey kAccentRow2[] = {A(10, "â"), A(11, "ä"), A(12, "á"), A(13, "î"), A(14, "í"),
                                            A(15, "ì"), A(16, "ó"), A(17, "ò"), A(18, "û"), A(19, "ù")};
constexpr fui::KeyboardKey kAccentRow3[] = {control(nullptr, fui::KeyKind::Shift, fui::QWERTY_KEY_SHIFT, kWide),
                                            A(20, "ú"),
                                            A(21, "ÿ"),
                                            A(22, "œ"),
                                            A(23, "æ"),
                                            A(24, "ñ"),
                                            control("Del", fui::KeyKind::Delete, fui::QWERTY_KEY_BACKSPACE, kWide)};

constexpr fui::KeyboardKey kAccentShiftRow1[] = {A(0, "É"), A(1, "È"), A(2, "Ê"), A(3, "Ë"), A(4, "À"),
                                                 A(5, "Ç"), A(6, "Ï"), A(7, "Ö"), A(8, "Ü"), A(9, "Ô")};
constexpr fui::KeyboardKey kAccentShiftRow2[] = {A(10, "Â"), A(11, "Ä"), A(12, "Á"), A(13, "Î"), A(14, "Í"),
                                                 A(15, "Ì"), A(16, "Ó"), A(17, "Ò"), A(18, "Û"), A(19, "Ù")};
constexpr fui::KeyboardKey kAccentShiftRow3[] = {
    control(nullptr, fui::KeyKind::Shift, fui::QWERTY_KEY_SHIFT, kWide),
    A(20, "Ú"),
    A(21, "Ÿ"),
    A(22, "Œ"),
    A(23, "Æ"),
    A(24, "Ñ"),
    control("Del", fui::KeyKind::Delete, fui::QWERTY_KEY_BACKSPACE, kWide)};

#undef A

constexpr fui::KeyboardKey kAccentBottom[] = {control("ABC", fui::KeyKind::Normal, kKeyAccents, 4),
                                              control("Space", fui::KeyKind::Space, fui::QWERTY_KEY_SPACE, 12),
                                              control("OK", fui::KeyKind::Ok, fui::QWERTY_KEY_ENTER, 4)};
constexpr fui::KeyboardKey kLettersBottom[] = {control("?123", fui::KeyKind::Mode, fui::QWERTY_KEY_MODE, 4),
                                               control("ÁÉ", fui::KeyKind::Normal, kKeyAccents, 4),
                                               control("Space", fui::KeyKind::Space, fui::QWERTY_KEY_SPACE, 8),
                                               control("OK", fui::KeyKind::Ok, fui::QWERTY_KEY_ENTER, 4)};

template <size_t N>
constexpr fui::KeyboardRow row(const fui::KeyboardKey (&keys)[N], const uint8_t inset = 0) {
  return fui::KeyboardRow{keys, static_cast<uint8_t>(N), inset, false};
}

}  // namespace

const fui::KeyboardLayout& layoutFor(KeyboardState& s) {
  if (s.page == Page::Accents) {
    s.rows[0] = row(s.shifted ? kAccentShiftRow1 : kAccentRow1);
    s.rows[1] = row(s.shifted ? kAccentShiftRow2 : kAccentRow2);
    // 16 of the 20 units: centered like the SDK's shorter letter rows.
    s.rows[2] = row(s.shifted ? kAccentShiftRow3 : kAccentRow3, 2);
    s.rows[3] = row(kAccentBottom);
    s.layout = fui::KeyboardLayout{s.rows, 4};
    return s.layout;
  }
  const bool symbols = s.page == Page::Symbols;
  const fui::KeyboardLayout& built =
      fui::buildKeyboardLayout(s.buffer, fui::KeyboardLayoutId::QwertyEn, s.shifted, symbols);
  if (symbols) return built;
  for (uint8_t i = 0; i < built.rowCount; ++i) s.rows[i] = built.rows[i];
  s.rows[built.rowCount - 1] = row(kLettersBottom);
  s.layout = fui::KeyboardLayout{s.rows, built.rowCount};
  return s.layout;
}

KeyResult applyKey(KeyboardState& s, std::string& text, const int value, const size_t maxBytes) {
  switch (value) {
    case fui::QWERTY_KEY_SHIFT:
      s.shifted = !s.shifted;
      return KeyResult::Relayout;
    case fui::QWERTY_KEY_MODE:
      s.page = s.page == Page::Symbols ? Page::Letters : Page::Symbols;
      s.shifted = false;
      return KeyResult::Relayout;
    case kKeyAccents:
      s.page = s.page == Page::Accents ? Page::Letters : Page::Accents;
      s.shifted = false;
      return KeyResult::Relayout;
    case fui::QWERTY_KEY_LANG:
      return KeyResult::Ignored;
    case fui::QWERTY_KEY_ENTER:
      return KeyResult::Submit;
    case fui::QWERTY_KEY_BACKSPACE:
      if (text.empty()) return KeyResult::Ignored;
      learn::eraseLastChar(text);
      return KeyResult::Edited;
    default:
      break;
  }
  const char* out = fui::keyboardOutputFor(layoutFor(s), static_cast<int16_t>(value));
  if (!out || !learn::appendLimited(text, out, maxBytes)) return KeyResult::Ignored;
  if (s.shifted && s.page != Page::Symbols) s.shifted = false;
  return KeyResult::Edited;
}

}  // namespace learnkb
