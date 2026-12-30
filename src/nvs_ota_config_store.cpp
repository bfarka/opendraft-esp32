#include "nvs_ota_config_store.h"

#include <Preferences.h>

#include <cstring>

namespace opendraft {
namespace {

constexpr const char* kKeyAutoCheck = "auto_chk";
constexpr const char* kKeySkippedVersion = "skip_ver";

}  // namespace

bool NvsOtaConfigStore::load(OtaConfig& out) {
  out = defaultOtaConfig();

  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    return false;
  }

  out.auto_check = prefs.getUChar(kKeyAutoCheck, 1) != 0;
  prefs.getString(kKeySkippedVersion, out.skipped_version, sizeof(out.skipped_version));
  prefs.end();

  if (out.skipped_version[0] != '\0' && !isValidVersionString(out.skipped_version)) {
    out.skipped_version[0] = '\0';
  }
  return true;
}

bool NvsOtaConfigStore::save(const OtaConfig& cfg) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    return false;
  }

  bool ok = prefs.putUChar(kKeyAutoCheck, cfg.auto_check ? 1U : 0U) == sizeof(uint8_t);
  ok = prefs.putString(kKeySkippedVersion, cfg.skipped_version) ==
           std::strlen(cfg.skipped_version) &&
       ok;
  prefs.end();
  return ok;
}

}  // namespace opendraft
