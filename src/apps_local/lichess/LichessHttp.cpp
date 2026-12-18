#include "LichessHttp.h"

#include <Logging.h>

#include "LichessJson.h"

#if defined(FREEINK_NET_WOLFSSL)
#include <SecureHttpClient.h>
#include <esp_heap_caps.h>

// lichess.org is issued by Google Trust Services (WE1, under GTS Root R4) as
// of 2026-12; the bundle also covers Let's Encrypt, so a change of issuer
// between those two does not lock the app out.
#include "../study/StudySyncRoots.h"
#endif

namespace lichess::http {

namespace {
constexpr char kBase[] = "https://lichess.org";
}

std::string errorText(const std::string& body) {
  Json root;
  if (!parseJson(body.data(), body.size(), root)) return "";
  return stringOr(root, "error");
}

#if defined(FREEINK_NET_WOLFSSL)

bool prepare(freeink::SecureHttpClient& client, const std::string& path, const std::string& token,
             const uint32_t timeoutMs) {
  client.setCACert(study::kBridgeCaRoots);
  client.setTimeout(timeoutMs);
  client.setUserAgent("CrossPlay-ESP32-" CROSSPOINT_VERSION);
  if (!client.begin(std::string(kBase) + path)) return false;
  if (!token.empty()) client.addHeader("Authorization", "Bearer " + token);
  return true;
}

int get(freeink::SecureHttpClient& client, const std::string& path, const std::string& token, std::string& body,
        const size_t cap) {
  body.clear();
  if (!prepare(client, path, token, 20000)) return -1;
  client.addHeader("Accept", "application/json");
  bool overflow = false;
  const int status = client.GET([&body, &overflow, cap](const uint8_t* data, const size_t len) {
    if (body.size() + len > cap) {
      overflow = true;
      return false;
    }
    body.append(reinterpret_cast<const char*>(data), len);
    return true;
  });
  return overflow ? -1 : status;
}

int post(freeink::SecureHttpClient& client, const std::string& path, const std::string& token, const std::string& form,
         std::string& body, const size_t cap) {
  body.clear();
  if (!prepare(client, path, token, 20000)) return -1;
  client.addHeader("Accept", "application/json");
  if (form.empty()) {
    // The client writes no Content-Length for an empty body, and a POST
    // without one can be refused with 411.
    client.addHeader("Content-Length", "0");
  } else {
    client.addHeader("Content-Type", "application/x-www-form-urlencoded");
  }
  return client.sendRequest("POST", reinterpret_cast<const uint8_t*>(form.data()), form.size(),
                            [&body, cap](const uint8_t* data, const size_t len) {
                              const size_t room = cap > body.size() ? cap - body.size() : 0;
                              body.append(reinterpret_cast<const char*>(data), len < room ? len : room);
                              return true;
                            });
}

int stream(freeink::SecureHttpClient& client, const char* method, const std::string& path, const std::string& token,
           const std::string& form, const DataCallback& onData, const AbortCallback& shouldAbort, bool& complete) {
  complete = false;
  // Long enough for an opponent who thinks for a minute without Lichess sending
  // a keep-alive; a stream that goes quiet past this reconnects.
  if (!prepare(client, path, token, 60000)) return -1;
  client.addHeader("Accept", "application/x-ndjson");
  if (!form.empty()) client.addHeader("Content-Type", "application/x-www-form-urlencoded");
  const int status =
      client.sendRequest(method, reinterpret_cast<const uint8_t*>(form.data()), form.size(), onData, shouldAbort);
  complete = status > 0 && client.responseComplete() && !client.aborted() && !client.callbackAborted();
  return status;
}

void logHeap(const char* what) {
  LOG_INF("LICHESS", "%s: internal free=%u largest=%u, psram free=%u", what,
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

#else

bool prepare(freeink::SecureHttpClient&, const std::string&, const std::string&, uint32_t) { return false; }
int get(freeink::SecureHttpClient&, const std::string&, const std::string&, std::string& body, size_t) {
  body.clear();
  return -1;
}
int post(freeink::SecureHttpClient&, const std::string&, const std::string&, const std::string&, std::string& body,
         size_t) {
  body.clear();
  return -1;
}
int stream(freeink::SecureHttpClient&, const char*, const std::string&, const std::string&, const std::string&,
           const DataCallback&, const AbortCallback&, bool& complete) {
  complete = false;
  return -1;
}
void logHeap(const char*) {}

#endif

}  // namespace lichess::http
