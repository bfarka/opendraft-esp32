#include "opendraft/ota_manifest.h"

#include <opendraft/json_lite.h>
#include <opendraft/semver.h>

#include <cctype>
#include <cstring>

namespace opendraft {
namespace {

void copyStr(char* dst, size_t dst_size, const char* src) {
  if (dst == nullptr || dst_size == 0) {
    return;
  }
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  const size_t len = std::strlen(src);
  const size_t n = len < (dst_size - 1) ? len : (dst_size - 1);
  if (n > 0) {
    std::memcpy(dst, src, n);
  }
  dst[n] = '\0';
}

bool hasControlOrWhitespace(const char* s) {
  for (size_t i = 0; s[i] != '\0'; ++i) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c <= 0x20 || c >= 0x7F) {
      return true;
    }
  }
  return false;
}

bool startsWithIgnoreCase(const char* s, const char* prefix) {
  size_t i = 0;
  while (prefix[i] != '\0') {
    if (s[i] == '\0') {
      return false;
    }
    if (std::tolower(static_cast<unsigned char>(s[i])) !=
        std::tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
    ++i;
  }
  return true;
}

bool endsWithIgnoreCase(const char* s, size_t len, const char* suffix) {
  const size_t slen = std::strlen(suffix);
  if (len < slen) {
    return false;
  }
  const char* tail = s + (len - slen);
  for (size_t i = 0; i < slen; ++i) {
    if (std::tolower(static_cast<unsigned char>(tail[i])) !=
        std::tolower(static_cast<unsigned char>(suffix[i]))) {
      return false;
    }
  }
  return true;
}

bool equalsIgnoreCase(const char* a, size_t alen, const char* b) {
  const size_t blen = std::strlen(b);
  if (alen != blen) {
    return false;
  }
  for (size_t i = 0; i < alen; ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

bool isHexChar(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

struct ManifestParseCtx {
  OtaManifest* manifest = nullptr;
  bool has_schema = false;
  bool has_version = false;
  bool has_board = false;
  bool has_firmware_url = false;
  bool has_firmware_size = false;
  bool has_firmware_sha256 = false;
  const char* error = "Invalid manifest JSON";
};

bool onManifestField(const char* key, JsonValueType type, const char* str_val, bool /*bool_val*/,
                     int32_t int_val, void* ctx) {
  auto* c = static_cast<ManifestParseCtx*>(ctx);
  if (std::strcmp(key, "schema") == 0) {
    if (type != JsonValueType::kInt || int_val <= 0) {
      c->error = "Manifest schema must be a positive integer";
      return false;
    }
    c->has_schema = true;
    c->manifest->schema = static_cast<uint32_t>(int_val);
    return true;
  }
  if (std::strcmp(key, "version") == 0) {
    if (type != JsonValueType::kString) {
      c->error = "Manifest version must be a string";
      return false;
    }
    c->has_version = true;
    copyStr(c->manifest->version, sizeof(c->manifest->version), str_val);
    return true;
  }
  if (std::strcmp(key, "tag") == 0) {
    if (type != JsonValueType::kString) {
      c->error = "Manifest tag must be a string";
      return false;
    }
    copyStr(c->manifest->tag, sizeof(c->manifest->tag), str_val);
    return true;
  }
  if (std::strcmp(key, "board") == 0) {
    if (type != JsonValueType::kString) {
      c->error = "Manifest board must be a string";
      return false;
    }
    c->has_board = true;
    copyStr(c->manifest->board, sizeof(c->manifest->board), str_val);
    return true;
  }
  if (std::strcmp(key, "publishedAt") == 0) {
    if (type == JsonValueType::kString) {
      copyStr(c->manifest->published_at, sizeof(c->manifest->published_at), str_val);
    }
    return true;
  }
  if (std::strcmp(key, "firmwareUrl") == 0) {
    if (type != JsonValueType::kString) {
      c->error = "Manifest firmwareUrl must be a string";
      return false;
    }
    c->has_firmware_url = true;
    copyStr(c->manifest->firmware_url, sizeof(c->manifest->firmware_url), str_val);
    return true;
  }
  if (std::strcmp(key, "firmwareSize") == 0) {
    if (type != JsonValueType::kInt || int_val <= 0) {
      c->error = "Manifest firmwareSize must be a positive integer";
      return false;
    }
    c->has_firmware_size = true;
    c->manifest->firmware_size = static_cast<uint32_t>(int_val);
    return true;
  }
  if (std::strcmp(key, "firmwareSha256") == 0) {
    if (type != JsonValueType::kString) {
      c->error = "Manifest firmwareSha256 must be a string";
      return false;
    }
    c->has_firmware_sha256 = true;
    copyStr(c->manifest->firmware_sha256, sizeof(c->manifest->firmware_sha256), str_val);
    return true;
  }
  if (std::strcmp(key, "releaseUrl") == 0) {
    if (type == JsonValueType::kString) {
      copyStr(c->manifest->release_url, sizeof(c->manifest->release_url), str_val);
    }
    return true;
  }
  if (std::strcmp(key, "notes") == 0) {
    if (type == JsonValueType::kString) {
      copyStr(c->manifest->notes, sizeof(c->manifest->notes), str_val);
    }
    return true;
  }
  return true;
}

}  // namespace

bool isAllowedOtaFirmwareUrl(const char* url) {
  if (url == nullptr || hasControlOrWhitespace(url)) {
    return false;
  }
  const size_t prefix_len = std::strlen(kOtaAllowedDownloadPrefix);
  if (std::strncmp(url, kOtaAllowedDownloadPrefix, prefix_len) != 0) {
    return false;
  }
  // Ensure there is an actual path segment after the prefix and no query-free traversal.
  const char* rest = url + prefix_len;
  return rest[0] != '\0' && std::strstr(rest, "..") == nullptr && std::strlen(url) < 192;
}

bool isAllowedOtaRedirectUrl(const char* url) {
  if (url == nullptr || hasControlOrWhitespace(url)) {
    return false;
  }
  constexpr const char* kHttps = "https://";
  if (!startsWithIgnoreCase(url, kHttps)) {
    return false;
  }
  const char* host_start = url + std::strlen(kHttps);
  const char* host_end = host_start;
  while (*host_end != '\0' && *host_end != '/' && *host_end != '?' && *host_end != '#') {
    if (*host_end == '@') {
      // Reject userinfo tricks like https://github.com@evil.example/
      return false;
    }
    ++host_end;
  }
  const size_t authority_len = static_cast<size_t>(host_end - host_start);
  if (authority_len == 0) {
    return false;
  }

  // Strip optional explicit :443 port only; reject any other port.
  size_t host_len = authority_len;
  const char* colon = static_cast<const char*>(std::memchr(host_start, ':', authority_len));
  if (colon != nullptr) {
    const char* port = colon + 1;
    const size_t port_len = static_cast<size_t>(host_end - port);
    if (port_len != 3 || std::memcmp(port, "443", 3) != 0) {
      return false;
    }
    host_len = static_cast<size_t>(colon - host_start);
  }

  if (equalsIgnoreCase(host_start, host_len, "github.com")) {
    return true;
  }
  constexpr const char* kGhCdnSuffix = ".githubusercontent.com";
  if (host_len > std::strlen(kGhCdnSuffix) &&
      endsWithIgnoreCase(host_start, host_len, kGhCdnSuffix)) {
    return true;
  }
  return false;
}

bool isValidSha256Hex(const char* hex) {
  if (hex == nullptr || std::strlen(hex) != 64) {
    return false;
  }
  for (size_t i = 0; i < 64; ++i) {
    if (!isHexChar(hex[i])) {
      return false;
    }
  }
  return true;
}

bool parseOtaManifestJson(const char* json, size_t len, OtaManifest& out, const char** error_out) {
  out = OtaManifest{};
  auto fail = [error_out](const char* msg) {
    if (error_out != nullptr) {
      *error_out = msg;
    }
    return false;
  };

  ManifestParseCtx ctx{};
  ctx.manifest = &out;
  if (!parseFlatJsonObject(json, len, onManifestField, &ctx)) {
    return fail(ctx.error);
  }
  if (!ctx.has_schema || out.schema != 1) {
    return fail("Unsupported manifest schema");
  }
  if (!ctx.has_board || std::strcmp(out.board, kOtaBoardName) != 0) {
    return fail("Manifest board mismatch");
  }
  SemVer ver{};
  if (!ctx.has_version || !parseSemVer(out.version, ver)) {
    return fail("Invalid manifest version");
  }
  if (!ctx.has_firmware_url || !isAllowedOtaFirmwareUrl(out.firmware_url)) {
    return fail("Disallowed firmware URL");
  }
  if (!ctx.has_firmware_size || out.firmware_size == 0 ||
      out.firmware_size > kMaxOtaPartitionBytes) {
    return fail("Firmware size out of range");
  }
  if (!ctx.has_firmware_sha256 || !isValidSha256Hex(out.firmware_sha256)) {
    return fail("Invalid firmware SHA-256 digest");
  }
  for (size_t i = 0; i < 64; ++i) {
    out.firmware_sha256[i] =
        static_cast<char>(std::tolower(static_cast<unsigned char>(out.firmware_sha256[i])));
  }

  if (out.release_url[0] != '\0' && !isAllowedOtaRedirectUrl(out.release_url)) {
    out.release_url[0] = '\0';
  }
  if (error_out != nullptr) {
    *error_out = "";
  }
  return true;
}

bool validateEsp32C6ImageHeader(const uint8_t* data, size_t len, const char** error_out) {
  auto fail = [error_out](const char* msg) {
    if (error_out != nullptr) {
      *error_out = msg;
    }
    return false;
  };

  if (data == nullptr || len < 24) {
    return fail("Firmware image header truncated");
  }
  if (data[0] != 0xE9) {
    return fail("Invalid ESP32 image magic byte");
  }
  const uint16_t chip_id = static_cast<uint16_t>(data[12]) |
                           static_cast<uint16_t>(static_cast<uint16_t>(data[13]) << 8U);
  if (chip_id != kEsp32C6ChipId) {
    return fail("Firmware image is not for ESP32-C6");
  }
  if (error_out != nullptr) {
    *error_out = "";
  }
  return true;
}

}  // namespace opendraft
