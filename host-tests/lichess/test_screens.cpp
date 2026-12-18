// LICHESS's screens, built against the real font cuts: what each one draws,
// what it makes tappable, and that nothing it says is cut short or lands off
// the panel.

#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/apps_local/ui/fonts/toybox_14.h"
#include "../../src/apps_local/ui/fonts/toybox_20.h"
#include "../../src/apps_local/ui/fonts/toybox_30.h"
#include "../fittedtitle/real_target.h"
#include "LichessScreens.h"

static int checks = 0;
static int failures = 0;

static void check(const bool ok, const std::string& what) {
  ++checks;
  if (ok) return;
  ++failures;
  std::printf("  FAIL: %s\n", what.c_str());
}

namespace {

fui::DeviceContext device() {
  fui::DeviceContext ctx;
  ctx.width = 480;
  ctx.height = 800;
  ctx.hasTouch = true;
  return ctx;
}

const fitted::Faces kAppFaces{&toybox_14, &toybox_20, &toybox_30};

struct Built {
  Built() : target(kAppFaces) {}
  fitted::RealTarget target;
  toybox::Interactions interactions;
  fui::InputSnapshot noInput{};

  fui::ActionEvent tap(const int x, const int y) {
    fui::InputSnapshot input;
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(x);
    input.touchY = static_cast<int16_t>(y);
    return interactions.route(input);
  }

  const fui::Interaction* find(const fui::ActionId action, const int16_t value = -1) const {
    for (size_t i = 0; i < interactions.count(); ++i) {
      const fui::Interaction& it = interactions.data()[i];
      if (it.action == action && (value < 0 || it.value == value)) return &it;
    }
    return nullptr;
  }

  bool routes(const fui::ActionId action, const int16_t value = -1) {
    const fui::Interaction* hit = find(action, value);
    if (!hit) return false;
    const fui::ActionEvent e = tap(hit->rect.x + hit->rect.width / 2, hit->rect.y + hit->rect.height / 2);
    return e.action == action && (value < 0 || e.value == value);
  }

  bool drew(const char* text) const {
    for (const fitted::TextRun& run : target.texts) {
      if (run.drawn.find(text) != std::string::npos) return true;
    }
    return false;
  }

  void sound(const std::string& where) const {
    const fui::Rect panel = fui::makeRect(0, 0, 480, 800);
    for (const fitted::TextRun& run : target.texts) {
      check(!run.cut(), where + " cuts \"" + run.asked + "\"");
      const bool on = run.rect.x >= panel.x && run.rect.y >= panel.y && run.rect.right() <= panel.right() &&
                      run.rect.bottom() <= panel.bottom();
      check(on, where + ": \"" + run.asked + "\" lands off the panel");
    }
    check(!interactions.overflowed(), where + " overflows the interaction table");
  }
};

lichessui::MenuModel menu() {
  lichessui::MenuModel m;
  m.username = "DarylTheMagnificent";
  m.timeControl = 2;
  m.rated = true;
  return m;
}

void testMenuShowsResumeOnlyWhenAvailable() {
  for (const bool resume : {false, true}) {
    Built b;
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    lichessui::MenuModel m = menu();
    m.resumeAvailable = resume;
    m.notice = "NO OPPONENT FOUND. TRY AGAIN?";
    lichessui::buildMenu(screen, m);
    b.sound(resume ? "menu with resume" : "menu");
    check(b.routes(lichessui::ActionResume) == resume, "menu: RESUME only when a game is running");
    check(b.routes(lichessui::ActionPlay), "menu: PLAY is tappable");
    check(b.routes(lichessui::ActionTimeControl, 0) && b.routes(lichessui::ActionTimeControl, 3),
          "menu: every time control is tappable");
    check(b.routes(lichessui::ActionRated), "menu: the rated switch is tappable");
    check(b.routes(lichessui::ActionForget), "menu: FORGET TOKEN is tappable");
    check(b.drew("15+10") && b.drew("30+0"), "menu: time controls drawn");
    check(b.drew("DarylTheMagnificent"), "menu: the username is shown");
  }
}

void testMenuPlayBlockedWhileChecking() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  lichessui::MenuModel m = menu();
  m.checking = true;
  lichessui::buildMenu(screen, m);
  b.sound("menu checking");
  check(b.find(lichessui::ActionPlay) == nullptr, "menu: PLAY waits while the games list is checked");
  Built c;
  toybox::Frame frame2(c.target, device(), c.noInput, c.interactions);
  toybox::Screen screen2(frame2);
  m.checking = false;
  m.playBlocked = true;
  lichessui::buildMenu(screen2, m);
  check(c.find(lichessui::ActionPlay) == nullptr, "menu: PLAY waits out a rate limit");
}

lichessui::GameModel game() {
  lichessui::GameModel m;
  m.topName = "MagnusTheSecondCousin";
  m.topRating = 1622;
  m.topProvisional = true;
  m.bottomName = "DarylTheMagnificent";
  m.bottomRating = 1500;
  std::snprintf(m.topClock, sizeof(m.topClock), "%s", "10:00");
  std::snprintf(m.bottomClock, sizeof(m.bottomClock), "%s", "9.8");
  m.bottomToMove = true;
  m.lastSan = "exd8=Q+";
  m.title = "15+10 RATED";
  return m;
}

lichessui::BuiltGame buildGame(Built& b, const lichessui::GameModel& m) {
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  return lichessui::buildGame(screen, m);
}

void testGameNormal() {
  Built b;
  const lichessui::BuiltGame built = buildGame(b, game());
  b.sound("game");
  check(b.routes(lichessui::ActionResign) && b.routes(lichessui::ActionOfferDraw), "game: RESIGN and OFFER DRAW");
  check(b.find(lichessui::ActionAbort) == nullptr, "game: no ABORT once moves are made");
  check(b.drew("10:00") && b.drew("9.8"), "game: both clocks drawn");
  check(b.drew("exd8=Q+"), "game: the last move is shown");
  check(built.board.width >= 8 * 40 && built.board.width == built.board.height, "game: a square board of size");
  check(built.board.x >= 0 && built.board.right() <= 480 && built.board.bottom() <= 800, "game: board on the panel");
}

// A sixteen-letter name keeps its rating whole beside a five-figure clock.
void testGameKeepsRatings() {
  Built b;
  lichessui::GameModel m = game();
  m.topName = "KnightRider_1990";
  std::snprintf(m.topClock, sizeof(m.topClock), "%s", "30:00");
  buildGame(b, m);
  b.sound("game, long name");
  check(b.drew("1622?"), "game: the opponent's rating is not cut");
  check(b.drew("30:00"), "game: a thirty-minute clock fits");
}

void testGameShowsDrawBandOnlyOnOffer() {
  Built b;
  lichessui::GameModel m = game();
  m.draw.opponentOffers = true;
  buildGame(b, m);
  b.sound("game with a draw offer");
  check(b.routes(lichessui::ActionAcceptDraw) && b.routes(lichessui::ActionDeclineDraw),
        "game: ACCEPT and DECLINE on an offer");
  Built c;
  buildGame(c, game());
  check(c.find(lichessui::ActionAcceptDraw) == nullptr && c.find(lichessui::ActionDeclineDraw) == nullptr,
        "game: no ACCEPT without an offer");
  Built d;
  lichessui::GameModel mine = game();
  mine.draw.youOffered = true;
  buildGame(d, mine);
  check(d.find(lichessui::ActionOfferDraw) == nullptr && d.drew("DRAW OFFERED"),
        "game: your own offer shows and cannot be sent twice");
}

void testGameAbortOnlyBeforeFirstMove() {
  Built b;
  lichessui::GameModel m = game();
  m.canAbort = true;
  buildGame(b, m);
  check(b.routes(lichessui::ActionAbort), "game: ABORT before your first move");
  check(b.find(lichessui::ActionResign) == nullptr, "game: no RESIGN while ABORT is offered");
}

void testGameClaimWinOnlyWhenZero() {
  for (const int seconds : {-1, 5, 0}) {
    Built b;
    lichessui::GameModel m = game();
    m.claimWinInSeconds = seconds;
    buildGame(b, m);
    b.sound("game, opponent gone");
    check((b.find(lichessui::ActionClaimWin) != nullptr) == (seconds == 0), "game: CLAIM WIN only at zero");
  }
}

void testGameConfirmLeaveAndPromotion() {
  Built b;
  lichessui::GameModel m = game();
  m.confirmLeave = true;
  buildGame(b, m);
  b.sound("game, leaving");
  check(b.routes(lichessui::ActionLeaveYes) && b.routes(lichessui::ActionLeaveNo), "game: LEAVE and STAY");
  check(b.find(lichessui::ActionResign) == nullptr, "game: no RESIGN under the leave question");

  Built c;
  lichessui::GameModel p = game();
  p.choosingPromotion = true;
  buildGame(c, p);
  c.sound("game, promotion");
  check(c.routes(lichessui::ActionPromote, 5) && c.routes(lichessui::ActionPromote, 2), "game: queen and knight");
  check(c.routes(lichessui::ActionPromote, 4) && c.routes(lichessui::ActionPromote, 3), "game: rook and bishop");
}

void testGameDisconnectedAndPending() {
  Built b;
  lichessui::GameModel m = game();
  m.connected = false;
  m.pendingMove = true;
  buildGame(b, m);
  b.sound("game, reconnecting");
  check(b.drew("RECONNECTING"), "game: a lost connection is shown");

  Built c;
  lichessui::GameModel n = game();
  n.notice = "LICHESS REFUSED THAT MOVE";
  buildGame(c, n);
  c.sound("game, notice");
  check(c.drew("LICHESS REFUSED THAT MOVE"), "game: a notice takes the status line");
  check(!c.drew("exd8=Q+"), "game: the notice replaces the last move");
}

void testSquareAtRoundTrips() {
  const lichessui::BoardGeometry g = lichessui::boardGeometryIn(fui::makeRect(16, 100, 448, 460));
  check(g.squareSize == 56, "geometry: 448 wide makes 56px squares");
  bool all = true;
  for (const bool whiteAtBottom : {true, false}) {
    for (int square = 0; square < 64; ++square) {
      const fui::Rect r = lichessui::squareRect(g, square, whiteAtBottom);
      all = all && lichessui::squareAt(g, r.x + r.width / 2, r.y + r.height / 2, whiteAtBottom) == square;
    }
  }
  check(all, "geometry: every square's centre maps back to it, both ways up");
  check(lichessui::squareAt(g, 5, 200, true) == -1 && lichessui::squareAt(g, 200, 99, true) == -1,
        "geometry: off the board is -1");
  const fui::Rect a1 = lichessui::squareRect(g, 0, true);
  check(a1.y > lichessui::squareRect(g, 56, true).y, "geometry: a1 at the bottom with white below");
}

void testResultAbortedOffersNewGame() {
  const lichess::Outcome outcomes[] = {lichess::Outcome::Won, lichess::Outcome::Lost, lichess::Outcome::Drawn,
                                       lichess::Outcome::Aborted};
  for (const lichess::Outcome outcome : outcomes) {
    Built b;
    toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
    toybox::Screen screen(frame);
    lichessui::ResultModel m;
    m.result.outcome = outcome;
    m.result.status = lichess::Status::InsufficientMaterialClaim;
    m.opponent = "MagnusTheSecondCousin";
    lichessui::buildResult(screen, m);
    b.sound("result");
    check(b.routes(lichessui::ActionNewGame) && b.routes(lichessui::ActionMenu), "result: NEW GAME and MENU");
  }
}

void testResultTextEveryStatus() {
  bool all = true;
  for (int s = 0; s <= static_cast<int>(lichess::Status::VariantEnd); ++s) {
    const char* reason = lichessui::reasonText(static_cast<lichess::Status>(s));
    all = all && reason != nullptr;
  }
  check(all, "result: every status has a reason line");
  lichess::Result won;
  won.outcome = lichess::Outcome::Won;
  check(std::strcmp(lichessui::outcomeText(won), "YOU WON") == 0, "result: YOU WON");
}

void testSignInAndSeeking() {
  Built b;
  toybox::Frame frame(b.target, device(), b.noInput, b.interactions);
  toybox::Screen screen(frame);
  lichessui::SignInModel m;
  m.typed = "lip_AbCdEfGhIjKlMnOpQrSt";
  m.error = "LICHESS DID NOT ACCEPT THAT TOKEN.";
  const fui::Rect keyboardTop = lichessui::buildSignIn(screen, m);
  b.sound("sign in");
  check(b.drew("lip_AbCdEfGhIjKlMnOpQrSt"), "sign in: the typed token is shown");
  check(b.drew("API ACCESS TOKENS"), "sign in: the steps are shown");
  check(keyboardTop.y > 300 && keyboardTop.y < 800, "sign in: room is left for the keyboard");

  Built c;
  toybox::Frame frame2(c.target, device(), c.noInput, c.interactions);
  toybox::Screen screen2(frame2);
  lichessui::SeekingModel s;
  s.timeControl = 3;
  s.rated = false;
  s.waitedSeconds = 75;
  lichessui::buildSeeking(screen2, s);
  c.sound("seeking");
  check(c.routes(lichessui::ActionCancel), "seeking: CANCEL");
  check(c.drew("30+0") && c.drew("1:15"), "seeking: the time control and the wait");
}

}  // namespace

void testGameResignAsksFirst() {
  Built b;
  lichessui::GameModel m = game();
  m.confirmResign = true;
  buildGame(b, m);
  b.sound("game, resigning");
  check(b.routes(lichessui::ActionResignYes) && b.routes(lichessui::ActionResignNo), "game: RESIGN asks first");
  check(b.find(lichessui::ActionResign) == nullptr && b.find(lichessui::ActionOfferDraw) == nullptr,
        "game: only the question's two answers");
  check(b.drew("RESIGN THIS GAME?"), "game: the question is said");
}

void testGamePromotionCanBeCancelled() {
  Built b;
  lichessui::GameModel m = game();
  m.choosingPromotion = true;
  buildGame(b, m);
  b.sound("game, promotion with cancel");
  check(b.routes(lichessui::ActionCancelPromotion), "game: a promotion can be taken back");
}

int main() {
  testMenuShowsResumeOnlyWhenAvailable();
  testMenuPlayBlockedWhileChecking();
  testGameNormal();
  testGameKeepsRatings();
  testGameShowsDrawBandOnlyOnOffer();
  testGameAbortOnlyBeforeFirstMove();
  testGameClaimWinOnlyWhenZero();
  testGameConfirmLeaveAndPromotion();
  testGameResignAsksFirst();
  testGamePromotionCanBeCancelled();
  testGameDisconnectedAndPending();
  testSquareAtRoundTrips();
  testResultAbortedOffersNewGame();
  testResultTextEveryStatus();
  testSignInAndSeeking();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
