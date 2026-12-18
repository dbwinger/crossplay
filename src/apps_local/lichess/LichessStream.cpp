#include "LichessStream.h"

#include <Logging.h>

#include "LichessHttp.h"

#if defined(FREEINK_NET_WOLFSSL)
#include <Memory.h>
#include <SecureHttpClient.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#endif

namespace lichess {

#if defined(FREEINK_NET_WOLFSSL)

namespace {

constexpr uint32_t kTaskStack = 12288;
constexpr size_t kLineBuffer = 8192;
constexpr int kOutboxDepth = 24;
constexpr size_t kPlayingCap = 32768;
constexpr size_t kErrorCap = 512;
constexpr uint32_t kRateLimitWaitMs = 60000;

struct StreamRequest {
  enum class Kind : uint8_t { Game, Seek } kind = Kind::Game;
  char gameId[16] = {};
  uint8_t minutes = 0;
  uint8_t increment = 0;
  bool rated = true;
  uint32_t generation = 0;
};

struct CommandRequest {
  enum class Kind : uint8_t { Action, Playing, Account } kind = Kind::Action;
  CommandKind command = CommandKind::Move;
  char gameId[16] = {};
  char uci[8] = {};
};

void copyId(char (&out)[16], const std::string& id) { std::snprintf(out, sizeof(out), "%s", id.c_str()); }

}  // namespace

struct Stream::Shared {
  std::string token;
  QueueHandle_t streamQueue = nullptr;
  QueueHandle_t commandQueue = nullptr;
  QueueHandle_t outbox = nullptr;  // StreamMsg*
  std::atomic<bool> stopping{false};
  // Bumped by every new stream request and by cancelStream(), so the running
  // stream can tell that it is no longer wanted.
  std::atomic<uint32_t> generation{0};
  TaskHandle_t streamTask = nullptr;
  TaskHandle_t commandTask = nullptr;
  bool streamStackExternal = false;
  bool commandStackExternal = false;
  char* lineBuffer = nullptr;
  freeink::SecureHttpClient streamClient;
  freeink::SecureHttpClient commandClient;

  ~Shared() {
    StreamMsg* msg = nullptr;
    while (outbox != nullptr && xQueueReceive(outbox, &msg, 0) == pdTRUE) delete msg;
    if (outbox != nullptr) vQueueDelete(outbox);
    if (streamQueue != nullptr) vQueueDelete(streamQueue);
    if (commandQueue != nullptr) vQueueDelete(commandQueue);
    heap_caps_free(lineBuffer);
  }

  void post(std::unique_ptr<StreamMsg> msg) {
    StreamMsg* raw = msg.release();
    if (xQueueSend(outbox, &raw, pdMS_TO_TICKS(100)) != pdTRUE) {
      LOG_ERR("LICHESS", "Outbox full, dropped a message of kind %d", static_cast<int>(raw->kind));
      delete raw;
    }
  }

  void postKind(const StreamMsg::Kind kind, const int status = 0, const std::string& text = "") {
    auto msg = makeUniqueNoThrow<StreamMsg>();
    if (!msg) {
      LOG_ERR("LICHESS", "OOM: StreamMsg");
      return;
    }
    msg->kind = kind;
    msg->httpStatus = status;
    msg->text = text;
    post(std::move(msg));
  }

  // Sleeps up to `ms`, waking early when the request is no longer wanted.
  bool waitUnlessCancelled(const uint32_t ms, const uint32_t myGeneration) {
    for (uint32_t waited = 0; waited < ms; waited += 100) {
      if (stopping || generation != myGeneration) return false;
      vTaskDelay(pdMS_TO_TICKS(100));
    }
    return !stopping && generation == myGeneration;
  }

  void runGame(const StreamRequest& request);
  void runSeek(const StreamRequest& request);
  void runCommand(const CommandRequest& request);
};

namespace {

// A task whose stack came from heap_caps must not delete itself, so both
// workers end by dropping their share of the state and suspending; stop()
// deletes them (see GoActivity::onExit).
void releaseAndPark(std::shared_ptr<Stream::Shared>& shared) {
  shared.reset();
  vTaskSuspend(nullptr);
}

void streamWorker(void* arg) {
  auto* holder = static_cast<std::shared_ptr<Stream::Shared>*>(arg);
  std::shared_ptr<Stream::Shared> shared = *holder;
  delete holder;
  while (!shared->stopping) {
    StreamRequest request;
    if (xQueueReceive(shared->streamQueue, &request, pdMS_TO_TICKS(200)) != pdTRUE) continue;
    if (request.generation != shared->generation) continue;
    if (request.kind == StreamRequest::Kind::Game) {
      shared->runGame(request);
    } else {
      shared->runSeek(request);
    }
  }
  shared->streamClient.end();
  releaseAndPark(shared);
}

void commandWorker(void* arg) {
  auto* holder = static_cast<std::shared_ptr<Stream::Shared>*>(arg);
  std::shared_ptr<Stream::Shared> shared = *holder;
  delete holder;
  while (!shared->stopping) {
    CommandRequest request;
    if (xQueueReceive(shared->commandQueue, &request, pdMS_TO_TICKS(200)) != pdTRUE) continue;
    shared->runCommand(request);
  }
  shared->commandClient.end();
  releaseAndPark(shared);
}

bool createWorker(TaskFunction_t fn, const char* name, const std::shared_ptr<Stream::Shared>& shared,
                  TaskHandle_t& handle, bool& external) {
  // The shared_ptr travels to the task in a heap holder the task deletes.
  auto* holder = new (std::nothrow) std::shared_ptr<Stream::Shared>(shared);
  if (holder == nullptr) return false;
  external = false;
  // Internal RAM is what Wi-Fi and TLS fight over, so the stacks go to PSRAM.
  // Nothing these tasks do needs the flash cache off, the one thing a PSRAM
  // stack cannot do.
  if (xTaskCreatePinnedToCoreWithCaps(fn, name, kTaskStack, holder, 1, &handle, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS) {
    external = true;
    return true;
  }
  if (xTaskCreatePinnedToCore(fn, name, kTaskStack, holder, 1, &handle, 0) == pdPASS) return true;
  delete holder;
  handle = nullptr;
  return false;
}

void joinWorker(TaskHandle_t task, const bool external) {
  if (task == nullptr) return;
  for (int i = 0; i < 500 && eTaskGetState(task) != eSuspended; ++i) vTaskDelay(pdMS_TO_TICKS(10));
  if (eTaskGetState(task) != eSuspended) {
    // Deleting a task mid-run is the crash; a parked leak is a stack until the
    // next reboot, and the task touches only the shared block it still owns.
    LOG_ERR("LICHESS", "A network worker did not stop in time; leaving it parked");
    return;
  }
  if (external) {
    vTaskDeleteWithCaps(task);
  } else {
    vTaskDelete(task);
  }
}

}  // namespace

void Stream::Shared::runGame(const StreamRequest& request) {
  const uint32_t myGeneration = request.generation;
  const std::string path = std::string("/api/board/game/stream/") + request.gameId;
  LineSplitter splitter(lineBuffer, kLineBuffer);
  Backoff backoff;
  bool reportedDown = false;
  bool gameOver = false;
  const auto cancelled = [this, myGeneration] { return stopping || generation != myGeneration; };

  while (!cancelled()) {
    splitter.reset();
    bool sawBytes = false;
    http::logHeap("game stream connect");
    bool complete = false;
    const int status = http::stream(
        streamClient, "GET", path, token, "",
        [&](const uint8_t* data, const size_t len) {
          if (!sawBytes) {
            sawBytes = true;
            backoff.reset();
            if (reportedDown) {
              reportedDown = false;
              auto msg = makeUniqueNoThrow<StreamMsg>();
              if (msg) {
                msg->kind = StreamMsg::Kind::Connection;
                msg->connected = true;
                post(std::move(msg));
              }
            }
          }
          splitter.feed(data, len, [&](const char* line, const size_t lineLen) {
            Event event = parseEvent(line, lineLen);
            if (event.type == EventType::ChatLine || event.type == EventType::Unknown) return;
            if (event.type == EventType::Malformed) {
              LOG_ERR("LICHESS", "Dropped a line Lichess sent that did not parse (%u bytes)",
                      static_cast<unsigned>(lineLen));
              return;
            }
            if (event.type == EventType::GameFull) gameOver = isOver(event.full.state.status);
            if (event.type == EventType::GameState) gameOver = isOver(event.state.status);
            auto msg = makeUniqueNoThrow<StreamMsg>();
            if (!msg) {
              LOG_ERR("LICHESS", "OOM: StreamMsg");
              return;
            }
            msg->kind = StreamMsg::Kind::GameEvent;
            msg->event = std::move(event);
            post(std::move(msg));
          });
          return true;
        },
        cancelled, complete);
    if (splitter.droppedLines() > 0) {
      LOG_ERR("LICHESS", "%u over-long lines dropped", static_cast<unsigned>(splitter.droppedLines()));
    }
    if (cancelled()) return;
    if (status == 401) {
      postKind(StreamMsg::Kind::AuthFailed, status);
      return;
    }
    if (status == 429) {
      postKind(StreamMsg::Kind::RateLimited, status);
      if (!waitUnlessCancelled(kRateLimitWaitMs, myGeneration)) return;
      continue;
    }
    if (status == 200 && gameOver) {
      postKind(StreamMsg::Kind::GameEnded, status);
      return;
    }
    if (status == 404) {
      // Gone: aborted before it started, or an id that never was.
      postKind(StreamMsg::Kind::GameEnded, status);
      return;
    }
    LOG_INF("LICHESS", "Game stream ended (status %d, complete %d); reconnecting", status, complete ? 1 : 0);
    if (!reportedDown) {
      reportedDown = true;
      auto msg = makeUniqueNoThrow<StreamMsg>();
      if (msg) {
        msg->kind = StreamMsg::Kind::Connection;
        msg->connected = false;
        msg->httpStatus = status;
        post(std::move(msg));
      }
    }
    if (!waitUnlessCancelled(backoff.nextDelayMs(), myGeneration)) return;
  }
}

void Stream::Shared::runSeek(const StreamRequest& request) {
  const uint32_t myGeneration = request.generation;
  char form[64];
  std::snprintf(form, sizeof(form), "rated=%s&time=%u&increment=%u&variant=standard", request.rated ? "true" : "false",
                static_cast<unsigned>(request.minutes), static_cast<unsigned>(request.increment));
  std::string body;
  const auto cancelled = [this, myGeneration] { return stopping || generation != myGeneration; };
  http::logHeap("seek connect");
  bool complete = false;
  const int status = http::stream(
      streamClient, "POST", "/api/board/seek", token, form,
      [&body](const uint8_t* data, const size_t len) {
        // A real-time seek sends only keep-alive newlines; an error is a small
        // JSON body worth keeping for its message.
        const size_t room = kErrorCap > body.size() ? kErrorCap - body.size() : 0;
        body.append(reinterpret_cast<const char*>(data), len < room ? len : room);
        return true;
      },
      cancelled, complete);
  // A cancelled seek closes its connection, which is what withdraws it; the
  // activity checks the games list itself.
  if (cancelled()) return;
  if (status == 401) {
    postKind(StreamMsg::Kind::AuthFailed, status);
  } else if (status == 429) {
    postKind(StreamMsg::Kind::RateLimited, status);
  } else if (status == 200 && complete) {
    postKind(StreamMsg::Kind::SeekEnded, status);
  } else {
    postKind(StreamMsg::Kind::SeekFailed, status == 200 ? -1 : status, http::errorText(body));
  }
}

void Stream::Shared::runCommand(const CommandRequest& request) {
  std::string body;
  if (request.kind == CommandRequest::Kind::Playing) {
    http::logHeap("playing");
    const int status = http::get(commandClient, "/api/account/playing?nb=50", token, body, kPlayingCap);
    auto msg = makeUniqueNoThrow<StreamMsg>();
    if (!msg) {
      LOG_ERR("LICHESS", "OOM: StreamMsg");
      return;
    }
    if (status == 200 && parsePlaying(body, msg->playing)) {
      msg->kind = StreamMsg::Kind::Playing;
    } else if (status == 401) {
      msg->kind = StreamMsg::Kind::AuthFailed;
    } else if (status == 429) {
      msg->kind = StreamMsg::Kind::RateLimited;
    } else {
      msg->kind = StreamMsg::Kind::PlayingFailed;
    }
    msg->httpStatus = status;
    post(std::move(msg));
    return;
  }
  if (request.kind == CommandRequest::Kind::Account) {
    http::logHeap("account");
    const int status = http::get(commandClient, "/api/account", token, body, 8192);
    std::string username;
    if (status == 200 && parseAccount(body, username)) {
      postKind(StreamMsg::Kind::Account, status, username);
    } else if (status == 401) {
      postKind(StreamMsg::Kind::AuthFailed, status);
    } else {
      postKind(StreamMsg::Kind::AccountFailed, status);
    }
    return;
  }

  std::string path = std::string("/api/board/game/") + request.gameId;
  switch (request.command) {
    case CommandKind::Move:
      path += "/move/";
      path += request.uci;
      break;
    case CommandKind::Resign:
      path += "/resign";
      break;
    case CommandKind::Abort:
      path += "/abort";
      break;
    case CommandKind::DrawYes:
      path += "/draw/yes";
      break;
    case CommandKind::DrawNo:
      path += "/draw/no";
      break;
    case CommandKind::ClaimVictory:
      path += "/claim-victory";
      break;
  }
  const int status = http::post(commandClient, path, token, "", body, kErrorCap);
  if (status == 200) return;
  LOG_ERR("LICHESS", "Command %d failed with status %d", static_cast<int>(request.command), status);
  auto msg = makeUniqueNoThrow<StreamMsg>();
  if (!msg) {
    LOG_ERR("LICHESS", "OOM: StreamMsg");
    return;
  }
  msg->kind = status == 401 ? StreamMsg::Kind::AuthFailed
                            : (status == 429 ? StreamMsg::Kind::RateLimited : StreamMsg::Kind::CommandFailed);
  msg->command = request.command;
  msg->httpStatus = status;
  msg->text = http::errorText(body);
  post(std::move(msg));
}

bool Stream::start(const std::string& token) {
  stop();
  std::shared_ptr<Shared> shared(new (std::nothrow) Shared());
  if (!shared) {
    LOG_ERR("LICHESS", "OOM: stream state");
    return false;
  }
  shared->token = token;
  shared->lineBuffer = static_cast<char*>(heap_caps_malloc(kLineBuffer, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  shared->streamQueue = xQueueCreate(2, sizeof(StreamRequest));
  shared->commandQueue = xQueueCreate(8, sizeof(CommandRequest));
  shared->outbox = xQueueCreate(kOutboxDepth, sizeof(StreamMsg*));
  if (shared->lineBuffer == nullptr || shared->streamQueue == nullptr || shared->commandQueue == nullptr ||
      shared->outbox == nullptr) {
    LOG_ERR("LICHESS", "OOM: stream buffers or queues");
    return false;
  }
  if (!createWorker(&streamWorker, "lichess_stream", shared, shared->streamTask, shared->streamStackExternal) ||
      !createWorker(&commandWorker, "lichess_cmd", shared, shared->commandTask, shared->commandStackExternal)) {
    LOG_ERR("LICHESS", "Could not start the network workers");
    shared->stopping = true;
    joinWorker(shared->streamTask, shared->streamStackExternal);
    return false;
  }
  shared_ = std::move(shared);
  return true;
}

void Stream::stop() {
  if (!shared_) return;
  shared_->stopping = true;
  ++shared_->generation;
  joinWorker(shared_->streamTask, shared_->streamStackExternal);
  joinWorker(shared_->commandTask, shared_->commandStackExternal);
  shared_.reset();
}

void Stream::watchGame(const std::string& gameId) {
  if (!shared_) return;
  StreamRequest request;
  request.kind = StreamRequest::Kind::Game;
  copyId(request.gameId, gameId);
  request.generation = ++shared_->generation;
  if (xQueueSend(shared_->streamQueue, &request, 0) != pdTRUE) LOG_ERR("LICHESS", "Stream queue full");
}

void Stream::seek(const TimeControl& timeControl, const bool rated) {
  if (!shared_) return;
  StreamRequest request;
  request.kind = StreamRequest::Kind::Seek;
  request.minutes = timeControl.minutes;
  request.increment = timeControl.increment;
  request.rated = rated;
  request.generation = ++shared_->generation;
  if (xQueueSend(shared_->streamQueue, &request, 0) != pdTRUE) LOG_ERR("LICHESS", "Stream queue full");
}

void Stream::cancelStream() {
  if (shared_) ++shared_->generation;
}

void Stream::command(const CommandKind kind, const std::string& gameId, const char* uci) {
  if (!shared_) return;
  CommandRequest request;
  request.kind = CommandRequest::Kind::Action;
  request.command = kind;
  copyId(request.gameId, gameId);
  std::snprintf(request.uci, sizeof(request.uci), "%s", uci);
  if (xQueueSend(shared_->commandQueue, &request, 0) != pdTRUE) {
    LOG_ERR("LICHESS", "Command queue full");
    shared_->postKind(StreamMsg::Kind::CommandFailed, -1);
  }
}

void Stream::fetchPlaying() {
  if (!shared_) return;
  CommandRequest request;
  request.kind = CommandRequest::Kind::Playing;
  if (xQueueSend(shared_->commandQueue, &request, 0) != pdTRUE) LOG_ERR("LICHESS", "Command queue full");
}

void Stream::fetchAccount() {
  if (!shared_) return;
  CommandRequest request;
  request.kind = CommandRequest::Kind::Account;
  if (xQueueSend(shared_->commandQueue, &request, 0) != pdTRUE) LOG_ERR("LICHESS", "Command queue full");
}

bool Stream::poll(StreamMsg& out) {
  if (!shared_) return false;
  StreamMsg* raw = nullptr;
  if (xQueueReceive(shared_->outbox, &raw, 0) != pdTRUE) return false;
  std::unique_ptr<StreamMsg> msg(raw);
  out = std::move(*msg);
  return true;
}

#else

// The simulator has no TLS: the app replays its demo file instead.
struct Stream::Shared {};

bool Stream::start(const std::string&) { return false; }
void Stream::stop() { shared_.reset(); }
void Stream::watchGame(const std::string&) {}
void Stream::seek(const TimeControl&, bool) {}
void Stream::cancelStream() {}
void Stream::command(CommandKind, const std::string&, const char*) {}
void Stream::fetchPlaying() {}
void Stream::fetchAccount() {}
bool Stream::poll(StreamMsg&) { return false; }

#endif

}  // namespace lichess
