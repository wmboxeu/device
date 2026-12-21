#include "reading_filter.h"

namespace esphome::wmbox {

double jump_limit(const std::string &unit) {
  if (unit == "kwh")
    return 1000.0;
  if (unit == "mwh")
    return 1.0;
  if (unit == "gj")
    return 10.0;
  if (unit == "m3")
    return 100.0;
  if (unit == "l")
    return 100000.0;
  if (unit == "hca")
    return 10000.0;
  return INFINITY;
}

bool filter_value(FilterSlot &s, double x, double limit) {
  if (std::isnan(x))
    return false;
  const bool out_of_range = !std::isnan(s.ref) && (x < s.ref || x > s.ref + limit);
  if (out_of_range && ++s.rejects < FILTER_ACCEPT_AFTER)
    return false;
  s.ref = x;
  s.rejects = 0;
  return true;
}

Reading filter_apply(ReadingFilter &f, const std::string &unit, const Reading &raw) {
  if (unit != f.unit) {
    f.slot = {};
    f.unit = unit;
  }
  const double limit = jump_limit(unit);
  Reading out;
  for (size_t i = 0; i < raw.size(); i++) {
    f.accepted[i] = !std::isnan(raw[i]) && filter_value(f.slot[i], raw[i], limit);
    if (!std::isnan(raw[i]) && !f.accepted[i])
      f.rejected++;
    out[i] = f.slot[i].ref;
  }
  return out;
}

void filter_seed(ReadingFilter &f, const std::string &unit, const Reading &ref) {
  f.unit = unit;
  for (size_t i = 0; i < ref.size(); i++) {
    f.slot[i].ref = ref[i];
    f.slot[i].rejects = 0;
  }
}

}  // namespace esphome::wmbox
