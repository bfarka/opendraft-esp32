#include <opendraft/ota_config.h>
#include <opendraft/wifi_config.h>
#include <unity.h>

#include <cstring>

using opendraft::ConfigError;
using opendraft::WifiConfig;
using opendraft::WifiConfigPatch;
using opendraft::WifiMode;

void setUp() {}
void tearDown() {}

void test_default_wifi_config_is_valid_open_ap() {
  const WifiConfig cfg = opendraft::defaultWifiConfig();
  TEST_ASSERT_EQUAL(WifiMode::kAp, cfg.mode);
  TEST_ASSERT_EQUAL_STRING("opendraft", cfg.ap_ssid);
  TEST_ASSERT_EQUAL_STRING("", cfg.ap_password);
  TEST_ASSERT_EQUAL_STRING("", cfg.sta_ssid);
  TEST_ASSERT_EQUAL_STRING("", cfg.sta_password);
  TEST_ASSERT_EQUAL_STRING("opendraft", cfg.hostname);
  TEST_ASSERT_TRUE(opendraft::validateWifiConfig(cfg).ok());
}

void test_ssid_validation_boundaries() {
  TEST_ASSERT_FALSE(opendraft::isValidSsid(nullptr));
  TEST_ASSERT_FALSE(opendraft::isValidSsid(""));
  TEST_ASSERT_TRUE(opendraft::isValidSsid("A"));
  TEST_ASSERT_TRUE(opendraft::isValidSsid("12345678901234567890123456789012"));
  TEST_ASSERT_FALSE(opendraft::isValidSsid("123456789012345678901234567890123"));
  TEST_ASSERT_FALSE(opendraft::isValidSsid("bad\nssid"));
  TEST_ASSERT_FALSE(opendraft::isValidSsid("bad\x7fssid"));
}

void test_ap_password_validation() {
  TEST_ASSERT_FALSE(opendraft::isValidApPassword(nullptr));
  TEST_ASSERT_TRUE(opendraft::isValidApPassword(""));
  TEST_ASSERT_FALSE(opendraft::isValidApPassword("1234567"));
  TEST_ASSERT_TRUE(opendraft::isValidApPassword("12345678"));
  char max_pass[64];
  std::memset(max_pass, 'a', 63);
  max_pass[63] = '\0';
  TEST_ASSERT_TRUE(opendraft::isValidApPassword(max_pass));

  char too_long[65];
  std::memset(too_long, 'a', 64);
  too_long[64] = '\0';
  TEST_ASSERT_FALSE(opendraft::isValidApPassword(too_long));
  TEST_ASSERT_FALSE(opendraft::isValidApPassword("bad\tpass!"));
}

void test_sta_password_validation_accepts_64_hex_psk() {
  TEST_ASSERT_FALSE(opendraft::isValidStaPassword(nullptr));
  TEST_ASSERT_TRUE(opendraft::isValidStaPassword(""));
  TEST_ASSERT_FALSE(opendraft::isValidStaPassword("short"));
  TEST_ASSERT_TRUE(opendraft::isValidStaPassword("correcthorse"));

  char hex_psk[65];
  std::memset(hex_psk, 'a', 64);
  hex_psk[64] = '\0';
  TEST_ASSERT_TRUE(opendraft::isValidStaPassword(hex_psk));

  hex_psk[10] = 'g';  // non-hex in 64-char PSK
  TEST_ASSERT_FALSE(opendraft::isValidStaPassword(hex_psk));

  char too_long[66];
  std::memset(too_long, 'a', 65);
  too_long[65] = '\0';
  TEST_ASSERT_FALSE(opendraft::isValidStaPassword(too_long));
}

void test_hostname_normalization_and_validation() {
  char out[33] = {};
  TEST_ASSERT_TRUE(opendraft::normalizeAndValidateHostname("OpenDraft-Fan1", out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("opendraft-fan1", out);

  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname(nullptr, out, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("", out, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("-leading", out, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("trailing-", out, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("bad_host", out, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("a.b", out, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("host", nullptr, sizeof(out)));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("host", out, 1));
  TEST_ASSERT_FALSE(opendraft::normalizeAndValidateHostname("123456789012345678901234567890123",
                                                            out, sizeof(out)));
}

void test_validate_wifi_config_errors() {
  WifiConfig cfg = opendraft::defaultWifiConfig();
  cfg.ap_ssid[0] = '\0';
  TEST_ASSERT_EQUAL(ConfigError::kInvalidApSsid, opendraft::validateWifiConfig(cfg).error);

  cfg = opendraft::defaultWifiConfig();
  std::strcpy(cfg.ap_password, "123");
  TEST_ASSERT_EQUAL(ConfigError::kInvalidApPassword, opendraft::validateWifiConfig(cfg).error);

  cfg = opendraft::defaultWifiConfig();
  std::strcpy(cfg.hostname, "Upper");
  TEST_ASSERT_EQUAL(ConfigError::kInvalidHostname, opendraft::validateWifiConfig(cfg).error);

  cfg = opendraft::defaultWifiConfig();
  cfg.mode = WifiMode::kSta;
  TEST_ASSERT_EQUAL(ConfigError::kInvalidStaSsid, opendraft::validateWifiConfig(cfg).error);

  std::strcpy(cfg.sta_ssid, "PainCave");
  std::strcpy(cfg.sta_password, "bad");
  TEST_ASSERT_EQUAL(ConfigError::kInvalidStaPassword, opendraft::validateWifiConfig(cfg).error);

  std::strcpy(cfg.sta_password, "validpass1");
  TEST_ASSERT_TRUE(opendraft::validateWifiConfig(cfg).ok());

  cfg.mode = WifiMode::kAp;
  std::strcpy(cfg.sta_password, "bad");
  TEST_ASSERT_EQUAL(ConfigError::kInvalidStaPassword, opendraft::validateWifiConfig(cfg).error);
}

void test_apply_patch_preserves_and_clears_passwords() {
  WifiConfig current = opendraft::defaultWifiConfig();
  current.mode = WifiMode::kSta;
  std::strcpy(current.sta_ssid, "HomeWiFi");
  std::strcpy(current.sta_password, "SecretPass1");
  std::strcpy(current.ap_password, "ApSecret12");

  WifiConfigPatch patch{};
  patch.has_sta_password = true;
  patch.sta_password[0] = '\0';  // empty string should preserve existing password
  patch.has_hostname = true;
  std::strcpy(patch.hostname, "PainCave-Fan");
  patch.clear_ap_password = true;

  WifiConfig out{};
  const auto res = opendraft::applyWifiConfigPatch(current, patch, out);
  TEST_ASSERT_TRUE(res.ok());
  TEST_ASSERT_EQUAL_STRING("SecretPass1", out.sta_password);
  TEST_ASSERT_EQUAL_STRING("", out.ap_password);
  TEST_ASSERT_EQUAL_STRING("paincave-fan", out.hostname);

  // Explicit clear on STA password
  WifiConfigPatch clear_sta{};
  clear_sta.clear_sta_password = true;
  const auto res2 = opendraft::applyWifiConfigPatch(out, clear_sta, out);
  TEST_ASSERT_TRUE(res2.ok());
  TEST_ASSERT_EQUAL_STRING("", out.sta_password);

  // Update AP SSID and invalid hostname rejected
  WifiConfigPatch bad_host{};
  bad_host.has_ap_ssid = true;
  std::strcpy(bad_host.ap_ssid, "FanAP");
  bad_host.has_hostname = true;
  std::strcpy(bad_host.hostname, "-invalid");
  const auto res3 = opendraft::applyWifiConfigPatch(current, bad_host, out);
  TEST_ASSERT_FALSE(res3.ok());
  TEST_ASSERT_EQUAL(ConfigError::kInvalidHostname, res3.error);
}

void test_default_ota_config_and_version_validation() {
  const opendraft::OtaConfig cfg = opendraft::defaultOtaConfig();
  TEST_ASSERT_TRUE(cfg.auto_check);
  TEST_ASSERT_EQUAL_STRING("", cfg.skipped_version);

  TEST_ASSERT_TRUE(opendraft::isValidVersionString("0.1.0"));
  TEST_ASSERT_TRUE(opendraft::isValidVersionString("0.2.0-rc.1+build.4"));
  TEST_ASSERT_FALSE(opendraft::isValidVersionString(nullptr));
  TEST_ASSERT_FALSE(opendraft::isValidVersionString(""));
  TEST_ASSERT_FALSE(opendraft::isValidVersionString("0.1.0 bad"));
  TEST_ASSERT_FALSE(opendraft::isValidVersionString("123456789012345678901234567890123"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_default_wifi_config_is_valid_open_ap);
  RUN_TEST(test_ssid_validation_boundaries);
  RUN_TEST(test_ap_password_validation);
  RUN_TEST(test_sta_password_validation_accepts_64_hex_psk);
  RUN_TEST(test_hostname_normalization_and_validation);
  RUN_TEST(test_validate_wifi_config_errors);
  RUN_TEST(test_apply_patch_preserves_and_clears_passwords);
  RUN_TEST(test_default_ota_config_and_version_validation);
  return UNITY_END();
}
