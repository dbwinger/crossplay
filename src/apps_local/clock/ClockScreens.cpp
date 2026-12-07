#include "ClockScreens.h"

#include <cstdio>
#include <cstring>

namespace clockui {
namespace {

// The two answers are the biggest targets on the screen: a ring is answered
// half awake, often from arm's length.
constexpr int16_t kAnswerHeight = 110;

fui::TextStyle styleOf(const fui::FontId font, const fui::TextAlign align) {
  fui::TextStyle style;
  style.font = font;
  style.align = align;
  style.color = fui::Color::Black;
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
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

// An app button, labelled in the small slot (the UI cut under appFaces()).
void appButton(toybox::Screen& screen, const char* label, const fui::ActionId action, const fui::Rect& rect,
               const fui::StyleSet& styles) {
  fui::ButtonProps button;
  button.label = label;
  button.action = action;
  button.styles = styles;
  button.text = toybox::buttonText(screen.theme());
  screen.button(button, rect);
}

// A control that is there but cannot be used now: drawn dithered, not routed.
void spentButton(toybox::Screen& screen, const char* label, const fui::Rect& rect) {
  appButton(screen, label, fui::NO_ACTION, rect, toybox::disabledButtonStyles());
}

void textIn(toybox::Screen& screen, const fui::Rect& box, const char* text, const fui::FontId font,
            const toybox::CutMetrics& cut, const fui::TextAlign align) {
  screen.target().text(toybox::inkCentred(box, cut), text, styleOf(font, align));
}

int16_t widthOf(toybox::Screen& screen, const char* text, const fui::FontId font) {
  return screen.target().measureText(font, text, styleOf(font, fui::TextAlign::Left)).width;
}

// `text`, or as much of it as fits `width`: trailing " / City" parts go first
// (a zone keeps its first city), then characters, behind "...". The renderer
// would cut it too, with an ellipsis Jersey does not carry.
const char* fitTo(toybox::Screen& screen, const char* text, const fui::FontId font, const int16_t width, char* buf,
                  const size_t size) {
  if (text == nullptr || widthOf(screen, text, font) <= width) return text;
  std::snprintf(buf, size, "%s", text);
  for (char* cut = std::strstr(buf, " / "); cut != nullptr; cut = std::strstr(buf, " / ")) {
    char* last = cut;
    for (char* next = std::strstr(last + 3, " / "); next != nullptr; next = std::strstr(next + 3, " / ")) last = next;
    *last = '\0';
    if (widthOf(screen, buf, font) <= width) return buf;
  }
  for (size_t n = std::strlen(buf); n > 0; --n) {
    if (n + 3 >= size) continue;
    std::memcpy(buf + n, "...", 4);
    if (widthOf(screen, buf, font) <= width) return buf;
  }
  return "";
}

void hairline(toybox::Screen& screen, const int16_t x, const int16_t y, const int16_t width) {
  screen.target().fill(fui::makeRect(x, y, width, toybox::kHairline), fui::Paint::solid(fui::Color::Black));
}

}  // namespace

// --- Chrome ---------------------------------------------------------------

fui::Rect buildChrome(toybox::Screen& screen, const Section section) {
  chrome(screen, "CLOCK");
  const fui::Rect body = screen.body();
  constexpr const char* kTabs[kSectionCount] = {"CLOCK", "ALARM", "TIMER", "WATCH"};
  constexpr int16_t kTabHeight = 52;
  // Edge to edge, not inside the margins: at the UI cut a five-letter label
  // needs ~110 of a quarter panel's 120 pixels ("ALARMS" needs 125, hence ALARM).
  const int16_t panelW = static_cast<int16_t>(body.x + body.right());
  const int16_t w = static_cast<int16_t>(panelW / kSectionCount);
  for (int i = 0; i < kSectionCount; ++i) {
    const fui::Rect tab = fui::makeRect(static_cast<int16_t>(i * w), body.y, w, kTabHeight);
    const bool open = static_cast<int>(section) == i;
    appButton(screen, kTabs[i], static_cast<fui::ActionId>(ActionSection0 + i), tab,
              open ? toybox::invertedStyles() : toybox::rowStyles());
  }
  const int16_t top = static_cast<int16_t>(body.y + kTabHeight + toybox::kGutter * 2);
  return fui::makeRect(body.x, top, body.width, static_cast<int16_t>(body.bottom() - top));
}

// --- Clock -----------------------------------------------------------------

void buildClock(toybox::Screen& screen, const fui::Rect& body, const ClockModel& model) {
  const int16_t half = static_cast<int16_t>((body.width - toybox::kGutter) / 2);
  const int16_t buttonsY = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);

  if (!model.clockSet) {
    const fui::Rect say = fui::makeRect(body.x, static_cast<int16_t>(body.y + toybox::kGutter * 4), body.width,
                                        toybox::kUiCut.lineHeight);
    textIn(screen, say, "TIME NOT SET", toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Center);
    appButton(screen, "SET TIME", ActionSetTime,
              fui::makeRect(body.x, static_cast<int16_t>(say.bottom() + toybox::kGutter * 2), body.width,
                            toybox::kPillHeight),
              toybox::invertedStyles());
    return;
  }

  int16_t y = body.y;
  if (model.missed != nullptr) {
    constexpr int16_t kOkW = 80;
    const fui::Rect words =
        fui::makeRect(body.x, y, static_cast<int16_t>(body.width - kOkW - toybox::kGutter), toybox::kPillHeight);
    char fitted[64];
    textIn(screen, words, fitTo(screen, model.missed, toybox::kSmallFont, words.width, fitted, sizeof(fitted)),
           toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Left);
    appButton(screen, "OK", ActionClearMissed,
              fui::makeRect(static_cast<int16_t>(body.right() - kOkW), y, kOkW, toybox::kPillHeight),
              toybox::invertedStyles());
    y = static_cast<int16_t>(y + toybox::kPillHeight + toybox::kGutter);
  }
  const fui::Rect timeBox = fui::makeRect(body.x, y, body.width, toybox::kLargeCut.lineHeight);
  textIn(screen, timeBox, model.time, toybox::kBodyFont, toybox::kLargeCut, fui::TextAlign::Center);
  y = static_cast<int16_t>(timeBox.bottom());
  if (model.date != nullptr) {
    const fui::Rect dateBox = fui::makeRect(body.x, y, body.width, toybox::kUiCut.lineHeight);
    textIn(screen, dateBox, model.date, toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Center);
    y = static_cast<int16_t>(dateBox.bottom());
  }

  if (model.zoneCount > 0) {
    y = static_cast<int16_t>(y + toybox::kGutter);
    hairline(screen, body.x, y, body.width);
    y = static_cast<int16_t>(y + toybox::kGutter);
    constexpr int16_t kZoneRow = 54;
    for (uint8_t i = 0; i < model.zoneCount && i < clockcore::kMaxZones; ++i) {
      const fui::Rect row = fui::makeRect(body.x, y, body.width, kZoneRow);
      textIn(screen, row, model.zones[i].city, toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Left);
      textIn(screen, row, model.zones[i].time, toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Right);
      y = static_cast<int16_t>(y + kZoneRow);
    }
  }

  if (model.canAddZone) {
    appButton(screen, "ADD ZONE", ActionAddZone, fui::makeRect(body.x, buttonsY, half, toybox::kPillHeight),
              toybox::rowStyles());
    appButton(screen, "SET TIME", ActionSetTime,
              fui::makeRect(static_cast<int16_t>(body.right() - half), buttonsY, half, toybox::kPillHeight),
              toybox::rowStyles());
  } else {
    appButton(screen, "SET TIME", ActionSetTime, fui::makeRect(body.x, buttonsY, body.width, toybox::kPillHeight),
              toybox::rowStyles());
  }
}

// --- Timer -----------------------------------------------------------------

void buildTimer(toybox::Screen& screen, const fui::Rect& body, const TimerModel& model) {
  int16_t y = body.y;
  const fui::Rect setBox = fui::makeRect(body.x, y, body.width, toybox::kLargeCut.lineHeight);
  textIn(screen, setBox, model.setText, toybox::kBodyFont, toybox::kLargeCut, fui::TextAlign::Center);
  y = static_cast<int16_t>(setBox.bottom() + toybox::kGutter);

  constexpr const char* kSteps[] = {"+1", "+5", "+10", "RESET"};
  constexpr fui::ActionId kStepActions[] = {ActionPlus1, ActionPlus5, ActionPlus10, ActionReset};
  const int16_t gap = 6;
  const int16_t stepW = static_cast<int16_t>((body.width - gap * 3) / 4);
  for (int i = 0; i < 4; ++i) {
    appButton(screen, kSteps[i], kStepActions[i],
              fui::makeRect(static_cast<int16_t>(body.x + i * (stepW + gap)), y, stepW, toybox::kPillHeight),
              toybox::rowStyles());
  }
  y = static_cast<int16_t>(y + toybox::kPillHeight + toybox::kGutter);

  constexpr int16_t kStartHeight = 64;
  const fui::Rect start = fui::makeRect(body.x, y, body.width, kStartHeight);
  if (model.canStart) {
    appButton(screen, "START", ActionStart, start, toybox::invertedStyles());
  } else {
    spentButton(screen, "START", start);
  }
  y = static_cast<int16_t>(start.bottom() + toybox::kGutter * 2);

  constexpr int16_t kRunRow = 52;
  constexpr int16_t kCancelW = 140;
  constexpr int16_t kCancelH = 44;
  for (uint8_t i = 0; i < model.runningCount && i < clockcore::kMaxTimers; ++i) {
    const fui::Rect row = fui::makeRect(body.x, y, body.width, kRunRow);
    const fui::Rect words =
        fui::makeRect(row.x, row.y, static_cast<int16_t>(row.width - kCancelW - toybox::kGutter), row.height);
    textIn(screen, words, model.running[i].label, toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Left);
    textIn(screen, words, model.running[i].remaining, toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Right);
    appButton(screen, "CANCEL", static_cast<fui::ActionId>(ActionCancelTimer0 + i),
              fui::makeRect(static_cast<int16_t>(row.right() - kCancelW),
                            static_cast<int16_t>(row.y + (kRunRow - kCancelH) / 2), kCancelW, kCancelH),
              toybox::rowStyles());
    y = static_cast<int16_t>(y + kRunRow);
  }
}

void buildRing(toybox::Screen& screen, const RingModel& model) {
  chrome(screen, "RINGING");
  const fui::Rect body = screen.body();

  int16_t y = body.y;
  if (model.nowText != nullptr) {
    const int16_t h = toybox::kDisplayCut.lineHeight;
    screen.target().text(toybox::inkCentred(fui::makeRect(body.x, y, body.width, h), toybox::kDisplayCut),
                         model.nowText, styleOf(toybox::kDisplayFont, fui::TextAlign::Center));
    y = static_cast<int16_t>(y + h + toybox::kGutter * 2);
  }

  const fui::TextStyle line = styleOf(toybox::kUiFont, fui::TextAlign::Center);
  for (uint8_t i = 0; i < model.count && i < kMaxRingLines; ++i) {
    if (model.lines[i] == nullptr) continue;
    const fui::Rect row = fui::makeRect(body.x, y, body.width, toybox::kRowHeight);
    screen.target().text(toybox::inkCentred(row, toybox::kUiCut), model.lines[i], line);
    y = static_cast<int16_t>(y + toybox::kRowHeight);
  }

  const int16_t gap = toybox::kGutter;
  const int16_t half = static_cast<int16_t>((body.width - gap) / 2);
  const int16_t answersY = static_cast<int16_t>(body.bottom() - kAnswerHeight);

  fui::ButtonProps snooze;
  snooze.label = "SNOOZE";
  snooze.action = ActionSnooze;
  snooze.styles = toybox::rowStyles();
  screen.button(snooze, fui::makeRect(body.x, answersY, half, kAnswerHeight));

  fui::ButtonProps dismiss;
  dismiss.label = "DISMISS";
  dismiss.action = ActionDismiss;
  dismiss.styles = toybox::invertedStyles();
  screen.button(dismiss, fui::makeRect(static_cast<int16_t>(body.right() - half), answersY, half, kAnswerHeight));
}

// --- Alarms ----------------------------------------------------------------

void buildAlarms(toybox::Screen& screen, const fui::Rect& body, const AlarmsModel& model) {
  const int16_t addY = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);
  if (model.count == 0) {
    const fui::Rect say = fui::makeRect(body.x, static_cast<int16_t>(body.y + toybox::kGutter * 4), body.width,
                                        toybox::kUiCut.lineHeight);
    textIn(screen, say, "NO ALARMS", toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Center);
    appButton(screen, "ADD ALARM", ActionAddAlarm,
              fui::makeRect(body.x, static_cast<int16_t>(say.bottom() + toybox::kGutter * 2), body.width,
                            toybox::kPillHeight),
              toybox::invertedStyles());
    return;
  }

  constexpr int16_t kRow = 52;
  constexpr int16_t kRowGap = 4;
  constexpr int16_t kToggleW = 80;
  const int16_t editW = static_cast<int16_t>(body.width - kToggleW - toybox::kGutter);
  int16_t y = body.y;
  for (uint8_t i = 0; i < model.count && i < clockcore::kMaxAlarms; ++i) {
    const fui::Rect edit = fui::makeRect(body.x, y, editW, kRow);
    appButton(screen, nullptr, static_cast<fui::ActionId>(ActionAlarmEdit0 + i), edit, toybox::rowStyles());
    const fui::Rect words = fui::makeRect(static_cast<int16_t>(edit.x + toybox::kGutter), edit.y,
                                          static_cast<int16_t>(edit.width - toybox::kGutter * 2), edit.height);
    char fitted[40];
    textIn(screen, words, fitTo(screen, model.rows[i].text, toybox::kSmallFont, words.width, fitted, sizeof(fitted)),
           toybox::kSmallFont, toybox::kUiCut, fui::TextAlign::Left);
    const bool on = model.rows[i].enabled;
    appButton(screen, on ? "ON" : "OFF", static_cast<fui::ActionId>(ActionAlarmToggle0 + i),
              fui::makeRect(static_cast<int16_t>(body.right() - kToggleW), y, kToggleW, kRow),
              on ? toybox::invertedStyles() : toybox::rowStyles());
    y = static_cast<int16_t>(y + kRow + kRowGap);
  }
  if (model.canAdd) {
    appButton(screen, "ADD ALARM", ActionAddAlarm, fui::makeRect(body.x, addY, body.width, toybox::kPillHeight),
              toybox::rowStyles());
  }
}

// --- Stopwatch -------------------------------------------------------------

void buildStopwatch(toybox::Screen& screen, const fui::Rect& body, const StopwatchModel& model) {
  int16_t y = body.y;
  const fui::Rect timeBox = fui::makeRect(body.x, y, body.width, toybox::kLargeCut.lineHeight);
  textIn(screen, timeBox, model.elapsed, toybox::kBodyFont, toybox::kLargeCut, fui::TextAlign::Center);
  y = static_cast<int16_t>(timeBox.bottom() + toybox::kGutter);

  constexpr int16_t kControlH = 64;
  const int16_t gap = 6;
  const int16_t third = static_cast<int16_t>((body.width - gap * 2) / 3);
  appButton(screen, model.running ? "STOP" : "START", ActionStartStop, fui::makeRect(body.x, y, third, kControlH),
            toybox::invertedStyles());
  const fui::Rect lap = fui::makeRect(static_cast<int16_t>(body.x + third + gap), y, third, kControlH);
  if (model.canLap) {
    appButton(screen, "LAP", ActionLap, lap, toybox::rowStyles());
  } else {
    spentButton(screen, "LAP", lap);
  }
  const fui::Rect reset = fui::makeRect(static_cast<int16_t>(body.right() - third), y, third, kControlH);
  if (model.canReset) {
    appButton(screen, "RESET", ActionWatchReset, reset, toybox::rowStyles());
  } else {
    spentButton(screen, "RESET", reset);
  }
  y = static_cast<int16_t>(y + kControlH + toybox::kGutter * 2);

  constexpr int16_t kLapRow = 48;
  for (uint8_t i = 0; i < model.lapCount && i < kLapsShown; ++i) {
    if (model.laps[i] == nullptr) continue;
    textIn(screen, fui::makeRect(body.x, y, body.width, kLapRow), model.laps[i], toybox::kSmallFont, toybox::kUiCut,
           fui::TextAlign::Left);
    y = static_cast<int16_t>(y + kLapRow);
  }
}

// --- The zone picker -------------------------------------------------------

void buildZonePicker(toybox::Screen& screen, const ZonePickerModel& model) {
  chrome(screen, "ZONES", model.pageLabel);
  const fui::Rect body = screen.body();
  constexpr int16_t kRow = 52;
  constexpr int16_t kRowGap = 6;
  int16_t y = body.y;
  for (uint8_t i = 0; i < model.count && i < kZoneRowsPerPage; ++i) {
    char fitted[48];
    const char* name = fitTo(screen, model.names[i], toybox::kSmallFont,
                             static_cast<int16_t>(body.width - toybox::kGutter * 3), fitted, sizeof(fitted));
    appButton(screen, name, static_cast<fui::ActionId>(ActionZoneRow0 + i), fui::makeRect(body.x, y, body.width, kRow),
              model.chosen[i] ? toybox::invertedStyles() : toybox::rowStyles());
    y = static_cast<int16_t>(y + kRow + kRowGap);
  }
  appButton(
      screen, "DONE", ActionZoneDone,
      fui::makeRect(body.x, static_cast<int16_t>(body.bottom() - toybox::kPillHeight), body.width, toybox::kPillHeight),
      toybox::invertedStyles());
}

// --- Set time --------------------------------------------------------------

void buildSetTime(toybox::Screen& screen, const SetTimeModel& model) {
  chrome(screen, "SET TIME");
  const fui::Rect body = screen.body();
  static constexpr const char* kLabels[clockcore::kFieldCount] = {"YEAR", "MONTH", "DAY", "HOUR", "MINUTE"};
  constexpr int16_t kRow = 76;
  constexpr int16_t kStep = 64;
  constexpr int16_t kStepH = 60;
  constexpr int16_t kLabelW = 130;
  int16_t y = body.y;
  for (int i = 0; i < clockcore::kFieldCount; ++i) {
    const fui::Rect row = fui::makeRect(body.x, y, body.width, kRow);
    textIn(screen, fui::makeRect(row.x, row.y, kLabelW, kRow), kLabels[i], toybox::kSmallFont, toybox::kUiCut,
           fui::TextAlign::Left);
    const int16_t plusX = static_cast<int16_t>(row.right() - kStep);
    const int16_t minusX = static_cast<int16_t>(plusX - toybox::kGutter - kStep);
    const fui::Rect value = fui::makeRect(static_cast<int16_t>(row.x + kLabelW), row.y,
                                          static_cast<int16_t>(minusX - row.x - kLabelW), kRow);
    if (model.values[i] != nullptr) {
      textIn(screen, value, model.values[i], toybox::kDisplayFont, toybox::kDisplayCut, fui::TextAlign::Center);
    }
    const int16_t stepY = static_cast<int16_t>(row.y + (kRow - kStepH) / 2);
    appButton(screen, "-", static_cast<fui::ActionId>(ActionStepDown0 + i), fui::makeRect(minusX, stepY, kStep, kStepH),
              toybox::rowStyles());
    appButton(screen, "+", static_cast<fui::ActionId>(ActionStepUp0 + i), fui::makeRect(plusX, stepY, kStep, kStepH),
              toybox::rowStyles());
    y = static_cast<int16_t>(y + kRow);
  }
  appButton(
      screen, "SAVE", ActionSaveTime,
      fui::makeRect(body.x, static_cast<int16_t>(body.bottom() - toybox::kPillHeight), body.width, toybox::kPillHeight),
      toybox::invertedStyles());
}

// --- The alarm editor -------------------------------------------------------

void buildAlarmEdit(toybox::Screen& screen, const AlarmEditModel& model) {
  chrome(screen, "ALARM");
  const fui::Rect body = screen.body();
  constexpr int16_t kRow = 52;
  const int16_t gap = 6;
  int16_t y = body.y;

  const fui::Rect timeBox = fui::makeRect(body.x, y, body.width, toybox::kLargeCut.lineHeight);
  textIn(screen, timeBox, model.time, toybox::kBodyFont, toybox::kLargeCut, fui::TextAlign::Center);
  y = static_cast<int16_t>(timeBox.bottom() + toybox::kGutter);

  // HOUR [-][+], then MINUTE [-5][-1][+1][+5]: a minute at a time is thirty
  // taps to the half hour. The label column clears "MINUTE" (126px at the UI
  // cut) with a gutter to spare.
  constexpr int16_t kLabelW = 140;
  const int16_t controlsW = static_cast<int16_t>(body.width - kLabelW);
  textIn(screen, fui::makeRect(body.x, y, kLabelW, kRow), "HOUR", toybox::kSmallFont, toybox::kUiCut,
         fui::TextAlign::Left);
  const int16_t halfW = static_cast<int16_t>((controlsW - gap) / 2);
  const int16_t controlsX = static_cast<int16_t>(body.x + kLabelW);
  appButton(screen, "-", ActionHourDown, fui::makeRect(controlsX, y, halfW, kRow), toybox::rowStyles());
  appButton(screen, "+", ActionHourUp, fui::makeRect(static_cast<int16_t>(body.right() - halfW), y, halfW, kRow),
            toybox::rowStyles());
  y = static_cast<int16_t>(y + kRow + gap);

  textIn(screen, fui::makeRect(body.x, y, kLabelW, kRow), "MINUTE", toybox::kSmallFont, toybox::kUiCut,
         fui::TextAlign::Left);
  static constexpr const char* kMinuteLabels[] = {"-5", "-1", "+1", "+5"};
  static constexpr fui::ActionId kMinuteActions[] = {ActionMinuteDown5, ActionMinuteDown, ActionMinuteUp,
                                                     ActionMinuteUp5};
  const int16_t quarterW = static_cast<int16_t>((controlsW - gap * 3) / 4);
  for (int i = 0; i < 4; ++i) {
    appButton(screen, kMinuteLabels[i], kMinuteActions[i],
              fui::makeRect(static_cast<int16_t>(controlsX + i * (quarterW + gap)), y, quarterW, kRow),
              toybox::rowStyles());
  }
  y = static_cast<int16_t>(y + kRow + toybox::kGutter);

  static constexpr const char* kDayLetters[] = {"S", "M", "T", "W", "T", "F", "S"};
  const int16_t dayW = static_cast<int16_t>((body.width - gap * 6) / 7);
  bool anyDay = false;
  for (int d = 0; d < 7; ++d) {
    anyDay = anyDay || model.days[d];
    appButton(screen, kDayLetters[d], static_cast<fui::ActionId>(ActionDay0 + d),
              fui::makeRect(static_cast<int16_t>(body.x + d * (dayW + gap)), y, dayW, kRow),
              model.days[d] ? toybox::invertedStyles() : toybox::rowStyles());
  }
  y = static_cast<int16_t>(y + kRow);
  const fui::Rect hint = fui::makeRect(body.x, y, body.width, toybox::kUiCut.lineHeight);
  textIn(screen, hint, anyDay ? "RINGS ON THE FILLED DAYS" : "NO DAYS: RINGS ONCE", toybox::kSmallFont, toybox::kUiCut,
         fui::TextAlign::Center);
  y = static_cast<int16_t>(hint.bottom() + toybox::kGutter);

  char fitted[40];
  const int16_t labelRoom = static_cast<int16_t>(body.width - toybox::kGutter * 3);
  const char* label = model.label != nullptr
                          ? fitTo(screen, model.label, toybox::kSmallFont, labelRoom, fitted, sizeof(fitted))
                          : "ADD A LABEL";
  appButton(screen, label, ActionLabel, fui::makeRect(body.x, y, body.width, kRow), toybox::rowStyles());

  const int16_t answersY = static_cast<int16_t>(body.bottom() - toybox::kPillHeight);
  if (model.canDelete) {
    const int16_t half = static_cast<int16_t>((body.width - toybox::kGutter) / 2);
    appButton(screen, "DELETE", ActionDeleteAlarm, fui::makeRect(body.x, answersY, half, toybox::kPillHeight),
              toybox::rowStyles());
    appButton(screen, "SAVE", ActionSaveAlarm,
              fui::makeRect(static_cast<int16_t>(body.right() - half), answersY, half, toybox::kPillHeight),
              toybox::invertedStyles());
  } else {
    appButton(screen, "SAVE", ActionSaveAlarm, fui::makeRect(body.x, answersY, body.width, toybox::kPillHeight),
              toybox::invertedStyles());
  }
}

}  // namespace clockui
