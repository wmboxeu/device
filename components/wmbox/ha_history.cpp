#include "ha_history.h"

#include <vector>

namespace esphome::wmbox {

namespace {

Reading row_use(const Series &s, int32_t period) {
  for (const UsageRow &r : usage_rows(s))
    if (r.period == period)
      return r.use;
  return no_reading();
}

}  // namespace

HaHistoryValues no_history() { return {no_reading(), no_reading(), no_reading(), no_reading()}; }

void ha_history_refresh(HistoryKeeper &k, const std::string &id, HaHistoryCache &c) {
  c = HaHistoryCache{};
  if (!k.time_known() || k.open_day() < 0)
    return;
  c.day = k.open_day();
  c.month = k.open_month();
  Series days, months;
  k.load_series(id, false, days);
  k.load_series(id, true, months);
  c.day_ref = open_ref(days, c.day);
  c.month_ref = open_ref(months, c.month);
  c.yesterday = row_use(days, c.day - 1);
  c.last_month = row_use(months, c.month - 1);
}

bool ha_history_stale(const HistoryKeeper &k, const HaHistoryCache &c) {
  return k.time_known() && c.day != k.open_day();
}

HaHistoryValues ha_history_values(const HaHistoryCache &c, const OpenMeter *open) {
  HaHistoryValues v = no_history();
  if (c.day < 0)
    return v;
  v[static_cast<size_t>(HistoryPeriod::YESTERDAY)] = c.yesterday;
  v[static_cast<size_t>(HistoryPeriod::LAST_MONTH)] = c.last_month;
  if (open != nullptr) {
    v[static_cast<size_t>(HistoryPeriod::TODAY)] = open_use(c.day_ref, open->last, open->first_day);
    v[static_cast<size_t>(HistoryPeriod::THIS_MONTH)] = open_use(c.month_ref, open->last, open->first_month);
  }
  return v;
}

}  // namespace esphome::wmbox
