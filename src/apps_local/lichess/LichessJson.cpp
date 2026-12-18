#include "LichessJson.h"

#include <Utf8.h>

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace lichess {

namespace {

class JsonReader {
 public:
  JsonReader(const char* text, const size_t len) : p_(text), end_(text + len) {}

  bool document(Json& out) {
    space();
    if (!value(out, 0)) return false;
    space();
    return p_ == end_;
  }

 private:
  static constexpr int kMaxDepth = 24;
  static constexpr int kMaxNodes = 2000;

  void space() {
    while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) ++p_;
  }

  bool literal(const char* word) {
    const size_t n = std::strlen(word);
    if (static_cast<size_t>(end_ - p_) < n || std::memcmp(p_, word, n) != 0) return false;
    p_ += n;
    return true;
  }

  bool value(Json& out, const int depth) {
    if (depth > kMaxDepth || ++nodes_ > kMaxNodes || p_ >= end_) return false;
    switch (*p_) {
      case '{':
        return object(out, depth);
      case '[':
        return array(out, depth);
      case '"':
        out.type = Json::Type::String;
        return string(out.text);
      case 't':
        out.type = Json::Type::Bool;
        out.boolean = true;
        return literal("true");
      case 'f':
        out.type = Json::Type::Bool;
        out.boolean = false;
        return literal("false");
      case 'n':
        out.type = Json::Type::Null;
        return literal("null");
      default:
        return number(out);
    }
  }

  static bool digit(const char c) { return c >= '0' && c <= '9'; }

  bool number(Json& out) {
    const char* start = p_;
    if (p_ < end_ && *p_ == '-') ++p_;
    if (p_ >= end_ || !digit(*p_)) return false;
    while (p_ < end_ && digit(*p_)) ++p_;
    if (p_ < end_ && *p_ == '.') {
      ++p_;
      if (p_ >= end_ || !digit(*p_)) return false;
      while (p_ < end_ && digit(*p_)) ++p_;
    }
    if (p_ < end_ && (*p_ == 'e' || *p_ == 'E')) {
      ++p_;
      if (p_ < end_ && (*p_ == '+' || *p_ == '-')) ++p_;
      if (p_ >= end_ || !digit(*p_)) return false;
      while (p_ < end_ && digit(*p_)) ++p_;
    }
    char buffer[40];
    const size_t length = static_cast<size_t>(p_ - start);
    if (length >= sizeof(buffer)) return false;
    std::memcpy(buffer, start, length);
    buffer[length] = '\0';
    out.type = Json::Type::Number;
    out.number = std::strtod(buffer, nullptr);
    return std::isfinite(out.number);
  }

  bool hex4(uint32_t& out) {
    if (end_ - p_ < 4) return false;
    out = 0;
    for (int i = 0; i < 4; ++i) {
      const char c = *p_++;
      out <<= 4;
      if (c >= '0' && c <= '9') {
        out |= static_cast<uint32_t>(c - '0');
      } else if (c >= 'a' && c <= 'f') {
        out |= static_cast<uint32_t>(c - 'a' + 10);
      } else if (c >= 'A' && c <= 'F') {
        out |= static_cast<uint32_t>(c - 'A' + 10);
      } else {
        return false;
      }
    }
    return true;
  }

  bool string(std::string& out) {
    ++p_;  // the opening quote
    while (p_ < end_) {
      const char c = *p_++;
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) return false;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (p_ >= end_) return false;
      const char e = *p_++;
      switch (e) {
        case '"':
        case '\\':
        case '/':
          out += e;
          break;
        case 'b':
        case 'f':
        case 'n':
        case 'r':
        case 't':
          // Nothing this app shows has a use for control characters; a space
          // keeps the words either side apart.
          out += ' ';
          break;
        case 'u': {
          uint32_t cp = 0;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            uint32_t low = 0;
            if (end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
              p_ += 2;
              if (!hex4(low)) return false;
            }
            cp = (low >= 0xDC00 && low <= 0xDFFF) ? 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00) : 0xFFFD;
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
          }
          utf8AppendCodepoint(cp, out);
          break;
        }
        default:
          return false;
      }
    }
    return false;
  }

  bool array(Json& out, const int depth) {
    out.type = Json::Type::Array;
    ++p_;
    space();
    if (p_ < end_ && *p_ == ']') {
      ++p_;
      return true;
    }
    while (true) {
      out.items.emplace_back();
      space();
      if (!value(out.items.back(), depth + 1)) return false;
      space();
      if (p_ >= end_) return false;
      if (*p_ == ',') {
        ++p_;
        continue;
      }
      if (*p_ == ']') {
        ++p_;
        return true;
      }
      return false;
    }
  }

  bool object(Json& out, const int depth) {
    out.type = Json::Type::Object;
    ++p_;
    space();
    if (p_ < end_ && *p_ == '}') {
      ++p_;
      return true;
    }
    while (true) {
      space();
      if (p_ >= end_ || *p_ != '"') return false;
      out.members.emplace_back();
      if (!string(out.members.back().first)) return false;
      space();
      if (p_ >= end_ || *p_ != ':') return false;
      ++p_;
      space();
      if (!value(out.members.back().second, depth + 1)) return false;
      space();
      if (p_ >= end_) return false;
      if (*p_ == ',') {
        ++p_;
        continue;
      }
      if (*p_ == '}') {
        ++p_;
        return true;
      }
      return false;
    }
  }

  const char* p_;
  const char* end_;
  int nodes_ = 0;
};

}  // namespace

const Json* Json::get(const char* key) const {
  if (type != Type::Object) return nullptr;
  for (const auto& member : members) {
    if (member.first == key) return &member.second;
  }
  return nullptr;
}

bool parseJson(const char* text, const size_t len, Json& out) {
  out = Json{};
  JsonReader reader(text, len);
  return reader.document(out);
}

std::string stringOr(const Json& object, const char* key, const char* fallback) {
  const Json* value = object.get(key);
  return value != nullptr && value->isString() ? value->text : std::string(fallback);
}

int64_t intOr(const Json& object, const char* key, const int64_t fallback) {
  const Json* value = object.get(key);
  return value != nullptr && value->isNumber() ? static_cast<int64_t>(value->number) : fallback;
}

bool boolOr(const Json& object, const char* key, const bool fallback) {
  const Json* value = object.get(key);
  return value != nullptr && value->type == Json::Type::Bool ? value->boolean : fallback;
}

}  // namespace lichess
