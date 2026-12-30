#include <opendraft/version.h>
#include <unity.h>

#include <cstring>

void setUp() {}
void tearDown() {}

void test_firmware_version_matches_macro() {
  const char* ver = opendraft::firmwareVersion();
  TEST_ASSERT_NOT_NULL(ver);
  TEST_ASSERT_GREATER_THAN_size_t(0, std::strlen(ver));
  TEST_ASSERT_EQUAL_STRING(OPENDRAFT_VERSION, ver);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_firmware_version_matches_macro);
  return UNITY_END();
}
