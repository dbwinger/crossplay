#include "CalendarScreens.h"

#include <cstdio>
#include <cstring>

namespace calui {
namespace {

// The app binds toybox::proseMenuFaces(): the button cut in the small slot,
// for the rows a calendar is made of, and the UI cut for labels and tabs.
constexpr const toybox::CutMetrics& kRowCut = toybox::kButtonCut;
constexpr int16_t kTabHeight = 52;
constexpr int16_t kFooterHeight = 52;
constexpr int16_t kBox = 26;  // a task's tick box
// The interactions a screen leaves for its rows: the table holds 24, the tabs
// and the footer take 7, and MORE and a missed alert's OK keep one each.
constexpr int kRowHits = static_cast<int>(toybox::kMaxInteractions) - 7 - 2;

const fui::Paint kInk = fui::Paint::solid(fui::Color::Black);
const fui::Paint kPaper = fui::Paint::solid(fui::Color::White);

fui::TextStyle styleOf(const fui::FontId font, const fui::TextAlign align, const fui::Color color = fui::Color::Black) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  style.color = color;
  return style;
}

void chromeBand(toybox::Screen& screen, const char* title) {
  fui::HeaderProps header;
  header.title = title;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

void appButton(toybox::Screen& screen, const char* label, const fui::ActionId action, const fui::Rect& rect,
               const fui::StyleSet& styles, const int16_t value = 0) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.value = value;
  button.styles = styles;
  button.text = toybox::buttonText(screen.theme());
  screen.button(button, rect);
}

void textIn(toybox::Screen& screen, const fui::Rect& box, const char* text, const fui::FontId font,
            const toybox::CutMetrics& cut, const fui::TextAlign align, const fui::Color color = fui::Color::Black) {
  if (text == nullptr || text[0] == '\0') return;
  screen.target().text(toybox::inkCentred(box, cut), text, styleOf(font, align, color));
}

int16_t widthOf(toybox::Screen& screen, const char* text, const fui::FontId font) {
  return screen.target().measureText(font, text, styleOf(font, fui::TextAlign::Left)).width;
}

// `text`, or as much as fits `width` behind "...". The renderer would cut it
// too, with an ellipsis Jersey does not carry.
const char* fitTo(toybox::Screen& screen, const char* text, const fui::FontId font, const int16_t width, char* buf,
                  const size_t size) {
  if (text == nullptr || widthOf(screen, text, font) <= width) return text;
  std::snprintf(buf, size, "%s", text);
  for (size_t n = std::strlen(buf); n > 0; --n) {
    if (n + 3 >= size) continue;
    std::memcpy(buf + n, "...", 4);
    if (widthOf(screen, buf, font) <= width) return buf;
  }
  return "";
}

// Fitted text in the row cut.
void rowText(toybox::Screen& screen, const fui::Rect& box, const char* text, const fui::TextAlign align,
             const fui::Color color = fui::Color::Black) {
  char fitted[calcore::kTitleMax + 4];
  textIn(screen, box, fitTo(screen, text, toybox::kSmallFont, box.width, fitted, sizeof(fitted)), toybox::kSmallFont,
         kRowCut, align, color);
}

void hairline(toybox::Screen& screen, const int16_t x, const int16_t y, const int16_t width) {
  screen.target().fill(fui::makeRect(x, y, width, toybox::kHairline), kInk);
}

void outline(toybox::Screen& screen, const fui::Rect& r, const int16_t weight) {
  screen.target().fill(fui::makeRect(r.x, r.y, r.width, weight), kInk);
  screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.bottom() - weight), r.width, weight), kInk);
  screen.target().fill(fui::makeRect(r.x, r.y, weight, r.height), kInk);
  screen.target().fill(fui::makeRect(static_cast<int16_t>(r.right() - weight), r.y, weight, r.height), kInk);
}

// A tick box: heavy when it can be ticked, a hairline when it is only shown.
void tickBox(toybox::Screen& screen, const fui::Rect& box, const bool ticked, const bool live) {
  outline(screen, box, live ? 3 : 1);
  if (ticked) {
    screen.target().fill(fui::makeRect(static_cast<int16_t>(box.x + 6), static_cast<int16_t>(box.y + 6),
                                       static_cast<int16_t>(box.width - 12), static_cast<int16_t>(box.height - 12)),
                         kInk);
  }
}

fui::Rect centredBox(const fui::Rect& row, const int16_t x, const int16_t size) {
  return fui::makeRect(x, static_cast<int16_t>(row.y + (row.height - size) / 2), size, size);
}

bool isTask(const RowKind k) { return k == RowKind::Daily || k == RowKind::OneOff || k == RowKind::Overdue; }
// A row with a tick box: the tasks, and a reminder, which is marked done.
bool hasBox(const RowKind k) { return isTask(k) || k == RowKind::Reminder; }

// Whether drawRow registers the row's one hit: a daily task only when it can
// be ticked, as tapping it does nothing else; every item that opens, always.
bool tappable(const Row& row) {
  switch (row.kind) {
    case RowKind::Section:
    case RowKind::Missed:
      return false;
    case RowKind::Daily:
      return row.tickable;
    default:
      return true;
  }
}

// One row of the Day or the Agenda: box, time, a bar, the title. `live` registers its
// taps; the Agenda draws the same rows asleep.
void drawRow(toybox::Screen& screen, const fui::Rect& r, const Row& row, const uint8_t index, const bool live) {
  if (row.kind == RowKind::Section) {
    rowText(screen, r, row.title, fui::TextAlign::Left);
    if (row.time != nullptr) rowText(screen, r, row.time, fui::TextAlign::Right);
    hairline(screen, r.x, static_cast<int16_t>(r.bottom() - 2), r.width);
    return;
  }

  int16_t x = r.x;
  if (hasBox(row.kind)) {
    const fui::Rect box = centredBox(r, x, kBox);
    tickBox(screen, box, row.ticked, row.tickable);
    x = static_cast<int16_t>(x + kBox + toybox::kGutter);
  }
  constexpr int16_t kTimeW = 84;
  if (!isTask(row.kind) || row.time != nullptr) {
    rowText(screen, fui::makeRect(x, r.y, kTimeW, r.height), row.time, fui::TextAlign::Right);
    screen.target().fill(fui::makeRect(static_cast<int16_t>(x + kTimeW + 8), r.y, 3, r.height), kInk);
    x = static_cast<int16_t>(x + kTimeW + 20);
  }
  const fui::Rect words = fui::makeRect(x, r.y, static_cast<int16_t>(r.right() - x), r.height);
  rowText(screen, words, row.title, fui::TextAlign::Left);
  if (row.ticked && hasBox(row.kind)) {
    const int16_t w = widthOf(screen, row.title, toybox::kSmallFont);
    hairline(screen, words.x, static_cast<int16_t>(r.y + r.height / 2), w < words.width ? w : words.width);
  }
  if (live && tappable(row)) screen.frame().hit(r, ActionRow, index);
}

constexpr int16_t kDayRow = 40;

void footer(toybox::Screen& screen, const fui::Rect& body) {
  const int16_t y = static_cast<int16_t>(body.bottom() + toybox::kGutter);
  constexpr int16_t kArrowW = 72;
  const int16_t gap = 8;
  const int16_t middle = static_cast<int16_t>((body.width - kArrowW * 2 - gap * 3) / 2);
  int16_t x = body.x;
  appButton(screen, "<", ActionPrev, fui::makeRect(x, y, kArrowW, kFooterHeight), toybox::rowStyles());
  x = static_cast<int16_t>(x + kArrowW + gap);
  appButton(screen, "ADD", ActionAdd, fui::makeRect(x, y, middle, kFooterHeight), toybox::invertedStyles());
  x = static_cast<int16_t>(x + middle + gap);
  appButton(screen, "MENU", ActionSettings, fui::makeRect(x, y, middle, kFooterHeight), toybox::rowStyles());
  appButton(screen, ">", ActionNext,
            fui::makeRect(static_cast<int16_t>(body.right() - kArrowW), y, kArrowW, kFooterHeight),
            toybox::rowStyles());
}

}  // namespace

// --- Chrome -------------------------------------------------------------------

fui::Rect buildChrome(toybox::Screen& screen, const char* title, const View view, const char* timeNotSet) {
  chromeBand(screen, title);
  const fui::Rect body = screen.body();
  int16_t top = body.y;
  if (timeNotSet != nullptr) {
    constexpr int16_t kSetW = 150;
    textIn(screen, fui::makeRect(body.x, top, static_cast<int16_t>(body.width - kSetW), kTabHeight), timeNotSet,
           toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Left);
    appButton(screen, "SET TIME", ActionSetTime,
              fui::makeRect(static_cast<int16_t>(body.right() - kSetW), top, kSetW, kTabHeight),
              toybox::invertedStyles());
  } else {
    constexpr const char* kTabs[kViewCount] = {"DAY", "WEEK", "MONTH"};
    const int16_t panelW = static_cast<int16_t>(body.x + body.right());
    const int16_t w = static_cast<int16_t>(panelW / kViewCount);
    for (int i = 0; i < kViewCount; ++i) {
      const bool open = static_cast<int>(view) == i;
      appButton(screen, kTabs[i], ActionTab, fui::makeRect(static_cast<int16_t>(i * w), top, w, kTabHeight),
                open ? toybox::invertedStyles() : toybox::rowStyles(), static_cast<int16_t>(i));
    }
  }
  top = static_cast<int16_t>(top + kTabHeight + toybox::kGutter);
  const int16_t bottom = static_cast<int16_t>(body.bottom() - kFooterHeight - toybox::kGutter);
  const fui::Rect inner = fui::makeRect(body.x, top, body.width, static_cast<int16_t>(bottom - top));
  footer(screen, inner);
  return inner;
}

// --- Day ----------------------------------------------------------------------

RowTap rowTap(const Row& row, const fui::Rect& body, const int x) {
  if (!tappable(row)) return RowTap::None;
  if (row.kind == RowKind::Daily) return RowTap::Tick;
  const bool inBox = hasBox(row.kind) && x < body.x + kBox + toybox::kGutter;
  return inBox && row.tickable ? RowTap::Tick : RowTap::Open;
}

uint8_t buildDay(toybox::Screen& screen, const fui::Rect& body, const DayModel& model) {
  int16_t y = body.y;
  if (model.missed != nullptr) {
    constexpr int16_t kOkW = 72;
    const fui::Rect band = fui::makeRect(body.x, y, body.width, kDayRow);
    screen.target().fill(band, kInk);
    rowText(screen,
            fui::makeRect(static_cast<int16_t>(band.x + 8), band.y,
                          static_cast<int16_t>(band.width - kOkW - 16), band.height),
            model.missed, fui::TextAlign::Left, fui::Color::White);
    appButton(screen, "OK", ActionClearMissed,
              fui::makeRect(static_cast<int16_t>(band.right() - kOkW), band.y, kOkW, band.height),
              toybox::rowStyles());
    y = static_cast<int16_t>(y + kDayRow + toybox::kGutter / 2);
  }
  if (model.count == 0) {
    textIn(screen, fui::makeRect(body.x, static_cast<int16_t>(y + toybox::kGutter * 3), body.width, kDayRow),
           "NOTHING TODAY", toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Center);
    return 0;
  }

  const int16_t moreTop = static_cast<int16_t>(body.bottom() - kDayRow);
  int hits = 0;
  uint8_t shown = 0;
  for (uint8_t i = model.first; i < model.count; ++i) {
    const Row& row = model.rows[i];
    const bool last = i + 1 == model.count;
    const int16_t limit = last ? body.bottom() : moreTop;
    if (y + kDayRow > limit || hits + tappable(row) > kRowHits) break;
    // A heading goes over only with its first row under it.
    if (row.kind == RowKind::Section && !last) {
      const int16_t nextLimit = i + 2 == model.count ? body.bottom() : moreTop;
      if (y + 2 * kDayRow > nextLimit) break;
    }
    drawRow(screen, fui::makeRect(body.x, y, body.width, kDayRow), row, i, true);
    hits += tappable(row);
    y = static_cast<int16_t>(y + kDayRow);
    ++shown;
  }
  if (model.first + shown < model.count) {
    char label[20];
    std::snprintf(label, sizeof(label), "MORE (%d)", model.count - model.first - shown);
    appButton(screen, label, ActionMore, fui::makeRect(body.x, moreTop, body.width, kDayRow), toybox::rowStyles());
  }
  return shown;
}

// --- Week ---------------------------------------------------------------------

void buildWeek(toybox::Screen& screen, const fui::Rect& body, const WeekModel& model) {
  // Seven columns: the day on top, its items as stacked chips, the tasks as a
  // bar along the foot.
  const int16_t gap = 4;
  const int16_t colW = static_cast<int16_t>((body.width - gap * 6) / 7);
  for (int d = 0; d < 7; ++d) {
    const WeekDay& day = model.days[d];
    const fui::Rect col = fui::makeRect(static_cast<int16_t>(body.x + d * (colW + gap)), body.y, colW, body.height);
    // "MON 14" is wider than a seventh of the panel: the name over the date.
    const fui::Rect head = fui::makeRect(col.x, col.y, col.width, static_cast<int16_t>(kDayRow + 24));
    if (day.today) screen.target().fill(head, kInk);
    char name[8] = "";
    const char* date = "";
    if (day.label != nullptr) {
      std::snprintf(name, sizeof(name), "%s", day.label);
      char* space = std::strchr(name, ' ');
      if (space != nullptr) {
        *space = '\0';
        date = day.label + (space - name) + 1;
      }
    }
    const fui::Color headInk = day.today ? fui::Color::White : fui::Color::Black;
    textIn(screen, fui::makeRect(col.x, col.y, col.width, 30), name, toybox::kSmallFont, kRowCut, fui::TextAlign::Center,
           headInk);
    textIn(screen, fui::makeRect(col.x, static_cast<int16_t>(col.y + 30), col.width, 30), date, toybox::kSmallFont, kRowCut,
           fui::TextAlign::Center, headInk);
    outline(screen, col, 1);
    int16_t y = static_cast<int16_t>(head.bottom() + 6);
    for (uint8_t i = 0; i < day.lineCount; ++i) {
      const fui::Rect chip = fui::makeRect(static_cast<int16_t>(col.x + 3), y, static_cast<int16_t>(col.width - 6), 30);
      outline(screen, chip, 1);
      rowText(screen, fui::makeRect(static_cast<int16_t>(chip.x + 3), chip.y, static_cast<int16_t>(chip.width - 6), 30),
              day.lines[i], fui::TextAlign::Left);
      y = static_cast<int16_t>(y + 34);
    }
    if (day.more > 0) {
      char more[12];
      std::snprintf(more, sizeof(more), "+%u", day.more);
      textIn(screen, fui::makeRect(col.x, y, col.width, 30), more, toybox::kSmallFont, kRowCut, fui::TextAlign::Center);
    }
    if (day.tasks > 0) {
      const int16_t barH = static_cast<int16_t>((col.height - kDayRow * 2) * day.ticked / day.tasks);
      screen.target().fill(fui::makeRect(static_cast<int16_t>(col.x + col.width / 2 - 6),
                                         static_cast<int16_t>(col.bottom() - 8 - barH), 12, barH),
                           kInk);
    }
    screen.frame().hit(col, ActionWeekDay, static_cast<int16_t>(d));
  }
}

// --- Month --------------------------------------------------------------------

namespace {
constexpr int16_t kLettersH = 34;
}

fui::Rect buildMonth(toybox::Screen& screen, const fui::Rect& body, const MonthModel& model) {
  const int16_t cellW = static_cast<int16_t>(body.width / 7);
  const int16_t gridW = static_cast<int16_t>(cellW * 7);
  const int16_t gridX = static_cast<int16_t>(body.x + (body.width - gridW) / 2);
  for (int c = 0; c < 7; ++c) {
    textIn(screen, fui::makeRect(static_cast<int16_t>(gridX + c * cellW), body.y, cellW, kLettersH),
           model.weekdayLetters[c], toybox::kSmallFont, kRowCut, fui::TextAlign::Center);
  }
  const int16_t top = static_cast<int16_t>(body.y + kLettersH);
  const int16_t cellH = static_cast<int16_t>((body.height - kLettersH) / 6);
  const fui::Rect grid = fui::makeRect(gridX, top, gridW, static_cast<int16_t>(cellH * 6));
  for (int i = 0; i < 42; ++i) {
    const MonthCell& cell = model.cells[i];
    const fui::Rect r = fui::makeRect(static_cast<int16_t>(gridX + (i % 7) * cellW),
                                      static_cast<int16_t>(top + (i / 7) * cellH), cellW, cellH);
    hairline(screen, r.x, r.y, r.width);
    if (cell.dayOfMonth == 0) continue;
    char number[12];
    std::snprintf(number, sizeof(number), "%u", cell.dayOfMonth);
    [[maybe_unused]] const fui::Color ink = cell.today ? fui::Color::White : fui::Color::Black;
    // A streak calendar: a day whose tasks were all done is a solid disc,
    // today a ring, and items as a short rule under the number.
    const int16_t cx = static_cast<int16_t>(r.x + r.width / 2);
    const int16_t cy = static_cast<int16_t>(r.y + r.height / 2 - 4);
    const int16_t radius = static_cast<int16_t>((r.width < r.height ? r.width : r.height) / 2 - 6);
    if (cell.today) {
      toybox::ring(screen, cx, cy, static_cast<int16_t>(radius + 4), 3, fui::Color::Black, fui::Color::White);
    }
    if (cell.allTicked) toybox::disc(screen, cx, cy, radius, fui::Color::Black);
    textIn(screen, fui::makeRect(r.x, static_cast<int16_t>(cy - 20), r.width, 40), number, toybox::kSmallFont, kRowCut,
           fui::TextAlign::Center, cell.allTicked ? fui::Color::White : fui::Color::Black);
    for (uint8_t k = 0; k < cell.items && k < 3; ++k) {
      screen.target().fill(fui::makeRect(static_cast<int16_t>(cx - 14 + k * 10), static_cast<int16_t>(r.bottom() - 9), 7, 4),
                           kInk);
    }
  }
  screen.frame().hit(grid, ActionGrid);
  return grid;
}

int monthCellAt(const fui::Rect& grid, const int x, const int y) {
  if (!grid.contains(static_cast<int16_t>(x), static_cast<int16_t>(y))) return -1;
  const int col = (x - grid.x) * 7 / grid.width;
  const int row = (y - grid.y) * 6 / grid.height;
  return row * 7 + col;
}

// --- The item form ------------------------------------------------------------

namespace {

constexpr int16_t kFormRow = 52;
constexpr int16_t kLabelW = 120;

void label(toybox::Screen& screen, const int16_t x, const int16_t y, const char* text) {
  textIn(screen, fui::makeRect(x, y, kLabelW, kFormRow), text, toybox::kSmallFont, kRowCut, fui::TextAlign::Left);
}

// [-]  value  [+], filling `w` from `x`.
void stepper(toybox::Screen& screen, const int16_t x, const int16_t y, const int16_t w, const char* value,
             const fui::ActionId down, const fui::ActionId up, const int16_t step = 0) {
  constexpr int16_t kStepW = 64;
  appButton(screen, "-", down, fui::makeRect(x, y, kStepW, kFormRow), toybox::rowStyles(), step);
  textIn(screen, fui::makeRect(static_cast<int16_t>(x + kStepW), y, static_cast<int16_t>(w - kStepW * 2), kFormRow),
         value, toybox::kSmallFont, kRowCut, fui::TextAlign::Center);
  appButton(screen, "+", up, fui::makeRect(static_cast<int16_t>(x + w - kStepW), y, kStepW, kFormRow),
            toybox::rowStyles(), step);
}

void kinds(toybox::Screen& screen, const fui::Rect& body, const int16_t y, const FormModel& model) {
  constexpr const char* kNames[] = {"EVENT", "REMINDER", "TASK"};
  const int16_t gap = 6;
  const int16_t w = static_cast<int16_t>((body.width - gap * 2) / 3);
  for (int k = 0; k < 3; ++k) {
    const bool on = static_cast<int>(model.kind) == k;
    const fui::Rect r = fui::makeRect(static_cast<int16_t>(body.x + k * (w + gap)), y, w, kFormRow);
    if (model.canChangeKind) {
      appButton(screen, kNames[k], ActionKind, r, on ? toybox::invertedStyles() : toybox::rowStyles(),
                static_cast<int16_t>(k));
    } else if (on) {
      appButton(screen, kNames[k], fui::NO_ACTION, r, toybox::invertedStyles());
    }
  }
}

void answers(toybox::Screen& screen, const fui::Rect& body, const FormModel& model) {
  const int16_t y = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);
  if (model.askThisOrAll) {
    const int16_t half = static_cast<int16_t>((body.width - toybox::kGutter) / 2);
    appButton(screen, "THIS ONE", ActionDelete, fui::makeRect(body.x, y, half, toybox::kPillHeight),
              toybox::rowStyles(), 1);
    appButton(screen, "ALL", ActionDelete,
              fui::makeRect(static_cast<int16_t>(body.right() - half), y, half, toybox::kPillHeight),
              toybox::invertedStyles(), 2);
    return;
  }
  const fui::StyleSet save = model.canSave ? toybox::invertedStyles() : toybox::disabledButtonStyles();
  const fui::ActionId saveAction = model.canSave ? static_cast<fui::ActionId>(ActionSave) : fui::NO_ACTION;
  if (model.canDelete) {
    const int16_t half = static_cast<int16_t>((body.width - toybox::kGutter) / 2);
    appButton(screen, "DELETE", ActionDelete, fui::makeRect(body.x, y, half, toybox::kPillHeight), toybox::rowStyles());
    appButton(screen, "SAVE", saveAction,
              fui::makeRect(static_cast<int16_t>(body.right() - half), y, half, toybox::kPillHeight), save);
  } else {
    appButton(screen, "SAVE", saveAction, fui::makeRect(body.x, y, body.width, toybox::kPillHeight), save);
  }
}

}  // namespace

void buildForm(toybox::Screen& screen, const FormModel& model) {
  constexpr const char* kTitles[] = {"EVENT", "REMINDER", "TASK"};
  chromeBand(screen, kTitles[static_cast<int>(model.kind)]);
  const fui::Rect body = screen.body();
  const int16_t gap = 6;
  int16_t y = body.y;
  kinds(screen, body, y, model);
  y = static_cast<int16_t>(y + kFormRow + toybox::kGutter);

  char fitted[calcore::kTitleMax + 4];
  const char* title =
      model.title != nullptr ? fitTo(screen, model.title, toybox::kUiFont, static_cast<int16_t>(body.width - 24), fitted,
                                     sizeof(fitted))
                             : "ADD A TITLE";
  appButton(screen, title, ActionTitle, fui::makeRect(body.x, y, body.width, kFormRow), toybox::rowStyles());
  y = static_cast<int16_t>(y + kFormRow + toybox::kGutter);
  const bool timed = model.kind != Kind::Task && !model.allDay;

  // A label down the left of every row, the controls beside it.
  const int16_t cw = static_cast<int16_t>(body.width - kLabelW);
  const int16_t cx = static_cast<int16_t>(body.x + kLabelW);
  label(screen, body.x, y, "DATE");
  stepper(screen, cx, y, cw, model.date, ActionDateDown, ActionDateUp);
  y = static_cast<int16_t>(y + kFormRow + gap);
  if (model.kind != Kind::Task) {
    label(screen, body.x, y, "TIME");
    if (timed) {
      stepper(screen, cx, y, static_cast<int16_t>(cw - 110 - gap), model.time, ActionTimeDown, ActionTimeUp, 15);
    }
    appButton(screen, "ALL DAY", ActionAllDay, fui::makeRect(static_cast<int16_t>(body.right() - 110), y, 110, kFormRow),
              model.allDay ? toybox::invertedStyles() : toybox::rowStyles());
    y = static_cast<int16_t>(y + kFormRow + gap);
    if (model.kind == Kind::Event && timed) {
      label(screen, body.x, y, "LENGTH");
      stepper(screen, cx, y, cw, model.length, ActionLengthDown, ActionLengthUp);
      y = static_cast<int16_t>(y + kFormRow + gap);
    }
    label(screen, body.x, y, "REPEAT");
    appButton(screen, model.repeat, ActionRepeat, fui::makeRect(cx, y, cw, kFormRow), toybox::rowStyles());
    y = static_cast<int16_t>(y + kFormRow + gap);
    label(screen, body.x, y, "ALERT");
    const int16_t beepW = 120;
    appButton(screen, model.lead, ActionLead, fui::makeRect(cx, y, static_cast<int16_t>(cw - beepW - gap), kFormRow),
              toybox::rowStyles());
    appButton(screen, model.beep ? "BEEP" : "SILENT", ActionBeep,
              fui::makeRect(static_cast<int16_t>(body.right() - beepW), y, beepW, kFormRow),
              model.beep ? toybox::invertedStyles() : toybox::rowStyles());
  }
  answers(screen, body, model);
}

// --- Daily tasks --------------------------------------------------------------

namespace {
constexpr const char* kDayLetters[] = {"S", "M", "T", "W", "T", "F", "S"};
}

uint8_t buildDailyList(toybox::Screen& screen, const DailyListModel& model) {
  chromeBand(screen, "DAILY TASKS");
  const fui::Rect body = screen.body();
  const int16_t addY = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);
  if (model.canAdd) {
    appButton(screen, "ADD DAILY TASK", ActionAdd, fui::makeRect(body.x, addY, body.width, toybox::kPillHeight),
              toybox::invertedStyles());
  }
  if (model.count == 0) {
    textIn(screen, fui::makeRect(body.x, static_cast<int16_t>(body.y + toybox::kGutter * 3), body.width, 40),
           "EACH PAYS $50 A DAY", toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Center);
    return 0;
  }
  constexpr int16_t kRow = 52;
  const int16_t moreTop = static_cast<int16_t>(addY - toybox::kGutter - kRow);
  int16_t y = body.y;
  uint8_t shown = 0;
  for (uint8_t i = model.first; i < model.count && shown < 15; ++i) {
    const bool last = i + 1 == model.count;
    if (y + kRow > (last ? static_cast<int16_t>(addY - toybox::kGutter) : moreTop)) break;
    const DailyRow& row = model.rows[i];
    const fui::Rect r = fui::makeRect(body.x, y, body.width, static_cast<int16_t>(kRow - 4));
    appButton(screen, nullptr, ActionRow, r, toybox::rowStyles(), static_cast<int16_t>(i));
    const fui::Rect inner = fui::makeRect(static_cast<int16_t>(r.x + 12), r.y, static_cast<int16_t>(r.width - 24), r.height);
    // The title, then the week as seven boxes, the days it is due filled.
    constexpr int16_t kCell = 22;
    const int16_t weekW = kCell * 7 + 2 * 6;
    rowText(screen, fui::makeRect(inner.x, inner.y, static_cast<int16_t>(inner.width - weekW - 8), inner.height), row.title,
            fui::TextAlign::Left);
    for (int d = 0; d < 7; ++d) {
      const fui::Rect cell = centredBox(inner, static_cast<int16_t>(inner.right() - weekW + d * (kCell + 2)), kCell);
      const bool due = (row.days >> d) & 1;
      if (due) screen.target().fill(cell, kInk);
      else outline(screen, cell, 1);
      textIn(screen, cell, kDayLetters[d], toybox::kSmallFont, kRowCut, fui::TextAlign::Center,
             due ? fui::Color::White : fui::Color::Black);
    }
    y = static_cast<int16_t>(y + kRow);
    ++shown;
  }
  if (model.first + shown < model.count) {
    appButton(screen, "MORE", ActionMore, fui::makeRect(body.x, moreTop, body.width, static_cast<int16_t>(kRow - 4)),
              toybox::rowStyles());
  }
  return shown;
}

void buildDailyEdit(toybox::Screen& screen, const DailyEditModel& model) {
  chromeBand(screen, "DAILY TASK");
  const fui::Rect body = screen.body();
  int16_t y = body.y;
  char fitted[calcore::kTitleMax + 4];
  const char* title =
      model.title != nullptr ? fitTo(screen, model.title, toybox::kUiFont, static_cast<int16_t>(body.width - 24), fitted,
                                     sizeof(fitted))
                             : "ADD A TITLE";
  appButton(screen, title, ActionTitle, fui::makeRect(body.x, y, body.width, kFormRow), toybox::rowStyles());
  y = static_cast<int16_t>(y + kFormRow + toybox::kGutter * 2);
  const int16_t gap = 6;
  const int16_t dayW = static_cast<int16_t>((body.width - gap * 6) / 7);
  for (int i = 0; i < 7; ++i) {
    const int d = model.weekStartsMonday ? (i + 1) % 7 : i;
    const bool on = (model.days >> d) & 1;
    appButton(screen, kDayLetters[d], ActionDay, fui::makeRect(static_cast<int16_t>(body.x + i * (dayW + gap)), y, dayW, kFormRow),
              on ? toybox::invertedStyles() : toybox::rowStyles(), static_cast<int16_t>(d));
  }
  y = static_cast<int16_t>(y + kFormRow);
  textIn(screen, fui::makeRect(body.x, y, body.width, 40), "DUE ON THE FILLED DAYS", toybox::kSmallFont, kRowCut,
         fui::TextAlign::Center);
  FormModel answer;
  answer.canSave = model.canSave;
  answer.canDelete = model.canDelete;
  answers(screen, body, answer);
}

// --- Settings -----------------------------------------------------------------

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  chromeBand(screen, "CALENDAR");
  const fui::Rect body = screen.body();
  int16_t y = body.y;
  char daily[24];
  std::snprintf(daily, sizeof(daily), "%u", model.dailyCount);
  struct Setting {
    const char* name;
    const char* value;
    fui::ActionId action;
  };
  const Setting rows[] = {{"DAILY TASKS", daily, ActionDailyTasks},
                          {"WEEK STARTS", model.weekStartsMonday ? "MONDAY" : "SUNDAY", ActionWeekStart},
                          {"ALERT", model.defaultLead, ActionDefaultLead},
                          {"BEEP", model.defaultBeep ? "ON" : "OFF", ActionDefaultBeep},
                          {"AGENDA ASLEEP", model.agenda ? "ON" : "OFF", ActionAgenda}};
  for (const Setting& s : rows) {
    appButton(screen, nullptr, s.action, fui::makeRect(body.x, y, body.width, kFormRow), toybox::rowStyles());
    const fui::Rect inner =
        fui::makeRect(static_cast<int16_t>(body.x + 14), y, static_cast<int16_t>(body.width - 28), kFormRow);
    textIn(screen, inner, s.name, toybox::kSmallFont, kRowCut, fui::TextAlign::Left);
    textIn(screen, inner, s.value, toybox::kSmallFont, kRowCut, fui::TextAlign::Right);
    y = static_cast<int16_t>(y + kFormRow + 6);
  }
}

// --- The Agenda ---------------------------------------------------------------

void buildAgenda(toybox::Screen& screen, const AgendaModel& model) {
  const fui::Rect safe = screen.frame().safeRect();
  const fui::Rect page = fui::makeRect(static_cast<int16_t>(safe.x + toybox::kMargin),
                                       static_cast<int16_t>(safe.y + toybox::kMargin),
                                       static_cast<int16_t>(safe.width - toybox::kMargin * 2),
                                       static_cast<int16_t>(safe.height - toybox::kMargin * 2));
  int16_t y = page.y;
  // A band across the top, then the day's schedule and its tasks side by
  // side.
  const int16_t bandH = static_cast<int16_t>(toybox::kMargin + toybox::kDisplayCut.lineHeight + kRowCut.lineHeight + 8);
  const fui::Rect band = fui::makeRect(safe.x, safe.y, safe.width, bandH);
  screen.target().fill(band, kInk);
  const int16_t nameY = static_cast<int16_t>(band.y + toybox::kMargin / 2);
  textIn(screen, fui::makeRect(page.x, nameY, page.width, toybox::kDisplayCut.lineHeight), model.weekday,
         toybox::kDisplayFont, toybox::kDisplayCut, fui::TextAlign::Left, fui::Color::White);
  textIn(screen,
         fui::makeRect(page.x, static_cast<int16_t>(nameY + toybox::kDisplayCut.lineHeight), page.width,
                       kRowCut.lineHeight),
         model.date, toybox::kSmallFont, kRowCut, fui::TextAlign::Left, fui::Color::White);
  y = static_cast<int16_t>(band.bottom() + toybox::kGutter);
  const int16_t colW = static_cast<int16_t>((page.width - toybox::kGutter) / 2);
  const int16_t floor = static_cast<int16_t>(model.earned != nullptr ? page.bottom() - kDayRow : page.bottom());
  int16_t ly = y;
  int16_t ry = y;
  for (uint8_t i = 0; i < model.count; ++i) {
    const Row& row = model.rows[i];
    if (row.kind == RowKind::Section) continue;
    const bool right = isTask(row.kind);
    int16_t& cy = right ? ry : ly;
    if (cy + kDayRow > floor) continue;
    const int16_t cx = right ? static_cast<int16_t>(page.x + colW + toybox::kGutter) : page.x;
    Row compact = row;
    if (!right && row.time != nullptr) {
      drawRow(screen, fui::makeRect(cx, cy, colW, 26), Row{RowKind::Section, nullptr, row.time}, i, false);
      cy = static_cast<int16_t>(cy + 26);
      compact.time = nullptr;
      compact.kind = RowKind::Missed;
    }
    drawRow(screen, fui::makeRect(cx, cy, colW, 34), compact, i, false);
    cy = static_cast<int16_t>(cy + (right ? kDayRow : 40));
  }
  screen.target().fill(fui::makeRect(static_cast<int16_t>(page.x + colW + toybox::kGutter / 2), y, 2,
                                     static_cast<int16_t>(floor - y)),
                       kInk);
  if (model.earned != nullptr) {
    const fui::Rect foot = fui::makeRect(page.x, static_cast<int16_t>(page.bottom() - kDayRow), page.width, kDayRow);
    hairline(screen, foot.x, foot.y, foot.width);
    rowText(screen, foot, model.earned, fui::TextAlign::Right);
  }
}

}  // namespace calui
