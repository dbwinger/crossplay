#pragma once

// The LICHESS network workers.
//
// Two FreeRTOS tasks, so the main loop never waits on the network:
//  - the stream worker holds the one long request (a seek, or a game's NDJSON
//    stream), reconnecting a dropped game with backoff;
//  - the command worker sends moves and the game actions, and fetches the
//    games list and the account, on a client that stays connected between
//    requests.
// A game needs both at once: the stream never ends while a move is sent.
//
// Everything the workers touch lives in a heap block they share with this
// object, so a worker that cannot be stopped in time is left parked rather than
// deleted mid-run, and never reads a destroyed activity.
//
// Results come back as StreamMsg through poll(), on the main loop only.
// The token is never logged.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "LichessCore.h"

namespace lichess {

enum class CommandKind : uint8_t { Move, Resign, Abort, DrawYes, DrawNo, ClaimVictory };

struct StreamMsg {
  enum class Kind : uint8_t {
    GameEvent,      // event: one parsed line of the game stream
    GameEnded,      // the game stream closed because the game is over
    SeekEnded,      // the seek stream closed cleanly: matched or expired
    SeekFailed,     // httpStatus (-1 for a transport failure), text from Lichess
    Playing,        // playing: the games list
    PlayingFailed,  // httpStatus
    Account,        // text: the username
    AccountFailed,  // httpStatus
    CommandFailed,  // command, httpStatus, text
    Connection,     // connected: the game stream dropped or came back
    AuthFailed,     // a 401: the token is no good
    RateLimited,    // a 429: wait a minute before the next request
  };
  Kind kind = Kind::GameEvent;
  Event event;
  CommandKind command = CommandKind::Move;
  int httpStatus = 0;
  std::vector<PlayingGame> playing;
  std::string text;
  bool connected = false;
};

class Stream {
 public:
  Stream() = default;
  ~Stream() { stop(); }
  Stream(const Stream&) = delete;
  Stream& operator=(const Stream&) = delete;

  // Starts both workers with this token. False when the device has no room for
  // them (logged); the app then shows its connection error.
  bool start(const std::string& token);
  // Ends any request and both workers. Waits up to a few seconds.
  void stop();
  bool running() const { return shared_ != nullptr; }

  // The stream worker: one of these at a time; a new one ends the last.
  void watchGame(const std::string& gameId);
  void seek(const TimeControl& timeControl, bool rated);
  void cancelStream();

  // The command worker, in the order asked. `gameId` is needed by moves and
  // actions; `uci` by moves only.
  void command(CommandKind kind, const std::string& gameId, const char* uci = "");
  void fetchPlaying();
  void fetchAccount();

  // The next result, if any. Main loop only.
  bool poll(StreamMsg& out);

  struct Shared;

 private:
  std::shared_ptr<Shared> shared_;
};

}  // namespace lichess
