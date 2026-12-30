#pragma once

#include <cstddef>
#include <cstdint>

namespace opendraft {

class JsonWriter {
 public:
  JsonWriter(char* buffer, size_t capacity);

  JsonWriter& beginObject();
  JsonWriter& endObject();
  JsonWriter& beginArray();
  JsonWriter& endArray();
  JsonWriter& key(const char* name);

  JsonWriter& stringValue(const char* value);
  JsonWriter& intValue(int32_t value);
  JsonWriter& uintValue(uint32_t value);
  JsonWriter& boolValue(bool value);
  JsonWriter& nullValue();

  JsonWriter& fieldString(const char* name, const char* value);
  JsonWriter& fieldInt(const char* name, int32_t value);
  JsonWriter& fieldUint(const char* name, uint32_t value);
  JsonWriter& fieldBool(const char* name, bool value);

  bool overflowed() const { return overflowed_; }
  size_t length() const { return length_; }
  const char* data() const { return buffer_; }

 private:
  void putChar(char ch);
  void putRaw(const char* str);
  void writeCommaIfNeeded();
  void markValueWritten();

  static constexpr size_t kMaxDepth = 8;

  char* buffer_;
  size_t capacity_;
  size_t length_ = 0;
  bool overflowed_ = false;
  bool expect_value_ = false;
  bool need_comma_[kMaxDepth] = {};
  size_t depth_ = 0;
};

enum class JsonValueType : uint8_t {
  kString = 0,
  kBool,
  kInt,
  kNull,
};

using JsonFieldCallback = bool (*)(const char* key, JsonValueType type, const char* str_val,
                                   bool bool_val, int32_t int_val, void* ctx);

bool parseFlatJsonObject(const char* json, size_t len, JsonFieldCallback cb, void* ctx);

}  // namespace opendraft
