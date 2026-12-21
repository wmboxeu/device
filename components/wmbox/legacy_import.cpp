#include "legacy_import.h"

#include <cmath>
#include <cstring>
#include <limits>

#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.legacy";

namespace {

constexpr size_t DAYS = 366;   // wmbox.yaml: float[366], int[366]
constexpr size_t MONTHS = 24;  // wmbox.yaml: float[24], int[24]

struct KeyEntry {
  const char *id;
  const char *key;
};

// python3 -c "import hashlib; print(1944399030 ^ int(hashlib.md5(b'<id>').hexdigest()[:8], 16))"
constexpr KeyEntry kKeys[] = {
    {"hist_energy", "3612138874"},        {"hist_t1", "4182673646"},
    {"hist_t2", "646702872"},             {"hist_water", "4072217403"},
    {"hist_dates", "2395944551"},         {"hist_head", "3676385784"},
    {"hist_count", "417945846"},          {"mhist_energy", "708674312"},
    {"mhist_t1", "306553798"},            {"mhist_t2", "817491834"},
    {"mhist_water", "376369348"},         {"mhist_keys", "3673133448"},
    {"mhist_head", "4094470997"},         {"mhist_count", "946442130"},
    {"energy_day_start", "1452339695"},   {"t1_day_start", "3985280096"},
    {"t2_day_start", "3152829276"},       {"water_day_start", "1445714522"},
    {"energy_month_start", "2398783917"}, {"t1_month_start", "83909352"},
    {"t2_month_start", "3472985505"},     {"water_month_start", "974031935"},
    {"energy_total_saved", "1773259450"}, {"water_total_saved", "3539749883"},
};

// Blob o dokładnie tej długości; inaczej false (brak albo inny format).
template<typename T> bool read_array(BlobStore &ns, const char *id, size_t n, std::vector<T> &out) {
  out.clear();
  const char *key = legacy_nvs_key(id);
  std::vector<uint8_t> blob;
  if (key == nullptr || !ns.load(key, blob))
    return false;
  if (blob.size() != n * sizeof(T)) {
    ESP_LOGW(TAG, "%s: %u B zamiast %u B - pomijam", id, static_cast<unsigned>(blob.size()),
             static_cast<unsigned>(n * sizeof(T)));
    return false;
  }
  out.resize(n);
  std::memcpy(out.data(), blob.data(), blob.size());  // ESP32 i host: little endian
  return true;
}

template<typename T> T read_one(BlobStore &ns, const char *id, T fallback) {
  std::vector<T> v;
  return read_array(ns, id, 1, v) ? v[0] : fallback;
}

void read_ring(BlobStore &ns, LegacyRing &r, size_t n, const char *const uses[4], const char *keys, const char *head,
               const char *count) {
  for (int i = 0; i < 4; i++)
    read_array(ns, uses[i], n, r.use[i]);
  read_array(ns, keys, n, r.keys);
  r.head = read_one<int32_t>(ns, head, -1);
  r.count = read_one<int32_t>(ns, count, -1);
}

}  // namespace

const char *legacy_nvs_key(const std::string &global_id) {
  for (const auto &e : kKeys) {
    if (global_id == e.id)
      return e.key;
  }
  return nullptr;
}

bool legacy_totals(BlobStore &esphome_ns, float &energy_total, float &water_total) {
  energy_total = read_one<float>(esphome_ns, "energy_total_saved", 0.0f);
  water_total = read_one<float>(esphome_ns, "water_total_saved", 0.0f);
  return energy_total > 0 || water_total > 0;
}

bool legacy_load(BlobStore &esphome_ns, LegacyData &out) {
  static const char *const day_uses[4] = {"hist_energy", "hist_t1", "hist_t2", "hist_water"};
  static const char *const month_uses[4] = {"mhist_energy", "mhist_t1", "mhist_t2", "mhist_water"};
  static const char *const day_starts[4] = {"energy_day_start", "t1_day_start", "t2_day_start", "water_day_start"};
  static const char *const month_starts[4] = {"energy_month_start", "t1_month_start", "t2_month_start",
                                              "water_month_start"};
  LegacyData d;
  read_ring(esphome_ns, d.days, DAYS, day_uses, "hist_dates", "hist_head", "hist_count");
  read_ring(esphome_ns, d.months, MONTHS, month_uses, "mhist_keys", "mhist_head", "mhist_count");
  for (int i = 0; i < 4; i++) {
    d.day_start[i] = read_one<float>(esphome_ns, day_starts[i], 0.0f);
    d.month_start[i] = read_one<float>(esphome_ns, month_starts[i], 0.0f);
  }
  legacy_totals(esphome_ns, d.energy_total, d.water_total);
  out = std::move(d);
  return out.energy_total > 0 || out.water_total > 0;
}

bool legacy_series(const LegacyData &d, LegacyPart part, bool months, Series &out) {
  const LegacyRing &r = months ? d.months : d.days;
  const std::array<float, 4> &anchor = months ? d.month_start : d.day_start;
  const int32_t cap = static_cast<int32_t>(months ? MONTHS : DAYS);
  const std::array<int, 3> vals = part == LegacyPart::ENERGY ? std::array<int, 3>{0, 1, 2} : std::array<int, 3>{3, -1, -1};
  const int main = vals[0];
  if (r.head < 0 || r.head >= cap || r.count < 1 || r.count > cap || r.keys.size() != static_cast<size_t>(cap))
    return false;
  if (!(anchor[main] > 0) || r.use[main].size() != static_cast<size_t>(cap))
    return false;

  // stany na koniec każdego wpisu, w kolejności zapisu: stan[k-1] = stan[k] - zużycie[k]
  const int32_t count = r.count;
  auto index = [&](int32_t k) { return static_cast<size_t>((r.head - count + k + cap) % cap); };
  std::vector<Triple> states(count, nan_triple());
  for (size_t j = 0; j < 3; j++) {
    const int v = vals[j];
    if (v < 0 || !(anchor[v] > 0) || r.use[v].size() != static_cast<size_t>(cap))
      continue;
    double s = anchor[v];
    for (int32_t k = count - 1; k >= 0; k--) {
      states[k][j] = static_cast<float>(s);
      s -= r.use[v][index(k)];
    }
  }

  Series s;
  s.unit = part == LegacyPart::ENERGY ? "kwh" : "m3";
  int32_t last = std::numeric_limits<int32_t>::min();
  for (int32_t k = 0; k < count; k++) {
    int32_t period;
    const int32_t key = r.keys[index(k)];
    if (!(months ? parse_yyyymm(key, period) : parse_yyyymmdd(key, period)) || period <= last)
      continue;  // zła albo nierosnąca data: wpis pominięty, jego zużycie zostaje w łańcuchu
    series_put(s, period, states[k], months ? MONTHS_CAP : DAYS_CAP);
    last = period;
  }
  bool any = false;
  for (const Triple &t : s.states)
    any = any || std::isfinite(t[0]);
  if (!any)
    return false;
  out = std::move(s);
  return true;
}

bool legacy_matches(LegacyPart part, float legacy_total, const std::string &media, const std::string &unit,
                    double state0) {
  if (!(legacy_total > 0) || !std::isfinite(state0))
    return false;
  if (part == LegacyPart::ENERGY)
    return media == "electricity" && unit == "kwh" && state0 >= legacy_total && state0 <= legacy_total + 1000.0;
  return media.find("water") != std::string::npos && unit == "m3" && state0 >= legacy_total &&
         state0 <= legacy_total + 100.0;
}

bool legacy_try_import(BlobStore &esphome_ns, HistoryKeeper &keeper, const std::string &id, const std::string &media,
                       const std::string &unit, double state0) {
  float totals[2];
  if (!legacy_totals(esphome_ns, totals[0], totals[1]))
    return false;
  bool imported = false;
  for (LegacyPart part : {LegacyPart::ENERGY, LegacyPart::WATER}) {
    const size_t p = static_cast<size_t>(part);
    if (keeper.meta().legacy_done[p] || !legacy_matches(part, totals[p], media, unit, state0))
      continue;
    LegacyData d;
    if (!legacy_load(esphome_ns, d))
      continue;
    Series days, months;
    if (!legacy_series(d, part, false, days))
      days = Series{};
    if (!legacy_series(d, part, true, months))
      months = Series{};
    uint16_t nd = 0, nm = 0;
    if (!keeper.import_series(id, days, months, nd, nm))
      continue;  // spróbuje przy następnym odczycie
    keeper.meta().legacy_done[p] = 1;
    keeper.meta().legacy_days[p] = nd;
    keeper.meta().legacy_months[p] = nm;
    keeper.save_meta();
    ESP_LOGI(TAG, "Przeniesiono historie %s do licznika %s: %u dni, %u miesiecy",
             part == LegacyPart::ENERGY ? "pradu" : "wody", id.c_str(), static_cast<unsigned>(nd),
             static_cast<unsigned>(nm));
    imported = true;
  }
  return imported;
}

}  // namespace esphome::wmbox
