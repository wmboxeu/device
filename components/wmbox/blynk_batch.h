// Treść wysyłki do Blynka: JSON batch_ds dzielony na części ≤ 1000 B, szacunek wiadomości w miesiącu, info/mcu.
// Czysty C++ (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ha_fields.h"

namespace esphome::wmbox {

// Limit Blynka to 1024 B na wiadomość razem z tematem i nagłówkiem; "batch_ds" to 8 B tematu.
inline constexpr size_t BL_PART_MAX = 1000;

struct BlynkValue {
  std::string stream;
  FieldKind kind;
  double num;
  std::string text;
};

// Obiekty JSON ≤ BL_PART_MAX, kolejność zachowana, dzielone między polami. Pole bez wartości (NaN, Inf,
// pusty tekst) pominięte; brak wartości → pusta lista.
std::vector<std::string> batch_parts(const std::vector<BlynkValue> &values);
uint32_t msgs_month(size_t parts, uint16_t interval_s);  // parts * 2592000 / interval_s
std::string info_mcu_json(const std::string &version, const std::string &build, size_t rxbuff);

}  // namespace esphome::wmbox
