#include "opendraft/semver.h"

#include <cstddef>
#include <cstring>

namespace opendraft {
namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }

bool isPrereleaseChar(char c) {
  return isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
}

bool parseU16Component(const char* s, size_t& pos, uint16_t& out) {
  if (!isDigit(s[pos])) {
    return false;
  }
  const char first = s[pos];
  uint32_t value = 0;
  size_t digits = 0;
  while (isDigit(s[pos])) {
    value = value * 10U + static_cast<uint32_t>(s[pos] - '0');
    if (value > 65535U) {
      return false;
    }
    ++pos;
    ++digits;
  }
  if (first == '0' && digits > 1) {
    return false;
  }
  out = static_cast<uint16_t>(value);
  return true;
}

bool isAllDigits(const char* s, size_t len) {
  if (len == 0) {
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    if (!isDigit(s[i])) {
      return false;
    }
  }
  return true;
}

bool nextIdent(const char* pre, size_t& pos, const char*& start, size_t& len) {
  if (pre[pos] == '\0') {
    return false;
  }
  start = pre + pos;
  len = 0;
  while (pre[pos] != '\0' && pre[pos] != '.') {
    ++pos;
    ++len;
  }
  if (pre[pos] == '.') {
    ++pos;
  }
  return true;
}

int compareNumericIdent(const char* a, size_t alen, const char* b, size_t blen) {
  if (alen != blen) {
    return alen < blen ? -1 : 1;
  }
  const int cmp = std::memcmp(a, b, alen);
  if (cmp < 0) {
    return -1;
  }
  return cmp > 0 ? 1 : 0;
}

int compareAlphaIdent(const char* a, size_t alen, const char* b, size_t blen) {
  const size_t min_len = alen < blen ? alen : blen;
  const int cmp = std::memcmp(a, b, min_len);
  if (cmp != 0) {
    return cmp < 0 ? -1 : 1;
  }
  if (alen == blen) {
    return 0;
  }
  return alen < blen ? -1 : 1;
}

int comparePrerelease(const char* a, const char* b) {
  size_t pa = 0;
  size_t pb = 0;
  while (true) {
    const char* sa = nullptr;
    const char* sb = nullptr;
    size_t la = 0;
    size_t lb = 0;
    const bool ha = nextIdent(a, pa, sa, la);
    const bool hb = nextIdent(b, pb, sb, lb);
    if (!ha && !hb) {
      return 0;
    }
    if (!ha) {
      return -1;
    }
    if (!hb) {
      return 1;
    }
    const bool na = isAllDigits(sa, la);
    const bool nb = isAllDigits(sb, lb);
    int cmp = 0;
    if (na && nb) {
      cmp = compareNumericIdent(sa, la, sb, lb);
    } else if (na) {
      return -1;
    } else if (nb) {
      return 1;
    } else {
      cmp = compareAlphaIdent(sa, la, sb, lb);
    }
    if (cmp != 0) {
      return cmp;
    }
  }
}

}  // namespace

bool parseSemVer(const char* input, SemVer& out) {
  out = SemVer{};
  if (input == nullptr || input[0] == '\0') {
    return false;
  }

  size_t pos = 0;
  if (input[pos] == 'v') {
    ++pos;
  }

  if (!parseU16Component(input, pos, out.major) || input[pos] != '.') {
    return false;
  }
  ++pos;
  if (!parseU16Component(input, pos, out.minor) || input[pos] != '.') {
    return false;
  }
  ++pos;
  if (!parseU16Component(input, pos, out.patch)) {
    return false;
  }

  if (input[pos] == '-') {
    ++pos;
    if (input[pos] == '\0') {
      return false;
    }
    size_t out_len = 0;
    size_t ident_len = 0;
    char ident_first = '\0';
    while (input[pos] != '\0' && input[pos] != '+') {
      const char c = input[pos];
      if (c == '.') {
        if (ident_len == 0) {
          return false;
        }
        if (ident_first == '0' && ident_len > 1 &&
            isAllDigits(out.prerelease + out_len - ident_len, ident_len)) {
          return false;
        }
        ident_len = 0;
        ident_first = '\0';
      } else {
        if (!isPrereleaseChar(c)) {
          return false;
        }
        if (ident_len == 0) {
          ident_first = c;
        }
        ++ident_len;
      }
      if (out_len + 1 >= sizeof(out.prerelease)) {
        return false;
      }
      out.prerelease[out_len++] = c;
      ++pos;
    }
    if (ident_len == 0) {
      return false;
    }
    if (ident_first == '0' && ident_len > 1 &&
        isAllDigits(out.prerelease + out_len - ident_len, ident_len)) {
      return false;
    }
    out.prerelease[out_len] = '\0';
    out.has_prerelease = true;
  }

  if (input[pos] == '+') {
    ++pos;
    if (input[pos] == '\0') {
      return false;
    }
    size_t build_ident_len = 0;
    while (input[pos] != '\0') {
      const char c = input[pos];
      if (c == '.') {
        if (build_ident_len == 0) {
          return false;
        }
        build_ident_len = 0;
      } else if (isPrereleaseChar(c)) {
        ++build_ident_len;
      } else {
        return false;
      }
      ++pos;
    }
    if (build_ident_len == 0) {
      return false;
    }
  }

  return input[pos] == '\0';
}

int compareSemVer(const SemVer& a, const SemVer& b) {
  if (a.major != b.major) {
    return a.major < b.major ? -1 : 1;
  }
  if (a.minor != b.minor) {
    return a.minor < b.minor ? -1 : 1;
  }
  if (a.patch != b.patch) {
    return a.patch < b.patch ? -1 : 1;
  }
  if (!a.has_prerelease && !b.has_prerelease) {
    return 0;
  }
  if (a.has_prerelease && !b.has_prerelease) {
    return -1;
  }
  if (!a.has_prerelease && b.has_prerelease) {
    return 1;
  }
  return comparePrerelease(a.prerelease, b.prerelease);
}

bool isNewerVersion(const char* current, const char* candidate) {
  SemVer cur{};
  SemVer cand{};
  if (!parseSemVer(current, cur) || !parseSemVer(candidate, cand)) {
    return false;
  }
  return compareSemVer(cand, cur) > 0;
}

}  // namespace opendraft
