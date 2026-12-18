#include "LichessActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../DevMode.h"
#include "../../SilentRestart.h"
#include "../../activities/ActivityResult.h"
#include "../../activities/RenderLock.h"
#include "../../activities/network/WifiSelectionActivity.h"
#include "../Shelf.h"
#include "../chess/ChessPieces.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxKeyboard.h"
#include "../ui/ToyboxTheme.h"

namespace fui = freeink::ui;

namespace {

constexpr const char* kTag = "LICHESS";
constexpr char kPrefsPath[] = "/.crosspoint/lichess.json";
constexpr size_t kPrefsCap = 2048;
constexpr size_t kMaxToken = 64;
// Lichess tokens are "lip_" and about twenty more; anything this short is a
// slip of the finger, not worth a round trip to find out.
constexpr size_t kMinToken = 8;
constexpr uint32_t kRateLimitMs = 60000;
constexpr uint32_t kListRetryMs = 1000;

const fui::KeyboardLayout& layoutFor(const bool shifted, const bool symbols) {
  return fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted, symbols, true, false);
}

// Solid silhouette for black, outline over a knocked-out silhouette for white,
// as CHESS draws them (ChessActivity.cpp, drawPieceAt): a hollow white piece
// would let the dithered square show through it.
const uint8_t* solidFor(const uint8_t type, const bool small) {
  switch (type) {
    case chess::Pawn:
      return small ? chessart::kPawnSolidSmall : chessart::kPawnSolid;
    case chess::Knight:
      return small ? chessart::kKnightSolidSmall : chessart::kKnightSolid;
    case chess::Bishop:
      return small ? chessart::kBishopSolidSmall : chessart::kBishopSolid;
    case chess::Rook:
      return small ? chessart::kRookSolidSmall : chessart::kRookSolid;
    case chess::Queen:
      return small ? chessart::kQueenSolidSmall : chessart::kQueenSolid;
    case chess::King:
      return small ? chessart::kKingSolidSmall : chessart::kKingSolid;
    default:
      return nullptr;
  }
}

const uint8_t* outlineFor(const uint8_t type, const bool small) {
  switch (type) {
    case chess::Pawn:
      return small ? chessart::kPawnLightSmall : chessart::kPawnLight;
    case chess::Knight:
      return small ? chessart::kKnightLightSmall : chessart::kKnightLight;
    case chess::Bishop:
      return small ? chessart::kBishopLightSmall : chessart::kBishopLight;
    case chess::Rook:
      return small ? chessart::kRookLightSmall : chessart::kRookLight;
    case chess::Queen:
      return small ? chessart::kQueenLightSmall : chessart::kQueenLight;
    case chess::King:
      return small ? chessart::kKingLightSmall : chessart::kKingLight;
    default:
      return nullptr;
  }
}

void drawPieceAt(const GfxRenderer& renderer, const uint8_t piece, const int size, const int x, const int y) {
  const uint8_t type = chess::pieceType(piece);
  const bool small = size == chessart::kSmallPieceSize;
  const uint8_t* solid = solidFor(type, small);
  const uint8_t* outline = outlineFor(type, small);
  if (solid == nullptr || outline == nullptr) return;
  if (chess::isBlack(piece)) {
    toybox::blit1bpp(renderer, solid, size, x, y, true);
    return;
  }
  toybox::blit1bpp(renderer, solid, size, x, y, false);
  toybox::blit1bpp(renderer, outline, size, x, y, true);
}

}  // namespace

std::unique_ptr<Activity> LichessActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<LichessActivity>(renderer, mappedInput);
}

// --- Lifecycle ----------------------------------------------------------------------

void LichessActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  scratch_ = makeUniqueNoThrow<chess::MoveList>();
  if (!scratch_) LOG_ERR(kTag, "OOM: move list");
  chess::setStartPosition(replay_.position);
  loadPrefs();
#if defined(SIMULATOR)
  if (loadDemo()) {
    requestUpdate();
    return;
  }
#endif
  if (prefs_.token.empty()) {
    show(Phase::SignIn);
    raiseKeyboard();
  } else {
    phase_ = Phase::Menu;
    connectOnFirstPass_ = AfterConnect::MenuCheck;
    requestUpdate();
  }
}

void LichessActivity::onExit() {
  stream_.stop();
  Activity::onExit();
  // The radio comes down with the app unless Developer Mode raised it, as
  // HackerNewsActivity::onExit does it.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

// --- Storage and the network ----------------------------------------------------------

void LichessActivity::loadPrefs() {
  std::string json;
  if (!Storage.exists(kPrefsPath) || !Storage.readFileToString(kTag, kPrefsPath, kPrefsCap, json)) return;
  if (!lichess::parsePrefs(json, prefs_)) {
    LOG_ERR(kTag, "%s did not parse; starting signed out", kPrefsPath);
    prefs_ = lichess::Prefs{};
  }
}

void LichessActivity::savePrefs() {
  const std::string json = lichess::prefsToJson(prefs_);
  if (!Storage.writeFile(kPrefsPath, String(json.c_str()))) LOG_ERR(kTag, "could not write %s", kPrefsPath);
}

void LichessActivity::ensureConnected(const AfterConnect what) {
#if defined(SIMULATOR)
  (void)what;
  return;
#else
  if (WiFi.status() == WL_CONNECTED) {
    onConnected(what);
    return;
  }
  // The picker acts on the Back press; a release that follows belongs to it.
  backPressSeen_ = false;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this, what](const ActivityResult& result) {
                           RenderLock lock(*this);
                           if (result.isCancelled) {
                             checkingToken_ = false;
                             listFor_ = ListFor::None;
                             playWhenChecked_ = false;
                             if (phase_ != Phase::SignIn) toMenu(tr(STR_LICHESS_NO_WIFI));
                             return;
                           }
                           onConnected(what);
                         });
#endif
}

bool LichessActivity::startStream(const std::string& token) {
  if (stream_.running()) return true;
  if (stream_.start(token)) return true;
  notice_ = tr(STR_LICHESS_NO_ROOM);
  return false;
}

void LichessActivity::onConnected(const AfterConnect what) {
  switch (what) {
    case AfterConnect::CheckToken:
      stream_.stop();
      if (!startStream(typed_)) {
        checkingToken_ = false;
        break;
      }
      stream_.fetchAccount();
      break;
    case AfterConnect::MenuCheck:
      if (startStream(prefs_.token)) {
        startMenuCheck();
      } else {
        listFor_ = ListFor::None;
      }
      break;
    case AfterConnect::None:
      break;
  }
  interactionsReady_ = false;
  requestUpdate();
}

// --- Messages from the workers ------------------------------------------------------------

void LichessActivity::handle(const lichess::StreamMsg& msg) {
  using Kind = lichess::StreamMsg::Kind;
  switch (msg.kind) {
    case Kind::GameEvent:
      if (phase_ == Phase::Game) handleEvent(msg.event);
      return;
    case Kind::GameEnded:
      if (phase_ != Phase::Game) return;
      if (lichess::isOver(state_.status)) {
        endGame(lichess::resultFor(state_, youAreWhite_));
      } else {
        toMenu(tr(STR_LICHESS_GAME_GONE));
      }
      return;
    case Kind::Connection:
      connected_ = msg.connected;
      break;
    case Kind::SeekEnded:
      if (phase_ != Phase::Seeking || listFor_ == ListFor::AfterCancel) return;
      listFor_ = ListFor::AfterSeek;
      seekAttempt_ = 0;
      stream_.fetchPlaying();
      return;
    case Kind::SeekFailed:
      if (phase_ != Phase::Seeking) return;
      if (msg.httpStatus == 429) rateLimitedUntil_ = millis() + kRateLimitMs;
      if (msg.httpStatus < 0) {
        toMenu(tr(STR_LICHESS_LOST_CONNECTION));
      } else {
        std::snprintf(noticeBuf_, sizeof(noticeBuf_), "%s",
                      msg.text.empty() ? tr(STR_LICHESS_UNREACHABLE) : msg.text.c_str());
        toMenu(noticeBuf_);
      }
      return;
    case Kind::Playing:
      handlePlaying(msg.playing);
      return;
    case Kind::PlayingFailed: {
      const ListFor was = listFor_;
      listFor_ = ListFor::None;
      playWhenChecked_ = false;
      switch (lichess::listFailure(was == ListFor::AfterSeek || was == ListFor::AfterCancel, phase_ == Phase::Menu)) {
        case lichess::ListFailure::BackToMenu:
          toMenu(tr(STR_LICHESS_UNREACHABLE));
          return;
        case lichess::ListFailure::Notice:
          notice_ = tr(STR_LICHESS_UNREACHABLE);
          break;
        case lichess::ListFailure::Ignore:
          return;
      }
      break;
    }
    case Kind::Account:
      if (!checkingToken_) return;
      checkingToken_ = false;
      prefs_.token = typed_;
      prefs_.username = msg.text;
      typed_.clear();
      keyboardShown_ = false;
      savePrefs();
      phase_ = Phase::Menu;
      notice_ = nullptr;
      startMenuCheck();
      break;
    case Kind::AccountFailed:
      if (!checkingToken_) return;
      checkingToken_ = false;
      stream_.stop();
      notice_ = msg.httpStatus == 401 ? tr(STR_LICHESS_BAD_TOKEN) : tr(STR_LICHESS_UNREACHABLE);
      raiseKeyboard();
      break;
    case Kind::CommandFailed:
      LOG_ERR(kTag, "command %d failed: %d", static_cast<int>(msg.command), msg.httpStatus);
      if (msg.command == lichess::CommandKind::Move) {
        moveGate_.withdraw();
        selected_ = -1;
        notice_ = tr(STR_LICHESS_MOVE_REFUSED);
      } else {
        notice_ = tr(STR_LICHESS_ACTION_FAILED);
      }
      break;
    case Kind::AuthFailed:
      if (checkingToken_) {
        checkingToken_ = false;
        notice_ = tr(STR_LICHESS_BAD_TOKEN);
        stream_.stop();
        raiseKeyboard();
        break;
      }
      stream_.stop();
      prefs_.token.clear();
      savePrefs();
      show(Phase::SignIn);
      notice_ = tr(STR_LICHESS_TOKEN_REVOKED);
      raiseKeyboard();
      return;
    case Kind::RateLimited:
      rateLimitedUntil_ = millis() + kRateLimitMs;
      notice_ = tr(STR_LICHESS_RATE_LIMITED);
      if (moveGate_.pending()) {
        moveGate_.withdraw();
        selected_ = -1;
      }
      if (listFor_ != ListFor::None) {
        listFor_ = ListFor::None;
        playWhenChecked_ = false;
        if (phase_ == Phase::Seeking) toMenu(tr(STR_LICHESS_RATE_LIMITED));
      }
      break;
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::handlePlaying(const std::vector<lichess::PlayingGame>& games) {
  const ListFor was = listFor_;
  listFor_ = ListFor::None;
  playing_ = games;

  if (was == ListFor::AfterSeek || was == ListFor::AfterCancel) {
    if (phase_ != Phase::Seeking) return;
    std::string found;
    const int attempt = was == ListFor::AfterCancel ? 2 : seekAttempt_;
    switch (lichess::seekVerdict(before_, games, attempt, found)) {
      case lichess::SeekVerdict::Found: {
        bool white = true;
        for (const lichess::PlayingGame& g : games) {
          if (g.gameId == found) white = g.white;
        }
        enterGame(found, white);
        return;
      }
      case lichess::SeekVerdict::RetryList:
        listFor_ = ListFor::AfterSeek;
        ++seekAttempt_;
        retryListAt_ = millis() + kListRetryMs;
        return;
      case lichess::SeekVerdict::Expired:
        toMenu(was == ListFor::AfterCancel ? nullptr : tr(STR_LICHESS_NO_OPPONENT));
        return;
    }
    return;
  }

  if (was != ListFor::Menu) return;
  const lichess::PlayingGame* running = lichess::runningRealtime(games);
  resumeId_ = running != nullptr ? running->gameId : std::string();
  resumeWhite_ = running != nullptr && running->white;
  bool variantRunning = false;
  for (const lichess::PlayingGame& g : games) {
    if (!g.standard && g.speed != "correspondence") variantRunning = true;
  }
  if (running == nullptr && variantRunning) notice_ = tr(STR_LICHESS_VARIANT_RUNNING);

  // Opening the app goes straight back into a game that is still running.
  const bool first = firstCheck_;
  firstCheck_ = false;
  if (running != nullptr && first && phase_ == Phase::Menu) {
    enterGame(resumeId_, resumeWhite_);
    return;
  }
  if (playWhenChecked_) {
    playWhenChecked_ = false;
    if (running == nullptr) {
      play();
      return;
    }
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::handleEvent(const lichess::Event& event) {
  switch (event.type) {
    case lichess::EventType::GameFull:
      if (!event.full.standard) {
        toMenu(tr(STR_LICHESS_VARIANT_RUNNING));
        return;
      }
      white_ = event.full.white;
      black_ = event.full.black;
      initialFen_ = event.full.initialFen;
      std::snprintf(title_, sizeof(title_), "%d+%d %s", static_cast<int>(event.full.initialMs / 60000),
                    static_cast<int>(event.full.incrementMs / 1000), event.full.rated ? "RATED" : "CASUAL");
      applyState(event.full.state);
      break;
    case lichess::EventType::GameState:
      applyState(event.state);
      break;
    case lichess::EventType::OpponentGone:
      claimWinInSeconds_ = event.gone ? event.claimWinInSeconds : -1;
      goneAtMs_ = millis();
      break;
    case lichess::EventType::ChatLine:
    case lichess::EventType::Unknown:
    case lichess::EventType::Malformed:
      return;
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::applyState(const lichess::GameState& state) {
  state_ = state;
  const bool replayed = scratch_ && lichess::replayMoves(initialFen_, state.moves, *scratch_, replay_);
  moveGate_.replayed(replayed, replay_.plies);
  if (replayed) {
    clocks_.reset(state, replay_.position.whiteToMove, replay_.plies, millis());
  } else {
    // The last board that replayed stays, but nobody moves on it.
    LOG_ERR(kTag, "moves did not replay; keeping the last board");
  }
  if (selected_ >= 0 && !chess::isColour(replay_.position.squares[selected_], youAreWhite_)) selected_ = -1;
  if (lichess::isOver(state.status)) endGame(lichess::resultFor(state, youAreWhite_));
}

// --- Moving between screens ------------------------------------------------------------

void LichessActivity::show(const Phase phase) {
  phase_ = phase;
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::toMenu(const char* notice) {
  if (phase_ == Phase::Game || phase_ == Phase::Seeking) stream_.cancelStream();
  notice_ = notice;
  confirmLeave_ = false;
  confirmResign_ = false;
  promoFrom_ = -1;
  show(Phase::Menu);
  if (listFor_ == ListFor::None && stream_.running()) startMenuCheck();
}

void LichessActivity::startMenuCheck() {
#if defined(SIMULATOR)
  return;
#else
  if (!stream_.running()) {
    ensureConnected(AfterConnect::MenuCheck);
    return;
  }
  listFor_ = ListFor::Menu;
  stream_.fetchPlaying();
#endif
}

void LichessActivity::play() {
  if (listFor_ == ListFor::Menu || lichess::rateLimited(rateLimitedUntil_, millis())) return;
  if (!stream_.running()) {
    playWhenChecked_ = true;
    ensureConnected(AfterConnect::MenuCheck);
    return;
  }
  before_.clear();
  before_.reserve(playing_.size());
  for (const lichess::PlayingGame& g : playing_) before_.push_back(g.gameId);
  notice_ = nullptr;
  seekStartedMs_ = millis();
  shownWaitSeconds_ = 0;
  stream_.seek(lichess::kTimeControls[prefs_.timeControl], prefs_.rated);
  show(Phase::Seeking);
}

void LichessActivity::enterGame(const std::string& gameId, const bool white) {
  gameId_ = gameId;
  youAreWhite_ = white;
  initialFen_.clear();
  white_ = lichess::Player{};
  black_ = lichess::Player{};
  state_ = lichess::GameState{};
  chess::setStartPosition(replay_.position);
  replay_.hasLast = false;
  replay_.plies = 0;
  replay_.lastSan[0] = '\0';
  clocks_ = lichess::Clocks{};
  selected_ = -1;
  moveGate_.enter();
  promoFrom_ = -1;
  confirmLeave_ = false;
  confirmResign_ = false;
  connected_ = true;
  claimWinInSeconds_ = -1;
  notice_ = nullptr;
  title_[0] = '\0';
  stream_.watchGame(gameId);
  show(Phase::Game);
}

void LichessActivity::endGame(const lichess::Result& result) {
  result_ = result;
  moveGate_.withdraw();
  confirmLeave_ = false;
  confirmResign_ = false;
  promoFrom_ = -1;
  show(Phase::Result);
}

// --- Input ---------------------------------------------------------------------------

void LichessActivity::loop() {
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) backPressSeen_ = true;

  if (connectOnFirstPass_ != AfterConnect::None) {
    const AfterConnect what = connectOnFirstPass_;
    connectOnFirstPass_ = AfterConnect::None;
    RenderLock lock(*this);
#if !defined(SIMULATOR)
    // PLAY waits from the first paint, not from when the picker returns.
    if (what == AfterConnect::MenuCheck) listFor_ = ListFor::Menu;
#endif
    ensureConnected(what);
    return;
  }

  // Everything below changes what render() reads on the render task.
  bool leave = false;
  {
    RenderLock lock(*this);
    leave = step();
  }
  if (leave) shelf::leave(renderer, mappedInput);
}

bool LichessActivity::step() {
  while (stream_.poll(msg_)) handle(msg_);

  const uint32_t now = millis();
  if (listFor_ == ListFor::AfterSeek && retryListAt_ != 0 && now >= retryListAt_) {
    retryListAt_ = 0;
    stream_.fetchPlaying();
  }
  if (phase_ == Phase::Game && clocksChanged()) requestUpdate();
  if (phase_ == Phase::Menu && lichess::rateLimited(rateLimitedUntil_, now) != shownRateLimited_) requestUpdate();
  if (phase_ == Phase::Seeking) {
    const uint32_t waited = (now - seekStartedMs_) / 1000;
    if (waited != shownWaitSeconds_) {
      shownWaitSeconds_ = waited;
      requestUpdate();
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back) && backPressSeen_) {
    backPressSeen_ = false;
    switch (phase_) {
      case Phase::SignIn:
      case Phase::Menu:
        return true;
      case Phase::Seeking: {
        fui::ActionEvent cancel;
        cancel.action = lichessui::ActionCancel;
        routeAction(cancel);
        return false;
      }
      case Phase::Game:
        // Back answers an open question before it asks one.
        if (confirmResign_ || promoFrom_ >= 0) {
          confirmResign_ = false;
          promoFrom_ = -1;
          selected_ = -1;
        } else {
          confirmLeave_ = !confirmLeave_;
        }
        show(Phase::Game);
        return false;
      case Phase::Result:
        toMenu(nullptr);
        return false;
    }
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return false;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(x);
  input.touchY = static_cast<int16_t>(y);

  if (phase_ == Phase::SignIn && keyboardShown_ && kbGate_.revealed()) {
    const fui::ActionEvent key = kbInteractions_.routePublished(input);
    if (key.action == lichessui::ActionKey) {
      handleKey(key.value);
      return false;
    }
  }
  if (!interactionsReady_) return false;
  const fui::ActionEvent event = interactions_.route(input);
  if (event.action != fui::NO_ACTION) {
    routeAction(event);
    return false;
  }
  if (phase_ == Phase::Game && surfaceRevealed()) tapBoard(x, y);
  return false;
}

void LichessActivity::routeAction(const fui::ActionEvent& event) {
  switch (event.action) {
    case lichessui::ActionPlay:
      play();
      return;
    case lichessui::ActionResume:
      if (!resumeId_.empty()) enterGame(resumeId_, resumeWhite_);
      return;
    case lichessui::ActionTimeControl:
      if (event.value >= 0 && event.value < lichess::kTimeControlCount && event.value != prefs_.timeControl) {
        prefs_.timeControl = static_cast<uint8_t>(event.value);
        savePrefs();
      }
      break;
    case lichessui::ActionRated:
      if ((event.value != 0) != prefs_.rated) {
        prefs_.rated = event.value != 0;
        savePrefs();
      }
      break;
    case lichessui::ActionForget:
      stream_.stop();
      prefs_.token.clear();
      prefs_.username.clear();
      savePrefs();
      notice_ = nullptr;
      firstCheck_ = true;
      show(Phase::SignIn);
      raiseKeyboard();
      return;
    case lichessui::ActionSignIn:
      raiseKeyboard();
      break;
    case lichessui::ActionCancel:
      if (phase_ != Phase::Seeking || listFor_ == ListFor::AfterCancel) return;
      // A match can land just as the seek is cancelled: look once before
      // giving up on it.
      stream_.cancelStream();
      listFor_ = ListFor::AfterCancel;
      retryListAt_ = 0;
      stream_.fetchPlaying();
      return;
    case lichessui::ActionResign:
      confirmResign_ = true;
      break;
    case lichessui::ActionResignYes:
      confirmResign_ = false;
      stream_.command(lichess::CommandKind::Resign, gameId_);
      break;
    case lichessui::ActionResignNo:
      confirmResign_ = false;
      break;
    case lichessui::ActionCancelPromotion:
      promoFrom_ = -1;
      selected_ = -1;
      break;
    case lichessui::ActionAbort:
      stream_.command(lichess::CommandKind::Abort, gameId_);
      return;
    case lichessui::ActionOfferDraw:
    case lichessui::ActionAcceptDraw:
      stream_.command(lichess::CommandKind::DrawYes, gameId_);
      return;
    case lichessui::ActionDeclineDraw:
      stream_.command(lichess::CommandKind::DrawNo, gameId_);
      return;
    case lichessui::ActionClaimWin:
      stream_.command(lichess::CommandKind::ClaimVictory, gameId_);
      return;
    case lichessui::ActionLeaveYes:
      toMenu(nullptr);
      return;
    case lichessui::ActionLeaveNo:
      confirmLeave_ = false;
      break;
    case lichessui::ActionPromote: {
      chess::Move move;
      if (scratch_ && promoFrom_ >= 0 &&
          lichess::isLegalTap(replay_.position, promoFrom_, promoTo_, static_cast<uint8_t>(event.value), *scratch_,
                              move)) {
        promoFrom_ = -1;
        sendMove(move);
        return;
      }
      promoFrom_ = -1;
      selected_ = -1;
      break;
    }
    case lichessui::ActionNewGame:
      playWhenChecked_ = true;
      toMenu(nullptr);
      return;
    case lichessui::ActionMenu:
      toMenu(nullptr);
      return;
    default:
      return;
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::raiseKeyboard() {
  if (!keyboardShown_) {
    keyboardShown_ = true;
    shifted_ = false;
    symbols_ = false;
    kbGate_.arm();
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::handleKey(const int value) {
  if (checkingToken_) return;
  const fui::KeyboardLayout& layout = layoutFor(shifted_, symbols_);
  switch (value) {
    case fui::QWERTY_KEY_SHIFT:
      shifted_ = !shifted_;
      break;
    case fui::QWERTY_KEY_MODE:
      symbols_ = !symbols_;
      shifted_ = false;
      break;
    case fui::QWERTY_KEY_LANG:
      return;
    case fui::QWERTY_KEY_ENTER:
      if (typed_.size() < kMinToken) {
        notice_ = tr(STR_LICHESS_TOO_SHORT);
        break;
      }
      notice_ = nullptr;
      checkingToken_ = true;
      ensureConnected(AfterConnect::CheckToken);
      break;
    case fui::QWERTY_KEY_BACKSPACE:
      if (!typed_.empty()) typed_.pop_back();
      break;
    default: {
      const char* out = fui::keyboardOutputFor(layout, static_cast<int16_t>(value));
      if (out == nullptr || typed_.size() + std::strlen(out) > kMaxToken) return;
      // A token has no spaces; a space typed by mistake would only fail later.
      if (std::strcmp(out, " ") == 0) return;
      typed_ += out;
      if (shifted_ && !symbols_) shifted_ = false;
      break;
    }
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::tapBoard(const int x, const int y) {
  if (!scratch_ || !moveGate_.canMove() || confirmLeave_ || confirmResign_ || promoFrom_ >= 0) return;
  if (lichess::isOver(state_.status) || replay_.position.whiteToMove != youAreWhite_) return;
  const lichessui::BoardGeometry geometry = lichessui::boardGeometryIn(boardRect_);
  const int square = lichessui::squareAt(geometry, x, y, youAreWhite_);
  if (square < 0) return;
  const uint8_t piece = replay_.position.squares[square];
  notice_ = nullptr;
  if (chess::isColour(piece, youAreWhite_)) {
    selected_ = square == selected_ ? -1 : square;
  } else if (selected_ >= 0) {
    if (lichess::needsPromotion(replay_.position, selected_, square, *scratch_)) {
      promoFrom_ = selected_;
      promoTo_ = square;
    } else {
      chess::Move move;
      if (lichess::isLegalTap(replay_.position, selected_, square, chess::Empty, *scratch_, move)) {
        sendMove(move);
        return;
      }
      selected_ = -1;
    }
  } else {
    return;
  }
  interactionsReady_ = false;
  requestUpdate();
}

void LichessActivity::sendMove(const chess::Move& move) {
  char uci[6];
  lichess::moveToUci(move, uci);
  pendingPosition_ = replay_.position;
  chess::Undo undo;
  chess::makeMove(pendingPosition_, move, undo);
  moveGate_.sent(replay_.plies);
  selected_ = -1;
  stream_.command(lichess::CommandKind::Move, gameId_, uci);
  interactionsReady_ = false;
  requestUpdate();
}

uint32_t LichessActivity::surfaceMeaning() const {
  return static_cast<uint32_t>(replay_.plies) << 8 | static_cast<uint32_t>(selected_ + 1) |
         (moveGate_.pending() ? 1u << 31 : 0u);
}

// --- Drawing ---------------------------------------------------------------------------

bool LichessActivity::clocksChanged() {
  const uint32_t now = millis();
  if (lichess::claimWinLeft(claimWinInSeconds_, goneAtMs_, now) != shownClaimWin_) return true;
  char white[8];
  char black[8];
  lichess::formatClock(clocks_.remaining(true, now), white);
  lichess::formatClock(clocks_.remaining(false, now), black);
  // Tenths would ask for ten paints a second; the panel gets one a second.
  if (std::strchr(white, '.') != nullptr || std::strchr(black, '.') != nullptr) {
    if (now - lastTenthsPaintMs_ < 1000) return false;
    lastTenthsPaintMs_ = now;
  }
  return std::strcmp(white, shownClocks_[0]) != 0 || std::strcmp(black, shownClocks_[1]) != 0;
}

void LichessActivity::fillGameModel(lichessui::GameModel& model) {
  const uint32_t now = millis();
  const lichess::Player& you = youAreWhite_ ? white_ : black_;
  const lichess::Player& them = youAreWhite_ ? black_ : white_;
  model.title = title_;
  model.topName = them.name.empty() ? "LICHESS AI" : them.name.c_str();
  model.topRating = them.rating;
  model.topProvisional = them.provisional;
  model.bottomName = you.name.empty() ? prefs_.username.c_str() : you.name.c_str();
  model.bottomRating = you.rating;
  model.bottomProvisional = you.provisional;
  lichess::formatClock(clocks_.remaining(!youAreWhite_, now), model.topClock);
  lichess::formatClock(clocks_.remaining(youAreWhite_, now), model.bottomClock);
  std::memcpy(shownClocks_[0], youAreWhite_ ? model.bottomClock : model.topClock, 8);
  std::memcpy(shownClocks_[1], youAreWhite_ ? model.topClock : model.bottomClock, 8);
  model.bottomToMove = replay_.position.whiteToMove == youAreWhite_;
  model.lastSan = replay_.lastSan;
  model.connected = connected_;
  model.draw = lichess::drawStateFor(state_, youAreWhite_);
  model.canAbort = replay_.plies < 2;
  model.claimWinInSeconds = lichess::claimWinLeft(claimWinInSeconds_, goneAtMs_, now);
  shownClaimWin_ = model.claimWinInSeconds;
  model.pendingMove = moveGate_.pending();
  model.notice = notice_;
  model.confirmLeave = confirmLeave_;
  model.confirmResign = confirmResign_;
  model.choosingPromotion = promoFrom_ >= 0;
}

void LichessActivity::drawBoard(const fui::Rect& area, const chess::Position& position,
                                const bool showSelection) const {
  const lichessui::BoardGeometry geometry = lichessui::boardGeometryIn(area);
  const int size = geometry.squareSize;
  const int pieceSize = size >= chessart::kPieceSize ? chessart::kPieceSize : chessart::kSmallPieceSize;
  for (int square = 0; square < 64; ++square) {
    const fui::Rect r = lichessui::squareRect(geometry, square, youAreWhite_);
    // Dark squares dithered, never solid, as CHESS does: solid fills ghost.
    const bool dark = (((square & 7) + (square >> 3)) & 1) == 0;
    if (dark) renderer.fillRectDither(r.x, r.y, size, size, LightGray);
    const uint8_t piece = position.squares[square];
    if (piece != chess::Empty) {
      const int inset = (size - pieceSize) / 2;
      drawPieceAt(renderer, piece, pieceSize, r.x + inset, r.y + inset);
    }
    const bool last = replay_.hasLast && (square == replay_.last.from || square == replay_.last.to);
    if (last) renderer.drawRect(r.x + 1, r.y + 1, size - 2, size - 2, 2, true);
    if (showSelection && square == selected_) renderer.drawRect(r.x, r.y, size, size, 4, true);
  }
  renderer.drawRect(geometry.originX - 2, geometry.originY - 2, size * 8 + 4, size * 8 + 4, 2, true);
}

fui::Rect LichessActivity::keyboardRect() const {
  return toybox::searchKeyboardRect(renderer, layoutFor(shifted_, symbols_));
}

void LichessActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::proseMenuFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);
  switch (phase_) {
    case Phase::SignIn: {
      lichessui::SignInModel model;
      model.typed = typed_.c_str();
      model.error = notice_;
      model.checking = checkingToken_;
      lichessui::buildSignIn(screen, model);
      break;
    }
    case Phase::Menu: {
      lichessui::MenuModel model;
      model.username = prefs_.username.c_str();
      model.timeControl = prefs_.timeControl;
      model.rated = prefs_.rated;
      model.resumeAvailable = !resumeId_.empty();
      model.checking = listFor_ == ListFor::Menu;
      model.playBlocked = lichess::rateLimited(rateLimitedUntil_, millis());
      shownRateLimited_ = model.playBlocked;
      model.notice = notice_;
      lichessui::buildMenu(screen, model);
      break;
    }
    case Phase::Seeking: {
      lichessui::SeekingModel model;
      model.timeControl = prefs_.timeControl;
      model.rated = prefs_.rated;
      model.waitedSeconds = shownWaitSeconds_;
      lichessui::buildSeeking(screen, model);
      break;
    }
    case Phase::Game: {
      lichessui::GameModel model;
      fillGameModel(model);
      const lichessui::BuiltGame built = lichessui::buildGame(screen, model);
      boardRect_ = built.board;
      drawBoard(built.board, moveGate_.pending() ? pendingPosition_ : replay_.position, !moveGate_.pending());
      break;
    }
    case Phase::Result: {
      lichessui::ResultModel model;
      model.result = result_;
      const lichess::Player& them = youAreWhite_ ? black_ : white_;
      model.opponent = them.name.c_str();
      const fui::Rect left = lichessui::buildResult(screen, model);
      if (left.height > 8 * 16) drawBoard(left, replay_.position, false);
      break;
    }
  }
  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "Lichess");
  if (phase_ == Phase::SignIn && keyboardShown_) {
    toybox::drawSearchKeyboard(renderer, layoutFor(shifted_, symbols_), symbols_, lichessui::ActionKey,
                               kbInteractions_);
    kbGate_.markBuilt();
  }
  renderer.displayBuffer();
}

// --- The simulator's demo seam ------------------------------------------------------------

#if defined(SIMULATOR)
bool LichessActivity::loadDemo() {
  constexpr char kDemoPath[] = "/.crosspoint/lichess-demo.ndjson";
  std::string text;
  if (!Storage.exists(kDemoPath) || !Storage.readFileToString(kTag, kDemoPath, 64 * 1024, text)) return false;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    if (end > start) demoLines_.emplace_back(text, start, end - start);
    start = end + 1;
  }
  if (demoLines_.empty()) return false;
  // The demo plays as whoever the saved username is, else as white.
  gameId_ = "demo";
  phase_ = Phase::Game;
  const lichess::Event first = lichess::parseEvent(demoLines_[0].data(), demoLines_[0].size());
  youAreWhite_ =
      first.type != lichess::EventType::GameFull || prefs_.username.empty() || first.full.black.name != prefs_.username;
  // How far into the file to play: CROSSPLAY_LICHESS_DEMO_LINES, else line one.
  const char* wanted = std::getenv("CROSSPLAY_LICHESS_DEMO_LINES");
  const size_t lines = wanted != nullptr && std::atoi(wanted) > 0 ? static_cast<size_t>(std::atoi(wanted)) : 1;
  for (size_t i = 0; i < lines && i < demoLines_.size(); ++i) {
    handleEvent(lichess::parseEvent(demoLines_[i].data(), demoLines_[i].size()));
  }
  return true;
}
#endif
