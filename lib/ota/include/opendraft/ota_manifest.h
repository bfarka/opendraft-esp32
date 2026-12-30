#pragma once

#include <cstddef>
#include <cstdint>

namespace opendraft {

inline constexpr const char* kOtaRepoSlug = "bfarka/opendraft-esp32";
inline constexpr const char* kOtaBoardName = "esp32-c6-devkitm-1";
inline constexpr const char* kOtaManifestUrl =
    "https://github.com/bfarka/opendraft-esp32/releases/latest/download/manifest.json";
inline constexpr const char* kOtaAllowedDownloadPrefix =
    "https://github.com/bfarka/opendraft-esp32/releases/download/";
inline constexpr uint32_t kMaxOtaPartitionBytes = 0x1F0000U;  // 1,984 KB (no_fs.csv app0/app1)
inline constexpr uint16_t kEsp32C6ChipId = 0x000DU;

struct OtaManifest {
  uint32_t schema = 0;
  char version[33] = {};
  char tag[35] = {};
  char board[32] = {};
  char published_at[32] = {};
  char firmware_url[192] = {};
  uint32_t firmware_size = 0;
  char firmware_sha256[65] = {};
  char release_url[160] = {};
  char notes[208] = {};
};

bool isAllowedOtaFirmwareUrl(const char* url);

bool isAllowedOtaRedirectUrl(const char* url);

bool isValidSha256Hex(const char* hex);

bool parseOtaManifestJson(const char* json, size_t len, OtaManifest& out, const char** error_out);

bool validateEsp32C6ImageHeader(const uint8_t* data, size_t len, const char** error_out);

}  // namespace opendraft
