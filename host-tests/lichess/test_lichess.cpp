// The LICHESS core: what the Board API sends, the board it describes, the
// clocks, the result, and the decisions the activity takes on them.
//
// The fixtures are the shapes lichess.org sends (field order, omitted
// booleans, a "startpos" initialFen), taken from the API's own examples.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/apps_local/lichess/LichessCore.h"
#include "../../src/apps_local/lichess/LichessJson.h"

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* name) {
  ++checksRun;
  if (!condition) {
    ++checksFailed;
    std::printf("FAIL: %s\n", name);
  }
}

lichess::Event eventOf(const char* line) { return lichess::parseEvent(line, std::strlen(line)); }

// --- Task 2: lines and events ----------------------------------------------

void testSplitterJoinsAcrossChunks() {
  char buffer[64];
  lichess::LineSplitter splitter(buffer, sizeof(buffer));
  std::vector<std::string> lines;
  const auto collect = [&lines](const char* line, const size_t len) { lines.emplace_back(line, len); };
  const char first[] = "{\"a\":1}\n{\"b\"";
  const char second[] = ":2}\n\n";
  splitter.feed(reinterpret_cast<const uint8_t*>(first), std::strlen(first), collect);
  splitter.feed(reinterpret_cast<const uint8_t*>(second), std::strlen(second), collect);
  check(lines.size() == 2, "splitter: two lines, the keep-alive skipped");
  check(lines.size() == 2 && lines[0] == "{\"a\":1}", "splitter: first line whole");
  check(lines.size() == 2 && lines[1] == "{\"b\":2}", "splitter: line joined across chunks");
}

void testSplitterDropsOverlongLine() {
  char buffer[16];
  lichess::LineSplitter splitter(buffer, sizeof(buffer));
  std::vector<std::string> lines;
  const auto collect = [&lines](const char* line, const size_t len) { lines.emplace_back(line, len); };
  const std::string longLine(40, 'x');
  const std::string input = longLine + "\n{\"ok\":1}\n";
  // Fed in small pieces, so the overflow happens mid-chunk and across chunks.
  for (size_t i = 0; i < input.size(); i += 7) {
    const size_t n = std::min<size_t>(7, input.size() - i);
    splitter.feed(reinterpret_cast<const uint8_t*>(input.data() + i), n, collect);
  }
  check(lines.size() == 1 && lines[0] == "{\"ok\":1}", "splitter: overlong line dropped whole, next kept");
  check(splitter.droppedLines() == 1, "splitter: counts the dropped line");
}

constexpr char kGameFull[] =
    R"({"type":"gameFull","id":"5IrD6Gzz","variant":{"key":"standard","name":"Standard","short":"Std"},)"
    R"("clock":{"initial":600000,"increment":0},"speed":"rapid","perf":{"name":"Rapid"},"rated":true,)"
    R"("createdAt":1523825103562,"white":{"id":"alice","name":"Alice","title":null,"rating":1500},)"
    R"("black":{"id":"bob","name":"Bob","rating":1622,"provisional":true},"initialFen":"startpos",)"
    R"("state":{"type":"gameState","moves":"e2e4 c7c5","wtime":598000,"btime":600000,"winc":0,"binc":0,)"
    R"("status":"started"}})";

void testGameFull() {
  const lichess::Event event = eventOf(kGameFull);
  check(event.type == lichess::EventType::GameFull, "gameFull: type");
  check(event.full.id == "5IrD6Gzz", "gameFull: id");
  check(event.full.standard, "gameFull: standard variant");
  check(event.full.rated, "gameFull: rated");
  check(event.full.initialMs == 600000 && event.full.incrementMs == 0, "gameFull: clock");
  check(event.full.white.name == "Alice" && event.full.white.rating == 1500, "gameFull: white");
  check(!event.full.white.provisional && event.full.black.provisional, "gameFull: provisional flag");
  check(event.full.initialFen.empty(), "gameFull: startpos is the empty FEN");
  check(event.full.state.moves == "e2e4 c7c5", "gameFull: moves");
  check(event.full.state.wtimeMs == 598000 && event.full.state.btimeMs == 600000, "gameFull: times");
  check(event.full.state.status == lichess::Status::Started, "gameFull: status");
}

void testGameFullVariantAndFen() {
  const char line[] =
      R"({"type":"gameFull","id":"x","variant":{"key":"chess960"},"clock":{"initial":900000,"increment":10000},)"
      R"("rated":false,"white":{"name":"A"},"black":{"aiLevel":3},"initialFen":"8/8/8/8/8/8/8/K6k w - - 0 1",)"
      R"("state":{"type":"gameState","moves":"","wtime":900000,"btime":900000,"winc":10000,"binc":10000,"status":"started"}})";
  const lichess::Event event = eventOf(line);
  check(event.type == lichess::EventType::GameFull, "gameFull 960: parsed");
  check(!event.full.standard, "gameFull 960: not standard");
  check(event.full.initialFen == "8/8/8/8/8/8/8/K6k w - - 0 1", "gameFull 960: FEN kept");
  check(event.full.black.name.empty() && event.full.black.rating == 0, "gameFull: a player with no name");
}

void testGameStateDrawAndWinner() {
  const lichess::Event event =
      eventOf(R"({"type":"gameState","moves":"e2e4","wtime":1,"btime":2,"winc":0,"binc":0,"status":"resign",)"
              R"("winner":"black","bdraw":true})");
  check(event.type == lichess::EventType::GameState, "gameState: type");
  check(event.state.status == lichess::Status::Resign, "gameState: status");
  check(event.state.winner == lichess::Side::Black, "gameState: winner");
  check(event.state.bdraw && !event.state.wdraw, "gameState: draw flags");
  check(event.state.wtimeMs == 1 && event.state.btimeMs == 2, "gameState: times");
}

void testOpponentGone() {
  const lichess::Event event = eventOf(R"({"type":"opponentGone","gone":true,"claimWinInSeconds":8})");
  check(event.type == lichess::EventType::OpponentGone, "opponentGone: type");
  check(event.gone && event.claimWinInSeconds == 8, "opponentGone: fields");
  const lichess::Event back = eventOf(R"({"type":"opponentGone","gone":false})");
  check(!back.gone && back.claimWinInSeconds == -1, "opponentGone: back, no countdown");
}

void testChatAndUnknownAndMalformed() {
  check(eventOf(R"({"type":"chatLine","room":"player","username":"bob","text":"hi"})").type ==
            lichess::EventType::ChatLine,
        "chatLine recognised");
  check(eventOf(R"({"type":"somethingNew","x":1})").type == lichess::EventType::Unknown, "unknown type");
  check(eventOf(R"({"type":)").type == lichess::EventType::Malformed, "truncated line is malformed");
  check(eventOf("[1,2]").type == lichess::EventType::Malformed, "not an object is malformed");
  check(eventOf(R"({"type":"gameState","moves":"e2e4"})").type == lichess::EventType::Malformed,
        "gameState missing its clocks is malformed");
}

void testEveryStatusName() {
  struct Case {
    const char* name;
    lichess::Status status;
  };
  const Case cases[] = {
      {"created", lichess::Status::Created},
      {"started", lichess::Status::Started},
      {"aborted", lichess::Status::Aborted},
      {"mate", lichess::Status::Mate},
      {"resign", lichess::Status::Resign},
      {"stalemate", lichess::Status::Stalemate},
      {"timeout", lichess::Status::Timeout},
      {"draw", lichess::Status::Draw},
      {"outoftime", lichess::Status::OutOfTime},
      {"cheat", lichess::Status::Cheat},
      {"noStart", lichess::Status::NoStart},
      {"unknownFinish", lichess::Status::UnknownFinish},
      {"insufficientMaterialClaim", lichess::Status::InsufficientMaterialClaim},
      {"variantEnd", lichess::Status::VariantEnd},
  };
  bool all = true;
  for (const Case& c : cases) all = all && lichess::parseStatus(c.name) == c.status;
  check(all, "every status name maps to its value");
  check(lichess::parseStatus("wat") == lichess::Status::UnknownFinish, "unknown status is unknownFinish");
}

void testPlaying() {
  const std::string json =
      R"({"nowPlaying":[{"gameId":"g1","fullId":"g1xxxx","color":"black","fen":"x","hasMoved":true,)"
      R"("isMyTurn":true,"lastMove":"e2e4","opponent":{"id":"o","username":"O","rating":1500},"perf":"correspondence",)"
      R"("rated":true,"secondsLeft":86400,"source":"lobby","speed":"correspondence","variant":{"key":"standard"}},)"
      R"({"gameId":"g2","fullId":"g2yyyy","color":"white","speed":"rapid","variant":{"key":"standard"},"isMyTurn":false}],)"
      R"("nbMyTurn":1})";
  std::vector<lichess::PlayingGame> games;
  check(lichess::parsePlaying(json, games), "playing: parsed");
  check(games.size() == 2, "playing: two games");
  check(games.size() == 2 && games[0].gameId == "g1" && !games[0].white && games[0].isMyTurn,
        "playing: first game fields");
  check(games.size() == 2 && games[0].speed == "correspondence", "playing: speed");
  check(games.size() == 2 && games[1].white && games[1].standard, "playing: second game fields");
  std::vector<lichess::PlayingGame> none;
  check(lichess::parsePlaying(R"({"nowPlaying":[],"nbMyTurn":0})", none) && none.empty(), "playing: empty list");
  check(!lichess::parsePlaying("<html>", none), "playing: garbage refused");
}

void testAccount() {
  std::string username;
  check(lichess::parseAccount(R"({"id":"daryl","username":"Daryl","perfs":{}})", username) && username == "Daryl",
        "account: username");
  check(!lichess::parseAccount(R"({"error":"No such token"})", username), "account: error refused");
}

// --- Task 3: the board ----------------------------------------------------------

chess::MoveList scratch;  // ~1KB: static, as on the device

int sq(const char* name) { return (name[1] - '1') * 8 + (name[0] - 'a'); }

uint8_t at(const lichess::Replay& replay, const char* square) { return replay.position.squares[sq(square)]; }

void testReplayFromStart() {
  lichess::Replay replay;
  check(lichess::replayMoves("", "e2e4 e7e5 g1f3", scratch, replay), "replay: three moves");
  check(replay.plies == 3, "replay: ply count");
  check(!replay.position.whiteToMove, "replay: black to move");
  check(replay.hasLast && replay.last.from == sq("g1") && replay.last.to == sq("f3"), "replay: last move");
  check(std::strcmp(replay.lastSan, "Nf3") == 0, "replay: SAN of the last move");
  lichess::Replay empty;
  check(lichess::replayMoves("", "", scratch, empty) && empty.plies == 0 && !empty.hasLast,
        "replay: no moves is the start position");
}

void testReplayCastlingBothSpellings() {
  const std::string fen = "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1";
  const char* whiteSpellings[] = {"e1g1", "e1h1"};
  for (const char* uci : whiteSpellings) {
    lichess::Replay replay;
    const bool ok = lichess::replayMoves(fen, uci, scratch, replay);
    check(ok && at(replay, "g1") == chess::King && at(replay, "f1") == chess::Rook && at(replay, "h1") == chess::Empty,
          "replay: white short castle in both spellings");
  }
  const char* longSpellings[] = {"e1c1", "e1a1"};
  for (const char* uci : longSpellings) {
    lichess::Replay replay;
    const bool ok = lichess::replayMoves(fen, uci, scratch, replay);
    check(ok && at(replay, "c1") == chess::King && at(replay, "d1") == chess::Rook && at(replay, "a1") == chess::Empty,
          "replay: white long castle in both spellings");
  }
  const char* blackSpellings[] = {"a1a2 e8c8", "a1a2 e8a8"};
  for (const char* moves : blackSpellings) {
    lichess::Replay replay;
    const bool ok = lichess::replayMoves(fen, moves, scratch, replay);
    check(ok && at(replay, "c8") == (chess::King | chess::BlackFlag) &&
              at(replay, "d8") == (chess::Rook | chess::BlackFlag),
          "replay: black long castle in both spellings");
  }
  // A king-to-rook spelling must not be read as a king move onto its own rook
  // when castling is no longer available.
  lichess::Replay noRights;
  check(!lichess::replayMoves("r3k2r/8/8/8/8/8/8/R3K2R w - - 0 1", "e1h1", scratch, noRights),
        "replay: e1h1 without castling rights is refused");
}

void testReplayPromotionAndEnPassant() {
  lichess::Replay promoted;
  check(lichess::replayMoves("8/4P3/8/8/8/8/k7/7K w - - 0 1", "e7e8q", scratch, promoted) &&
            at(promoted, "e8") == chess::Queen,
        "replay: promotion to a queen");
  lichess::Replay knight;
  check(lichess::replayMoves("8/4P3/8/8/8/8/k7/7K w - - 0 1", "e7e8n", scratch, knight) &&
            at(knight, "e8") == chess::Knight,
        "replay: underpromotion");
  lichess::Replay passant;
  check(lichess::replayMoves("", "e2e4 a7a6 e4e5 d7d5 e5d6", scratch, passant) && at(passant, "d5") == chess::Empty &&
            at(passant, "d6") == chess::Pawn,
        "replay: en passant removes the passed pawn");
}

void testReplayRejectsIllegal() {
  lichess::Replay replay;
  check(lichess::replayMoves("", "e2e4", scratch, replay), "replay: a good start");
  const lichess::Replay before = replay;
  check(!lichess::replayMoves("", "e2e5", scratch, replay), "replay: an illegal move is refused");
  check(!lichess::replayMoves("", "e2e4 zz", scratch, replay), "replay: garbage is refused");
  check(!lichess::replayMoves("not a fen", "e2e4", scratch, replay), "replay: a bad FEN is refused");
  check(replay.plies == before.plies && replay.last == before.last &&
            std::memcmp(replay.position.squares, before.position.squares, 64) == 0,
        "replay: a refused replay leaves the last good board");
}

void testReplayFromFen() {
  lichess::Replay replay;
  check(lichess::replayMoves("4k3/8/8/8/8/8/8/4K2R w K - 0 1", "h1h8 e8d7", scratch, replay), "replay from a FEN");
  check(replay.plies == 2 && replay.position.whiteToMove && at(replay, "h8") == chess::Rook,
        "replay from a FEN: board");
}

void testTapLegality() {
  chess::Position start;
  chess::setStartPosition(start);
  chess::Move move;
  check(lichess::isLegalTap(start, sq("e2"), sq("e4"), chess::Empty, scratch, move), "tap: e2-e4 legal");
  char uci[6];
  lichess::moveToUci(move, uci);
  check(std::strcmp(uci, "e2e4") == 0, "tap: UCI e2e4");
  check(!lichess::isLegalTap(start, sq("e2"), sq("e5"), chess::Empty, scratch, move), "tap: e2-e5 illegal");
  check(!lichess::isLegalTap(start, sq("e7"), sq("e5"), chess::Empty, scratch, move), "tap: not your move");

  chess::Position promo;
  chess::parseFen("8/4P3/8/8/8/8/k7/7K w - - 0 1", promo);
  check(lichess::isLegalTap(promo, sq("e7"), sq("e8"), chess::Knight, scratch, move), "tap: promotion legal");
  lichess::moveToUci(move, uci);
  check(std::strcmp(uci, "e7e8n") == 0, "tap: promotion UCI");
  check(lichess::needsPromotion(promo, sq("e7"), sq("e8"), scratch), "tap: promotion asks which piece");
  check(!lichess::needsPromotion(start, sq("e2"), sq("e4"), scratch), "tap: a pawn push does not");

  chess::Position castle;
  chess::parseFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", castle);
  check(lichess::isLegalTap(castle, sq("e1"), sq("g1"), chess::Empty, scratch, move), "tap: castling legal");
  lichess::moveToUci(move, uci);
  check(std::strcmp(uci, "e1g1") == 0, "tap: castling sent as e1g1");
}

// --- Task 4: clocks, results, decisions --------------------------------------------

lichess::GameState stateOf(const int32_t w, const int32_t b, const lichess::Status status = lichess::Status::Started) {
  lichess::GameState state;
  state.wtimeMs = w;
  state.btimeMs = b;
  state.status = status;
  return state;
}

void testClockTicksForSideToMove() {
  lichess::Clocks clocks;
  clocks.reset(stateOf(600000, 600000), true, 2, 1000);
  check(clocks.remaining(true, 4500) == 596500, "clock: white's runs");
  check(clocks.remaining(false, 4500) == 600000, "clock: black's waits");
  clocks.reset(stateOf(596500, 600000), false, 3, 4500);
  check(clocks.remaining(false, 6500) == 598000 && clocks.remaining(true, 6500) == 596500, "clock: the turn passes");
}

void testClockNotRunningBeforeBlackMoves() {
  lichess::Clocks clocks;
  clocks.reset(stateOf(600000, 600000), false, 1, 0);
  check(clocks.remaining(false, 30000) == 600000 && clocks.remaining(true, 30000) == 600000,
        "clock: stopped until both sides have moved");
  clocks.reset(stateOf(600000, 600000, lichess::Status::Mate), true, 40, 0);
  check(clocks.remaining(true, 30000) == 600000, "clock: stopped once the game is over");
}

void testClockNeverNegative() {
  lichess::Clocks clocks;
  clocks.reset(stateOf(500, 600000), true, 10, 0);
  check(clocks.remaining(true, 10000) == 0, "clock: never below zero");
}

void testClockResetReplacesReckoning() {
  lichess::Clocks clocks;
  clocks.reset(stateOf(600000, 600000), true, 2, 0);
  check(clocks.remaining(true, 10000) == 590000, "clock: ten seconds gone");
  clocks.reset(stateOf(595000, 600000), true, 2, 10000);
  check(clocks.remaining(true, 11000) == 594000, "clock: Lichess's figure replaces ours");
}

void testFormatClock() {
  char out[8];
  lichess::formatClock(600000, out);
  check(std::strcmp(out, "10:00") == 0, "format: 10:00");
  lichess::formatClock(59000, out);
  check(std::strcmp(out, "0:59") == 0, "format: 0:59");
  lichess::formatClock(10000, out);
  check(std::strcmp(out, "0:10") == 0, "format: 0:10");
  lichess::formatClock(9800, out);
  check(std::strcmp(out, "9.8") == 0, "format: tenths under ten seconds");
  lichess::formatClock(0, out);
  check(std::strcmp(out, "0.0") == 0, "format: zero");
  lichess::formatClock(5400000, out);
  check(std::strcmp(out, "90:00") == 0, "format: ninety minutes");
}

lichess::GameState ended(const lichess::Status status, const lichess::Side winner) {
  lichess::GameState state = stateOf(1, 1, status);
  state.winner = winner;
  return state;
}

void testResultEveryStatus() {
  using lichess::Outcome;
  using lichess::Side;
  using lichess::Status;
  check(lichess::resultFor(ended(Status::Mate, Side::White), true).outcome == Outcome::Won, "result: mate, you win");
  check(lichess::resultFor(ended(Status::OutOfTime, Side::Black), true).outcome == Outcome::Lost,
        "result: flagged, you lose");
  check(lichess::resultFor(ended(Status::Resign, Side::White), false).outcome == Outcome::Lost,
        "result: as black, white wins");
  check(lichess::resultFor(ended(Status::Timeout, Side::Black), false).outcome == Outcome::Won,
        "result: opponent left, you claimed");
  check(lichess::resultFor(ended(Status::Cheat, Side::White), true).outcome == Outcome::Won, "result: cheat");
  check(lichess::resultFor(ended(Status::VariantEnd, Side::Black), false).outcome == Outcome::Won,
        "result: variant end");
  check(lichess::resultFor(ended(Status::Draw, Side::None), true).outcome == Outcome::Drawn, "result: draw");
  check(lichess::resultFor(ended(Status::Stalemate, Side::None), true).outcome == Outcome::Drawn, "result: stalemate");
  check(lichess::resultFor(ended(Status::InsufficientMaterialClaim, Side::None), false).outcome == Outcome::Drawn,
        "result: insufficient material");
  check(lichess::resultFor(ended(Status::OutOfTime, Side::None), true).outcome == Outcome::Drawn,
        "result: flagged against bare king is a draw");
  check(lichess::resultFor(ended(Status::Aborted, Side::None), true).outcome == Outcome::Aborted, "result: aborted");
  check(lichess::resultFor(ended(Status::NoStart, Side::White), true).outcome == Outcome::Aborted,
        "result: no start is aborted");
  check(lichess::resultFor(ended(Status::UnknownFinish, Side::None), true).outcome == Outcome::Drawn,
        "result: unknown finish, no winner");
  check(lichess::resultFor(ended(Status::Mate, Side::White), true).status == Status::Mate, "result: keeps status");
  check(!lichess::isOver(Status::Created) && !lichess::isOver(Status::Started) && lichess::isOver(Status::Draw),
        "isOver");
}

void testDrawState() {
  lichess::GameState state = stateOf(1, 1);
  state.wdraw = true;
  check(lichess::drawStateFor(state, false).opponentOffers && !lichess::drawStateFor(state, false).youOffered,
        "draw: white offers to black");
  check(lichess::drawStateFor(state, true).youOffered && !lichess::drawStateFor(state, true).opponentOffers,
        "draw: white's own offer");
  state.wdraw = false;
  state.bdraw = true;
  check(lichess::drawStateFor(state, false).youOffered, "draw: black's own offer");
}

lichess::PlayingGame game(const char* id, const char* speed, const bool standard = true) {
  lichess::PlayingGame g;
  g.gameId = id;
  g.speed = speed;
  g.standard = standard;
  return g;
}

void testSeekVerdict() {
  const std::vector<std::string> before = {"g1"};
  std::string id;
  check(lichess::seekVerdict(before, {game("g1", "correspondence"), game("g2", "rapid")}, 0, id) ==
                lichess::SeekVerdict::Found &&
            id == "g2",
        "seek: a new rapid game is ours");
  check(lichess::seekVerdict(before, {game("g3", "classical")}, 1, id) == lichess::SeekVerdict::Found && id == "g3",
        "seek: classical counts");
  check(lichess::seekVerdict(before, {game("g1", "rapid")}, 0, id) == lichess::SeekVerdict::RetryList,
        "seek: nothing new yet, ask again");
  check(lichess::seekVerdict(before, {game("g1", "rapid")}, 1, id) == lichess::SeekVerdict::RetryList,
        "seek: nothing new yet, second attempt");
  check(lichess::seekVerdict(before, {game("g1", "rapid")}, 2, id) == lichess::SeekVerdict::Expired,
        "seek: nothing after three looks");
  check(lichess::seekVerdict(before, {game("g4", "correspondence")}, 2, id) == lichess::SeekVerdict::Expired,
        "seek: a new correspondence game is not ours");
  check(lichess::seekVerdict(before, {game("g5", "rapid", false)}, 2, id) == lichess::SeekVerdict::Expired,
        "seek: a new variant game is not ours");
}

void testRunningRealtime() {
  const std::vector<lichess::PlayingGame> games = {game("c", "correspondence"), game("r", "rapid")};
  const lichess::PlayingGame* running = lichess::runningRealtime(games);
  check(running != nullptr && running->gameId == "r", "running: the rapid one");
  check(lichess::runningRealtime({game("c", "correspondence")}) == nullptr, "running: none");
  check(lichess::runningRealtime({game("v", "rapid", false)}) == nullptr, "running: variants are not resumed");
  check(lichess::runningRealtime({game("b", "blitz")}) != nullptr, "running: a blitz game from a challenge resumes");
}

void testPrefsRoundTrip() {
  lichess::Prefs prefs;
  prefs.token = "lip_ab\"c\\d";
  prefs.username = "Daryl";
  prefs.timeControl = 2;
  prefs.rated = false;
  lichess::Prefs back;
  check(lichess::parsePrefs(lichess::prefsToJson(prefs), back), "prefs: round trip parses");
  check(back.token == prefs.token && back.username == "Daryl" && back.timeControl == 2 && !back.rated,
        "prefs: round trip keeps every field");
  lichess::Prefs bad;
  check(!lichess::parsePrefs("{nope", bad), "prefs: malformed refused");
  lichess::Prefs partial;
  check(lichess::parsePrefs(R"({"token":"lip_x"})", partial) && partial.rated && partial.timeControl == 0,
        "prefs: missing fields keep their defaults");
  lichess::Prefs outOfRange;
  check(lichess::parsePrefs(R"({"timeControl":9})", outOfRange) && outOfRange.timeControl == 0,
        "prefs: an unknown time control falls back to the first");
}

void testTimeControls() {
  check(lichess::kTimeControls[0].minutes == 10 && lichess::kTimeControls[0].increment == 0, "tc: 10+0");
  check(lichess::kTimeControls[1].minutes == 10 && lichess::kTimeControls[1].increment == 5, "tc: 10+5");
  check(lichess::kTimeControls[2].minutes == 15 && lichess::kTimeControls[2].increment == 10, "tc: 15+10");
  check(lichess::kTimeControls[3].minutes == 30 && lichess::kTimeControls[3].increment == 0, "tc: 30+0");
}

void testBackoff() {
  lichess::Backoff backoff;
  const uint32_t a = backoff.nextDelayMs();
  const uint32_t b = backoff.nextDelayMs();
  const uint32_t c = backoff.nextDelayMs();
  const uint32_t d = backoff.nextDelayMs();
  const uint32_t e = backoff.nextDelayMs();
  check(a == 1000 && b == 2000 && c == 5000 && d == 10000 && e == 10000, "backoff: 1, 2, 5, then 10 s");
  backoff.reset();
  check(backoff.nextDelayMs() == 1000, "backoff: reset");
}

}  // namespace

// The board takes a move only once it shows Lichess's position and no move of
// ours is still on its way.
void testMoveGate() {
  lichess::MoveGate gate;
  gate.enter();
  check(!gate.canMove(), "gate: nothing to move on before the first state");
  gate.replayed(true, 30);
  check(gate.canMove(), "gate: a replayed state opens the board");
  gate.sent(30);
  check(!gate.canMove() && gate.pending(), "gate: a sent move closes it");
  gate.replayed(true, 30);
  check(gate.pending(), "gate: a state without our move keeps it pending");
  gate.withdraw();
  check(gate.canMove(), "gate: a refused or rate-limited move reopens the board");
  gate.sent(30);
  gate.replayed(true, 31);
  check(gate.canMove(), "gate: our move landing reopens it");
  gate.replayed(false, 31);
  check(!gate.canMove(), "gate: a move list that does not replay closes it");
  gate.replayed(true, 32);
  check(gate.canMove(), "gate: the next good state reopens it");
  gate.enter();
  check(!gate.canMove() && !gate.pending(), "gate: a new game starts closed and clear");
}

void testClaimWinLeft() {
  check(lichess::claimWinLeft(-1, 1000, 50000) == -1, "claim: nobody gone");
  check(lichess::claimWinLeft(30, 1000, 1000) == 30, "claim: the full count at first");
  check(lichess::claimWinLeft(30, 1000, 11500) == 20, "claim: counts down by the second");
  check(lichess::claimWinLeft(30, 1000, 60000) == 0, "claim: stops at zero");
}

void testRateLimited() {
  check(!lichess::rateLimited(0, 5), "rate: never limited");
  check(lichess::rateLimited(61000, 1000), "rate: limited until the minute is up");
  check(!lichess::rateLimited(61000, 61000), "rate: free again at the minute");
  check(lichess::rateLimited(0xFFFFFFF0u + 60000u, 0xFFFFFFF0u), "rate: across millis wrapping");
}

void testListFailure() {
  check(lichess::listFailure(true, false) == lichess::ListFailure::BackToMenu, "list: after a seek, to the menu");
  check(lichess::listFailure(false, true) == lichess::ListFailure::Notice,
        "list: on the menu, a notice and no second check");
  check(lichess::listFailure(false, false) == lichess::ListFailure::Ignore, "list: elsewhere, nothing");
}

int main() {
  testSplitterJoinsAcrossChunks();
  testSplitterDropsOverlongLine();
  testGameFull();
  testGameFullVariantAndFen();
  testGameStateDrawAndWinner();
  testOpponentGone();
  testChatAndUnknownAndMalformed();
  testEveryStatusName();
  testPlaying();
  testAccount();
  testReplayFromStart();
  testReplayCastlingBothSpellings();
  testReplayPromotionAndEnPassant();
  testReplayRejectsIllegal();
  testReplayFromFen();
  testTapLegality();
  testClockTicksForSideToMove();
  testClockNotRunningBeforeBlackMoves();
  testClockNeverNegative();
  testClockResetReplacesReckoning();
  testFormatClock();
  testResultEveryStatus();
  testDrawState();
  testSeekVerdict();
  testRunningRealtime();
  testPrefsRoundTrip();
  testTimeControls();
  testBackoff();
  testMoveGate();
  testClaimWinLeft();
  testRateLimited();
  testListFailure();
  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
