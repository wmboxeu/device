// JSON integracji dla API panelu: ustawienia i stan HA (bez hasła), pola licznika do wyboru.
// Czysty C++ (testowany na hoście).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ha_publisher.h"
#include "integrations_config.h"

namespace esphome::wmbox {

// blynk i ntfy niepuste (JSON z blynk_json, ntfy_json) → dopisane jako "blynk" i "ntfy" po "ha"
std::string integrations_json(const HaConfig &c, const HaLinkStatus &s, uint32_t now_ms, const std::string &blynk = "",
                              const std::string &ntfy = "");
std::string ha_fields_json(const std::string &id, const std::string &name, const std::vector<FieldView> &fields);

}  // namespace esphome::wmbox
