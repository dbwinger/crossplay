#include "PairsActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstdlib>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"

namespace {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kBestPath[] = "/.crosspoint/pairs.sav";
constexpr char kBestTempPath[] = "/.crosspoint/pairs.tmp";
#endif

// Fast refreshes leave a faint trace of the card backs; after this many taps
// the next one is painted clean.
constexpr int kFastPaintsBeforeClean = 30;
}  // namespace

std::unique_ptr<Activity> PairsActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<PairsActivity>(renderer, mappedInput);
}

void PairsActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  loadBest();
  newGame();
}

void PairsActivity::endEdit() {
  edits.fetch_add(1, std::memory_order_acq_rel);
  requestUpdate();
}

void PairsActivity::newGame() {
  beginEdit();
  pairs::deal(game, toybox::seed(), pairsui::faceCount());
  newBest = false;
  endEdit();
  cleanNext.store(true, std::memory_order_release);
}

// The file is one number: the fewest moves that ever cleared a board.
void PairsActivity::loadBest() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kBestPath)) return;
  char buffer[16] = {};
  if (Storage.readFileToBuffer(kBestPath, buffer, sizeof(buffer)) == 0) return;
  const long value = strtol(buffer, nullptr, 10);
  if (value <= 0 || value > 9999) return;
  beginEdit();
  best = static_cast<uint16_t>(value);
  endEdit();
#endif
}

// A temp file, then a rename, so losing power mid-write keeps the old best.
void PairsActivity::recordWin() {
  LOG_INF("PAIRS", "Board cleared in %u moves", static_cast<unsigned>(game.moves));
  if (best != 0 && game.moves >= best) return;
  newBest = true;
  best = game.moves;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  char line[16];
  snprintf(line, sizeof(line), "%u\n", static_cast<unsigned>(best));
  if (!Storage.writeFile(kBestTempPath, String(line))) {
    LOG_ERR("PAIRS", "Could not write %s", kBestTempPath);
    return;
  }
  Storage.remove(kBestPath);
  if (!Storage.rename(kBestTempPath, kBestPath)) LOG_ERR("PAIRS", "Could not rename the best score into place");
#endif
}

void PairsActivity::loop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    shelf::leave(renderer, mappedInput);
    return;
  }

  int tapX = 0;
  int tapY = 0;
  if (!interactionsReady || !mappedInput.wasScreenTapped(tapX, tapY)) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);
  const fui::ActionEvent event = interactions.route(input);

  if (event.action == pairsui::ActionNewGame) {
    newGame();
    return;
  }

  // A tap anywhere puts a shown miss away; a tap on a card also turns it.
  const int index = event.action == pairsui::ActionCard ? event.value : pairs::kNone;
  beginEdit();
  const pairs::Flip result = pairs::flip(game, index);
  if (result == pairs::Flip::Match && pairs::won(game)) recordWin();
  endEdit();
  if (result == pairs::Flip::Match && pairs::won(game)) cleanNext.store(true, std::memory_order_release);
}

void PairsActivity::render(RenderLock&&) {
  namespace fui = freeink::ui;

  for (;;) {
    const uint32_t before = edits.load(std::memory_order_acquire);
    if (before & 1u) continue;
    playModel.game = game;
    playModel.best = best;
    playModel.newBest = newBest;
    std::atomic_thread_fence(std::memory_order_acquire);
    if (edits.load(std::memory_order_relaxed) == before) break;
  }

  bool clean = cleanNext.exchange(false, std::memory_order_acq_rel);
  if (fastPaints >= kFastPaintsBeforeClean) clean = true;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);
  pairsui::buildPlay(surface, playModel);
  interactionsReady = true;
  toybox::reportOverflow(interactions, "Pairs");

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
