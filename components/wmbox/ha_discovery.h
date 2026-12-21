// Autowykrywanie MQTT w Home Assistant: tematy i JSON konfiguracji urządzeń (device-based discovery,
// skróty kluczy z homeassistant/components/mqtt/abbreviations.py). Czysty C++ (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ha_fields.h"

namespace esphome::wmbox {

inline constexpr size_t MAX_CONFIG_BYTES = 12288;  // najdłuższa konfiguracja jednego urządzenia

struct HaIdentity {
  std::string dev;      // "wmbox-a1b2c3"
  std::string mac;      // "24:58:7c:a1:b2:c3"
  std::string version;  // "2.2.0-dev"
};
struct HaMeterInfo {
  std::string id, name, manufacturer, model, media, main_field;
};
struct DiscoveryField {
  std::string field, label, entity_id;
  FieldMeta meta;
  bool remove{false};  // składnik {"p":"sensor"}: usunięcie encji
};

std::string ha_device_id(const uint8_t mac[6]);  // "wmbox-" + 3 ostatnie bajty, hex małymi literami
std::string ha_mac_text(const uint8_t mac[6]);
std::string status_topic(const std::string &dev);
std::string frames_topic(const std::string &dev);
std::string value_topic(const std::string &dev, const std::string &meter_id, const std::string &field);
std::string meter_object_id(const std::string &dev, const std::string &meter_id);
std::string config_topic(const std::string &prefix, const std::string &object_id);
std::string ha_status_topic(const std::string &prefix);
std::string meter_config_json(const HaIdentity &id, const HaMeterInfo &m, const std::vector<DiscoveryField> &fields);
std::string hub_config_json(const HaIdentity &id);

}  // namespace esphome::wmbox
