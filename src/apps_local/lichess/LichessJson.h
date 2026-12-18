#pragma once

// A small JSON tree reader for what lichess.org sends: one NDJSON line, or the
// few-KB answer of /api/account/playing.
//
// Freestanding, as WeatherCore's reader is, so the parsing runs in the host
// tests. Bounded by nesting depth and node count, so a hostile or broken answer
// costs a refusal rather than the stack or the heap.

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace lichess {

struct Json {
  enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string text;
  std::vector<Json> items;
  std::vector<std::pair<std::string, Json>> members;

  // The member named `key`, or nullptr when this is not an object or has none.
  const Json* get(const char* key) const;

  bool isString() const { return type == Type::String; }
  bool isNumber() const { return type == Type::Number; }
  bool isObject() const { return type == Type::Object; }
  bool isArray() const { return type == Type::Array; }
};

// Parses the whole of `text` as one JSON value. False on any syntax error,
// trailing bytes, or a document past the depth (24) or node (2000) caps.
bool parseJson(const char* text, size_t len, Json& out);

// Member helpers that read a typed value or fall back when it is absent or of
// another type.
std::string stringOr(const Json& object, const char* key, const char* fallback = "");
int64_t intOr(const Json& object, const char* key, int64_t fallback);
bool boolOr(const Json& object, const char* key, bool fallback);

}  // namespace lichess
