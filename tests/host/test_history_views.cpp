#include "check.h"
#include "history_views.h"
#include "json_writer.h"

#include <cmath>

using namespace esphome::wmbox;

static bool contains(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

// dwa zamknięte dni prądu ze strefami (15 i 16 grudnia 2026)
static Series power_days() {
  Series s;
  s.unit = "kwh";
  s.first = 20802;
  s.base = {15680, 11096.2f, 4583.8f};
  s.states = {{15686.81f, 11101.2f, 4585.61f}, {15694.05f, 11106.3f, 4587.75f}};
  return s;
}

static OpenMeter power_open() {
  OpenMeter m;
  m.id = "20202020";
  m.unit = "kwh";
  m.last = {15695.12f, 11107.0f, 4588.12f};
  m.seen_day = m.seen_month = true;
  return m;
}

// woda: 13 grudnia odczyt, 14 brak, 15 odczyt
static Series water_days() {
  Series s;
  s.unit = "m3";
  s.first = 20800;
  s.states = {{120, NAN, NAN}, {NAN, NAN, NAN}, {121.5f, NAN, NAN}};
  return s;
}

TEST(history_json_days_shape) {
  const OpenMeter open = power_open();
  std::string j = history_json("20202020", false, power_days(), &open, 20804);
  CHECK(contains(j, "\"id\":\"20202020\",\"unit\":\"kwh\",\"tariffs\":true,\"period\":\"days\""));
  CHECK(contains(j, "\"dates\":[\"2026-12-15\",\"2026-12-16\"]"));
  CHECK(contains(j, "\"state\":[[15686.81,15694.05],[11101.2,11106.3],[4585.61,4587.75]]"));
  CHECK(contains(j, "\"use\":[[6.81,7.24],[5,5.1],[1.81,2.14]]"));
  CHECK(contains(j, "\"since\":[null,null]"));
  CHECK(contains(j, "\"current\":{\"date\":\"2026-12-17\",\"state\":[15695.12,11107,4588.12],\"use\":[1.07,0.7,0.37],"
                    "\"since\":null}"));
}

TEST(history_json_months_labels) {
  Series m;
  m.unit = "kwh";
  m.first = 24322;
  m.states = {{15600, NAN, NAN}};
  std::string j = history_json("20202020", true, m, nullptr, 24323);
  CHECK(contains(j, "\"period\":\"months\""));
  CHECK(contains(j, "\"dates\":[\"2026-11\"]"));
  CHECK(contains(j, "\"current\":null"));
}

TEST(history_json_no_tariffs_and_gap) {
  std::string j = history_json("30303030", false, water_days(), nullptr, 20804);
  CHECK(contains(j, "\"unit\":\"m3\",\"tariffs\":false"));
  CHECK(contains(j, "\"since\":[null,null,\"2026-12-14\"]"));
  CHECK(contains(j, "\"state\":[[120,null,121.5],[null,null,null],[null,null,null]]"));
  CHECK(contains(j, "\"use\":[[null,null,1.5],[null,null,null],[null,null,null]]"));
}

TEST(history_json_empty_series) {
  CHECK_EQ(history_json("20202020", false, Series{}, nullptr, 20804),
           "{\"id\":\"20202020\",\"unit\":\"\",\"tariffs\":false,\"period\":\"days\",\"dates\":[],"
           "\"state\":[[],[],[]],\"use\":[[],[],[]],\"since\":[],\"current\":null}");
}

TEST(history_csv_format) {
  std::string c = history_csv(false, power_days());
  CHECK_EQ(c.rfind("\xEF\xBB\xBF"
                   "data;zużycie [kWh];zużycie T1 [kWh];zużycie T2 [kWh];stan [kWh];stan T1 [kWh];stan T2 [kWh]\r\n",
                   0),
           0u);
  CHECK(contains(c, "\r\n2026-12-16;7,240;5,100;2,140;15694,050;11106,300;4587,750\r\n"
                    "2026-12-15;6,810;5,000;1,810;15686,810;11101,200;4585,610\r\n"));
}

TEST(history_csv_empty_cells_for_nan) {
  std::string c = history_csv(false, water_days());
  CHECK(contains(c, "stan [m³]"));
  CHECK(contains(c, "\r\n2026-12-14;;;;;;\r\n"));
  CHECK(contains(c, "\r\n2026-12-15;1,500;;;121,500;;\r\n"));
}

TEST(csv_filenames_and_units) {
  CHECK_EQ(history_csv_filename("20202020", false), "wmbox-20202020-dni.csv");
  CHECK_EQ(history_csv_filename("20202020", true), "wmbox-20202020-miesiace.csv");
  CHECK_EQ(unit_label("kwh"), "kWh");
  CHECK_EQ(unit_label("mwh"), "MWh");
  CHECK_EQ(unit_label("gj"), "GJ");
  CHECK_EQ(unit_label("m3"), "m³");
  CHECK_EQ(unit_label("l"), "L");
  CHECK_EQ(unit_label("hca"), "HCA");
  CHECK_EQ(unit_label("x"), "x");
}

TEST(import_status_json) {
  HistoryMeta m;
  m.legacy_done = {1, 0};
  m.legacy_days = {312, 0};
  m.legacy_months = {11, 0};
  JsonWriter w;
  w.begin_object().key("i");
  write_import_status(w, m, true, true);
  w.end_object();
  CHECK_EQ(w.str(), "{\"i\":{\"energy\":\"done\",\"energy_days\":312,\"energy_months\":11,"
                    "\"water\":\"waiting\",\"water_days\":0,\"water_months\":0}}");
  JsonWriter n;
  n.begin_object().key("i");
  write_import_status(n, m, true, false);
  n.end_object();
  CHECK(contains(n.str(), "\"water\":\"none\""));
}
