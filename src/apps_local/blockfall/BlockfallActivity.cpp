#include "BlockfallActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"

namespace bf = blockfall;

namespace {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kRecordPath[] = "/.crosspoint/blockfall.sav";
constexpr char kRecordTempPath[] = "/.crosspoint/blockfall.tmp";
#endif

// Fast refreshes leave a faint trace of what moved; after this many the next
// line clear is painted clean, where a blink reads as the rows going away.
constexpr int kFastPaintsBeforeClean = 60;

// PLAY AGAIN sits where DROP was, so a burst of drops that outlives the game
// would start the next one unseen. Taps on the finished board wait this long,
// which covers the clean refresh that shows it.
constexpr unsigned long kEndTapLockMs = 2500;
}  // namespace

std::unique_ptr<Activity> BlockfallActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<BlockfallActivity>(renderer, mappedInput);
}

void BlockfallActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  loadRecord();
  goTo(Screen::Menu);
}

void BlockfallActivity::endEdit() {
  edits.fetch_add(1, std::memory_order_acq_rel);
  requestUpdate();
}

void BlockfallActivity::goTo(const Screen next) {
  beginEdit();
  screen = next;
  endEdit();
}

void BlockfallActivity::newGame() {
  beginEdit();
  bf::start(game, toybox::seed());
  screen = Screen::Play;
  canResume = false;
  resultRecorded = false;
  lastStepMs = millis();
  endEdit();
  cleanNext.store(true, std::memory_order_release);
}

// The save file is one line of numbers: best score, best lines, last score,
// whether there is a last well, then its two hundred cells top row first.
// Parsed into locals and committed only whole, so a torn file costs the
// ornament and nothing else.
void BlockfallActivity::loadRecord() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kRecordPath)) return;
  char buffer[640] = {};
  if (Storage.readFileToBuffer(kRecordPath, buffer, sizeof(buffer)) == 0) return;

  constexpr int kFields = 4 + bf::kRows * bf::kColumns;
  long values[kFields] = {};
  char* cursor = buffer;
  for (int i = 0; i < kFields; ++i) {
    char* next = nullptr;
    values[i] = strtol(cursor, &next, 10);
    if (next == cursor) return;
    cursor = next;
  }

  blockui::Record loaded;
  loaded.best = static_cast<uint32_t>(values[0]);
  loaded.bestLines = static_cast<uint16_t>(values[1]);
  loaded.lastScore = static_cast<uint32_t>(values[2]);
  loaded.hasLast = values[3] != 0;
  for (int row = 0; row < bf::kRows; ++row) {
    for (int column = 0; column < bf::kColumns; ++column) {
      const long cell = values[4 + row * bf::kColumns + column];
      if (cell < 0 || cell > bf::kKinds) return;
      loaded.lastWell[row][column] = static_cast<uint8_t>(cell);
    }
  }
  beginEdit();
  record = loaded;
  endEdit();
#endif
}

// Written once, when a game ends: a temp file, then a rename, so losing power
// mid-write leaves the old record rather than an empty one.
void BlockfallActivity::recordResult() {
  if (resultRecorded) return;
  resultRecorded = true;
  overSinceMs = millis();
  LOG_INF("BLOCK", "Game over: %lu points, %u lines", static_cast<unsigned long>(game.score),
          static_cast<unsigned>(game.lines));

  beginEdit();
  if (game.score > record.best) record.best = game.score;
  if (game.lines > record.bestLines) record.bestLines = game.lines;
  record.lastScore = game.score;
  record.hasLast = true;
  std::memcpy(record.lastWell, game.well, sizeof(record.lastWell));
  endEdit();
  cleanNext.store(true, std::memory_order_release);

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  char line[640];
  int used = snprintf(line, sizeof(line), "%lu %u %lu 1", static_cast<unsigned long>(record.best),
                      static_cast<unsigned>(record.bestLines), static_cast<unsigned long>(record.lastScore));
  for (int row = 0; row < bf::kRows && used > 0 && used < static_cast<int>(sizeof(line)); ++row) {
    for (int column = 0; column < bf::kColumns && used < static_cast<int>(sizeof(line)); ++column) {
      used += snprintf(line + used, sizeof(line) - used, " %u", static_cast<unsigned>(record.lastWell[row][column]));
    }
  }
  if (used <= 0 || used + 2 > static_cast<int>(sizeof(line))) {
    LOG_ERR("BLOCK", "Record line did not fit %d bytes", static_cast<int>(sizeof(line)));
    return;
  }
  snprintf(line + used, sizeof(line) - used, "\n");
  if (!Storage.writeFile(kRecordTempPath, String(line))) {
    LOG_ERR("BLOCK", "Could not write %s", kRecordTempPath);
    return;
  }
  Storage.remove(kRecordPath);
  if (!Storage.rename(kRecordTempPath, kRecordPath)) LOG_ERR("BLOCK", "Could not rename the record into place");
#endif
}

void BlockfallActivity::readTouch(int& moveX, int& turn, bool& drop, bool& hold) {
  namespace fui = freeink::ui;
  int tapX = 0;
  int tapY = 0;
  if (!interactionsReady || !mappedInput.wasScreenTapped(tapX, tapY)) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);
  switch (interactions.route(input).action) {
    case blockui::ActionLeft:
      moveX = -1;
      break;
    case blockui::ActionRight:
      moveX = 1;
      break;
    case blockui::ActionRotate:
      turn = 1;
      break;
    case blockui::ActionTurnLeft:
      turn = -1;
      break;
    case blockui::ActionHold:
      hold = true;
      break;
    case blockui::ActionDrop:
      drop = true;
      break;
    default:
      break;
  }
}

// The controls, the keys, and gravity. Every change goes through one edit
// so render never sees a piece half moved.
void BlockfallActivity::handlePlayInput() {
  using Button = MappedInputManager::Button;

  int moveX = 0;
  int turn = 0;
  bool nudge = false;
  bool drop = false;
  bool hold = false;

  // The keys are aliases for the touches, never the only way to play: Up
  // turns, Down nudges one row, the Sticky's third key drops, and front Left
  // and Right, where a device has them, move.
  if (mappedInput.wasPressed(Button::Left)) moveX = -1;
  if (mappedInput.wasPressed(Button::Right)) moveX = 1;
  if (mappedInput.wasPressed(Button::Up)) turn = 1;
  if (mappedInput.wasPressed(Button::Down)) nudge = true;
  if (mappedInput.wasReleased(Button::Confirm)) drop = true;
  readTouch(moveX, turn, drop, hold);

  const unsigned long now = millis();
  const bool gravityDue = now - lastStepMs >= bf::gravityMs(game.level);
  if (moveX == 0 && turn == 0 && !nudge && !drop && !hold && !gravityDue) return;

  beginEdit();
  if (hold && bf::holdPiece(game)) lastStepMs = now;
  if (moveX != 0) bf::shift(game, moveX);
  if (turn != 0) bf::rotate(game, turn);
  if (nudge) {
    bf::step(game, true);
    lastStepMs = now;
  }
  if (drop) {
    bf::hardDrop(game);
    lastStepMs = now;
  } else if (gravityDue) {
    bf::step(game, false);
    lastStepMs = now;
  }
  endEdit();
}

void BlockfallActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (screen == Screen::Menu) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    // Back from a falling piece pauses it behind the menu; the game waits there
    // until RESUME, or until the app is left.
    beginEdit();
    canResume = !bf::over(game);
    screen = Screen::Menu;
    endEdit();
    return;
  }

  if (screen == Screen::Play) {
    if (bf::over(game)) {
      recordResult();
      if (millis() - overSinceMs < kEndTapLockMs) return;
    } else {
      handlePlayInput();
      return;
    }
  }

  int tapX = 0;
  int tapY = 0;
  if (!interactionsReady || !mappedInput.wasScreenTapped(tapX, tapY)) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);
  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case blockui::ActionMenuRow:
      if (static_cast<blockui::MenuRow>(event.value) == blockui::MenuRow::Resume && canResume) {
        beginEdit();
        screen = Screen::Play;
        lastStepMs = millis();
        endEdit();
        cleanNext.store(true, std::memory_order_release);
        return;
      }
      newGame();
      return;
    case blockui::ActionAgain:
      newGame();
      return;
    case blockui::ActionMenu:
      goTo(Screen::Menu);
      return;
    default:
      return;
  }
}

void BlockfallActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  // A consistent copy of what loop() owns: retry while an edit is part-way
  // through or one landed during the copy. Edits are a few field writes, so
  // this almost never loops.
  for (;;) {
    const uint32_t before = edits.load(std::memory_order_acquire);
    if (before & 1u) continue;
    paintedScreen = screen;
    playModel.game = game;
    playModel.best = record.best;
    menuModel.canResume = canResume;
    menuModel.record = record;
    std::atomic_thread_fence(std::memory_order_acquire);
    if (edits.load(std::memory_order_relaxed) == before) break;
  }

  bool clean = cleanNext.exchange(false, std::memory_order_acq_rel);
  if (paintedScreen == Screen::Play && playModel.game.lines != linesPainted) {
    if (fastPaints >= kFastPaintsBeforeClean) clean = true;
  }
  linesPainted = playModel.game.lines;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  if (paintedScreen == Screen::Play) {
    blockui::buildPlay(surface, playModel);
  } else {
    blockui::buildMenu(surface, menuModel);
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Blockfall");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (clean) {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    fastPaints = 0;
  } else {
    renderer.displayBuffer();
    ++fastPaints;
  }
}
