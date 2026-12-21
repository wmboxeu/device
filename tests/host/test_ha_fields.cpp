#include "check.h"
#include "frames.h"
#include "ha_fields.h"
#include "ha_samples.h"
#include "meter_engine.h"

#include <cmath>

using namespace esphome::wmbox;

static const JsonScalar *find_key(const std::vector<JsonScalar> &v, const std::string &k) {
  for (const auto &s : v)
    if (s.key == k)
      return &s;
  return nullptr;
}

TEST(flat_json_parses_scalars) {
  std::vector<JsonScalar> v;
  CHECK(parse_flat_json(AMI_JSON, v));
  const JsonScalar *e = find_key(v, "total_energy_consumption_kwh");
  CHECK(e != nullptr && e->kind == FieldKind::NUMBER);
  if (e != nullptr)
    CHECK_NEAR(e->num, 15694.05, 1e-9);
  const JsonScalar *d = find_key(v, "device_date_time");
  CHECK(d != nullptr && d->kind == FieldKind::TEXT);
  if (d != nullptr)
    CHECK_EQ(d->text, "2019-03-20 12:57:00");
  const JsonScalar *r = find_key(v, "rssi_dbm");
  CHECK(r != nullptr);
  if (r != nullptr)
    CHECK_EQ(r->num, -60.0);
  std::vector<JsonScalar> x;
  CHECK(parse_flat_json(" { \"a\" : -1.5e-3 , \"b\" : \"x\\\"y\\\\z\\u0105\" } ", x));
  CHECK_EQ(x.size(), 2u);
  if (x.size() == 2) {
    CHECK_NEAR(x[0].num, -0.0015, 1e-12);
    CHECK_EQ(x[1].text, "x\"y\\zą");
  }
}

TEST(flat_json_rejects_and_skips) {
  std::vector<JsonScalar> v;
  CHECK(!parse_flat_json("", v));
  CHECK(!parse_flat_json("[1]", v));
  CHECK(!parse_flat_json("{\"a\":1", v));
  CHECK(!parse_flat_json("{\"a\":1}x", v));
  CHECK(!parse_flat_json("{\"a\":-}", v));
  CHECK(parse_flat_json(R"({"a":null,"b":true,"c":[1,{"d":2}],"e":{"f":1},"g":2})", v));
  CHECK_EQ(v.size(), 1u);
  if (!v.empty())
    CHECK_EQ(v[0].key, "g");
  CHECK(parse_flat_json("{}", v));
  CHECK(v.empty());
}

static void meta_is(const std::string &field, const char *unit, const char *dc, const char *sc) {
  FieldMeta m = field_meta(field, FieldKind::NUMBER, "");
  CHECK_EQ(m.unit, unit);
  CHECK_EQ(m.device_class, dc);
  CHECK_EQ(m.state_class, sc);
  CHECK(!m.diagnostic);
}

TEST(field_meta_table) {
  auto m = field_meta("total_energy_consumption_kwh", FieldKind::NUMBER, "electricity");
  CHECK_EQ(m.unit, "kWh");
  CHECK_EQ(m.device_class, "energy");
  CHECK_EQ(m.state_class, "total_increasing");
  CHECK(!m.diagnostic);
  CHECK_EQ(field_meta("total_energy_consumption_tariff_1_kwh", FieldKind::NUMBER, "").state_class, "total_increasing");
  m = field_meta("energy_at_set_date_kwh", FieldKind::NUMBER, "");
  CHECK_EQ(m.device_class, "energy");
  CHECK_EQ(m.state_class, "");
  meta_is("current_power_consumption_kw", "kW", "power", "measurement");
  meta_is("voltage_at_phase_1_v", "V", "voltage", "measurement");
  meta_is("current_at_phase_1_a", "A", "current", "measurement");
  meta_is("frequency_hz", "Hz", "frequency", "measurement");
  meta_is("flow_temperature_c", "°C", "temperature", "measurement");
  meta_is("power_net_kw", "kW", "power", "measurement");
  m = field_meta("rssi_dbm", FieldKind::NUMBER, "");
  CHECK_EQ(m.unit, "dBm");
  CHECK_EQ(m.device_class, "signal_strength");
  CHECK_EQ(m.state_class, "measurement");
  CHECK(m.diagnostic);
  m = field_meta("total_reactive_power_l_kvarh", FieldKind::NUMBER, "");
  CHECK_EQ(m.unit, "kvarh");
  CHECK_EQ(m.device_class, "");
  CHECK_EQ(m.state_class, "");
  m = field_meta("device_date_time", FieldKind::TEXT, "");
  CHECK_EQ(m.unit, "");
  CHECK_EQ(m.state_class, "");
  CHECK_EQ(m.device_class, "");
}

TEST(field_meta_m3_by_media) {
  CHECK_EQ(field_meta("total_m3", FieldKind::NUMBER, "water").device_class, "water");
  CHECK_EQ(field_meta("total_m3", FieldKind::NUMBER, "warm water").device_class, "water");
  CHECK_EQ(field_meta("total_m3", FieldKind::NUMBER, "gas").device_class, "gas");
  CHECK_EQ(field_meta("total_m3", FieldKind::NUMBER, "electricity").device_class, "");
  CHECK_EQ(field_meta("total_m3", FieldKind::NUMBER, "water").unit, "m³");
  CHECK_EQ(field_meta("total_m3", FieldKind::NUMBER, "water").state_class, "total_increasing");
  CHECK_EQ(field_meta("consumption_at_set_date_1_m3", FieldKind::NUMBER, "water").state_class, "");
}

TEST(labels_dictionary_and_patterns) {
  CHECK_EQ(field_label("total_energy_consumption_kwh"), "Energia pobrana");
  CHECK_EQ(field_label("total_energy_consumption_tariff_1_kwh"), "Energia pobrana T1");
  CHECK_EQ(field_label("total_energy_production_tariff_2_kwh"), "Energia oddana T2");
  CHECK_EQ(field_label("current_power_consumption_kw"), "Moc pobierana");
  CHECK_EQ(field_label("current_power_production_kw"), "Moc oddawana");
  CHECK_EQ(field_label("voltage_at_phase_3_v"), "Napięcie L3");
  CHECK_EQ(field_label("current_at_phase_2_a"), "Prąd L2");
  CHECK_EQ(field_label("total_m3"), "Stan licznika");
  CHECK_EQ(field_label("rssi_dbm"), "Sygnał licznika");
  CHECK_EQ(field_label("power_net_kw"), "Moc netto");
  CHECK_EQ(field_label("consumption_at_set_date_1_m3"), "consumption_at_set_date_1_m3");
  CHECK_EQ(field_label("voltage_at_phase_x_v"), "voltage_at_phase_x_v");
}

TEST(catalog_skips_metadata_and_bad_names) {
  for (const char *k : {"_", "media", "meter", "name", "id", "timestamp", "device"})
    CHECK(is_metadata_key(k));
  CHECK(!is_metadata_key("rssi_dbm"));
  CHECK(valid_field_name("total_m3"));
  CHECK(valid_field_name(std::string(64, 'a')));
  CHECK(!valid_field_name(std::string(65, 'a')));
  CHECK(!valid_field_name(""));
  CHECK(!valid_field_name("a/b"));
  CHECK(!valid_field_name("a+b"));
  CHECK(!valid_field_name("a#"));
  CHECK(!valid_field_name("ą"));
  MeterCatalog c;
  catalog_merge(c, parse(AMI_JSON), {});
  CHECK_EQ(c.fields.size(), 8u);  // 7 pól + power_net_kw (0.33 - 0)
  CHECK(catalog_find(c, "id") == nullptr);
  CHECK(catalog_find(c, "timestamp") == nullptr);
  CHECK(catalog_find(c, "device") == nullptr);
  const CatalogField *net = catalog_find(c, NET_POWER_FIELD);
  CHECK(net != nullptr);
  if (net != nullptr)
    CHECK_NEAR(net->num, 0.33, 1e-9);
  MeterCatalog d;
  catalog_merge(d, parse(R"({"a/b":1,"x+y":2,"Ok_9":3})"), {});
  CHECK_EQ(d.fields.size(), 1u);
}

TEST(catalog_is_union_of_telegrams) {
  MeterCatalog c;
  CHECK(catalog_merge(c, parse(R"({"a_v":1,"b_v":2})"), {}));
  CHECK(catalog_merge(c, parse(R"({"a_v":3,"c":"x"})"), {}));
  CHECK(!catalog_merge(c, parse(R"({"a_v":4})"), {}));
  CHECK_EQ(catalog_find(c, "a_v")->num, 4.0);
  CHECK_EQ(catalog_find(c, "b_v")->num, 2.0);
  CHECK(catalog_find(c, "c")->kind == FieldKind::TEXT);
  CHECK_EQ(c.fields[2].name, "c");
  catalog_merge(c, parse(R"({"c":5})"), {});  // inny rodzaj: ignorowany
  CHECK(catalog_find(c, "c")->kind == FieldKind::TEXT);
  CHECK_EQ(catalog_find(c, "c")->text, "x");
}

TEST(catalog_limit_48) {
  std::string j = "{";
  for (int i = 0; i < 50; i++)
    j += (i ? "," : "") + std::string("\"f") + std::to_string(i) + "_v\":" + std::to_string(i);
  j += "}";
  MeterCatalog c;
  catalog_merge(c, parse(j.c_str()), {});
  CHECK_EQ(c.fields.size(), 48u);
  CHECK_EQ(c.skipped, 2u);
  CHECK(catalog_find(c, "f47_v") != nullptr);
  CHECK(catalog_find(c, "f49_v") == nullptr);
  // moc netto jest poza limitem
  catalog_merge(c, parse(R"({"current_power_consumption_kw":1,"current_power_production_kw":0.5})"), {});
  CHECK(catalog_find(c, NET_POWER_FIELD) != nullptr);
  CHECK(catalog_find(c, "current_power_consumption_kw") == nullptr);
}

TEST(catalog_known_from_selection) {
  MeterCatalog c;
  catalog_add_known(c, "total_m3", FieldKind::NUMBER);
  CHECK(!c.fields[0].has_value);
  CHECK(!catalog_merge(c, parse(R"({"total_m3":5})"), {}));
  CHECK_EQ(catalog_find(c, "total_m3")->num, 5.0);
  CHECK(catalog_find(c, "total_m3")->has_value);
}

TEST(tracked_values_come_from_filter) {
  TrackedInput t{tracked_fields("total_energy_consumption_kwh"), {20000, NAN, NAN}, {true, false, false}};
  MeterCatalog c;
  catalog_merge(c, parse(AMI_JSON), t);
  CHECK_EQ(catalog_find(c, "total_energy_consumption_kwh")->num, 20000.0);
  t.value = {1, NAN, NAN};
  t.accepted = {false, false, false};
  catalog_merge(c, parse(AMI_JSON), t);
  CHECK_EQ(catalog_find(c, "total_energy_consumption_kwh")->num, 20000.0);  // odrzucony: stara wartość
  MeterCatalog d;
  catalog_merge(d, parse(AMI_JSON), t);  // odrzucony pierwszy odczyt: pole jest, wartości brak
  CHECK(catalog_find(d, "total_energy_consumption_kwh") != nullptr);
  CHECK(!catalog_find(d, "total_energy_consumption_kwh")->has_value);
}

TEST(net_power_computed) {
  MeterCatalog c;
  catalog_merge(c, parse(R"({"current_power_consumption_kw":1.5,"current_power_production_kw":2})"), {});
  CHECK_NEAR(catalog_find(c, NET_POWER_FIELD)->num, -0.5, 1e-9);
  MeterCatalog d;
  catalog_merge(d, parse(R"({"current_power_consumption_kw":1.5})"), {});
  CHECK(catalog_find(d, NET_POWER_FIELD) == nullptr);
}

TEST(tracked_field_names) {
  auto t = tracked_fields("total_energy_consumption_kwh");
  CHECK_EQ(t[0], "total_energy_consumption_kwh");
  CHECK_EQ(t[1], "total_energy_consumption_tariff_1_kwh");
  CHECK_EQ(t[2], "total_energy_consumption_tariff_2_kwh");
  CHECK_EQ(tracked_fields("total_m3")[1], "total_tariff_1_m3");
  CHECK_EQ(tracked_fields("")[0], "");
  CHECK_EQ(tracked_fields("")[1], "");
}

TEST(default_selection_cases) {
  MeterCatalog a;
  catalog_merge(a, parse(AMI_JSON), {});
  CHECK(default_selection(a, "total_energy_consumption_kwh") ==
        (std::vector<std::string>{"total_energy_consumption_kwh", "current_power_consumption_kw"}));
  CHECK(default_selection(a, "").empty());
  MeterCatalog t;
  catalog_merge(t, parse(AMI_TARIFF_JSON), {});
  CHECK(default_selection(t, "total_energy_consumption_kwh") ==
        (std::vector<std::string>{"total_energy_consumption_kwh", "total_energy_consumption_tariff_1_kwh",
                                  "total_energy_consumption_tariff_2_kwh"}));
  MeterCatalog w;
  catalog_merge(w, parse(WATER_JSON), {});
  CHECK(default_selection(w, "total_m3") == std::vector<std::string>{"total_m3"});
}

TEST(engine_frames_feed_catalog) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"56914504", "", "", "amiplus", ""}), "");
  auto f = hex(AMIPLUS_TARIFF_FRAME);
  const MeterState *m = e.handle_frame(f, -60, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  MeterCatalog c;
  catalog_merge(c, parse(m->fields_json.c_str()), {tracked_fields(m->main_name), m->tracked, m->filter.accepted});
  CHECK(catalog_find(c, "voltage_at_phase_3_v") != nullptr);
  CHECK_NEAR(catalog_find(c, "voltage_at_phase_3_v")->num, 228.9, 1e-9);
  CHECK(catalog_find(c, "rssi_dbm") != nullptr);
  CHECK_EQ(catalog_find(c, "rssi_dbm")->num, -60.0);
  CHECK(catalog_find(c, NET_POWER_FIELD) == nullptr);
  CHECK(default_selection(c, m->main_name) ==
        (std::vector<std::string>{"total_energy_consumption_kwh", "total_energy_consumption_tariff_1_kwh",
                                  "total_energy_consumption_tariff_2_kwh"}));
  CHECK_EQ(e.add({"61070071", AVENTIES_KEY, "", "aventieswm", ""}), "");
  auto w = hex(AVENTIES_FRAME);
  m = e.handle_frame(w, -70, 6);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  MeterCatalog d;
  catalog_merge(d, parse(m->fields_json.c_str()), {tracked_fields(m->main_name), m->tracked, m->filter.accepted});
  CHECK(catalog_find(d, "consumption_at_set_date_14_m3") != nullptr);
  CHECK_NEAR(catalog_find(d, "consumption_at_set_date_14_m3")->num, 357.84, 1e-9);
  CHECK(catalog_find(d, "status") != nullptr && catalog_find(d, "status")->kind == FieldKind::TEXT);
  CHECK_EQ(catalog_find(d, "status")->text, "OK");
  CHECK(default_selection(d, m->main_name) == std::vector<std::string>{"total_m3"});
}

TEST(history_fields_and_labels) {
  CHECK_EQ(history_fields(false, false).size(), 4u);
  CHECK_EQ(history_fields(true, false).size(), 8u);
  CHECK_EQ(history_fields(true, true).size(), 12u);
  CHECK_EQ(history_fields(false, false)[0].name, "history_today");
  CHECK_EQ(history_fields(false, false)[3].name, "history_last_month");
  CHECK_EQ(history_fields(true, false)[4].name, "history_today_t1");
  CHECK_EQ(history_fields(true, true)[11].name, "history_last_month_t2");
  CHECK_EQ(history_fields(true, true)[11].slot, 2);
  CHECK(history_fields(true, true)[11].period == HistoryPeriod::LAST_MONTH);
  CHECK_EQ(history_label("total_energy_consumption_kwh", 1, HistoryPeriod::YESTERDAY), "Energia pobrana T1 wczoraj");
  CHECK_EQ(history_label("total_energy_consumption_kwh", 0, HistoryPeriod::TODAY), "Energia pobrana dziś");
  CHECK_EQ(history_label("total_m3", 0, HistoryPeriod::THIS_MONTH), "Zużycie ten miesiąc");
  CHECK_EQ(history_label("total_m3", 2, HistoryPeriod::LAST_MONTH), "Zużycie T2 poprzedni miesiąc");
  CHECK_EQ(history_label("total_xyz_mj", 0, HistoryPeriod::TODAY), "Zużycie dziś");
  FieldMeta base = field_meta("total_m3", FieldKind::NUMBER, "water");
  CHECK_EQ(history_meta(base, HistoryPeriod::TODAY).state_class, "total_increasing");
  CHECK_EQ(history_meta(base, HistoryPeriod::THIS_MONTH).state_class, "total_increasing");
  CHECK_EQ(history_meta(base, HistoryPeriod::LAST_MONTH).state_class, "");
  CHECK_EQ(history_meta(base, HistoryPeriod::LAST_MONTH).device_class, "water");
  CHECK_EQ(history_meta(base, HistoryPeriod::YESTERDAY).unit, "m³");
}

TEST(mqtt_number_format) {
  CHECK_EQ(format_mqtt_number(15694.05), "15694.05");
  CHECK_EQ(format_mqtt_number(236), "236");
  CHECK_EQ(format_mqtt_number(0.1 + 0.2), "0.3");
  CHECK_EQ(format_mqtt_number(-3.5), "-3.5");
  CHECK_EQ(format_mqtt_number(-0.0000001), "0");
  CHECK_EQ(format_mqtt_number(0), "0");
  CHECK_EQ(format_mqtt_number(1e15), "1000000000000000");
  CHECK_EQ(format_mqtt_number(NAN), "");
  CHECK_EQ(format_mqtt_number(INFINITY), "");
}
