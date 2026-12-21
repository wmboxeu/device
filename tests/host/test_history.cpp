#include "check.h"
#include "history.h"

#include <cmath>

using namespace esphome::wmbox;

// seria w kWh z samą wartością główną (T1/T2 = NaN)
static Series mk(int32_t first, std::vector<float> main) {
  Series s;
  s.unit = "kwh";
  s.first = first;
  for (float v : main)
    s.states.push_back({v, NAN, NAN});
  return s;
}

TEST(day_numbers) {
  CHECK_EQ(day_number(1970, 1, 1), 0);
  CHECK_EQ(day_number(2024, 2, 29), 19782);
  CHECK_EQ(day_number(2026, 12, 17), 20804);
  int y, m, d;
  civil_from_days(20788, y, m, d);
  CHECK_EQ(y, 2026);
  CHECK_EQ(m, 12);
  CHECK_EQ(d, 1);
  CHECK_EQ(month_number(2026, 12), 24323);
  CHECK_EQ(month_of_day(20804), 24323);
  CHECK_EQ(period_label(20802, false), "2026-12-15");
  CHECK_EQ(period_label(24322, true), "2026-11");
}

TEST(parse_legacy_dates) {
  int32_t p;
  CHECK(parse_yyyymmdd(20261215, p));
  CHECK_EQ(p, 20802);
  CHECK(!parse_yyyymmdd(20261332, p));
  CHECK(!parse_yyyymmdd(20260230, p));
  CHECK(!parse_yyyymmdd(0, p));
  CHECK(parse_yyyymm(202611, p));
  CHECK_EQ(p, 24322);
  CHECK(!parse_yyyymm(202613, p));
}

TEST(series_put_pads_and_trims) {
  Series s;
  series_put(s, 20800, {1, NAN, NAN}, 366);
  series_put(s, 20803, {4, NAN, NAN}, 366);
  CHECK_EQ(s.states.size(), 4u);
  CHECK(std::isnan(s.states[1][0]));
  CHECK_EQ(s.end(), 20804);
  Series c;
  for (int i = 0; i < 4; i++)
    series_put(c, 20800 + i, {float(i + 1), NAN, NAN}, 3);
  CHECK_EQ(c.first, 20801);
  CHECK_EQ(c.states.size(), 3u);
  CHECK_EQ(c.base[0], 1.0f);  // wypchnięty wpis zostaje bazą
}

TEST(series_put_overwrites_and_ignores_older) {
  Series s;
  series_put(s, 20800, {1, NAN, NAN}, 366);
  series_put(s, 20801, {2, NAN, NAN}, 366);
  series_put(s, 20800, {5, NAN, NAN}, 366);
  CHECK_EQ(s.states[0][0], 5.0f);
  series_put(s, 20799, {9, NAN, NAN}, 366);
  CHECK_EQ(s.first, 20800);
  CHECK_EQ(s.states.size(), 2u);
}

TEST(series_put_far_jump_clears) {
  Series s;
  series_put(s, 20000, {1, NAN, NAN}, 366);
  series_put(s, 20400, {2, NAN, NAN}, 366);
  CHECK_EQ(s.first, 20400);
  CHECK_EQ(s.states.size(), 1u);
  CHECK(std::isnan(s.base[0]));
}

TEST(series_round_trip) {
  Series s;
  s.unit = "kwh";
  s.first = 20800;
  s.base = {9, 8, 7};
  s.cut = 20801;
  s.states = {{1, 2, 3}, {NAN, NAN, NAN}, {4.5f, NAN, 6}};
  auto b = encode_series(s);
  Series o;
  CHECK(decode_series(b.data(), b.size(), 366, o));
  CHECK_EQ(o.unit, "kwh");
  CHECK_EQ(o.first, 20800);
  CHECK_EQ(o.cut, 20801);
  CHECK_EQ(o.base[0], 9.0f);
  CHECK_EQ(o.base[2], 7.0f);
  CHECK_EQ(o.states.size(), 3u);
  CHECK_EQ(o.states[0][1], 2.0f);
  CHECK(std::isnan(o.states[1][0]));
  CHECK(std::isnan(o.states[2][1]));
  CHECK_EQ(o.states[2][2], 6.0f);
}

TEST(decode_rejects_bad_blobs) {
  Series s = mk(20800, {1, 2, 3});
  auto b = encode_series(s);
  Series o;
  CHECK_EQ(b[0], HISTORY_FORMAT_VERSION);
  CHECK(!decode_series(nullptr, 0, 366, o));
  CHECK(!decode_series(b.data(), b.size() - 1, 366, o));
  auto v = b;
  v[0] = 2;
  CHECK(!decode_series(v.data(), v.size(), 366, o));
  auto x = b;
  x.push_back(0);
  CHECK(!decode_series(x.data(), x.size(), 366, o));
  CHECK(!decode_series(b.data(), b.size(), 2, o));  // więcej wpisów niż pojemność
}

TEST(full_rings_for_16_meters_fit_budget) {
  Series d, m;
  d.unit = m.unit = "kwh";
  for (int i = 0; i < 366; i++)
    series_put(d, 20000 + i, {1, 2, 3}, DAYS_CAP);
  for (int i = 0; i < 60; i++)
    series_put(m, 24000 + i, {1, 2, 3}, MONTHS_CAP);
  CHECK_EQ(d.states.size(), 366u);
  CHECK_EQ(m.states.size(), 60u);
  CHECK(16 * (encode_series(d).size() + encode_series(m).size()) + 1024 <= 100u * 1024);  // + hopen i hmeta
}

TEST(usage_basic_and_gap) {
  auto r = usage_rows(mk(20800, {10, 12, NAN, NAN, 20}));
  CHECK_EQ(r.size(), 5u);
  CHECK(std::isnan(r[0].use[0]));
  CHECK_EQ(r[0].since, -1);
  CHECK_NEAR(r[1].use[0], 2.0, 1e-6);
  CHECK(std::isnan(r[2].use[0]));
  CHECK_NEAR(r[4].use[0], 8.0, 1e-6);
  CHECK_EQ(r[4].since, 20802);
  CHECK_EQ(r[4].period, 20804);
}

TEST(usage_negative_is_null_and_series_continues) {
  auto r = usage_rows(mk(20800, {100, 5, 7}));
  CHECK(std::isnan(r[1].use[0]));
  CHECK_NEAR(r[2].use[0], 2.0, 1e-6);
}

TEST(usage_first_row_uses_base) {
  Series s = mk(20800, {10});
  s.base = {9, NAN, NAN};
  CHECK_NEAR(usage_rows(s)[0].use[0], 1.0, 1e-6);
}

TEST(usage_respects_cut) {
  Series s = mk(20800, {100, 5, 7});
  s.base = {90, NAN, NAN};
  s.cut = 20801;
  auto r = usage_rows(s);
  CHECK(std::isnan(r[1].use[0]));
  CHECK_NEAR(r[2].use[0], 2.0, 1e-6);
  s.cut = 20800;
  CHECK(std::isnan(usage_rows(s)[0].use[0]));  // baza sprzed cięcia nie liczy się
}

TEST(usage_per_value) {
  Series s;
  s.unit = "kwh";
  s.first = 20800;
  s.states = {{10, 5, NAN}, {12, NAN, NAN}, {15, 9, NAN}};
  auto r = usage_rows(s);
  CHECK_NEAR(r[2].use[1], 4.0, 1e-6);
  CHECK_NEAR(r[2].use[0], 3.0, 1e-6);
  CHECK_EQ(r[2].since, -1);
}

TEST(open_usage_cases) {
  Series s = mk(20802, {10, 12});
  CHECK_NEAR(open_usage(s, 20804, {15, NAN, NAN}, {13, NAN, NAN}).use[0], 3.0, 1e-6);
  CHECK_EQ(open_usage(s, 20804, {15, NAN, NAN}, {13, NAN, NAN}).since, -1);
  CHECK_NEAR(open_usage(Series{}, 20804, {15, NAN, NAN}, {13, NAN, NAN}).use[0], 2.0, 1e-6);  // pierwszy dzień
  CHECK_EQ(open_usage(mk(20800, {10}), 20804, {15, NAN, NAN}, nan_triple()).since, 20801);
  Series c = s;
  c.cut = 20804;
  CHECK(std::isnan(open_usage(c, 20804, {15, NAN, NAN}, {13, NAN, NAN}).use[0]));
  CHECK(std::isnan(open_usage(s, 20804, {11, NAN, NAN}, nan_triple()).use[0]));  // spadek
  CHECK(std::isnan(open_usage(s, 20804, nan_triple(), nan_triple()).use[0]));
}

TEST(merge_older_fills_only_before_fresh) {
  std::vector<float> old;
  for (int i = 0; i < 12; i++)
    old.push_back(100 + i);  // 20790..20801
  Series m = merge_older(mk(20790, old), mk(20800, {200, 201}), 366);
  CHECK_EQ(m.first, 20790);
  CHECK_EQ(m.states.size(), 12u);
  CHECK_EQ(m.states[9][0], 109.0f);
  CHECK_EQ(m.states[10][0], 200.0f);
  CHECK_EQ(m.states[11][0], 201.0f);
}

TEST(merge_older_into_empty_and_gap) {
  Series e;
  Series m = merge_older(mk(20790, {1, 2, 3}), e, 366);
  CHECK_EQ(m.first, 20790);
  CHECK_EQ(m.unit, "kwh");
  CHECK_EQ(m.states.size(), 3u);
  Series g = merge_older(mk(20790, {1, 2, 3}), mk(20800, {9}), 366);
  CHECK_EQ(g.states.size(), 11u);
  CHECK(std::isnan(g.states[5][0]));
  CHECK_EQ(g.states[10][0], 9.0f);
  Series t = merge_older(mk(20790, {1, 2, 3}), mk(20800, {9}), 5);
  CHECK_EQ(t.first, 20796);
}

static bool same_use(const Reading &a, const Reading &b) {
  for (size_t i = 0; i < 3; i++) {
    if (std::isnan(a[i]) != std::isnan(b[i]))
      return false;
    if (!std::isnan(a[i]) && std::fabs(a[i] - b[i]) > 1e-9)
      return false;
  }
  return true;
}

TEST(open_ref_matches_open_usage) {
  Series s = mk(20802, {10, 12});
  Series c = s;
  c.cut = 20804;
  Series z = mk(20802, {10, 12});
  z.states[1] = {12, 5, NAN};  // strefa T1 z własnym odniesieniem
  struct Case {
    Series s;
    Triple last, first;
  };
  const Case cases[] = {
      {s, {15, NAN, NAN}, {13, NAN, NAN}},       {s, {15, NAN, NAN}, {13, NAN, NAN}},
      {Series{}, {15, NAN, NAN}, {13, NAN, NAN}}, {mk(20800, {10}), {15, NAN, NAN}, nan_triple()},
      {c, {15, NAN, NAN}, {13, NAN, NAN}},       {s, {11, NAN, NAN}, nan_triple()},
      {s, nan_triple(), nan_triple()},           {z, {15, 7, 3}, {13, 6, 2}},
  };
  for (const auto &k : cases)
    CHECK(same_use(open_use(open_ref(k.s, 20804), k.last, k.first), open_usage(k.s, 20804, k.last, k.first).use));
}
