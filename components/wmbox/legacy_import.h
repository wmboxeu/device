// Jednorazowe przeniesienie historii z firmware wmbox.yaml (globals ESPHome w przestrzeni NVS "esphome",
// tylko do odczytu). Stare wartości to zużycie okresu; stany odtwarzamy wstecz od stanu na koniec ostatniego
// zamkniętego okresu (*_day_start / *_month_start). Czysty C++ (testowany na hoście).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "blob_store.h"
#include "history.h"
#include "history_keeper.h"

namespace esphome::wmbox {

enum class LegacyPart : uint8_t { ENERGY = 0, WATER = 1 };

struct LegacyRing {
  std::array<std::vector<float>, 4> use;  // [0] energia, [1] T1, [2] T2, [3] woda; puste = brak lub zła długość
  std::vector<int32_t> keys;              // yyyymmdd (dni) albo yyyymm (miesiące)
  int32_t head{-1}, count{-1};            // head = indeks następnego zapisu
};

struct LegacyData {
  LegacyRing days, months;
  std::array<float, 4> day_start{}, month_start{};  // 0 = nieznany
  float energy_total{0}, water_total{0};
};

// Klucz NVS globals ESPHome: 1944399030 ^ int(md5(id)[:8], 16) jako liczba dziesiętna; nullptr dla nieznanego ID.
const char *legacy_nvs_key(const std::string &global_id);
bool legacy_totals(BlobStore &esphome_ns, float &energy_total, float &water_total);  // false: brak starych danych
bool legacy_load(BlobStore &esphome_ns, LegacyData &out);
bool legacy_series(const LegacyData &d, LegacyPart part, bool months, Series &out);
bool legacy_matches(LegacyPart part, float legacy_total, const std::string &media, const std::string &unit, double state0);
// Przenosi pasujące, jeszcze nieprzeniesione części do historii licznika; true gdy coś przeniesiono.
bool legacy_try_import(BlobStore &esphome_ns, HistoryKeeper &keeper, const std::string &id, const std::string &media,
                       const std::string &unit, double state0);

}  // namespace esphome::wmbox
