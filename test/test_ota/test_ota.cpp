#include <opendraft/ota_manifest.h>
#include <opendraft/ota_state_machine.h>
#include <opendraft/semver.h>
#include <unity.h>

#include <cstring>

using opendraft::OtaConfig;
using opendraft::OtaManifest;
using opendraft::OtaState;
using opendraft::OtaStateMachine;
using opendraft::OtaTimingConfig;
using opendraft::SemVer;

void setUp() {}
void tearDown() {}

namespace {

OtaManifest makeValidManifest(const char* version = "0.1.1") {
  OtaManifest m{};
  m.schema = 1;
  std::strcpy(m.version, version);
  std::strcpy(m.tag, "v0.1.1");
  std::strcpy(m.board, opendraft::kOtaBoardName);
  std::strcpy(m.firmware_url,
              "https://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/"
              "opendraft-esp32-c6-v0.1.1.bin");
  m.firmware_size = 1234567U;
  std::memset(m.firmware_sha256, 'a', 64);
  m.firmware_sha256[64] = '\0';
  std::strcpy(m.release_url, "https://github.com/bfarka/opendraft-esp32/releases/tag/v0.1.1");
  std::strcpy(m.notes, "Fix Wi-Fi reconnect backoff");
  return m;
}

}  // namespace

void test_semver_parse_and_compare() {
  SemVer a{};
  SemVer b{};
  TEST_ASSERT_TRUE(opendraft::parseSemVer("0.1.0-dev", a));
  TEST_ASSERT_TRUE(a.has_prerelease);
  TEST_ASSERT_EQUAL_STRING("dev", a.prerelease);
  TEST_ASSERT_TRUE(opendraft::parseSemVer("v0.1.0", b));
  TEST_ASSERT_FALSE(b.has_prerelease);
  TEST_ASSERT_EQUAL_INT(-1, opendraft::compareSemVer(a, b));
  TEST_ASSERT_TRUE(opendraft::isNewerVersion("0.1.0-dev", "0.1.0"));
  TEST_ASSERT_TRUE(opendraft::isNewerVersion("0.1.0", "0.1.1"));
  TEST_ASSERT_TRUE(opendraft::isNewerVersion("0.1.1", "0.2.0-rc.1"));
  TEST_ASSERT_TRUE(opendraft::isNewerVersion("0.2.0-rc.2", "0.2.0-rc.10"));
  TEST_ASSERT_TRUE(opendraft::isNewerVersion("0.2.0-rc.10", "0.2.0"));
  TEST_ASSERT_FALSE(opendraft::isNewerVersion("0.2.0", "0.1.9"));
  TEST_ASSERT_FALSE(opendraft::isNewerVersion("0.2.0", "0.2.0"));

  // Invalid inputs
  TEST_ASSERT_FALSE(opendraft::parseSemVer(nullptr, a));
  TEST_ASSERT_FALSE(opendraft::parseSemVer("", a));
  TEST_ASSERT_FALSE(opendraft::parseSemVer("01.2.3", a));
  TEST_ASSERT_FALSE(opendraft::parseSemVer("1.2", a));
  TEST_ASSERT_FALSE(opendraft::parseSemVer("1.2.3-", a));
  TEST_ASSERT_FALSE(opendraft::parseSemVer("1.2.3-rc.01", a));
  TEST_ASSERT_FALSE(opendraft::parseSemVer("1.2.3+", a));
}

void test_ota_url_allowlist_and_sha256() {
  TEST_ASSERT_TRUE(opendraft::isAllowedOtaFirmwareUrl(
      "https://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/"
      "opendraft-esp32-c6-v0.1.1.bin"));
  TEST_ASSERT_FALSE(opendraft::isAllowedOtaFirmwareUrl(
      "http://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/fw.bin"));
  TEST_ASSERT_FALSE(
      opendraft::isAllowedOtaFirmwareUrl("https://evil.example.com/releases/download/v1/fw.bin"));
  TEST_ASSERT_FALSE(opendraft::isAllowedOtaFirmwareUrl(
      "https://github.com/bfarka/opendraft-esp32/releases/download/../evil.bin"));

  TEST_ASSERT_TRUE(opendraft::isAllowedOtaRedirectUrl("https://github.com/foo/bar"));
  TEST_ASSERT_TRUE(
      opendraft::isAllowedOtaRedirectUrl("https://release-assets.githubusercontent.com/abc?sig=1"));
  TEST_ASSERT_TRUE(opendraft::isAllowedOtaRedirectUrl(
      "https://objects.githubusercontent.com:443/github-production-release-asset/1"));
  TEST_ASSERT_FALSE(
      opendraft::isAllowedOtaRedirectUrl("http://release-assets.githubusercontent.com/abc"));
  TEST_ASSERT_FALSE(opendraft::isAllowedOtaRedirectUrl("https://github.com@evil.example.com/fw"));
  TEST_ASSERT_FALSE(opendraft::isAllowedOtaRedirectUrl("https://notgithub.com/fw"));
  TEST_ASSERT_FALSE(opendraft::isAllowedOtaRedirectUrl("https://github.com:8443/fw"));
  TEST_ASSERT_FALSE(opendraft::isAllowedOtaRedirectUrl("https://fakegithubusercontent.com/fw"));

  char hex[65];
  std::memset(hex, 'A', 64);
  hex[64] = '\0';
  TEST_ASSERT_TRUE(opendraft::isValidSha256Hex(hex));
  hex[5] = 'g';
  TEST_ASSERT_FALSE(opendraft::isValidSha256Hex(hex));
  TEST_ASSERT_FALSE(opendraft::isValidSha256Hex("abcd"));
}

void test_parse_ota_manifest_json() {
  const char* json = R"({
    "schema": 1,
    "version": "0.1.1",
    "tag": "v0.1.1",
    "board": "esp32-c6-devkitm-1",
    "publishedAt": "2026-12-30T12:00:00Z",
    "firmwareUrl": "https://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/opendraft-esp32-c6-v0.1.1.bin",
    "firmwareSize": 1245184,
    "firmwareSha256": "ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789",
    "releaseUrl": "https://github.com/bfarka/opendraft-esp32/releases/tag/v0.1.1",
    "notes": "Fix reconnect backoff"
  })";
  OtaManifest m{};
  const char* err = nullptr;
  TEST_ASSERT_TRUE(opendraft::parseOtaManifestJson(json, std::strlen(json), m, &err));
  TEST_ASSERT_EQUAL_UINT32(1U, m.schema);
  TEST_ASSERT_EQUAL_STRING("0.1.1", m.version);
  TEST_ASSERT_EQUAL_UINT32(1245184U, m.firmware_size);
  TEST_ASSERT_EQUAL_STRING("abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789",
                           m.firmware_sha256);
  TEST_ASSERT_EQUAL_STRING("Fix reconnect backoff", m.notes);

  // Wrong board rejected.
  const char* bad_board = R"({
    "schema": 1,
    "version": "0.1.1",
    "board": "esp32-s3",
    "firmwareUrl": "https://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/fw.bin",
    "firmwareSize": 1000,
    "firmwareSha256": "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"
  })";
  TEST_ASSERT_FALSE(opendraft::parseOtaManifestJson(bad_board, std::strlen(bad_board), m, &err));

  // Oversize rejected.
  const char* too_big = R"({
    "schema": 1,
    "version": "0.1.1",
    "board": "esp32-c6-devkitm-1",
    "firmwareUrl": "https://github.com/bfarka/opendraft-esp32/releases/download/v0.1.1/fw.bin",
    "firmwareSize": 2500000,
    "firmwareSha256": "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"
  })";
  TEST_ASSERT_FALSE(opendraft::parseOtaManifestJson(too_big, std::strlen(too_big), m, &err));

  // Evil URL rejected.
  const char* bad_url = R"({
    "schema": 1,
    "version": "0.1.1",
    "board": "esp32-c6-devkitm-1",
    "firmwareUrl": "https://evil.example.com/fw.bin",
    "firmwareSize": 1000,
    "firmwareSha256": "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"
  })";
  TEST_ASSERT_FALSE(opendraft::parseOtaManifestJson(bad_url, std::strlen(bad_url), m, &err));
}

void test_esp32c6_image_header_validation() {
  uint8_t header[24] = {};
  header[0] = 0xE9;
  header[12] = 0x0D;
  header[13] = 0x00;
  const char* err = nullptr;
  TEST_ASSERT_TRUE(opendraft::validateEsp32C6ImageHeader(header, sizeof(header), &err));
  TEST_ASSERT_FALSE(opendraft::validateEsp32C6ImageHeader(header, 10, &err));

  header[12] = 0x09;  // ESP32-S3
  TEST_ASSERT_FALSE(opendraft::validateEsp32C6ImageHeader(header, sizeof(header), &err));

  header[0] = 0x00;
  header[12] = 0x0D;
  TEST_ASSERT_FALSE(opendraft::validateEsp32C6ImageHeader(header, sizeof(header), &err));
}

void test_ota_state_machine_auto_check_skip_and_install() {
  OtaTimingConfig timing{};
  timing.initial_check_delay_ms = 20000;
  timing.check_interval_ms = 60000;
  timing.error_retry_delay_ms = 15000;
  timing.reboot_delay_ms = 1500;

  OtaStateMachine sm(timing);
  sm.begin("0.1.0", "app0", opendraft::defaultOtaConfig(), 0);

  // Offline: no check scheduled.
  auto a = sm.tick(30000, false, false);
  TEST_ASSERT_FALSE(a.start_manifest_check);

  // STA connects -> check scheduled 20s later.
  a = sm.tick(30000, true, false);
  TEST_ASSERT_FALSE(a.start_manifest_check);
  a = sm.tick(49999, true, false);
  TEST_ASSERT_FALSE(a.start_manifest_check);
  a = sm.tick(50000, true, false);
  TEST_ASSERT_TRUE(a.start_manifest_check);
  TEST_ASSERT_EQUAL(OtaState::kChecking, sm.state());

  // Manifest arrives with newer version.
  sm.onManifestCheckSucceeded(makeValidManifest("0.1.1"), 51000);
  TEST_ASSERT_EQUAL(OtaState::kUpdateAvailable, sm.state());
  TEST_ASSERT_TRUE(sm.updateAvailable());
  TEST_ASSERT_TRUE(sm.isBannerVisible());

  // Skip version hides banner but keeps updateAvailable true for Updates tab.
  const auto skip_act = sm.skipAvailableVersion();
  TEST_ASSERT_TRUE(skip_act.persist_config);
  TEST_ASSERT_FALSE(sm.isBannerVisible());
  TEST_ASSERT_TRUE(sm.updateAvailable());

  // Newer version re-enables banner.
  sm.onManifestCheckSucceeded(makeValidManifest("0.1.2"), 111000);
  TEST_ASSERT_TRUE(sm.isBannerVisible());

  // Fan running blocks install.
  bool accepted = true;
  const char* err = nullptr;
  sm.requestGithubInstall(112000, true, true, &accepted, &err);
  TEST_ASSERT_FALSE(accepted);
  TEST_ASSERT_NOT_EQUAL(0, std::strlen(err));

  // Fan stopped allows install.
  const auto inst = sm.requestGithubInstall(112000, true, false, &accepted, &err);
  TEST_ASSERT_TRUE(accepted);
  TEST_ASSERT_TRUE(inst.start_github_download);
  TEST_ASSERT_EQUAL(OtaState::kDownloading, sm.state());
  TEST_ASSERT_TRUE(opendraft::isOtaFlashingState(sm.state()));
  TEST_ASSERT_FALSE(sm.isBannerVisible());

  sm.onTransferProgress(617283U, 1234567U);
  auto sv = sm.statusView(113000, true, false);
  TEST_ASSERT_EQUAL_UINT8(49U, sv.progress_percent);

  sm.onTransferVerifying();
  TEST_ASSERT_EQUAL(OtaState::kVerifying, sm.state());

  sm.onTransferSucceeded(114000);
  TEST_ASSERT_EQUAL(OtaState::kRebooting, sm.state());
  TEST_ASSERT_FALSE(sm.tick(115499, true, false).reboot_device);
  TEST_ASSERT_TRUE(sm.tick(115500, true, false).reboot_device);
}

void test_ota_state_machine_manual_upload_and_error_backoff() {
  OtaTimingConfig timing{};
  timing.error_retry_delay_ms = 15000;
  OtaStateMachine sm(timing);
  sm.begin("0.1.0", "app1", opendraft::defaultOtaConfig(), 0);

  // Offline manual check rejected.
  bool accepted = true;
  const char* err = nullptr;
  sm.requestManualCheck(1000, false, &accepted, &err);
  TEST_ASSERT_FALSE(accepted);

  // Manual check error triggers retry backoff.
  sm.requestManualCheck(1000, true, &accepted, &err);
  TEST_ASSERT_TRUE(accepted);
  sm.onManifestCheckFailed("TLS error", 2000);
  TEST_ASSERT_EQUAL(OtaState::kError, sm.state());
  TEST_ASSERT_FALSE(sm.tick(16999, true, false).start_manifest_check);
  TEST_ASSERT_TRUE(sm.tick(17000, true, false).start_manifest_check);

  // Complete with same version -> up to date.
  sm.onManifestCheckSucceeded(makeValidManifest("0.1.0"), 18000);
  TEST_ASSERT_EQUAL(OtaState::kUpToDate, sm.state());
  TEST_ASSERT_FALSE(sm.updateAvailable());

  // Manual upload blocked when fan is running or oversize.
  TEST_ASSERT_FALSE(sm.requestManualUploadStart(500000, true, &err));
  TEST_ASSERT_FALSE(sm.requestManualUploadStart(0, false, &err));
  TEST_ASSERT_FALSE(
      sm.requestManualUploadStart(opendraft::kMaxOtaPartitionBytes + 1U, false, &err));

  // Manual upload succeeds offline (AP mode).
  TEST_ASSERT_TRUE(sm.requestManualUploadStart(500000, false, &err));
  TEST_ASSERT_EQUAL(OtaState::kUploading, sm.state());
  sm.onTransferProgress(250000, 500000);
  TEST_ASSERT_EQUAL_UINT8(50U, sm.summaryView().progress_percent);
  sm.onTransferFailed("Socket dropped", 20000);
  TEST_ASSERT_EQUAL(OtaState::kError, sm.state());
  TEST_ASSERT_EQUAL_STRING("Socket dropped", sm.statusView(20000, false, false).last_error);

  // Disable auto-check persists config and cancels scheduled checks.
  const auto off = sm.setAutoCheck(false, 21000, true);
  TEST_ASSERT_TRUE(off.persist_config);
  TEST_ASSERT_FALSE(sm.config().auto_check);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_semver_parse_and_compare);
  RUN_TEST(test_ota_url_allowlist_and_sha256);
  RUN_TEST(test_parse_ota_manifest_json);
  RUN_TEST(test_esp32c6_image_header_validation);
  RUN_TEST(test_ota_state_machine_auto_check_skip_and_install);
  RUN_TEST(test_ota_state_machine_manual_upload_and_error_backoff);
  return UNITY_END();
}
