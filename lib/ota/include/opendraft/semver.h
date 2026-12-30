#pragma once

#include <cstdint>

namespace opendraft {

struct SemVer {
  uint16_t major = 0;
  uint16_t minor = 0;
  uint16_t patch = 0;
  char prerelease[24] = {};
  bool has_prerelease = false;
};

bool parseSemVer(const char* input, SemVer& out);

// Returns -1 if a < b, 0 if a == b, +1 if a > b per SemVer 2.0.0 precedence.
int compareSemVer(const SemVer& a, const SemVer& b);

// Returns true iff both strings parse as SemVer and candidate > current.
bool isNewerVersion(const char* current, const char* candidate);

}  // namespace opendraft
