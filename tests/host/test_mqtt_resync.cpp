#include "check.h"
#include "mqtt_resync.h"

using namespace esphome::wmbox;

namespace {
uint32_t word(uint8_t kind, uint8_t error = 0) { return uint32_t{kind} << 8 | error; }
constexpr uint8_t AUTH = 3;
}  // namespace

TEST(link_word_follows_connection_events) {
  uint32_t w = LINK_NONE;
  w = link_word_after(w, MQTT_EV_CONNECTED, 0);
  CHECK_EQ(w, word(MQTT_EV_CONNECTED));
  w = link_word_after(w, MQTT_EV_DISCONNECTED, 0);
  CHECK_EQ(w, word(MQTT_EV_DISCONNECTED));
  w = link_word_after(w, MQTT_EV_FAILED, AUTH);
  CHECK_EQ(w, word(MQTT_EV_FAILED, AUTH));
  w = link_word_after(w, MQTT_EV_HA_ONLINE, 0);
  CHECK_EQ(w, word(MQTT_EV_FAILED, AUTH));
}

TEST(link_word_keeps_error_on_disconnect_after_failure) {
  // jak link_on_event: esp-mqtt zgłasza błąd, a zaraz po nim rozłączenie
  const uint32_t w = link_word_after(word(MQTT_EV_FAILED, AUTH), MQTT_EV_DISCONNECTED, 0);
  CHECK_EQ(w, word(MQTT_EV_FAILED, AUTH));
}

TEST(resync_lost_connected_brings_link_up) {
  const ResyncPlan p = plan_resync(false, word(MQTT_EV_CONNECTED), 1, 0, 0, 0);
  CHECK(!p.disconnect);
  CHECK(p.apply);
  CHECK_EQ(p.kind, MQTT_EV_CONNECTED);
  CHECK(!p.ha_online);
}

TEST(resync_lost_reconnect_disconnects_first) {
  // pętla widziała połączenie nr 1; rozłączenie i połączenie nr 2 przepadły
  const ResyncPlan p = plan_resync(true, word(MQTT_EV_CONNECTED), 2, 1, 0, 0);
  CHECK(p.disconnect);
  CHECK(p.apply);
  CHECK_EQ(p.kind, MQTT_EV_CONNECTED);
  CHECK(!p.ha_online);  // nowe połączenie i tak publikuje wszystko
}

TEST(resync_same_connection_without_changes_does_nothing_visible) {
  const ResyncPlan p = plan_resync(true, word(MQTT_EV_CONNECTED), 1, 1, 4, 4);
  CHECK(!p.disconnect);
  CHECK(!p.ha_online);
}

TEST(resync_lost_failure_applies_error) {
  const ResyncPlan p = plan_resync(true, word(MQTT_EV_FAILED, AUTH), 1, 1, 0, 0);
  CHECK(!p.disconnect);
  CHECK(p.apply);
  CHECK_EQ(p.kind, MQTT_EV_FAILED);
  CHECK_EQ(p.error, AUTH);
  CHECK(!p.ha_online);
}

TEST(resync_lost_ha_online_on_live_connection) {
  const ResyncPlan p = plan_resync(true, word(MQTT_EV_CONNECTED), 1, 1, 3, 2);
  CHECK(!p.disconnect);
  CHECK(p.ha_online);
}

TEST(resync_ha_online_ignored_when_link_down) {
  const ResyncPlan p = plan_resync(true, word(MQTT_EV_DISCONNECTED), 1, 1, 3, 2);
  CHECK(!p.ha_online);
}

TEST(resync_before_any_connection_event_applies_nothing) {
  const ResyncPlan p = plan_resync(false, LINK_NONE, 0, 0, 0, 0);
  CHECK(!p.disconnect);
  CHECK(!p.apply);
  CHECK(!p.ha_online);
}
