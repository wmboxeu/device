// Filtr złych odczytów: osobno dla wartości głównej i dwóch stref.
// Odrzuca spadek i skok powyżej progu dla jednostki; piąty kolejny odczyt spoza zakresu jest przyjmowany
// (jak w wmbox.yaml: wymiana licznika albo trwała zmiana). Czysty C++ (testowany na hoście).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace esphome::wmbox {

using Reading = std::array<double, 3>;  // [0] główna, [1] T1, [2] T2; NaN = brak
inline Reading no_reading() { return {NAN, NAN, NAN}; }

struct FilterSlot {
  double ref{NAN};  // ostatni przyjęty stan
  uint8_t rejects{0};
};

struct ReadingFilter {
  std::string unit;  // jednostka odniesień
  std::array<FilterSlot, 3> slot{};
  uint32_t rejected{0};  // odrzucenia od startu
  std::array<bool, 3> accepted{};  // wynik ostatniego filter_apply: true = wartość przyjęta teraz
};

inline constexpr uint8_t FILTER_ACCEPT_AFTER = 5;

double jump_limit(const std::string &unit);                 // INFINITY = bez górnego progu
bool filter_value(FilterSlot &s, double x, double limit);    // true = przyjęte (ref = x); NaN → false, bez zmian
Reading filter_apply(ReadingFilter &f, const std::string &unit, const Reading &raw);  // przyjęte stany (ref)
void filter_seed(ReadingFilter &f, const std::string &unit, const Reading &ref);

}  // namespace esphome::wmbox
