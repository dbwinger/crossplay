#pragma once

// PAIRS on the device: taps, the panel and the best-score file. The rules are
// in PairsCore.h and the drawing in PairsScreens.cpp.
//
// loop() changes the game while the render task may be copying it; a sequence
// counter (`edits`) lets render take a whole snapshot rather than half of one,
// as Blockfall does.

#include <atomic>
#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "PairsCore.h"
#include "PairsScreens.h"

class PairsActivity final : public Activity {
 public:
  PairsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Pairs", renderer, mappedInput) {}
  ~PairsActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void beginEdit() { edits.fetch_add(1, std::memory_order_acq_rel); }
  void endEdit();
  void newGame();
  void recordWin();
  void loadBest();

  pairs::Game game{};
  uint16_t best = 0;
  bool newBest = false;

  // Odd while loop() is part-way through changing the fields above.
  std::atomic<uint32_t> edits{0};
  // Set by loop() when the next paint should be a clean one; read by render.
  std::atomic<bool> cleanNext{false};
  // Render-task only: fast paints since the last clean one.
  int fastPaints = 0;
  pairsui::PlayModel playModel{};

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
