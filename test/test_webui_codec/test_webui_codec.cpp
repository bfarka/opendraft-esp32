#include <opendraft/api_codec.h>
#include <opendraft/json_lite.h>
#include <unity.h>

#include <cstdio>
#include <cstring>

using opendraft::DeviceStateView;
using opendraft::JsonValueType;
using opendraft::JsonWriter;
using opendraft::StaTestState;
using opendraft::StaTestStatus;
using opendraft::WifiConfig;
using opendraft::WifiConfigPatch;
using opendraft::WifiHardwareSnapshot;
using opendraft::WifiMode;
using opendraft::WifiRuntimeState;
using opendraft::WifiScanList;
using opendraft::WifiScanStatus;

void setUp() {}
void tearDown() {}

void test_json_writer_escaping_and_overflow() {
  char buf[128] = {};
  JsonWriter w(buf, sizeof(buf));
  w.beginObject()
      .fieldString("text", "a\"b\\c\nd\te\x01")
      .fieldInt("neg", -42)
      .fieldUint("pos", 7)
      .fieldBool("ok", true)
      .key("nil")
      .nullValue()
      .endObject();
  TEST_ASSERT_FALSE(w.overflowed());
  TEST_ASSERT_EQUAL_STRING(
      "{\"text\":\"a\\\"b\\\\c\\nd\\te\\u0001\",\"neg\":-42,\"pos\":7,\"ok\":true,\"nil\":null}",
      buf);

  char tiny[8] = {};
  JsonWriter wt(tiny, sizeof(tiny));
  wt.beginObject().fieldString("long", "overflow").endObject();
  TEST_ASSERT_TRUE(wt.overflowed());
}

struct TestParseState {
  int count = 0;
  int32_t num = 0;
  bool flag = false;
  char str[64] = {};
};

static bool captureField(const char* key, JsonValueType type, const char* str_val, bool bool_val,
                         int32_t int_val, void* ctx) {
  auto* st = static_cast<TestParseState*>(ctx);
  ++st->count;
  if (std::strcmp(key, "s") == 0 && type == JsonValueType::kString) {
    std::strcpy(st->str, str_val);
  } else if (std::strcmp(key, "b") == 0 && type == JsonValueType::kBool) {
    st->flag = bool_val;
  } else if (std::strcmp(key, "n") == 0 && type == JsonValueType::kInt) {
    st->num = int_val;
  }
  return true;
}

void test_parse_flat_json_object_valid_and_invalid() {
  TestParseState st{};
  const char* ok = R"( { "s": "hi \"there\"\\/", "b": true, "n": -12, "x": null } )";
  TEST_ASSERT_TRUE(opendraft::parseFlatJsonObject(ok, std::strlen(ok), captureField, &st));
  TEST_ASSERT_EQUAL_INT(4, st.count);
  TEST_ASSERT_EQUAL_STRING("hi \"there\"\\/", st.str);
  TEST_ASSERT_TRUE(st.flag);
  TEST_ASSERT_EQUAL_INT32(-12, st.num);

  TestParseState empty{};
  TEST_ASSERT_TRUE(opendraft::parseFlatJsonObject("{}", 2, captureField, &empty));
  TEST_ASSERT_EQUAL_INT(0, empty.count);

  TEST_ASSERT_FALSE(opendraft::parseFlatJsonObject("", 0, captureField, &empty));
  TEST_ASSERT_FALSE(opendraft::parseFlatJsonObject("[]", 2, captureField, &empty));
  TEST_ASSERT_FALSE(opendraft::parseFlatJsonObject("{\"a\":{}}", 8, captureField, &empty));
  TEST_ASSERT_FALSE(opendraft::parseFlatJsonObject("{\"a\":1.5}", 9, captureField, &empty));
  TEST_ASSERT_FALSE(opendraft::parseFlatJsonObject("{\"a\":1}x", 8, captureField, &empty));
  TEST_ASSERT_FALSE(
      opendraft::parseFlatJsonObject("{\"a\":\"unterminated}", 19, captureField, &empty));
}

void test_wifi_status_json_never_leaks_passwords() {
  WifiConfig cfg = opendraft::defaultWifiConfig();
  cfg.mode = WifiMode::kSta;
  std::strcpy(cfg.sta_ssid, "HomeWiFi");
  std::strcpy(cfg.sta_password, "SUPER_SECRET_STA_PASS");
  std::strcpy(cfg.ap_password, "SUPER_SECRET_AP_PASS");

  WifiHardwareSnapshot hw{};
  hw.rssi = -58;
  hw.ap_clients = 1;

  StaTestState st{};
  st.status = StaTestStatus::kFailed;
  std::strcpy(st.target_ssid, "OtherNet");
  std::strcpy(st.error, "Authentication failed");

  char buf[1024] = {};
  size_t len = 0;
  TEST_ASSERT_TRUE(opendraft::encodeWifiStatusJson(cfg, WifiRuntimeState::kApFallback, hw, st,
                                                   "192.168.4.1", buf, sizeof(buf), &len));
  TEST_ASSERT_GREATER_THAN_size_t(0, len);
  TEST_ASSERT_NULL(std::strstr(buf, "SUPER_SECRET_STA_PASS"));
  TEST_ASSERT_NULL(std::strstr(buf, "SUPER_SECRET_AP_PASS"));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"hasStaPassword\":true"));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"hasApPassword\":true"));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"state\":\"AP_FALLBACK\""));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"error\":\"Authentication failed\""));
}

void test_device_state_and_action_and_error_json() {
  DeviceStateView view{};
  view.version = "0.1.0-dev";
  view.uptime_ms = 12345;
  view.wifi_config = opendraft::defaultWifiConfig();
  view.wifi_state = WifiRuntimeState::kApStandalone;

  char buf[1024] = {};
  size_t len = 0;
  TEST_ASSERT_TRUE(opendraft::encodeDeviceStateJson(view, buf, sizeof(buf), &len));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"version\":\"0.1.0-dev\""));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"available\":false"));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"ota\":{\"state\":\"IDLE\""));

  TEST_ASSERT_TRUE(opendraft::encodeActionResponseJson(true, "SWITCH_AP", "Switching", "opendraft",
                                                       "192.168.4.1", buf, sizeof(buf), &len));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"action\":\"SWITCH_AP\""));

  TEST_ASSERT_TRUE(opendraft::encodeErrorJson("Bad input", buf, sizeof(buf), &len));
  TEST_ASSERT_EQUAL_STRING("{\"ok\":false,\"error\":\"Bad input\"}", buf);
}

void test_scan_list_dedupes_sorts_and_caps() {
  WifiScanList list{};
  list.status = WifiScanStatus::kDone;
  opendraft::insertScanNetwork(list, "", -20, false, 1);  // ignored
  opendraft::insertScanNetwork(list, "Weak", -80, true, 1);
  opendraft::insertScanNetwork(list, "Strong", -40, true, 6);
  opendraft::insertScanNetwork(list, "Weak", -50, false, 11);  // stronger duplicate replaces

  TEST_ASSERT_EQUAL_size_t(2, list.count);
  TEST_ASSERT_EQUAL_STRING("Strong", list.entries[0].ssid);
  TEST_ASSERT_EQUAL_INT8(-40, list.entries[0].rssi);
  TEST_ASSERT_EQUAL_STRING("Weak", list.entries[1].ssid);
  TEST_ASSERT_EQUAL_INT8(-50, list.entries[1].rssi);
  TEST_ASSERT_FALSE(list.entries[1].secure);

  for (int i = 0; i < 25; ++i) {
    char name[16] = {};
    std::snprintf(name, sizeof(name), "Net%02d", i);
    opendraft::insertScanNetwork(list, name, static_cast<int8_t>(-90 + i), true, 1);
  }
  TEST_ASSERT_EQUAL_size_t(opendraft::kMaxScanNetworks, list.count);
  TEST_ASSERT_GREATER_OR_EQUAL_INT8(list.entries[1].rssi, list.entries[0].rssi);

  char buf[2048] = {};
  size_t len = 0;
  TEST_ASSERT_TRUE(opendraft::encodeWifiScanJson(list, buf, sizeof(buf), &len));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"status\":\"DONE\""));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"ssid\":\"Strong\""));
}

void test_decode_wifi_config_patch_json() {
  WifiConfigPatch patch{};
  const char* err = nullptr;
  const char* body =
      R"({"mode":"STA","hostname":"paincave","apSsid":"OpenDraft-AP","clearApPassword":true,"staSsid":"Home","staPassword":"Password123","unknown":99})";
  TEST_ASSERT_TRUE(opendraft::decodeWifiConfigPatchJson(body, std::strlen(body), patch, &err));
  TEST_ASSERT_TRUE(patch.has_mode);
  TEST_ASSERT_EQUAL(WifiMode::kSta, patch.mode);
  TEST_ASSERT_TRUE(patch.has_hostname);
  TEST_ASSERT_EQUAL_STRING("paincave", patch.hostname);
  TEST_ASSERT_TRUE(patch.has_ap_ssid);
  TEST_ASSERT_EQUAL_STRING("OpenDraft-AP", patch.ap_ssid);
  TEST_ASSERT_TRUE(patch.clear_ap_password);
  TEST_ASSERT_TRUE(patch.has_sta_ssid);
  TEST_ASSERT_EQUAL_STRING("Home", patch.sta_ssid);
  TEST_ASSERT_TRUE(patch.has_sta_password);
  TEST_ASSERT_EQUAL_STRING("Password123", patch.sta_password);

  const char* bad_mode = R"({"mode":"MESH"})";
  TEST_ASSERT_FALSE(
      opendraft::decodeWifiConfigPatchJson(bad_mode, std::strlen(bad_mode), patch, &err));
  TEST_ASSERT_NOT_EQUAL(0, std::strlen(err));

  const char* bad_type = R"({"clearStaPassword":"yes"})";
  TEST_ASSERT_FALSE(
      opendraft::decodeWifiConfigPatchJson(bad_type, std::strlen(bad_type), patch, &err));
}

void test_captive_portal_helpers() {
  TEST_ASSERT_TRUE(opendraft::isCaptivePortalProbePath("/generate_204"));
  TEST_ASSERT_TRUE(opendraft::isCaptivePortalProbePath("/hotspot-detect.html"));
  TEST_ASSERT_TRUE(opendraft::isCaptivePortalProbePath("/connecttest.txt"));
  TEST_ASSERT_FALSE(opendraft::isCaptivePortalProbePath("/api/wifi"));
  TEST_ASSERT_FALSE(opendraft::isCaptivePortalProbePath(nullptr));

  TEST_ASSERT_FALSE(opendraft::shouldRedirectCaptivePortal(false, "connectivitycheck.gstatic.com",
                                                           "192.168.4.1", "opendraft"));
  TEST_ASSERT_FALSE(
      opendraft::shouldRedirectCaptivePortal(true, "192.168.4.1", "192.168.4.1", "opendraft"));
  TEST_ASSERT_FALSE(
      opendraft::shouldRedirectCaptivePortal(true, "192.168.4.1:80", "192.168.4.1", "opendraft"));
  TEST_ASSERT_FALSE(
      opendraft::shouldRedirectCaptivePortal(true, "OpenDraft.local", "192.168.4.1", "opendraft"));
  TEST_ASSERT_TRUE(opendraft::shouldRedirectCaptivePortal(true, "captive.apple.com", "192.168.4.1",
                                                          "opendraft"));
}

void test_json_parser_long_strings_and_size_bounds() {
  char ok_json[320] = {};
  char long_val[201] = {};
  std::memset(long_val, 'a', 200);
  std::snprintf(ok_json, sizeof(ok_json), "{\"s\":\"%s\"}", long_val);

  TestParseState st{};
  auto cb = [](const char* key, JsonValueType type, const char* /*str_val*/, bool /*bool_val*/,
               int32_t /*int_val*/, void* ctx) {
    if (std::strcmp(key, "s") == 0 && type == JsonValueType::kString) {
      ++static_cast<TestParseState*>(ctx)->count;
    }
    return true;
  };
  TEST_ASSERT_TRUE(opendraft::parseFlatJsonObject(ok_json, std::strlen(ok_json), cb, &st));
  TEST_ASSERT_EQUAL_INT(1, st.count);

  char too_long_val[260] = {};
  std::memset(too_long_val, 'b', 256);
  char too_long_json[320] = {};
  std::snprintf(too_long_json, sizeof(too_long_json), "{\"s\":\"%s\"}", too_long_val);
  TEST_ASSERT_FALSE(
      opendraft::parseFlatJsonObject(too_long_json, std::strlen(too_long_json), cb, &st));
}

void test_ota_status_and_config_patch_codec() {
  opendraft::OtaStatusView view{};
  view.state = opendraft::OtaState::kUpdateAvailable;
  std::strcpy(view.current_version, "0.1.0");
  std::strcpy(view.active_slot, "app0");
  view.auto_check = true;
  view.update_available = true;
  view.banner_visible = true;
  view.can_install = true;
  std::strcpy(view.latest_version, "0.1.1");
  std::strcpy(view.release_notes, "Fix reconnect backoff");
  std::strcpy(view.release_url, "https://github.com/bfarka/opendraft-esp32/releases/tag/v0.1.1");
  view.firmware_size = 123456;
  view.checked_once = true;

  char buf[1024] = {};
  size_t len = 0;
  TEST_ASSERT_TRUE(opendraft::encodeOtaStatusJson(view, buf, sizeof(buf), &len));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"state\":\"UPDATE_AVAILABLE\""));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"activeSlot\":\"app0\""));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"latestVersion\":\"0.1.1\""));
  TEST_ASSERT_NOT_NULL(std::strstr(buf, "\"bannerVisible\":true"));

  bool has_auto = false;
  bool auto_val = true;
  const char* err = nullptr;
  const char* body = R"({"autoCheck":false,"ignored":1})";
  TEST_ASSERT_TRUE(
      opendraft::decodeOtaConfigPatchJson(body, std::strlen(body), has_auto, auto_val, &err));
  TEST_ASSERT_TRUE(has_auto);
  TEST_ASSERT_FALSE(auto_val);

  const char* bad = R"({"autoCheck":"no"})";
  TEST_ASSERT_FALSE(
      opendraft::decodeOtaConfigPatchJson(bad, std::strlen(bad), has_auto, auto_val, &err));
  TEST_ASSERT_NOT_EQUAL(0, std::strlen(err));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_json_writer_escaping_and_overflow);
  RUN_TEST(test_parse_flat_json_object_valid_and_invalid);
  RUN_TEST(test_json_parser_long_strings_and_size_bounds);
  RUN_TEST(test_wifi_status_json_never_leaks_passwords);
  RUN_TEST(test_device_state_and_action_and_error_json);
  RUN_TEST(test_scan_list_dedupes_sorts_and_caps);
  RUN_TEST(test_decode_wifi_config_patch_json);
  RUN_TEST(test_ota_status_and_config_patch_codec);
  RUN_TEST(test_captive_portal_helpers);
  return UNITY_END();
}
