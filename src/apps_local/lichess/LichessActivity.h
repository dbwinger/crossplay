#pragma once

// LICHESS: real-time games on lichess.org against whoever Lichess pairs you
// with, through the Board API. See docs/apps/lichess.md.
//
// Thin on purpose. The rules live in LichessCore, the network in LichessStream
// (two workers, results through poll()), the screens in LichessScreens; this
// class joins Wi-Fi, keeps the token file, routes input and draws the board.

#include <PaintClock.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "LichessCore.h"
#include "LichessScreens.h"
#include "LichessStream.h"

class LichessActivity final : public Activity {
 public:
  LichessActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Lichess", renderer, mappedInput) {}
  ~LichessActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void onExit() override;
  void render(RenderLock&&) override;
  // A seek or a game is a live connection, and sleeping drops it.
  bool preventAutoSleep() override { return phase_ == Phase::Seeking || phase_ == Phase::Game; }
  uint32_t surfaceMeaning() const override;

 private:
  enum class Phase : uint8_t { SignIn, Menu, Seeking, Game, Result };
  // What the games list being fetched is for.
  enum class ListFor : uint8_t { None, Menu, AfterSeek, AfterCancel };
  // What to do once Wi-Fi is up.
  enum class AfterConnect : uint8_t { None, CheckToken, MenuCheck };

  // --- Storage and the network ---------------------------------------------
  void loadPrefs();
  void savePrefs();
  void ensureConnected(AfterConnect what);
  void onConnected(AfterConnect what);
  bool startStream(const std::string& token);

  // --- Messages from the workers -------------------------------------------
  void handle(const lichess::StreamMsg& msg);
  void handleEvent(const lichess::Event& event);
  void handlePlaying(const std::vector<lichess::PlayingGame>& games);
  void applyState(const lichess::GameState& state);

  // --- Moving between screens ------------------------------------------------
  void show(Phase phase);
  void toMenu(const char* notice);
  void startMenuCheck();
  void play();
  void enterGame(const std::string& gameId, bool white);
  void endGame(const lichess::Result& result);

  // --- Input ----------------------------------------------------------------
  // One loop pass under the render lock. True when the app should leave.
  bool step();
  void routeAction(const freeink::ui::ActionEvent& event);
  void handleKey(int value);
  void tapBoard(int x, int y);
  void sendMove(const chess::Move& move);
  void raiseKeyboard();

  // --- Drawing --------------------------------------------------------------
  void fillGameModel(lichessui::GameModel& model);
  void drawBoard(const freeink::ui::Rect& area, const chess::Position& position, bool showSelection) const;
  freeink::ui::Rect keyboardRect() const;
  bool clocksChanged();

#if defined(SIMULATOR)
  // The demo seam: /.crosspoint/lichess-demo.ndjson replayed as the game
  // stream, with no Wi-Fi and no Lichess, so the screens can be rendered.
  bool loadDemo();
  std::vector<std::string> demoLines_;
#endif

  Phase phase_ = Phase::Menu;
  lichess::Prefs prefs_;
  lichess::Stream stream_;
  // Held here, not on the loop task's stack: an Event carries a whole gameFull.
  lichess::StreamMsg msg_;

  // Wi-Fi is asked for on the first loop pass: onEnter is too early for the
  // picker, which is an activity of its own.
  AfterConnect connectOnFirstPass_ = AfterConnect::None;
  bool backPressSeen_ = false;
  const char* notice_ = nullptr;
  char noticeBuf_[96] = {};
  uint32_t rateLimitedUntil_ = 0;

  // Sign in.
  std::string typed_;
  bool checkingToken_ = false;
  bool keyboardShown_ = false;
  bool shifted_ = false;
  bool symbols_ = false;
  freeink::ui::InteractionBuffer<56> kbInteractions_;
  paintclock::RevealGate kbGate_;

  // The games list.
  ListFor listFor_ = ListFor::None;
  bool firstCheck_ = true;
  bool playWhenChecked_ = false;
  std::vector<lichess::PlayingGame> playing_;
  std::string resumeId_;
  bool resumeWhite_ = true;
  std::vector<std::string> before_;
  int seekAttempt_ = 0;
  uint32_t retryListAt_ = 0;
  uint32_t seekStartedMs_ = 0;
  uint32_t shownWaitSeconds_ = 0;

  // The game.
  std::string gameId_;
  bool youAreWhite_ = true;
  std::string initialFen_;
  lichess::Player white_;
  lichess::Player black_;
  char title_[24] = {};
  lichess::GameState state_;
  lichess::Replay replay_;
  lichess::Clocks clocks_;
  char shownClocks_[2][8] = {};
  uint32_t lastTenthsPaintMs_ = 0;
  std::unique_ptr<chess::MoveList> scratch_;
  int selected_ = -1;
  lichess::MoveGate moveGate_;
  bool confirmResign_ = false;
  int shownClaimWin_ = -1;
  bool shownRateLimited_ = false;
  chess::Position pendingPosition_;
  int promoFrom_ = -1;
  int promoTo_ = -1;
  bool confirmLeave_ = false;
  bool connected_ = true;
  int claimWinInSeconds_ = -1;
  uint32_t goneAtMs_ = 0;
  freeink::ui::Rect boardRect_{};
  lichess::Result result_;

  toybox::Interactions interactions_;
  bool interactionsReady_ = false;
};
