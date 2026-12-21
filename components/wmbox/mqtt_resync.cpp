#include "mqtt_resync.h"

namespace esphome::wmbox {

uint32_t link_word_after(uint32_t word, uint8_t kind, uint8_t error) {
  switch (kind) {
    case MQTT_EV_CONNECTED:
      return uint32_t{MQTT_EV_CONNECTED} << 8;
    case MQTT_EV_DISCONNECTED:
      return (word >> 8) == MQTT_EV_FAILED ? word : uint32_t{MQTT_EV_DISCONNECTED} << 8;
    case MQTT_EV_FAILED:
      return uint32_t{MQTT_EV_FAILED} << 8 | error;
    default:
      return word;
  }
}

ResyncPlan plan_resync(bool up, uint32_t word, uint32_t connects, uint32_t seen_connects, uint32_t ha_onlines,
                       uint32_t seen_ha_onlines) {
  ResyncPlan p;
  p.disconnect = up && connects != seen_connects;
  const bool still_up = up && !p.disconnect;  // to samo połączenie co przed przepadnięciem zdarzeń
  p.apply = word != LINK_NONE;
  bool up_after = still_up;
  if (p.apply) {
    p.kind = static_cast<uint8_t>(word >> 8);
    p.error = static_cast<uint8_t>(word & 0xFF);
    up_after = p.kind == MQTT_EV_CONNECTED;
  }
  p.ha_online = ha_onlines != seen_ha_onlines && still_up && up_after;
  return p;
}

}  // namespace esphome::wmbox
