#include "LichessCore.h"

#include <cstdio>
#include <cstring>
#include <utility>

#include "LichessJson.h"

namespace lichess {

namespace {

struct StatusName {
  const char* name;
  Status status;
};

constexpr StatusName kStatusNames[] = {
    {"created", Status::Created},
    {"started", Status::Started},
    {"aborted", Status::Aborted},
    {"mate", Status::Mate},
    {"resign", Status::Resign},
    {"stalemate", Status::Stalemate},
    {"timeout", Status::Timeout},
    {"draw", Status::Draw},
    {"outoftime", Status::OutOfTime},
    {"cheat", Status::Cheat},
    {"noStart", Status::NoStart},
    {"unknownFinish", Status::UnknownFinish},
    {"insufficientMaterialClaim", Status::InsufficientMaterialClaim},
    {"variantEnd", Status::VariantEnd},
};

bool isStandard(const Json& owner) {
  const Json* variant = owner.get("variant");
  // Lichess sends the variant as an object in game events and as an object in
  // the games list; a missing one means standard.
  if (variant == nullptr) return true;
  if (variant->isString()) return variant->text == "standard";
  return stringOr(*variant, "key", "standard") == "standard";
}

Side sideOf(const std::string& name) {
  if (name == "white") return Side::White;
  if (name == "black") return Side::Black;
  return Side::None;
}

// A gameState is only usable with its moves and both clocks.
bool readState(const Json& node, GameState& out) {
  const Json* moves = node.get("moves");
  const Json* wtime = node.get("wtime");
  const Json* btime = node.get("btime");
  if (moves == nullptr || !moves->isString() || wtime == nullptr || !wtime->isNumber() || btime == nullptr ||
      !btime->isNumber()) {
    return false;
  }
  out.moves = moves->text;
  out.wtimeMs = static_cast<int32_t>(wtime->number);
  out.btimeMs = static_cast<int32_t>(btime->number);
  out.wincMs = static_cast<int32_t>(intOr(node, "winc", 0));
  out.bincMs = static_cast<int32_t>(intOr(node, "binc", 0));
  out.status = parseStatus(stringOr(node, "status", "started"));
  out.winner = sideOf(stringOr(node, "winner"));
  out.wdraw = boolOr(node, "wdraw", false);
  out.bdraw = boolOr(node, "bdraw", false);
  return true;
}

void readPlayer(const Json* node, Player& out) {
  if (node == nullptr) return;
  out.name = stringOr(*node, "name");
  out.rating = static_cast<int>(intOr(*node, "rating", 0));
  out.provisional = boolOr(*node, "provisional", false);
}

bool readFull(const Json& node, GameFull& out) {
  const Json* state = node.get("state");
  if (state == nullptr || !readState(*state, out.state)) return false;
  out.id = stringOr(node, "id");
  if (out.id.empty()) return false;
  out.standard = isStandard(node);
  out.rated = boolOr(node, "rated", false);
  if (const Json* clock = node.get("clock")) {
    out.initialMs = static_cast<int32_t>(intOr(*clock, "initial", 0));
    out.incrementMs = static_cast<int32_t>(intOr(*clock, "increment", 0));
  }
  readPlayer(node.get("white"), out.white);
  readPlayer(node.get("black"), out.black);
  out.initialFen = stringOr(node, "initialFen", "startpos");
  if (out.initialFen == "startpos") out.initialFen.clear();
  return true;
}

int squareOf(const char file, const char rank) {
  if (file < 'a' || file > 'h' || rank < '1' || rank > '8') return -1;
  return (rank - '1') * 8 + (file - 'a');
}

uint8_t promotionOf(const char c) {
  switch (c) {
    case 'q':
      return chess::Queen;
    case 'r':
      return chess::Rook;
    case 'b':
      return chess::Bishop;
    case 'n':
      return chess::Knight;
    default:
      return chess::Empty;
  }
}

char promotionLetter(const uint8_t type) {
  switch (type) {
    case chess::Queen:
      return 'q';
    case chess::Rook:
      return 'r';
    case chess::Bishop:
      return 'b';
    case chess::Knight:
      return 'n';
    default:
      return '\0';
  }
}

bool findLegal(const chess::Position& position, const int from, const int to, const uint8_t promotion,
               chess::MoveList& scratch, chess::Move& out) {
  scratch.clear();
  chess::generateLegalMoves(position, scratch);
  for (int i = 0; i < scratch.count; ++i) {
    const chess::Move& move = scratch.moves[i];
    if (move.from == from && move.to == to && move.promotion == promotion) {
      out = move;
      return true;
    }
  }
  return false;
}

}  // namespace

Status parseStatus(const std::string& name) {
  for (const StatusName& entry : kStatusNames) {
    if (name == entry.name) return entry.status;
  }
  return Status::UnknownFinish;
}

Event parseEvent(const char* line, const size_t len) {
  Event event;
  Json root;
  if (!parseJson(line, len, root) || !root.isObject()) return event;
  const std::string type = stringOr(root, "type");
  if (type == "gameFull") {
    if (readFull(root, event.full)) event.type = EventType::GameFull;
  } else if (type == "gameState") {
    if (readState(root, event.state)) event.type = EventType::GameState;
  } else if (type == "opponentGone") {
    event.type = EventType::OpponentGone;
    event.gone = boolOr(root, "gone", false);
    event.claimWinInSeconds = static_cast<int>(intOr(root, "claimWinInSeconds", -1));
  } else if (type == "chatLine") {
    event.type = EventType::ChatLine;
  } else if (!type.empty()) {
    event.type = EventType::Unknown;
  }
  return event;
}

bool parsePlaying(const std::string& json, std::vector<PlayingGame>& out) {
  out.clear();
  Json root;
  if (!parseJson(json.data(), json.size(), root)) return false;
  const Json* list = root.get("nowPlaying");
  if (list == nullptr || !list->isArray()) return false;
  out.reserve(list->items.size());
  for (const Json& item : list->items) {
    PlayingGame game;
    game.gameId = stringOr(item, "gameId");
    if (game.gameId.empty()) continue;
    game.white = stringOr(item, "color", "white") == "white";
    game.speed = stringOr(item, "speed");
    game.standard = isStandard(item);
    game.isMyTurn = boolOr(item, "isMyTurn", false);
    out.push_back(std::move(game));
  }
  return true;
}

bool parseAccount(const std::string& json, std::string& username) {
  Json root;
  if (!parseJson(json.data(), json.size(), root)) return false;
  const std::string name = stringOr(root, "username");
  if (name.empty()) return false;
  username = name;
  return true;
}

bool uciToMove(const chess::Position& position, const char* uci, const size_t len, chess::MoveList& scratch,
               chess::Move& out) {
  if (len != 4 && len != 5) return false;
  const int from = squareOf(uci[0], uci[1]);
  int to = squareOf(uci[2], uci[3]);
  if (from < 0 || to < 0) return false;
  const uint8_t promotion = len == 5 ? promotionOf(uci[4]) : static_cast<uint8_t>(chess::Empty);
  if (len == 5 && promotion == chess::Empty) return false;

  // King-to-rook castling: the king's own rook on its home rank becomes the
  // two-square step the move generator knows.
  const uint8_t mover = position.squares[from];
  const uint8_t target = position.squares[to];
  if (chess::pieceType(mover) == chess::King && chess::pieceType(target) == chess::Rook &&
      chess::isBlack(mover) == chess::isBlack(target) && (from >> 3) == (to >> 3)) {
    to = (to & 7) > (from & 7) ? from + 2 : from - 2;
  }
  return findLegal(position, from, to, promotion, scratch, out);
}

void moveToUci(const chess::Move& move, char out[6]) {
  out[0] = static_cast<char>('a' + (move.from & 7));
  out[1] = static_cast<char>('1' + (move.from >> 3));
  out[2] = static_cast<char>('a' + (move.to & 7));
  out[3] = static_cast<char>('1' + (move.to >> 3));
  const char letter = promotionLetter(move.promotion);
  out[4] = letter;
  out[5] = '\0';
}

bool replayMoves(const std::string& initialFen, const std::string& moves, chess::MoveList& scratch, Replay& out) {
  Replay replay;
  if (initialFen.empty()) {
    chess::setStartPosition(replay.position);
  } else if (!chess::parseFen(initialFen.c_str(), replay.position)) {
    return false;
  }
  size_t i = 0;
  while (i < moves.size()) {
    if (moves[i] == ' ') {
      ++i;
      continue;
    }
    size_t end = i;
    while (end < moves.size() && moves[end] != ' ') ++end;
    chess::Move move;
    if (!uciToMove(replay.position, moves.data() + i, end - i, scratch, move)) return false;
    size_t next = end;
    while (next < moves.size() && moves[next] == ' ') ++next;
    // SAN needs the position before the move, and only the last one is shown.
    if (next >= moves.size()) chess::moveToSan(replay.position, move, replay.lastSan);
    chess::Undo undo;
    chess::makeMove(replay.position, move, undo);
    replay.last = move;
    replay.hasLast = true;
    ++replay.plies;
    i = next;
  }
  out = replay;
  return true;
}

bool isLegalTap(const chess::Position& position, const int from, const int to, const uint8_t promotion,
                chess::MoveList& scratch, chess::Move& out) {
  if (from < 0 || from > 63 || to < 0 || to > 63) return false;
  return findLegal(position, from, to, promotion, scratch, out);
}

bool needsPromotion(const chess::Position& position, const int from, const int to, chess::MoveList& scratch) {
  chess::Move move;
  return isLegalTap(position, from, to, chess::Queen, scratch, move);
}

void Clocks::reset(const GameState& state, const bool whiteToMoveNow, const int plies, const uint32_t nowMs) {
  whiteMs = state.wtimeMs;
  blackMs = state.btimeMs;
  whiteToMove = whiteToMoveNow;
  running = state.status == Status::Started && plies >= 2;
  stampMs = nowMs;
}

int32_t Clocks::remaining(const bool white, const uint32_t nowMs) const {
  int32_t left = white ? whiteMs : blackMs;
  if (running && white == whiteToMove) left -= static_cast<int32_t>(nowMs - stampMs);
  return left < 0 ? 0 : left;
}

void formatClock(const int32_t ms, char out[8]) {
  const int32_t clamped = ms < 0 ? 0 : ms;
  if (clamped < 10000) {
    const int tenths = static_cast<int>(clamped / 100);
    out[0] = static_cast<char>('0' + tenths / 10);
    out[1] = '.';
    out[2] = static_cast<char>('0' + tenths % 10);
    out[3] = '\0';
    return;
  }
  const int seconds = static_cast<int>(clamped / 1000);
  const int minutes = seconds / 60 % 100;
  int i = 0;
  if (minutes >= 10) out[i++] = static_cast<char>('0' + minutes / 10);
  out[i++] = static_cast<char>('0' + minutes % 10);
  out[i++] = ':';
  out[i++] = static_cast<char>('0' + seconds % 60 / 10);
  out[i++] = static_cast<char>('0' + seconds % 10);
  out[i] = '\0';
}

bool isOver(const Status status) { return status != Status::Created && status != Status::Started; }

Result resultFor(const GameState& state, const bool youAreWhite) {
  Result result;
  result.status = state.status;
  if (state.status == Status::Aborted || state.status == Status::NoStart) {
    result.outcome = Outcome::Aborted;
  } else if (state.winner == Side::None) {
    result.outcome = Outcome::Drawn;
  } else {
    result.outcome = (state.winner == Side::White) == youAreWhite ? Outcome::Won : Outcome::Lost;
  }
  return result;
}

DrawState drawStateFor(const GameState& state, const bool youAreWhite) {
  DrawState draw;
  draw.youOffered = youAreWhite ? state.wdraw : state.bdraw;
  draw.opponentOffers = youAreWhite ? state.bdraw : state.wdraw;
  return draw;
}

SeekVerdict seekVerdict(const std::vector<std::string>& before, const std::vector<PlayingGame>& now, const int attempt,
                        std::string& gameId) {
  for (const PlayingGame& game : now) {
    if (!game.standard || (game.speed != "rapid" && game.speed != "classical")) continue;
    bool seen = false;
    for (const std::string& id : before) seen = seen || id == game.gameId;
    if (seen) continue;
    gameId = game.gameId;
    return SeekVerdict::Found;
  }
  return attempt < 2 ? SeekVerdict::RetryList : SeekVerdict::Expired;
}

const PlayingGame* runningRealtime(const std::vector<PlayingGame>& games) {
  for (const PlayingGame& game : games) {
    if (game.standard && game.speed != "correspondence") return &game;
  }
  return nullptr;
}

namespace {

void appendJsonString(std::string& out, const std::string& text) {
  out += '"';
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char escaped[8];
      std::snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
      out += escaped;
    } else {
      out += c;
    }
  }
  out += '"';
}

}  // namespace

bool parsePrefs(const std::string& json, Prefs& out) {
  Json root;
  if (!parseJson(json.data(), json.size(), root) || !root.isObject()) return false;
  Prefs prefs;
  prefs.token = stringOr(root, "token");
  prefs.username = stringOr(root, "username");
  const int64_t index = intOr(root, "timeControl", 0);
  prefs.timeControl = index >= 0 && index < kTimeControlCount ? static_cast<uint8_t>(index) : 0;
  prefs.rated = boolOr(root, "rated", true);
  out = prefs;
  return true;
}

std::string prefsToJson(const Prefs& prefs) {
  std::string out;
  out.reserve(96 + prefs.token.size() + prefs.username.size());
  out += "{\"token\":";
  appendJsonString(out, prefs.token);
  out += ",\"username\":";
  appendJsonString(out, prefs.username);
  out += ",\"timeControl\":";
  out += std::to_string(static_cast<int>(prefs.timeControl));
  out += ",\"rated\":";
  out += prefs.rated ? "true" : "false";
  out += '}';
  return out;
}

uint32_t Backoff::nextDelayMs() {
  constexpr uint32_t kDelays[] = {1000, 2000, 5000, 10000};
  const int last = static_cast<int>(sizeof(kDelays) / sizeof(kDelays[0])) - 1;
  const uint32_t delay = kDelays[step < last ? step : last];
  if (step < last) ++step;
  return delay;
}

void MoveGate::enter() {
  synced_ = false;
  pending_ = false;
}

void MoveGate::replayed(const bool ok, const int plies) {
  synced_ = ok;
  if (ok && pending_ && plies > pendingPlies_) pending_ = false;
}

void MoveGate::sent(const int plies) {
  pending_ = true;
  pendingPlies_ = plies;
}

void MoveGate::withdraw() { pending_ = false; }

int claimWinLeft(const int claimWinInSeconds, const uint32_t goneAtMs, const uint32_t nowMs) {
  if (claimWinInSeconds < 0) return -1;
  const int elapsed = static_cast<int>((nowMs - goneAtMs) / 1000);
  return claimWinInSeconds > elapsed ? claimWinInSeconds - elapsed : 0;
}

bool rateLimited(const uint32_t untilMs, const uint32_t nowMs) {
  return untilMs != 0 && static_cast<int32_t>(untilMs - nowMs) > 0;
}

ListFailure listFailure(const bool afterSeek, const bool onMenu) {
  if (afterSeek) return ListFailure::BackToMenu;
  return onMenu ? ListFailure::Notice : ListFailure::Ignore;
}

}  // namespace lichess
