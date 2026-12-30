#include <radiant/radiant_ant.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(opendraft_ant, LOG_LEVEL_INF);

void radiant_ant_on_message(const struct radiant_ant_msg* msg) { ARG_UNUSED(msg); }

int main(void) {
  const radiant_ant_err_t rc = radiant_ant_init();
  if (rc != RADIANT_WIRE_RESPONSE_NO_ERROR) {
    LOG_ERR("radiant_ant_init failed: 0x%02x", rc);
    return -1;
  }

  LOG_INF("STATUS,SEARCHING");
  return 0;
}
