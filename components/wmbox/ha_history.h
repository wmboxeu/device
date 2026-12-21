// Wartości grupy „Z historii wmbox” dla Home Assistant: dziś, wczoraj, ten miesiąc, poprzedni miesiąc.
// Zamknięte okresy czytane z NVS tylko przy odświeżeniu (po połączeniu i po zmianie dnia), otwarte liczone
// z rekordu otwartego bez NVS. Czysty C++ (testowany na hoście).
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "ha_fields.h"
#include "history_keeper.h"

namespace esphome::wmbox {

using HaHistoryValues = std::array<Reading, 4>;  // indeks: static_cast<size_t>(HistoryPeriod)
HaHistoryValues no_history();

struct HaHistoryCache {
  int32_t day{-1}, month{-1};  // okresy otwarte, dla których policzono odniesienia (-1: brak czasu)
  OpenRef day_ref, month_ref;
  Reading yesterday = no_reading(), last_month = no_reading();
};
void ha_history_refresh(HistoryKeeper &k, const std::string &id, HaHistoryCache &c);  // czyta NVS
bool ha_history_stale(const HistoryKeeper &k, const HaHistoryCache &c);               // time_known && c.day != open_day
HaHistoryValues ha_history_values(const HaHistoryCache &c, const OpenMeter *open);     // bez NVS

}  // namespace esphome::wmbox
