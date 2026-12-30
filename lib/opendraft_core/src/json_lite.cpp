#include "opendraft/json_lite.h"

#include <cstdio>
#include <cstring>

namespace opendraft {
namespace {

constexpr size_t kMaxJsonBodyBytes = 2048;
constexpr size_t kMaxKeyLen = 39;
constexpr size_t kMaxStrValLen = 255;

bool isWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

void skipWs(const char* json, size_t len, size_t& pos) {
  while (pos < len && isWs(json[pos])) {
    ++pos;
  }
}

bool parseJsonString(const char* json, size_t len, size_t& pos, char* out, size_t out_size) {
  if (pos >= len || json[pos] != '"' || out == nullptr || out_size == 0) {
    return false;
  }
  ++pos;  // skip opening quote
  size_t out_len = 0;

  while (pos < len) {
    const char c = json[pos++];
    if (c == '"') {
      out[out_len] = '\0';
      return true;
    }

    char decoded = c;
    if (c == '\\') {
      if (pos >= len) {
        return false;
      }
      const char esc = json[pos++];
      switch (esc) {
        case '"':
          decoded = '"';
          break;
        case '\\':
          decoded = '\\';
          break;
        case '/':
          decoded = '/';
          break;
        case 'b':
          decoded = '\b';
          break;
        case 'f':
          decoded = '\f';
          break;
        case 'n':
          decoded = '\n';
          break;
        case 'r':
          decoded = '\r';
          break;
        case 't':
          decoded = '\t';
          break;
        default:
          return false;
      }
    } else if (static_cast<unsigned char>(c) < 0x20) {
      return false;
    }

    if (out_len + 1 >= out_size) {
      return false;
    }
    out[out_len++] = decoded;
  }

  return false;
}

bool matchLiteral(const char* json, size_t len, size_t& pos, const char* lit) {
  const size_t lit_len = std::strlen(lit);
  if (pos + lit_len > len) {
    return false;
  }
  if (std::memcmp(json + pos, lit, lit_len) != 0) {
    return false;
  }
  pos += lit_len;
  return true;
}

bool parseInt32(const char* json, size_t len, size_t& pos, int32_t& out) {
  if (pos >= len) {
    return false;
  }
  bool neg = false;
  if (json[pos] == '-') {
    neg = true;
    ++pos;
  }
  if (pos >= len || json[pos] < '0' || json[pos] > '9') {
    return false;
  }

  uint64_t acc = 0;
  const uint64_t limit = neg ? 2147483648ULL : 2147483647ULL;
  while (pos < len && json[pos] >= '0' && json[pos] <= '9') {
    acc = acc * 10ULL + static_cast<uint64_t>(json[pos] - '0');
    if (acc > limit) {
      return false;
    }
    ++pos;
  }

  // Reject floating-point or exponent forms for integer fields.
  if (pos < len && (json[pos] == '.' || json[pos] == 'e' || json[pos] == 'E')) {
    return false;
  }

  if (neg) {
    out = acc == 2147483648ULL ? INT32_MIN : -static_cast<int32_t>(acc);
  } else {
    out = static_cast<int32_t>(acc);
  }
  return true;
}

}  // namespace

JsonWriter::JsonWriter(char* buffer, size_t capacity) : buffer_(buffer), capacity_(capacity) {
  if (buffer_ != nullptr && capacity_ > 0) {
    buffer_[0] = '\0';
  } else {
    overflowed_ = true;
  }
}

void JsonWriter::putChar(char ch) {
  if (overflowed_ || buffer_ == nullptr) {
    overflowed_ = true;
    return;
  }
  if (length_ + 1 >= capacity_) {
    overflowed_ = true;
    return;
  }
  buffer_[length_++] = ch;
  buffer_[length_] = '\0';
}

void JsonWriter::putRaw(const char* str) {
  if (str == nullptr) {
    return;
  }
  for (size_t i = 0; str[i] != '\0'; ++i) {
    putChar(str[i]);
  }
}

void JsonWriter::writeCommaIfNeeded() {
  if (depth_ > 0 && !expect_value_ && need_comma_[depth_ - 1]) {
    putChar(',');
  }
}

void JsonWriter::markValueWritten() {
  expect_value_ = false;
  if (depth_ > 0) {
    need_comma_[depth_ - 1] = true;
  }
}

JsonWriter& JsonWriter::beginObject() {
  writeCommaIfNeeded();
  putChar('{');
  expect_value_ = false;
  if (depth_ < kMaxDepth) {
    need_comma_[depth_++] = false;
  } else {
    overflowed_ = true;
  }
  return *this;
}

JsonWriter& JsonWriter::endObject() {
  if (depth_ == 0) {
    overflowed_ = true;
    return *this;
  }
  --depth_;
  putChar('}');
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::beginArray() {
  writeCommaIfNeeded();
  putChar('[');
  expect_value_ = false;
  if (depth_ < kMaxDepth) {
    need_comma_[depth_++] = false;
  } else {
    overflowed_ = true;
  }
  return *this;
}

JsonWriter& JsonWriter::endArray() {
  if (depth_ == 0) {
    overflowed_ = true;
    return *this;
  }
  --depth_;
  putChar(']');
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::key(const char* name) {
  writeCommaIfNeeded();
  expect_value_ = true;
  stringValue(name);
  putChar(':');
  expect_value_ = true;
  return *this;
}

JsonWriter& JsonWriter::stringValue(const char* value) {
  writeCommaIfNeeded();
  putChar('"');
  if (value != nullptr) {
    static constexpr char kHex[] = "0123456789abcdef";
    for (size_t i = 0; value[i] != '\0'; ++i) {
      const auto c = static_cast<unsigned char>(value[i]);
      switch (c) {
        case '"':
          putRaw("\\\"");
          break;
        case '\\':
          putRaw("\\\\");
          break;
        case '\b':
          putRaw("\\b");
          break;
        case '\f':
          putRaw("\\f");
          break;
        case '\n':
          putRaw("\\n");
          break;
        case '\r':
          putRaw("\\r");
          break;
        case '\t':
          putRaw("\\t");
          break;
        default:
          if (c < 0x20) {
            const char esc[7] = {'\\', 'u', '0', '0', kHex[(c >> 4) & 0x0F], kHex[c & 0x0F], '\0'};
            putRaw(esc);
          } else {
            putChar(static_cast<char>(c));
          }
          break;
      }
    }
  }
  putChar('"');
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::intValue(int32_t value) {
  writeCommaIfNeeded();
  char tmp[16] = {};
  std::snprintf(tmp, sizeof(tmp), "%ld", static_cast<long>(value));
  putRaw(tmp);
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::uintValue(uint32_t value) {
  writeCommaIfNeeded();
  char tmp[16] = {};
  std::snprintf(tmp, sizeof(tmp), "%lu", static_cast<unsigned long>(value));
  putRaw(tmp);
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::boolValue(bool value) {
  writeCommaIfNeeded();
  putRaw(value ? "true" : "false");
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::nullValue() {
  writeCommaIfNeeded();
  putRaw("null");
  markValueWritten();
  return *this;
}

JsonWriter& JsonWriter::fieldString(const char* name, const char* value) {
  return key(name).stringValue(value);
}

JsonWriter& JsonWriter::fieldInt(const char* name, int32_t value) {
  return key(name).intValue(value);
}

JsonWriter& JsonWriter::fieldUint(const char* name, uint32_t value) {
  return key(name).uintValue(value);
}

JsonWriter& JsonWriter::fieldBool(const char* name, bool value) {
  return key(name).boolValue(value);
}

bool parseFlatJsonObject(const char* json, size_t len, JsonFieldCallback cb, void* ctx) {
  if (json == nullptr || cb == nullptr || len == 0 || len > kMaxJsonBodyBytes) {
    return false;
  }

  size_t pos = 0;
  skipWs(json, len, pos);
  if (pos >= len || json[pos] != '{') {
    return false;
  }
  ++pos;
  skipWs(json, len, pos);

  if (pos < len && json[pos] == '}') {
    ++pos;
    skipWs(json, len, pos);
    return pos == len;
  }

  while (pos < len) {
    char key[kMaxKeyLen + 1] = {};
    if (!parseJsonString(json, len, pos, key, sizeof(key))) {
      return false;
    }

    skipWs(json, len, pos);
    if (pos >= len || json[pos] != ':') {
      return false;
    }
    ++pos;
    skipWs(json, len, pos);
    if (pos >= len) {
      return false;
    }

    if (json[pos] == '"') {
      char val[kMaxStrValLen + 1] = {};
      if (!parseJsonString(json, len, pos, val, sizeof(val))) {
        return false;
      }
      if (!cb(key, JsonValueType::kString, val, false, 0, ctx)) {
        return false;
      }
    } else if (json[pos] == 't') {
      if (!matchLiteral(json, len, pos, "true") ||
          !cb(key, JsonValueType::kBool, "", true, 0, ctx)) {
        return false;
      }
    } else if (json[pos] == 'f') {
      if (!matchLiteral(json, len, pos, "false") ||
          !cb(key, JsonValueType::kBool, "", false, 0, ctx)) {
        return false;
      }
    } else if (json[pos] == 'n') {
      if (!matchLiteral(json, len, pos, "null") ||
          !cb(key, JsonValueType::kNull, "", false, 0, ctx)) {
        return false;
      }
    } else if (json[pos] == '-' || (json[pos] >= '0' && json[pos] <= '9')) {
      int32_t num = 0;
      if (!parseInt32(json, len, pos, num) || !cb(key, JsonValueType::kInt, "", false, num, ctx)) {
        return false;
      }
    } else {
      return false;
    }

    skipWs(json, len, pos);
    if (pos >= len) {
      return false;
    }
    if (json[pos] == ',') {
      ++pos;
      skipWs(json, len, pos);
      continue;
    }
    if (json[pos] == '}') {
      ++pos;
      skipWs(json, len, pos);
      return pos == len;
    }
    return false;
  }

  return false;
}

}  // namespace opendraft
