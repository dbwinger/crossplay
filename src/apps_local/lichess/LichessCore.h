#pragma once

// LICHESS rules and decisions: what the Board API sends, the board it
// describes, the clocks, the result, and the choices the activity makes on
// them.
//
// Freestanding C++17 on purpose: no Arduino, no ArduinoJson, no TLS, no
// renderer, no card. That is what lets host-tests/lichess feed it real lines
// from lichess.org and check every decision without a device or a network.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../chess/ChessCore.h"

namespace lichess {

// --- NDJSON lines -------------------------------------------------------------

// Cuts a byte stream into lines, holding at most one partial line in a
// caller-owned buffer. Empty lines (Lichess's keep-alives) are skipped. A line
// longer than capacity - 1 is dropped whole, up to its newline, and counted:
// a cut-off JSON line is worth nothing, and the next one is still good.
class LineSplitter {
 public:
  LineSplitter(char* buffer, const size_t capacity) : buffer_(buffer), capacity_(capacity) {}

  // Calls onLine(const char* line, size_t len) for each complete line.
  template <class F>
  void feed(const uint8_t* data, const size_t len, F&& onLine) {
    for (size_t i = 0; i < len; ++i) {
      const char c = static_cast<char>(data[i]);
      if (c == '\n') {
        if (overflowed_) {
          ++dropped_;
        } else if (length_ > 0) {
          buffer_[length_] = '\0';
          onLine(static_cast<const char*>(buffer_), length_);
        }
        length_ = 0;
        overflowed_ = false;
        continue;
      }
      if (overflowed_ || c == '\r') continue;
      if (length_ + 1 >= capacity_) {
        overflowed_ = true;
        continue;
      }
      buffer_[length_++] = c;
    }
  }

  // Forgets any partial line, as when a stream is reopened.
  void reset() {
    length_ = 0;
    overflowed_ = false;
  }

  uint32_t droppedLines() const { return dropped_; }

 private:
  char* buffer_;
  size_t capacity_;
  size_t length_ = 0;
  bool overflowed_ = false;
  uint32_t dropped_ = 0;
};

// --- Events -------------------------------------------------------------------

enum class Status : uint8_t {
  Created,
  Started,
  Aborted,
  Mate,
  Resign,
  Stalemate,
  Timeout,
  Draw,
  OutOfTime,
  Cheat,
  NoStart,
  UnknownFinish,
  InsufficientMaterialClaim,
  VariantEnd,
};

// Unknown names map to UnknownFinish: a status this app has never heard of is
// still a game that is over.
Status parseStatus(const std::string& name);

enum class Side : uint8_t { None, White, Black };

struct GameState {
  std::string moves;  // every move so far, UCI, space-separated
  int32_t wtimeMs = 0;
  int32_t btimeMs = 0;
  int32_t wincMs = 0;
  int32_t bincMs = 0;
  Status status = Status::Created;
  Side winner = Side::None;
  bool wdraw = false;
  bool bdraw = false;
};

struct Player {
  std::string name;  // empty for the Lichess AI
  int rating = 0;
  bool provisional = false;
};

struct GameFull {
  std::string id;
  bool standard = true;
  bool rated = false;
  int32_t initialMs = 0;
  int32_t incrementMs = 0;
  Player white;
  Player black;
  std::string initialFen;  // empty for "startpos"
  GameState state;
};

enum class EventType : uint8_t { GameFull, GameState, OpponentGone, ChatLine, Unknown, Malformed };

struct Event {
  EventType type = EventType::Malformed;
  GameFull full;               // GameFull only
  GameState state;             // GameState only
  bool gone = false;           // OpponentGone only
  int claimWinInSeconds = -1;  // OpponentGone only; -1 when Lichess gave none
};

// One line of the board game stream.
Event parseEvent(const char* line, size_t len);

// --- REST answers -------------------------------------------------------------

struct PlayingGame {
  std::string gameId;
  bool white = true;
  std::string speed;  // "rapid", "classical", "correspondence", ...
  bool standard = true;
  bool isMyTurn = false;
};

// GET /api/account/playing.
bool parsePlaying(const std::string& json, std::vector<PlayingGame>& out);

// GET /api/account: the display name.
bool parseAccount(const std::string& json, std::string& username);

// --- The board ------------------------------------------------------------------
// Every function here that generates moves takes a caller-owned MoveList
// (~1KB), which must not live on a task stack.

// Matches a UCI move against the legal moves of `position`. Castling is
// accepted both as the king's two-square step ("e1g1") and as king-to-rook
// ("e1h1"), which Lichess may send for Chess960 compatibility. False when no
// legal move matches.
bool uciToMove(const chess::Position& position, const char* uci, size_t len, chess::MoveList& scratch,
               chess::Move& out);

// "e2e4", "e7e8q". Castling is written as the king's two-square step.
void moveToUci(const chess::Move& move, char out[6]);

struct Replay {
  chess::Position position;
  chess::Move last{};
  bool hasLast = false;
  int plies = 0;
  char lastSan[10] = {};
};

// Rebuilds the board from the game's first position (`initialFen`, empty for
// the standard start) and every move so far. Returns false and leaves `out`
// untouched when the FEN or any move does not apply: the caller keeps showing
// the last board that made sense.
bool replayMoves(const std::string& initialFen, const std::string& moves, chess::MoveList& scratch, Replay& out);

// True when moving from `from` to `to` (with `promotion`, a piece type or
// Empty) is legal for the side to move; `out` is that move.
bool isLegalTap(const chess::Position& position, int from, int to, uint8_t promotion, chess::MoveList& scratch,
                chess::Move& out);

// True when from-to is a legal pawn move onto the last rank, so the player has
// to pick a piece before it can be sent.
bool needsPromotion(const chess::Position& position, int from, int to, chess::MoveList& scratch);

// --- Clocks -------------------------------------------------------------------

// Lichess's figures counted down locally between its messages. Each gameState
// replaces the reckoning outright, so drift never builds up.
struct Clocks {
  int32_t whiteMs = 0;
  int32_t blackMs = 0;
  bool whiteToMove = true;
  bool running = false;
  uint32_t stampMs = 0;

  // Lichess starts the clock only once both sides have moved, and stops it when
  // the game ends.
  void reset(const GameState& state, bool whiteToMoveNow, int plies, uint32_t nowMs);
  // Never below zero: at zero the clock waits for Lichess to call the flag.
  int32_t remaining(bool white, uint32_t nowMs) const;
};

// "10:00", "0:59", then tenths under ten seconds: "9.8". Fits 8 bytes.
void formatClock(int32_t ms, char out[8]);

// --- Results and offers ----------------------------------------------------------

bool isOver(Status status);

enum class Outcome : uint8_t { Won, Lost, Drawn, Aborted };

struct Result {
  Outcome outcome = Outcome::Drawn;
  Status status = Status::UnknownFinish;
};

// Read from your side. Aborted and NoStart are Aborted whatever `winner` says;
// any other status with no winner is a draw.
Result resultFor(const GameState& state, bool youAreWhite);

struct DrawState {
  bool opponentOffers = false;
  bool youOffered = false;
};

DrawState drawStateFor(const GameState& state, bool youAreWhite);

// --- Seeks and the games list ------------------------------------------------------

struct TimeControl {
  uint8_t minutes;
  uint8_t increment;
};

// All four are rapid or classical, which the Board API allows for seeks.
constexpr TimeControl kTimeControls[4] = {{10, 0}, {10, 5}, {15, 10}, {30, 0}};
constexpr int kTimeControlCount = 4;

enum class SeekVerdict : uint8_t { Found, RetryList, Expired };

// After a seek stream closes: a standard rapid or classical game that was not
// in `before` is the one the seek made. Otherwise ask again while attempt < 2
// (the list can lag the pairing by a moment), then call it expired.
SeekVerdict seekVerdict(const std::vector<std::string>& before, const std::vector<PlayingGame>& now, int attempt,
                        std::string& gameId);

// The first standard, real-time (not correspondence) game, or nullptr.
const PlayingGame* runningRealtime(const std::vector<PlayingGame>& games);

// --- Saved settings ------------------------------------------------------------------

struct Prefs {
  std::string token;
  std::string username;
  uint8_t timeControl = 0;  // index into kTimeControls
  bool rated = true;
};

bool parsePrefs(const std::string& json, Prefs& out);
std::string prefsToJson(const Prefs& prefs);

// --- Reconnecting ------------------------------------------------------------------------

// 1 s, 2 s, 5 s, then 10 s for every later attempt.
struct Backoff {
  int step = 0;
  uint32_t nextDelayMs();
  void reset() { step = 0; }
};

// --- Playing safely -------------------------------------------------------------

// Whether the board on screen may be moved on: only once it shows Lichess's
// position, and never while a move of ours is still on its way.
class MoveGate {
 public:
  void enter();
  // A gameState arrived; `ok` is whether its move list replayed.
  void replayed(bool ok, int plies);
  void sent(int plies);
  // The move was refused or rate-limited, so it never reached the board.
  void withdraw();
  bool pending() const { return pending_; }
  bool canMove() const { return synced_ && !pending_; }

 private:
  bool synced_ = false;
  bool pending_ = false;
  int pendingPlies_ = 0;
};

// Seconds until the absent opponent's game can be claimed, or -1 when nobody is gone.
int claimWinLeft(int claimWinInSeconds, uint32_t goneAtMs, uint32_t nowMs);

// Whether a 429's minute is still running; `untilMs` 0 means none was received.
bool rateLimited(uint32_t untilMs, uint32_t nowMs);

// What a failed games-list fetch does: a seek's end goes back to the menu, the
// menu only says so. Calling the menu again from the menu would fetch again.
enum class ListFailure : uint8_t { Ignore, Notice, BackToMenu };
ListFailure listFailure(bool afterSeek, bool onMenu);

}  // namespace lichess
