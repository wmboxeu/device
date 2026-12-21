// JSON integracji Blynk dla API panelu: ustawienia i stan (bez tokenu), pola licznika z nazwami strumieni.
// Czysty C++ (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "blynk_config.h"
#include "blynk_publisher.h"

namespace esphome::wmbox {

std::string blynk_json(const BlynkConfig &c, const BlynkStatus &s, size_t parts, uint32_t dropped, uint32_t now_ms);
std::string blynk_fields_json(const std::string &id, const std::string &name, const std::vector<BlynkFieldView> &fields);

}  // namespace esphome::wmbox
