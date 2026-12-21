#include "check.h"
#include "history_keeper.h"
#include "map_store.h"

#include <cmath>

using namespace esphome::wmbox;

static const std::string ID = "20202020";

// zamyka dzień 20802 ze stanem v (licznik ID, kWh)
static void closed_day(HistoryKeeper &k, float v) {
  k.tick(20802);
  k.on_reading(ID, "kwh", {v, NAN, NAN});
  k.tick(20803);
}

TEST(no_history_before_time_known) {
  MapStore st;
  HistoryKeeper k(st);
  k.on_reading(ID, "kwh", {1, NAN, NAN});
  CHECK(k.open_meter(ID) == nullptr);
  CHECK(!k.time_known());
}

TEST(first_tick_opens_day_without_close) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20804);
  CHECK(k.time_known());
  CHECK_EQ(k.open_day(), 20804);
  CHECK_EQ(k.open_month(), 24323);
  CHECK_EQ(st.data.count(days_key(ID)), 0u);
}

TEST(day_close_writes_state_and_base) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20802);
  k.on_reading(ID, "kwh", {15680.0, 11096.2, 4583.8});
  k.on_reading(ID, "kwh", {15686.81, 11101.2, 4585.61});
  k.tick(20803);
  Series d;
  CHECK(k.load_series(ID, false, d));
  CHECK_EQ(d.first, 20802);
  CHECK_EQ(d.unit, "kwh");
  CHECK_NEAR(d.states[0][0], 15686.81, 1e-3);
  CHECK_NEAR(d.states[0][2], 4585.61, 1e-3);
  CHECK_NEAR(d.base[0], 15680.0, 1e-3);
  CHECK_NEAR(usage_rows(d)[0].use[0], 6.81, 1e-3);
  CHECK_EQ(k.meta().last_closed, 20802);
  CHECK_EQ(days_key(ID), "hd20202020");
  CHECK_EQ(months_key(ID), "hm20202020");
}

TEST(day_without_telegram_is_nan) {
  MapStore st;
  HistoryKeeper k(st);
  closed_day(k, 100);
  k.tick(20804);
  Series d;
  k.load_series(ID, false, d);
  CHECK_EQ(d.states.size(), 2u);
  CHECK(std::isnan(d.states[1][0]));
  CHECK(std::isnan(d.states[1][1]));
  CHECK(std::isnan(d.states[1][2]));
}

TEST(device_off_days_are_nan) {
  MapStore st;
  {
    HistoryKeeper a(st);
    a.tick(20802);
    a.on_reading(ID, "kwh", {100, NAN, NAN});
    a.flush_open();
  }
  HistoryKeeper b(st);
  b.restore();
  b.tick(20806);
  Series d;
  b.load_series(ID, false, d);
  CHECK_EQ(d.first, 20802);
  CHECK_EQ(d.states.size(), 4u);
  CHECK_EQ(d.states[0][0], 100.0f);
  CHECK(std::isnan(d.states[3][0]));
  CHECK_EQ(b.open_day(), 20806);
}

TEST(restart_mid_day_keeps_open_record) {
  MapStore st;
  {
    HistoryKeeper a(st);
    a.tick(20802);
    a.on_reading(ID, "kwh", {100, NAN, NAN});
    a.flush_open();
  }
  HistoryKeeper b(st);
  b.restore();
  b.tick(20802);
  b.on_reading(ID, "kwh", {105, NAN, NAN});
  b.tick(20803);
  Series d;
  b.load_series(ID, false, d);
  CHECK_EQ(d.states[0][0], 105.0f);
  CHECK_EQ(d.base[0], 100.0f);
}

TEST(month_close) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20787);  // 2026-11-30
  k.on_reading(ID, "kwh", {50, NAN, NAN});
  k.tick(20788);  // 2026-12-01
  Series m;
  CHECK(k.load_series(ID, true, m));
  CHECK_EQ(m.first, 24322);
  CHECK_EQ(m.states[0][0], 50.0f);
  CHECK_EQ(m.base[0], 50.0f);
}

TEST(year_boundary_closes_day_and_month) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(day_number(2026, 12, 31));
  k.on_reading(ID, "kwh", {7, NAN, NAN});
  k.tick(day_number(2027, 1, 1));
  Series d, m;
  CHECK(k.load_series(ID, false, d));
  CHECK(k.load_series(ID, true, m));
  CHECK_EQ(period_label(d.first, false), "2026-12-31");
  CHECK_EQ(period_label(m.first, true), "2026-12");
  CHECK_EQ(k.open_month(), month_number(2027, 1));
}

TEST(clock_backwards_reopens_without_closing) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20804);
  k.on_reading(ID, "kwh", {1, NAN, NAN});
  k.tick(20800);
  CHECK_EQ(st.data.count(days_key(ID)), 0u);
  CHECK_EQ(k.open_day(), 20800);
}

TEST(unit_change_restarts_history) {
  MapStore st;
  HistoryKeeper k(st);
  closed_day(k, 100);
  k.on_reading(ID, "m3", {5, NAN, NAN});
  k.tick(20804);
  Series d;
  k.load_series(ID, false, d);
  CHECK_EQ(d.unit, "m3");
  CHECK_EQ(d.states.size(), 1u);
  CHECK_EQ(d.first, 20803);
  CHECK_EQ(d.base[0], 5.0f);
}

TEST(remove_meter_erases_history) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20787);
  k.on_reading(ID, "kwh", {50, NAN, NAN});
  k.tick(20788);
  CHECK_EQ(st.data.count(days_key(ID)), 1u);
  CHECK_EQ(st.data.count(months_key(ID)), 1u);
  k.remove_meter(ID);
  CHECK_EQ(st.data.count(days_key(ID)), 0u);
  CHECK_EQ(st.data.count(months_key(ID)), 0u);
  CHECK(k.open_meter(ID) == nullptr);
}

TEST(readd_same_id_starts_fresh) {
  MapStore st;
  HistoryKeeper k(st);
  closed_day(k, 100);
  k.on_reading(ID, "kwh", {101, NAN, NAN});
  k.remove_meter(ID);
  k.on_reading(ID, "kwh", {5, NAN, NAN});
  k.tick(20804);
  Series d;
  k.load_series(ID, false, d);
  CHECK_EQ(d.first, 20803);
  CHECK_EQ(d.states.size(), 1u);
  CHECK_EQ(d.base[0], 5.0f);
}

TEST(rename_moves_history_and_cuts) {
  MapStore st;
  HistoryKeeper k(st);
  closed_day(k, 100);
  k.rename_meter(ID, "30303030");
  CHECK_EQ(st.data.count(days_key(ID)), 0u);
  CHECK_EQ(st.data.count(days_key("30303030")), 1u);
  CHECK(k.open_meter(ID) == nullptr);
  CHECK(k.open_meter("30303030") != nullptr);
  k.on_reading("30303030", "kwh", {7, NAN, NAN});
  k.tick(20804);
  Series d;
  k.load_series("30303030", false, d);
  CHECK_EQ(d.cut, 20803);
  CHECK_EQ(d.states.size(), 2u);
  CHECK_EQ(d.states[1][0], 7.0f);
  CHECK(std::isnan(usage_rows(d)[1].use[0]));
}

TEST(save_failure_sets_and_clears_error) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20802);
  k.on_reading(ID, "kwh", {1, NAN, NAN});
  st.fail_saves = true;
  k.tick(20803);
  CHECK_EQ(k.last_error(), "Nie udało się zapisać historii.");
  st.fail_saves = false;
  k.on_reading(ID, "kwh", {2, NAN, NAN});
  k.tick(20804);
  CHECK_EQ(k.last_error(), "");
}

TEST(corrupt_blobs_do_not_crash) {
  MapStore st;
  st.data["hopen"] = {9, 9};
  st.data["hmeta"] = {7};
  st.data[days_key(ID)] = {0xFF, 1, 2};
  HistoryKeeper k(st);
  k.restore();
  CHECK_EQ(k.open_day(), -1);
  k.tick(20802);
  k.on_reading(ID, "kwh", {1, NAN, NAN});
  k.tick(20803);
  Series d;
  CHECK(k.load_series(ID, false, d));
  CHECK_EQ(d.states.size(), 1u);
}

TEST(last_state_for_filter_seed) {
  MapStore st;
  {
    HistoryKeeper a(st);
    closed_day(a, 100);
    a.on_reading(ID, "kwh", {104, 60, 44});
    a.flush_open();
  }
  HistoryKeeper b(st);
  b.restore();
  std::string unit;
  Reading r;
  CHECK(b.last_state(ID, unit, r));
  CHECK_EQ(unit, "kwh");
  CHECK_EQ(r[0], 104.0);
  CHECK_EQ(r[2], 44.0);
  st.data.erase("hopen");  // bez rekordu: najnowszy stan z serii dni
  HistoryKeeper c(st);
  c.restore();
  CHECK(c.last_state(ID, unit, r));
  CHECK_EQ(r[0], 100.0);
  CHECK(std::isnan(r[1]));
  CHECK(!c.last_state("99999999", unit, r));
}

TEST(flush_only_when_changed) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20802);
  k.on_reading(ID, "kwh", {1, NAN, NAN});
  k.flush_open();
  k.flush_open();
  CHECK_EQ(st.saves_by_key["hopen"], 1);
}

TEST(discard_prevents_writes) {
  MapStore st;
  HistoryKeeper k(st);
  k.tick(20802);
  k.on_reading(ID, "kwh", {1, NAN, NAN});
  k.discard();
  const int before = st.saves;
  k.flush_open();
  k.tick(20803);
  CHECK_EQ(st.saves, before);
}
