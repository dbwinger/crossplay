#pragma once

// Requests to lichess.org: one place that sets the verification roots, the
// token and the identity, so no LICHESS request can go out without them.
//
// Device only. In the simulator (no wolfSSL) every call answers -1, and the
// app plays its demo file instead of the network.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace freeink {
class SecureHttpClient;
}

namespace lichess::http {

using DataCallback = std::function<bool(const uint8_t* data, size_t len)>;
using AbortCallback = std::function<bool()>;

// Points `client` at https://lichess.org`path` with the token, the roots and
// a timeout. Every request below goes through it.
bool prepare(freeink::SecureHttpClient& client, const std::string& path, const std::string& token, uint32_t timeoutMs);

// A short GET whose body is kept, at most `cap` bytes. Returns the HTTP status,
// or -1 on a transport failure or a body past the cap.
int get(freeink::SecureHttpClient& client, const std::string& path, const std::string& token, std::string& body,
        size_t cap);

// A POST with a form body (empty for the Board API's action endpoints). The
// first `cap` bytes of the answer are kept for an error message.
int post(freeink::SecureHttpClient& client, const std::string& path, const std::string& token, const std::string& form,
         std::string& body, size_t cap);

// A request whose body streams to onData until the server closes it, the
// callback refuses, or shouldAbort says so. `complete` is true only when the
// server ended the body itself.
int stream(freeink::SecureHttpClient& client, const char* method, const std::string& path, const std::string& token,
           const std::string& form, const DataCallback& onData, const AbortCallback& shouldAbort, bool& complete);

// The "error" text of a Lichess error answer, or "" when there is none.
std::string errorText(const std::string& body);

// Logs the internal heap a TLS connection is about to compete for.
void logHeap(const char* what);

}  // namespace lichess::http
