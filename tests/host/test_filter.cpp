#include "check.h"
#include "reading_filter.h"

#include <cmath>

using namespace esphome::wmbox;

TEST(jump_limits_by_unit) {
  CHECK_EQ(jump_limit("kwh"), 1000.0);
  CHECK_EQ(jump_limit("mwh"), 1.0);
  CHECK_EQ(jump_limit("gj"), 10.0);
  CHECK_EQ(jump_limit("m3"), 100.0);
  CHECK_EQ(jump_limit("l"), 100000.0);
  CHECK_EQ(jump_limit("hca"), 10000.0);
  CHECK(std::isinf(jump_limit("c")));
}

TEST(filter_rejects_drop_and_jump) {
  FilterSlot s;
  CHECK(filter_value(s, 100.0, 1000));
  CHECK(!filter_value(s, 99.0, 1000));
  CHECK(!filter_value(s, 1100.5, 1000));
  CHECK_EQ(s.rejects, 2);
  CHECK(filter_value(s, 1100.0, 1000));  // równo ref + próg: przyjęte
  CHECK_EQ(s.rejects, 0);
  CHECK_EQ(s.ref, 1100.0);
}

TEST(filter_accepts_fifth_consecutive_reject) {
  FilterSlot s;
  filter_value(s, 500.0, 100);
  for (int i = 0; i < 4; i++)
    CHECK(!filter_value(s, 10.0, 100));
  CHECK(filter_value(s, 10.0, 100));
  CHECK_EQ(s.ref, 10.0);
  CHECK_EQ(s.rejects, 0);
}

TEST(filter_apply_nan_unit_and_counter) {
  ReadingFilter f;
  Reading out = filter_apply(f, "kwh", {100, 60, 40});
  CHECK_EQ(out[1], 60.0);
  out = filter_apply(f, "kwh", {90, NAN, 41});
  CHECK_EQ(out[0], 100.0);
  CHECK_EQ(out[1], 60.0);
  CHECK_EQ(out[2], 41.0);
  CHECK_EQ(f.rejected, 1u);  // NaN nie jest odrzuceniem
  out = filter_apply(f, "m3", {5, NAN, NAN});  // inna jednostka: odniesienia od nowa
  CHECK_EQ(out[0], 5.0);
  CHECK(std::isnan(out[1]));
}

TEST(filter_seed_after_restart) {
  ReadingFilter f;
  filter_seed(f, "kwh", {15000, NAN, NAN});
  Reading out = filter_apply(f, "kwh", {14000, NAN, NAN});
  CHECK_EQ(out[0], 15000.0);
  CHECK_EQ(f.rejected, 1u);
}

TEST(filter_apply_reports_accepted) {
  ReadingFilter f;
  filter_apply(f, "kwh", {100, 60, NAN});
  CHECK(f.accepted[0]);
  CHECK(f.accepted[1]);
  CHECK(!f.accepted[2]);  // NaN: nieprzyjęte
  filter_apply(f, "kwh", {90, 61, NAN});
  CHECK(!f.accepted[0]);  // spadek odrzucony
  CHECK(f.accepted[1]);
}
