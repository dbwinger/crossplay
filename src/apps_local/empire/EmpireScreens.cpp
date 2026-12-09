#include "EmpireScreens.h"

#include <FreeInkUIIcon.h>
#include <Icon.h>

#include <cstdio>


namespace empireui {
namespace {

constexpr int16_t kArrow = 44;
constexpr int16_t kCityButtonW = 120;

fui::TextStyle styleOf(const fui::FontId font, const fui::TextAlign align, const fui::Color color = fui::Color::Black) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  style.color = color;
  return style;
}

void chrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

void appButton(toybox::Screen& screen, const char* label, const fui::ActionId action, const fui::Rect& rect,
               const fui::StyleSet& styles) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.styles = styles;
  button.text = toybox::buttonText(screen.theme());
  screen.button(button, rect);
}

void textIn(toybox::Screen& screen, const fui::Rect& box, const char* text, const fui::FontId font,
            const toybox::CutMetrics& cut, const fui::TextAlign align, const fui::Color color = fui::Color::Black) {
  if (text == nullptr) return;
  screen.target().text(toybox::inkCentred(box, cut), text, styleOf(font, align, color));
}


void frameRect(toybox::Screen& screen, const fui::Rect& r) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  screen.target().fill(fui::makeRect(r.x, r.y, r.width, 2), ink);
  screen.target().fill(fui::makeRect(r.x, static_cast<int16_t>(r.bottom() - 2), r.width, 2), ink);
  screen.target().fill(fui::makeRect(r.x, r.y, 2, r.height), ink);
  screen.target().fill(fui::makeRect(static_cast<int16_t>(r.right() - 2), r.y, 2, r.height), ink);
}

}  // namespace

void buildPanArrows(toybox::Screen& screen, const fui::Rect& map) {
  const int16_t midX = static_cast<int16_t>(map.x + (map.width - kArrow) / 2);
  const int16_t midY = static_cast<int16_t>(map.y + (map.height - kArrow) / 2);
  const fui::StyleSet styles = toybox::rowStyles();
  appButton(screen, "<", kPanLeft, fui::makeRect(map.x, midY, kArrow, kArrow), styles);
  appButton(screen, ">", kPanRight, fui::makeRect(static_cast<int16_t>(map.right() - kArrow), midY, kArrow, kArrow),
            styles);
  appButton(screen, "^", kPanUp, fui::makeRect(midX, map.y, kArrow, kArrow), styles);
  appButton(screen, "v", kPanDown, fui::makeRect(midX, static_cast<int16_t>(map.bottom() - kArrow), kArrow, kArrow),
            styles);
}

namespace {

}  // namespace

// --- City ------------------------------------------------------------------------

fui::Rect buildCity(toybox::Screen& screen, const CityModel& m) {
  // A band; the map on the left; the numbers and the buttons stacked on the right.
  chrome(screen, m.title, m.money);
  const fui::Rect body = screen.body();
  constexpr int16_t kSide = 190;
  const int16_t sideX = static_cast<int16_t>(body.right() - kSide);
  int16_t y = body.y;
  const char* numbers[3] = {m.population, m.level, m.next};
  const char* asking[3] = {"TAP A PLOT", "FOR THE", m.placing};
  for (const char* line : m.placing ? asking : numbers) {
    textIn(screen, fui::makeRect(sideX, y, kSide, toybox::kButtonCut.lineHeight), line, toybox::kSmallFont,
           toybox::kButtonCut, fui::TextAlign::Left);
    y = static_cast<int16_t>(y + toybox::kButtonCut.lineHeight);
  }
  const int count = m.placing ? 1 : 3;
  int16_t by = static_cast<int16_t>(body.bottom() - count * toybox::kPillHeight - (count - 1) * toybox::kGutter / 2);
  const char* labels[3] = {"BUILD", "STATS", "STUDY"};
  const fui::ActionId actions[3] = {kBuild, kStats, kStudy};
  for (int i = 0; i < count; ++i) {
    appButton(screen, m.placing ? "CANCEL" : labels[i], m.placing ? static_cast<fui::ActionId>(kCancel) : actions[i],
              fui::makeRect(sideX, by, kSide, toybox::kPillHeight),
              i == 0 ? toybox::invertedStyles() : toybox::rowStyles());
    by = static_cast<int16_t>(by + toybox::kPillHeight + toybox::kGutter / 2);
  }
  const fui::Rect map =
      fui::makeRect(body.x, body.y, static_cast<int16_t>(sideX - toybox::kGutter - body.x), body.height);
  return map;
}

// --- Build list --------------------------------------------------------------------

void buildBuildList(toybox::Screen& screen, const BuildListModel& m) {
  chrome(screen, "BUILD", m.money);
  const fui::Rect body = screen.body();
  const int16_t listBottom = static_cast<int16_t>(body.bottom() - toybox::kPillHeight - toybox::kGutter / 2);
  appButton(screen, "CANCEL", kCancel,
            fui::makeRect(static_cast<int16_t>(body.right() - kCityButtonW), static_cast<int16_t>(listBottom + 6),
                          kCityButtonW, toybox::kPillHeight),
            toybox::rowStyles());
  if (m.page != nullptr) {
    textIn(screen,
           fui::makeRect(body.x, static_cast<int16_t>(listBottom + 6), kCityButtonW, toybox::kPillHeight), m.page,
           toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
    appButton(screen, "MORE", kMore,
              fui::makeRect(static_cast<int16_t>(body.right() - kCityButtonW * 2 - toybox::kGutter),
                            static_cast<int16_t>(listBottom + 6), kCityButtonW, toybox::kPillHeight),
              toybox::invertedStyles());
  }
  const int count = m.count < kRowsPerPage ? m.count : kRowsPerPage;
  constexpr int kCols = 2;
  constexpr int rows = kRowsPerPage / kCols;  // a short page keeps full-size rows
  const int16_t gap = 6;
  const int16_t cardW = static_cast<int16_t>((body.width - gap) / kCols);
  const int16_t cardH = static_cast<int16_t>((listBottom - body.y - gap * (rows - 1)) / (rows > 0 ? rows : 1));
  for (int i = 0; i < count; ++i) {
    const BuildRow& row = m.rows[i];
    const int col = i % kCols;
    const int line = i / kCols;
    const fui::Rect card = fui::makeRect(static_cast<int16_t>(body.x + col * (cardW + gap)),
                                         static_cast<int16_t>(body.y + line * (cardH + gap)), cardW, cardH);
    appButton(screen, "", row.enabled ? static_cast<fui::ActionId>(kRowBase + i) : fui::NO_ACTION, card,
              toybox::rowStyles());
    if (!row.enabled) {
      // Blocked rows are drawn with a doubled frame rather than dithered, so
      // the reason stays readable on the panel.
      frameRect(screen, fui::makeRect(static_cast<int16_t>(card.x + 3), static_cast<int16_t>(card.y + 3),
                                      static_cast<int16_t>(card.width - 6), static_cast<int16_t>(card.height - 6)));
    }
    int16_t textX = static_cast<int16_t>(card.x + toybox::kGutter);
    if (row.picture != nullptr) {
      const fui::Rect pic = fui::makeRect(static_cast<int16_t>(card.x + 4), card.y, card.height, card.height);
      screen.target().bitmap(pic, fui::bitmapFromIcon(*row.picture), fui::BitmapMode::Contain,
                             fui::Paint::solid(fui::Color::Black));
      textX = static_cast<int16_t>(pic.right() + 4);
    }
    const int16_t textW = static_cast<int16_t>(card.right() - toybox::kGutter - textX);
    const int16_t half = static_cast<int16_t>(card.height / 2);
    textIn(screen, fui::makeRect(textX, card.y, textW, half), row.name, toybox::kSmallFont, toybox::kButtonCut,
           fui::TextAlign::Left);
    textIn(screen, fui::makeRect(textX, card.y, textW, half), row.price, toybox::kSmallFont, toybox::kButtonCut,
           fui::TextAlign::Right);
    textIn(screen, fui::makeRect(textX, static_cast<int16_t>(card.y + half), textW, half), row.note,
           toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
  }
}

// --- Stats -------------------------------------------------------------------------

void buildStats(toybox::Screen& screen, const StatsModel& m) {
  chrome(screen, "STATS");
  const fui::Rect body = screen.body();
  const int16_t colW = static_cast<int16_t>((body.width - toybox::kGutter * 2) / 2);
  const int16_t lineH = toybox::kButtonCut.lineHeight;
  int16_t y = body.y;
  for (int i = 0; i < m.rowCount && i < 10; ++i) {
    const fui::Rect line = fui::makeRect(body.x, y, colW, lineH);
    textIn(screen, line, m.rows[i].label, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
    textIn(screen, line, m.rows[i].value, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Right);
    y = static_cast<int16_t>(y + lineH);
  }
  const int16_t bx = static_cast<int16_t>(body.x + colW + toybox::kGutter * 2);
  int16_t by = body.y;
  for (int i = 0; i < m.badgeCount && i < 4; ++i) {
    const fui::Rect badge = fui::makeRect(bx, by, colW, toybox::kPillHeight);
    if (m.badges[i].lit) {
      screen.target().fill(badge, fui::Paint::solid(fui::Color::Black));
      textIn(screen, badge, m.badges[i].name, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Center,
             fui::Color::White);
    } else {
      frameRect(screen, badge);
      textIn(screen, badge, m.badges[i].name, toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Center);
    }
    by = static_cast<int16_t>(by + toybox::kPillHeight + toybox::kGutter / 2);
  }
  const int16_t buttonsY = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);
  constexpr int16_t kCollectionW = 200;
  appButton(screen, "COLLECTION", kCollection,
            fui::makeRect(static_cast<int16_t>(body.right() - kCityButtonW - toybox::kGutter - kCollectionW), buttonsY,
                          kCollectionW, toybox::kPillHeight),
            toybox::rowStyles());
  appButton(screen, "DONE", kCancel,
            fui::makeRect(static_cast<int16_t>(body.right() - kCityButtonW), buttonsY, kCityButtonW,
                          toybox::kPillHeight),
            toybox::invertedStyles());
}

// --- Collection --------------------------------------------------------------------

void buildCollection(toybox::Screen& screen, const CollectionModel& m) {
  chrome(screen, "COLLECTION");
  const fui::Rect body = screen.body();
  const int16_t colW = static_cast<int16_t>((body.width - toybox::kGutter * 2) / 2);
  const int16_t lineH = toybox::kButtonCut.lineHeight;
  const auto column = [&](const int16_t x, const char* title, const CollectionModel::Kind (&kinds)[8]) {
    int found = 0;
    for (const auto& k : kinds) found += k.found ? 1 : 0;
    char head[32];
    snprintf(head, sizeof(head), "%s %d/8", title, found);
    textIn(screen, fui::makeRect(x, body.y, colW, lineH), head, toybox::kSmallFont, toybox::kButtonCut,
           fui::TextAlign::Left);
    int16_t y = static_cast<int16_t>(body.y + lineH + 4);
    for (const auto& k : kinds) {
      textIn(screen, fui::makeRect(static_cast<int16_t>(x + toybox::kGutter), y, colW, lineH),
             k.found ? k.name : "- - -", toybox::kSmallFont, toybox::kButtonCut, fui::TextAlign::Left);
      y = static_cast<int16_t>(y + lineH);
    }
  };
  column(body.x, "SHOPS", m.shops);
  column(static_cast<int16_t>(body.x + colW + toybox::kGutter * 2), "RESTAURANTS", m.restaurants);
  appButton(screen, "DONE", kStats,
            fui::makeRect(static_cast<int16_t>(body.right() - kCityButtonW),
                          static_cast<int16_t>(body.bottom() - toybox::kPillHeight), kCityButtonW, toybox::kPillHeight),
            toybox::invertedStyles());
}

// --- A building, tapped ------------------------------------------------------------

void buildSheet(toybox::Screen& screen, const SheetModel& m) {
  chrome(screen, m.name);
  const fui::Rect body = screen.body();
  textIn(screen, fui::makeRect(body.x, body.y, body.width, toybox::kUiCut.lineHeight), m.status, toybox::kUiFont,
         toybox::kUiCut, fui::TextAlign::Center);
  const int16_t y = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);
  if (m.picture != nullptr) {
    const int16_t top = static_cast<int16_t>(body.y + toybox::kUiCut.lineHeight + toybox::kGutter);
    screen.target().bitmap(fui::makeRect(body.x, top, body.width, static_cast<int16_t>(y - toybox::kGutter - top)),
                           fui::bitmapFromIcon(*m.picture), fui::BitmapMode::Center,
                           fui::Paint::solid(fui::Color::Black));
  }
  constexpr int16_t kWide = 220;
  int16_t x = body.x;
  if (m.canRepair) {
    appButton(screen, m.repairLabel, kRepair, fui::makeRect(x, y, kWide, toybox::kPillHeight),
              toybox::invertedStyles());
    x = static_cast<int16_t>(x + kWide + toybox::kGutter);
  }
  if (m.canMove) {
    appButton(screen, "MOVE", kMove, fui::makeRect(x, y, kCityButtonW, toybox::kPillHeight),
              m.canRepair ? toybox::rowStyles() : toybox::invertedStyles());
  }
  appButton(screen, "CLOSE", kCancel,
            fui::makeRect(static_cast<int16_t>(body.right() - kCityButtonW), y, kCityButtonW, toybox::kPillHeight),
            toybox::rowStyles());
}

// --- Notices -----------------------------------------------------------------------

void buildNotice(toybox::Screen& screen, const NoticeModel& m) {
  chrome(screen, "CAMP TO EMPIRE");
  const fui::Rect body = screen.body();
  int16_t y = static_cast<int16_t>(body.y + toybox::kGutter * 2);
  textIn(screen, fui::makeRect(body.x, y, body.width, toybox::kDisplayCut.lineHeight), m.headline,
         toybox::kDisplayFont, toybox::kDisplayCut, fui::TextAlign::Center);
  y = static_cast<int16_t>(y + toybox::kDisplayCut.lineHeight + toybox::kGutter);
  textIn(screen, fui::makeRect(body.x, y, body.width, toybox::kUiCut.lineHeight), m.body, toybox::kUiFont,
         toybox::kUiCut, fui::TextAlign::Center);
  appButton(screen, "OK", kOk,
            fui::makeRect(static_cast<int16_t>(body.x + (body.width - kCityButtonW) / 2),
                          static_cast<int16_t>(body.bottom() - toybox::kPillHeight), kCityButtonW, toybox::kPillHeight),
            toybox::invertedStyles());
}

}  // namespace empireui
