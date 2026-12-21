#include "check.h"
#include "history_keeper.h"
#include "legacy_import.h"
#include "map_store.h"

#include <cmath>
#include <cstring>

using namespace esphome::wmbox;

// Stara historia z wmbox.yaml: trzy dni (13–15 grudnia 2026) i dwa miesiące (październik, listopad).
static LegacyData sample() {
  LegacyData d;
  for (auto &u : d.days.use)
    u.assign(366, 0.0f);
  d.days.keys.assign(366, 0);
  const int32_t keys[3] = {20261213, 20261214, 20261215};
  const float e[3] = {5, 6, 7.25f}, t1[3] = {3, 4, 5}, t2[3] = {2, 2, 2.25f}, w[3] = {0.1f, 0.2f, 0.3f};
  for (int i = 0; i < 3; i++) {
    d.days.keys[i] = keys[i];
    d.days.use[0][i] = e[i];
    d.days.use[1][i] = t1[i];
    d.days.use[2][i] = t2[i];
    d.days.use[3][i] = w[i];
  }
  d.days.head = 3;
  d.days.count = 3;

  for (auto &u : d.months.use)
    u.assign(24, 0.0f);
  d.months.keys.assign(24, 0);
  d.months.keys[0] = 202610;
  d.months.keys[1] = 202611;
  const float me[2] = {300, 280}, m1[2] = {200, 180}, m2[2] = {100, 100}, mw[2] = {3, 2.5f};
  for (int i = 0; i < 2; i++) {
    d.months.use[0][i] = me[i];
    d.months.use[1][i] = m1[i];
    d.months.use[2][i] = m2[i];
    d.months.use[3][i] = mw[i];
  }
  d.months.head = 2;
  d.months.count = 2;

  d.day_start = {15694.05f, 11106.3f, 4587.75f, 123.456f};
  d.month_start = {15600, 11000, 4600, 120};
  d.energy_total = 15694.05f;
  d.water_total = 123.456f;
  return d;
}

template<typename T> static std::vector<uint8_t> raw(const std::vector<T> &v) {
  std::vector<uint8_t> out(v.size() * sizeof(T));
  if (!v.empty())
    std::memcpy(out.data(), v.data(), out.size());
  return out;
}
template<typename T> static std::vector<uint8_t> raw1(T v) { return raw(std::vector<T>{v}); }

static void put(MapStore &st, const char *id, const std::vector<uint8_t> &blob) {
  const char *key = legacy_nvs_key(id);
  CHECK(key != nullptr);
  if (key != nullptr && !blob.empty())
    st.data[key] = blob;
}

// zapis jak robi to ESPHome: surowe bloby pod kluczami z globals
static void put_legacy(MapStore &st, const LegacyData &d) {
  const char *uses[4] = {"hist_energy", "hist_t1", "hist_t2", "hist_water"};
  const char *muses[4] = {"mhist_energy", "mhist_t1", "mhist_t2", "mhist_water"};
  const char *ds[4] = {"energy_day_start", "t1_day_start", "t2_day_start", "water_day_start"};
  const char *ms[4] = {"energy_month_start", "t1_month_start", "t2_month_start", "water_month_start"};
  for (int i = 0; i < 4; i++) {
    put(st, uses[i], raw(d.days.use[i]));
    put(st, muses[i], raw(d.months.use[i]));
    put(st, ds[i], raw1(d.day_start[i]));
    put(st, ms[i], raw1(d.month_start[i]));
  }
  put(st, "hist_dates", raw(d.days.keys));
  put(st, "hist_head", raw1(d.days.head));
  put(st, "hist_count", raw1(d.days.count));
  put(st, "mhist_keys", raw(d.months.keys));
  put(st, "mhist_head", raw1(d.months.head));
  put(st, "mhist_count", raw1(d.months.count));
  put(st, "energy_total_saved", raw1(d.energy_total));
  put(st, "water_total_saved", raw1(d.water_total));
}

TEST(legacy_keys_match_python) {
  CHECK_EQ(std::string(legacy_nvs_key("hist_energy")), "3612138874");
  CHECK_EQ(std::string(legacy_nvs_key("mhist_keys")), "3673133448");
  CHECK_EQ(std::string(legacy_nvs_key("water_total_saved")), "3539749883");
  CHECK_EQ(std::string(legacy_nvs_key("t1_month_start")), "83909352");
  CHECK(legacy_nvs_key("oled_idx") == nullptr);
}

TEST(legacy_days_reconstructed_backward) {
  Series s;
  CHECK(legacy_series(sample(), LegacyPart::ENERGY, false, s));
  CHECK_EQ(s.first, 20800);
  CHECK_EQ(s.unit, "kwh");
  CHECK_EQ(s.states.size(), 3u);
  CHECK_NEAR(s.states[2][0], 15694.05, 1e-2);
  CHECK_NEAR(s.states[1][0], 15686.80, 1e-2);
  CHECK_NEAR(s.states[0][0], 15680.80, 1e-2);
  CHECK_NEAR(s.states[0][1], 11097.3, 1e-2);
  CHECK_NEAR(s.states[1][2], 4585.5, 1e-2);
  Series w;
  CHECK(legacy_series(sample(), LegacyPart::WATER, false, w));
  CHECK_EQ(w.unit, "m3");
  CHECK_NEAR(w.states[0][0], 122.956, 1e-3);
  CHECK(std::isnan(w.states[0][1]));
  CHECK(std::isnan(w.states[0][2]));
}

TEST(legacy_ring_wraps) {
  LegacyData d = sample();
  const int idx[3] = {364, 365, 0};
  LegacyData src = sample();
  for (auto &u : d.days.use)
    u.assign(366, 0.0f);
  d.days.keys.assign(366, 0);
  for (int k = 0; k < 3; k++) {
    d.days.keys[idx[k]] = src.days.keys[k];
    for (int v = 0; v < 4; v++)
      d.days.use[v][idx[k]] = src.days.use[v][k];
  }
  d.days.head = 1;
  d.days.count = 3;
  Series s;
  CHECK(legacy_series(d, LegacyPart::ENERGY, false, s));
  CHECK_EQ(s.first, 20800);
  CHECK_NEAR(s.states[0][0], 15680.80, 1e-2);
  CHECK_NEAR(s.states[2][0], 15694.05, 1e-2);
}

TEST(legacy_missing_day_is_nan) {
  LegacyData d = sample();
  d.days.keys[1] = 20261215;  // dwa wpisy: 13 i 15 grudnia
  d.days.use[0][1] = 7.25f;
  d.days.count = 2;
  d.days.head = 2;
  Series s;
  CHECK(legacy_series(d, LegacyPart::ENERGY, false, s));
  CHECK_EQ(s.states.size(), 3u);
  CHECK(std::isnan(s.states[1][0]));
  CHECK_NEAR(s.states[2][0], 15694.05, 1e-2);
  CHECK_NEAR(s.states[0][0], 15686.80, 1e-2);
}

TEST(legacy_non_increasing_dates_skipped) {
  LegacyData d = sample();
  d.days.keys[1] = 20261213;  // powtórzona data: wpis pominięty, zużycie zostaje w łańcuchu
  Series s;
  CHECK(legacy_series(d, LegacyPart::ENERGY, false, s));
  CHECK_EQ(s.first, 20800);
  CHECK_EQ(s.states.size(), 3u);
  CHECK_NEAR(s.states[0][0], 15680.80, 1e-2);
  CHECK(std::isnan(s.states[1][0]));
  CHECK_NEAR(s.states[2][0], 15694.05, 1e-2);
}

TEST(legacy_invalid_ring_is_skipped) {
  Series s;
  LegacyData a = sample();
  a.days.count = 400;
  CHECK(!legacy_series(a, LegacyPart::ENERGY, false, s));
  LegacyData b = sample();
  b.days.head = -1;
  CHECK(!legacy_series(b, LegacyPart::ENERGY, false, s));
  LegacyData c = sample();
  c.day_start[0] = 0;
  CHECK(!legacy_series(c, LegacyPart::ENERGY, false, s));
}

TEST(legacy_tariff_anchor_zero_gives_nan_tariffs) {
  LegacyData d = sample();
  d.day_start[1] = 0;
  d.day_start[2] = 0;
  Series s;
  CHECK(legacy_series(d, LegacyPart::ENERGY, false, s));
  for (const Triple &t : s.states) {
    CHECK(std::isfinite(t[0]));
    CHECK(std::isnan(t[1]));
    CHECK(std::isnan(t[2]));
  }
}

TEST(legacy_months) {
  Series m;
  CHECK(legacy_series(sample(), LegacyPart::ENERGY, true, m));
  CHECK_EQ(period_label(m.first, true), "2026-10");
  CHECK_EQ(m.states.size(), 2u);
  CHECK_NEAR(m.states[1][0], 15600, 1e-2);
  CHECK_NEAR(m.states[0][0], 15320, 1e-2);
}

TEST(legacy_match_rules) {
  CHECK(legacy_matches(LegacyPart::ENERGY, 15694.05f, "electricity", "kwh", 15700));
  CHECK(!legacy_matches(LegacyPart::ENERGY, 15694.05f, "electricity", "kwh", 15694.0));
  CHECK(!legacy_matches(LegacyPart::ENERGY, 15694.05f, "electricity", "kwh", 16700));
  CHECK(!legacy_matches(LegacyPart::ENERGY, 15694.05f, "water", "kwh", 15700));
  CHECK(!legacy_matches(LegacyPart::ENERGY, 15694.05f, "electricity", "mwh", 15700));
  CHECK(legacy_matches(LegacyPart::WATER, 123.456f, "water", "m3", 130));
  CHECK(legacy_matches(LegacyPart::WATER, 123.456f, "warm water", "m3", 130));
  CHECK(!legacy_matches(LegacyPart::WATER, 123.456f, "water", "m3", 230));
  CHECK(!legacy_matches(LegacyPart::WATER, 0.0f, "water", "m3", 1));
}

TEST(legacy_load_reads_blobs) {
  MapStore st;
  put_legacy(st, sample());
  LegacyData d;
  CHECK(legacy_load(st, d));
  CHECK_EQ(d.days.head, 3);
  CHECK_EQ(d.days.count, 3);
  CHECK_EQ(d.days.keys[2], 20261215);
  CHECK_EQ(d.days.use[0][2], 7.25f);
  CHECK_EQ(d.months.keys[1], 202611);
  CHECK_EQ(d.months.count, 2);
  CHECK_NEAR(d.day_start[3], 123.456, 1e-4);
  CHECK_NEAR(d.energy_total, 15694.05, 1e-2);
  float e = 0, w = 0;
  CHECK(legacy_totals(st, e, w));
  CHECK_NEAR(w, 123.456, 1e-4);

  st.data[legacy_nvs_key("hist_t1")] = std::vector<uint8_t>(100, 0);  // inna długość: część pominięta
  LegacyData p;
  CHECK(legacy_load(st, p));
  CHECK(p.days.use[1].empty());
  Series s;
  CHECK(legacy_series(p, LegacyPart::ENERGY, false, s));
  CHECK(std::isnan(s.states[0][1]));
  CHECK(std::isfinite(s.states[0][2]));

  MapStore empty;
  LegacyData q;
  CHECK(!legacy_load(empty, q));
  CHECK(!legacy_totals(empty, e, w));
}

TEST(legacy_import_into_matching_meter) {
  MapStore legacy;
  put_legacy(legacy, sample());
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20803);
  k.on_reading("20202020", "kwh", {15700, 11110, 4590});
  k.tick(20804);
  const auto before = legacy.data;
  CHECK(!legacy_try_import(legacy, k, "20202020", "electricity", "kwh", 14000));  // zły stan: czeka dalej
  CHECK_EQ(k.meta().legacy_done[0], 0);
  CHECK(legacy_try_import(legacy, k, "20202020", "electricity", "kwh", 15700));
  Series d;
  CHECK(k.load_series("20202020", false, d));
  CHECK_EQ(d.first, 20800);
  CHECK_NEAR(d.states[2][0], 15694.05, 1e-2);
  CHECK_NEAR(d.states[3][0], 15700, 1e-2);
  CHECK_EQ(k.meta().legacy_done[0], 1);
  CHECK_EQ(k.meta().legacy_days[0], 3);
  CHECK_EQ(k.meta().legacy_months[0], 2);
  CHECK_EQ(k.meta().legacy_done[1], 0);
  CHECK(!legacy_try_import(legacy, k, "20202020", "electricity", "kwh", 15700));  // tylko raz
  CHECK(legacy.data == before);
  CHECK_EQ(legacy.saves, 0);  // stare dane nietknięte
}
