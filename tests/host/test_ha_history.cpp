#include "check.h"
#include "ha_history.h"
#include "map_store.h"

#include <cmath>

using namespace esphome::wmbox;

static const std::string ID = "20202020";

static double at(const HaHistoryValues &v, HistoryPeriod p, int i) { return v[static_cast<size_t>(p)][i]; }

static void two_days(HistoryKeeper &k) {
  k.tick(20802);
  k.on_reading(ID, "kwh", {100, 60, 40});
  k.on_reading(ID, "kwh", {105, 62, 43});
  k.tick(20803);
  k.on_reading(ID, "kwh", {107, 63, 44});
}

TEST(ha_history_day_and_month_values) {
  MapStore st;
  HistoryKeeper k(st);
  two_days(k);
  HaHistoryCache c;
  ha_history_refresh(k, ID, c);
  HaHistoryValues v = ha_history_values(c, k.open_meter(ID));
  CHECK_NEAR(at(v, HistoryPeriod::YESTERDAY, 0), 5, 1e-4);
  CHECK_NEAR(at(v, HistoryPeriod::YESTERDAY, 2), 3, 1e-4);
  CHECK_NEAR(at(v, HistoryPeriod::TODAY, 0), 2, 1e-4);
  CHECK_NEAR(at(v, HistoryPeriod::TODAY, 1), 1, 1e-4);
  CHECK_NEAR(at(v, HistoryPeriod::THIS_MONTH, 0), 7, 1e-4);
  CHECK_NEAR(at(v, HistoryPeriod::THIS_MONTH, 2), 4, 1e-4);
  CHECK(std::isnan(at(v, HistoryPeriod::LAST_MONTH, 0)));
  // bez ponownego odświeżenia: kolejny odczyt zmienia tylko otwarte okresy
  k.on_reading(ID, "kwh", {108, 63, 44});
  v = ha_history_values(c, k.open_meter(ID));
  CHECK_NEAR(at(v, HistoryPeriod::TODAY, 0), 3, 1e-4);
  CHECK_NEAR(at(v, HistoryPeriod::YESTERDAY, 0), 5, 1e-4);
  // licznik bez rekordu otwartego: tylko zamknięte okresy
  v = ha_history_values(c, nullptr);
  CHECK(std::isnan(at(v, HistoryPeriod::TODAY, 0)));
  CHECK_NEAR(at(v, HistoryPeriod::YESTERDAY, 0), 5, 1e-4);
}

TEST(ha_history_stale_after_day_change) {
  MapStore st;
  HistoryKeeper k(st);
  two_days(k);
  HaHistoryCache c;
  ha_history_refresh(k, ID, c);
  CHECK(!ha_history_stale(k, c));
  k.tick(20804);
  CHECK(ha_history_stale(k, c));
  ha_history_refresh(k, ID, c);
  CHECK(!ha_history_stale(k, c));
  HaHistoryValues v = ha_history_values(c, k.open_meter(ID));
  CHECK_NEAR(at(v, HistoryPeriod::YESTERDAY, 0), 2, 1e-4);  // 107 - 105
}

TEST(ha_history_without_time_is_nan) {
  MapStore st;
  HistoryKeeper k(st);
  k.on_reading(ID, "kwh", {100, 60, 40});
  HaHistoryCache c;
  ha_history_refresh(k, ID, c);
  HaHistoryValues v = ha_history_values(c, k.open_meter(ID));
  for (const Reading &r : v)
    for (double x : r)
      CHECK(std::isnan(x));
  CHECK(!ha_history_stale(k, c));
  HaHistoryValues n = no_history();
  CHECK(std::isnan(n[3][2]));
}
