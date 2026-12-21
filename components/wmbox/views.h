// Widoki danych silnika: JSON dla API i karta licznika na OLED.
// Czysty C++ (bez ESPHome poza biblioteką wmbus_common).
#pragma once

#include <cstdint>
#include <string>

#include "meter_engine.h"

namespace esphome::wmbox {

std::string meters_json(const MeterEngine &e, uint32_t now_s);
std::string nearby_json(const MeterEngine &e, uint32_t now_s);
std::string drivers_json();
std::string error_json(const std::string &message);  // {"error":"..."}

struct OledCard {
  std::string title, value, unit, status;
};
OledCard oled_card(const MeterState &m, uint32_t now_s);

std::string ascii_fold(const std::string &utf8);  // polskie litery → ASCII, inne nie-ASCII → '?'
std::string format_value(double v);               // |v| >= 10000: %.0f; >= 100: %.1f; inaczej %.3f; NaN → "--"

}  // namespace esphome::wmbox
