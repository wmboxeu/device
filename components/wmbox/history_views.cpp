#include "history_views.h"

#include <cmath>
#include <cstdio>

namespace esphome::wmbox {

namespace {

constexpr int DECIMALS = 3;

void csv_number(std::string &out, double v) {
  if (!std::isfinite(v))
    return;  // pusta komórka
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", DECIMALS, v);
  for (char *c = buf; *c; c++) {
    if (*c == '.')
      *c = ',';
  }
  out += buf;
}

}  // namespace

std::string unit_label(const std::string &unit) {
  if (unit == "kwh")
    return "kWh";
  if (unit == "mwh")
    return "MWh";
  if (unit == "gj")
    return "GJ";
  if (unit == "m3")
    return "m³";
  if (unit == "l")
    return "L";
  if (unit == "hca")
    return "HCA";
  return unit;
}

std::string history_json(const std::string &id, bool months, const Series &series, const OpenMeter *open,
                         int32_t open_period) {
  // seria w innej jednostce niż bieżące odczyty zacznie się od nowa przy zamknięciu okresu
  const bool stale = open != nullptr && !open->unit.empty() && !series.empty() && series.unit != open->unit;
  const Series s = stale ? Series{} : series;
  const std::string unit = !s.unit.empty() ? s.unit : (open != nullptr ? open->unit : "");
  const std::vector<UsageRow> rows = usage_rows(s);

  const bool has_current = open != nullptr && open_period >= 0 && std::isfinite(open->last[0]);
  OpenUsage cur{no_reading(), -1};
  if (has_current)
    cur = open_usage(s, open_period, open->last, months ? open->first_month : open->first_day);

  bool tariffs = false;
  for (const UsageRow &r : rows)
    tariffs = tariffs || std::isfinite(r.state[1]) || std::isfinite(r.state[2]);
  if (has_current)
    tariffs = tariffs || std::isfinite(open->last[1]) || std::isfinite(open->last[2]);

  JsonWriter w;
  w.begin_object();
  w.key("id").str_value(id);
  w.key("unit").str_value(unit);
  w.key("tariffs").bool_value(tariffs);
  w.key("period").str_value(months ? "months" : "days");
  w.key("dates").begin_array();
  for (const UsageRow &r : rows)
    w.str_value(period_label(r.period, months));
  w.end_array();
  w.key("state").begin_array();
  for (size_t i = 0; i < 3; i++) {
    w.begin_array();
    for (const UsageRow &r : rows)
      w.num_value(r.state[i], DECIMALS);
    w.end_array();
  }
  w.end_array();
  w.key("use").begin_array();
  for (size_t i = 0; i < 3; i++) {
    w.begin_array();
    for (const UsageRow &r : rows)
      w.num_value(r.use[i], DECIMALS);
    w.end_array();
  }
  w.end_array();
  w.key("since").begin_array();
  for (const UsageRow &r : rows) {
    if (r.since >= 0)
      w.str_value(period_label(r.since, months));
    else
      w.null_value();
  }
  w.end_array();
  w.key("current");
  if (has_current) {
    w.begin_object();
    w.key("date").str_value(period_label(open_period, months));
    w.key("state").begin_array();
    for (float v : open->last)
      w.num_value(v, DECIMALS);
    w.end_array();
    w.key("use").begin_array();
    for (double v : cur.use)
      w.num_value(v, DECIMALS);
    w.end_array();
    w.key("since");
    if (cur.since >= 0)
      w.str_value(period_label(cur.since, months));
    else
      w.null_value();
    w.end_object();
  } else {
    w.null_value();
  }
  w.end_object();
  return w.str();
}

std::string history_csv(bool months, const Series &s) {
  const std::string u = s.unit.empty() ? "" : " [" + unit_label(s.unit) + "]";
  std::string out = "\xEF\xBB\xBF";
  out += "data;zużycie" + u + ";zużycie T1" + u + ";zużycie T2" + u + ";stan" + u + ";stan T1" + u + ";stan T2" + u +
         "\r\n";
  const std::vector<UsageRow> rows = usage_rows(s);
  out.reserve(out.size() + rows.size() * 72);
  for (size_t j = rows.size(); j-- > 0;) {
    const UsageRow &r = rows[j];
    out += period_label(r.period, months);
    for (double v : r.use) {
      out += ';';
      csv_number(out, v);
    }
    for (float v : r.state) {
      out += ';';
      csv_number(out, v);
    }
    out += "\r\n";
  }
  return out;
}

std::string history_csv_filename(const std::string &id, bool months) {
  return "wmbox-" + id + (months ? "-miesiace.csv" : "-dni.csv");
}

void write_import_status(JsonWriter &w, const HistoryMeta &meta, bool energy_available, bool water_available) {
  static const char *const names[2][3] = {{"energy", "energy_days", "energy_months"},
                                          {"water", "water_days", "water_months"}};
  const bool available[2] = {energy_available, water_available};
  w.begin_object();
  for (size_t p = 0; p < 2; p++) {
    const char *state = meta.legacy_done[p] ? "done" : (available[p] ? "waiting" : "none");
    w.key(names[p][0]).str_value(state);
    w.key(names[p][1]).int_value(meta.legacy_days[p]);
    w.key(names[p][2]).int_value(meta.legacy_months[p]);
  }
  w.end_object();
}

}  // namespace esphome::wmbox
