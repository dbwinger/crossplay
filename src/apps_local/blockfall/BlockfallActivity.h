#pragma once

// BLOCKFALL on the device: the clock, the input, the panel and the save file.
// The rules are in BlockfallCore.h and the drawing in BlockfallScreens.cpp.
//
// The one game on the shelf that moves on its own. Gravity is a timer here in
// loop(), so the main task changes the game while the render task may be
// copying it; a sequence counter (`edits`) lets render take a whole snapshot
// rather than half of one.

#include <atomic>
#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "BlockfallCore.h"
#include "BlockfallScreens.h"

class BlockfallActivity final : public Activity {
 public:
  BlockfallActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Blockfall", renderer, mappedInput) {}
  ~BlockfallActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // A falling piece with nobody touching the panel is still a game in play.
  bool preventAutoSleep() override { return screen == Screen::Play && !blockfall::over(game); }

 private:
  enum class Screen : uint8_t { Menu, Play };

  void beginEdit() { edits.fetch_add(1, std::memory_order_acq_rel); }
  void endEdit();
  void goTo(Screen next);
  void newGame();
  void handlePlayInput();
  // A tap on a control, turned into the rules' verbs.
  void readTouch(int& moveX, int& turn, bool& drop, bool& hold);
  void recordResult();
  void loadRecord();

  Screen screen = Screen::Menu;
  blockfall::Game game{};
  bool canResume = false;
  bool resultRecorded = false;
  unsigned long lastStepMs = 0;
  unsigned long overSinceMs = 0;
  blockui::Record record{};

  // Odd while loop() is part-way through changing the fields above.
  std::atomic<uint32_t> edits{0};
  // Set by loop() when the next paint should be a clean one; read by render.
  std::atomic<bool> cleanNext{false};
  // Render-task only: fast paints since the last clean one, and the line count
  // the last paint showed, so a clean paint can be spent on a line clear.
  int fastPaints = 0;
  uint16_t linesPainted = 0;
  // The render task's snapshot. Members rather than locals so a paint does not
  // put half a kilobyte of game on the render task's stack.
  Screen paintedScreen = Screen::Menu;
  blockui::PlayModel playModel{};
  blockui::MenuModel menuModel{};

  toybox::Interactions interactions;
  bool interactionsReady = false;
};
