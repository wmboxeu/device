#include "check.h"
#include "ha_publisher.h"
#include "ha_samples.h"
#include "map_store.h"

#include <cmath>
#include <cstdio>

using namespace esphome::wmbox;

namespace {

struct Rec : MqttSink {
  std::vector<MqttMessage> m;
  void publish(const MqttMessage &msg) override { this->m.push_back(msg); }
};

bool has(const std::string &s, const std::string &sub) { return s.find(sub) != std::string::npos; }

int count_topic(const Rec &r, const std::string &t) {
  int n = 0;
  for (const auto &m : r.m)
    n += m.topic == t ? 1 : 0;
  return n;
}

int index_of(const Rec &r, const std::string &t, size_t from = 0) {
  for (size_t i = from; i < r.m.size(); i++)
    if (r.m[i].topic == t)
      return static_cast<int>(i);
  return -1;
}

std::string payload_of(const Rec &r, const std::string &t) {
  for (size_t i = r.m.size(); i-- > 0;)
    if (r.m[i].topic == t)
      return r.m[i].payload;
  return "<brak>";
}

const MqttMessage *last_of(const Rec &r, const std::string &t) {
  for (size_t i = r.m.size(); i-- > 0;)
    if (r.m[i].topic == t)
      return &r.m[i];
  return nullptr;
}

// fragment JSON składnika: od "<pole>":{ do pierwszego }
std::string component(const std::string &cfg, const std::string &field) {
  const size_t a = cfg.find("\"" + field + "\":{");
  if (a == std::string::npos)
    return "";
  return cfg.substr(a, cfg.find('}', a) - a + 1);
}

const HaIdentity ID{"wmbox-a1b2c3", "24:58:7c:a1:b2:c3", "2.2.0-dev"};
const std::string CFG = "homeassistant/device/wmbox-a1b2c3_10101010/config";
const std::string HUB = "homeassistant/device/wmbox-a1b2c3/config";
const std::string STATUS = "wmbox/wmbox-a1b2c3/status";
const std::string FRAMES = "wmbox/wmbox-a1b2c3/frames";

HaMeterInfo ami() {
  return {"10101010", "Prąd", "Apator, Poland", "amiplus", "electricity", "total_energy_consumption_kwh"};
}
HaMeterInfo water_info() { return {"20202020", "Woda", "Apator, Poland", "apator162", "", ""}; }

std::string val(const std::string &f) { return "wmbox/wmbox-a1b2c3/10101010/" + f; }

void feed(HaPublisher &p) { p.on_telegram(ami(), AMI_JSON, {15694.05, NAN, NAN}, {true, false, false}); }

HaPublisher mk(Rec &r, MapStore &st, MeterCatalogs &cats) {
  HaPublisher p(r, st, cats);
  p.set_identity(ID);
  p.set_prefix("homeassistant");
  p.restore();
  p.set_meters({ami()});
  return p;
}

HaSelection stored(MapStore &st) {
  HaSelection s;
  auto it = st.data.find("ha_sel");
  if (it != st.data.end())
    decode_ha_selection(it->second.data(), it->second.size(), s);
  return s;
}

const MeterSelection *stored_meter(const HaSelection &s, const std::string &id) {
  for (const auto &m : s)
    if (m.meter_id == id)
      return &m;
  return nullptr;
}

bool no_value_topics(const Rec &r) {
  for (const auto &m : r.m)
    if (m.topic.rfind("wmbox/", 0) == 0)
      return false;
  return true;
}

}  // namespace

TEST(connect_publishes_status_hub_configs_then_values) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  CHECK(r.m.empty());  // bez połączenia nic
  p.on_connected();
  CHECK(r.m.size() >= 5);
  if (r.m.size() < 5)
    return;
  CHECK_EQ(r.m[0].topic, STATUS);
  CHECK_EQ(r.m[0].payload, "online");
  CHECK(r.m[0].must_deliver && r.m[0].retain);
  CHECK_EQ(r.m[1].topic, HUB);
  CHECK(r.m[1].must_deliver);
  CHECK_EQ(r.m[2].topic, CFG);
  CHECK(r.m[2].retain && r.m[2].must_deliver);
  CHECK(has(r.m[2].payload, "\"total_energy_consumption_kwh\":{\"p\":\"sensor\""));
  CHECK(has(r.m[2].payload, "\"current_power_consumption_kw\":{"));
  CHECK(!has(r.m[2].payload, "voltage_at_phase_1_v"));
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "15694.05");
  CHECK_EQ(payload_of(r, val("current_power_consumption_kw")), "0.33");
  CHECK(!last_of(r, val("current_power_consumption_kw"))->must_deliver);
  CHECK(last_of(r, val("current_power_consumption_kw"))->retain);
  CHECK_EQ(count_topic(r, val("voltage_at_phase_1_v")), 0);
  CHECK(p.connected());
}

TEST(telegram_publishes_selected_values_only) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  feed(p);
  CHECK_EQ(r.m.size(), 2u);
  CHECK_EQ(count_topic(r, CFG), 0);
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "15694.05");
  CHECK_EQ(payload_of(r, val("current_power_consumption_kw")), "0.33");
}

TEST(rejected_reading_skips_tracked_fields) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  p.on_connected();
  feed(p);
  r.m.clear();
  p.on_telegram(ami(), AMI_JSON, {15694.05, NAN, NAN}, {false, false, false});
  CHECK_EQ(count_topic(r, val("total_energy_consumption_kwh")), 0);
  CHECK_EQ(count_topic(r, val("current_power_consumption_kw")), 1);
}

TEST(tracked_value_comes_from_filter) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  p.on_connected();
  r.m.clear();
  p.on_telegram(ami(), AMI_JSON, {20000, NAN, NAN}, {true, false, false});
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "20000");
}

TEST(new_default_field_resends_config) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  p.on_connected();
  p.on_telegram(ami(), R"({"total_energy_consumption_kwh":1})", {1, NAN, NAN}, {true, false, false});
  CHECK_EQ(count_topic(r, CFG), 1);
  r.m.clear();
  const char *t2 = R"({"total_energy_consumption_kwh":2,"total_energy_consumption_tariff_1_kwh":1})";
  p.on_telegram(ami(), t2, {2, 1, NAN}, {true, true, false});
  const int cfg = index_of(r, CFG);
  const int v1 = index_of(r, val("total_energy_consumption_tariff_1_kwh"));
  CHECK(cfg >= 0);
  CHECK(v1 > cfg);
  if (cfg >= 0)
    CHECK(has(r.m[cfg].payload, "\"total_energy_consumption_tariff_1_kwh\":{\"p\":\"sensor\",\"name\":\"Energia pobrana T1\""));
  CHECK_EQ(payload_of(r, val("total_energy_consumption_tariff_1_kwh")), "1");
  r.m.clear();
  p.on_telegram(ami(), t2, {2, 1, NAN}, {true, true, false});
  CHECK_EQ(count_topic(r, CFG), 0);
}

TEST(ha_birth_resends_configs) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  p.on_ha_status("online");
  CHECK_EQ(count_topic(r, HUB), 1);
  CHECK_EQ(count_topic(r, CFG), 1);
  CHECK(no_value_topics(r));
  r.m.clear();
  p.on_ha_status("offline");
  CHECK(r.m.empty());
}

TEST(name_change_resends_config) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  HaMeterInfo m = ami();
  m.name = "Prąd dom";
  p.set_meters({m});
  CHECK_EQ(count_topic(r, CFG), 1);
  CHECK(has(payload_of(r, CFG), "\"name\":\"Prąd dom\""));
  r.m.clear();
  p.set_meters({m});
  CHECK(r.m.empty());
}

TEST(save_selection_unselect_sends_stub_then_clean) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  CHECK_EQ(p.save_selection("10101010", {{"total_energy_consumption_kwh", ""},
                                         {"voltage_at_phase_1_v", "sensor.prad_napiecie_l1"}}),
           "");
  CHECK(r.m.size() >= 4);
  if (r.m.size() < 4)
    return;
  CHECK_EQ(r.m[0].topic, CFG);
  CHECK(r.m[0].must_deliver);
  CHECK(has(r.m[0].payload, "\"current_power_consumption_kw\":{\"p\":\"sensor\"}"));
  CHECK(has(r.m[0].payload, "\"total_energy_consumption_kwh\":{\"p\":\"sensor\",\"name\""));
  CHECK_EQ(r.m[1].topic, CFG);
  CHECK(!has(r.m[1].payload, "current_power_consumption_kw"));
  CHECK(has(r.m[1].payload, "\"def_ent_id\":\"sensor.prad_napiecie_l1\""));
  CHECK_EQ(r.m[2].topic, val("current_power_consumption_kw"));
  CHECK_EQ(r.m[2].payload, "");
  CHECK(r.m[2].must_deliver);
  CHECK_EQ(payload_of(r, val("voltage_at_phase_1_v")), "236");
  CHECK_EQ(count_topic(r, val("total_energy_consumption_kwh")), 0);  // już zaznaczone: bez ponownej wysyłki
  HaSelection s = stored(st);
  const MeterSelection *e = stored_meter(s, "10101010");
  CHECK(e != nullptr);
  if (e == nullptr)
    return;
  CHECK_EQ(e->media, "electricity");
  CHECK_EQ(e->main_field, "total_energy_consumption_kwh");
  CHECK_EQ(e->fields.size(), 2u);
  for (const auto &f : e->fields)
    CHECK(f.kind == FieldKind::NUMBER);
}

TEST(save_selection_errors) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  CHECK_EQ(p.save_selection("99999999", {}), "Nie ma takiego licznika.");
  CHECK_EQ(p.save_selection("10101010", {{"nie_ma_pola", ""}}), "Nieznane pole: nie_ma_pola.");
  CHECK_EQ(p.save_selection("10101010", {{"total_energy_consumption_kwh", "Sensor.X"}}),
           "Zły identyfikator encji: Sensor.X. Wpisz np. sensor.prad_energia.");
  CHECK_EQ(st.saves, 0);
  st.fail_saves = true;
  CHECK_EQ(p.save_selection("10101010", {{"voltage_at_phase_1_v", ""}}), "Nie udało się zapisać ustawień.");
  CHECK(r.m.empty());
  int selected = 0;
  for (const auto &f : p.fields("10101010", nullptr)) {
    if (f.selected) {
      selected++;
      CHECK(f.field == "total_energy_consumption_kwh" || f.field == "current_power_consumption_kw");
    }
  }
  CHECK_EQ(selected, 2);
  CHECK(stored(st).empty());
}

TEST(save_selection_size_limits) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  HaPublisher p(r, st, cats);
  p.set_identity(ID);
  p.set_prefix("homeassistant");
  p.restore();
  const std::string entity = "sensor." + std::string(57, 'e');
  // jeden licznik: 48 pól 40-znakowych, wszystkie z ID encji → konfiguracja > 12288 B
  HaMeterInfo big{"40404040", "Duży", "", "", "electricity", ""};
  std::string j = "{";
  std::vector<FieldChoice> all;
  for (int i = 0; i < 48; i++) {
    char name[48];
    std::snprintf(name, sizeof(name), "f%02d_%s_kwh", i, std::string(32, 'x').c_str());
    j += (i ? ",\"" : "\"") + std::string(name) + "\":" + std::to_string(i);
    all.push_back({name, entity});
  }
  j += "}";
  // pięć liczników po 20 polach 20-znakowych
  std::vector<HaMeterInfo> infos{big};
  std::vector<std::string> small_json;
  std::vector<std::vector<FieldChoice>> small_choices;
  for (int k = 0; k < 5; k++) {
    infos.push_back({"5050505" + std::to_string(k + 1), "", "", "", "", ""});
    std::string sj = "{";
    std::vector<FieldChoice> ch;
    for (int i = 0; i < 20; i++) {
      char name[32];
      std::snprintf(name, sizeof(name), "g%02d_%s_v", i, std::string(14, 'x').c_str());
      sj += (i ? ",\"" : "\"") + std::string(name) + "\":1";
      ch.push_back({name, entity});
    }
    small_json.push_back(sj + "}");
    small_choices.push_back(ch);
  }
  p.set_meters(infos);
  p.on_telegram(big, j, no_reading(), {});
  CHECK_EQ(all[0].field.size(), 40u);
  CHECK_EQ(p.save_selection("40404040", all), TOO_MANY_FIELDS);
  CHECK_EQ(st.saves, 0);
  for (int k = 0; k < 5; k++)
    p.on_telegram(infos[k + 1], small_json[k], no_reading(), {});
  CHECK_EQ(small_choices[0][0].field.size(), 20u);
  for (int k = 0; k < 4; k++)
    CHECK_EQ(p.save_selection(infos[k + 1].id, small_choices[k]), "");
  CHECK_EQ(p.save_selection(infos[5].id, small_choices[4]), TOO_MANY_FIELDS);
  CHECK_EQ(st.saves, 4);
  CHECK_EQ(stored(st).size(), 4u);
}

TEST(empty_selection_removes_device_and_stays_removed) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  CHECK_EQ(p.save_selection("10101010", {}), "");
  CHECK(!r.m.empty());
  if (r.m.empty())
    return;
  CHECK_EQ(r.m[0].topic, CFG);
  CHECK_EQ(r.m[0].payload, "");
  CHECK(r.m[0].must_deliver);
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "");
  CHECK_EQ(payload_of(r, val("current_power_consumption_kw")), "");
  CHECK(last_of(r, val("total_energy_consumption_kwh"))->must_deliver);
  CHECK_EQ(count_topic(r, CFG), 1);
  r.m.clear();
  feed(p);
  CHECK(r.m.empty());
  Rec r2;
  MeterCatalogs cats2;  // restart: świeży katalog
  auto q = mk(r2, st, cats2);
  feed(q);
  q.on_connected();
  CHECK_EQ(count_topic(r2, HUB), 1);
  CHECK_EQ(count_topic(r2, CFG), 0);
  CHECK_EQ(count_topic(r2, val("total_energy_consumption_kwh")), 0);
  CHECK_EQ(count_topic(r2, val("current_power_consumption_kw")), 0);
}

TEST(restart_sends_no_removals) {
  MapStore st;
  HaSelection s{{"20202020", "water", "total_m3", {{"total_m3", FieldKind::NUMBER, ""}}}};
  st.data["ha_sel"] = encode_ha_selection(s);
  Rec r;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  p.set_meters({ami(), water_info()});
  p.on_connected();
  const std::string wcfg = "homeassistant/device/wmbox-a1b2c3_20202020/config";
  CHECK_EQ(count_topic(r, wcfg), 1);
  const std::string w = payload_of(r, wcfg);
  CHECK(has(w, "\"dev_cla\":\"water\""));
  CHECK(has(w, "\"stat_cla\":\"total_increasing\""));
  CHECK(has(w, "\"name\":\"Woda\""));
  CHECK_EQ(count_topic(r, CFG), 0);
  for (const auto &m : r.m) {
    CHECK(!m.payload.empty());
    CHECK(!has(m.payload, "{\"p\":\"sensor\"}"));
  }
}

TEST(remove_meter_clears_device) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  CHECK_EQ(p.save_selection("10101010", {{"total_energy_consumption_kwh", ""}}), "");
  r.m.clear();
  p.remove_meter("10101010");
  CHECK_EQ(payload_of(r, CFG), "");
  CHECK(last_of(r, CFG) != nullptr && last_of(r, CFG)->must_deliver);
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "");
  CHECK(last_of(r, val("total_energy_consumption_kwh"))->must_deliver);
  CHECK(stored_meter(stored(st), "10101010") == nullptr);
  CHECK(st.data.count("ha_sel") == 1);
  r.m.clear();
  p.on_ha_status("online");  // usunięty licznik nie wraca
  CHECK_EQ(count_topic(r, CFG), 0);
}

TEST(removal_while_disconnected_sent_on_connect) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  p.on_disconnected();
  r.m.clear();
  p.remove_meter("10101010");
  CHECK(r.m.empty());
  p.on_connected();
  CHECK(r.m.size() >= 3);
  if (r.m.size() < 3)
    return;
  CHECK_EQ(r.m[0].payload, "online");
  CHECK_EQ(r.m[1].topic, CFG);
  CHECK_EQ(r.m[1].payload, "");
  const int hub = index_of(r, HUB);
  CHECK(hub > 1);
  for (size_t i = static_cast<size_t>(hub); i < r.m.size(); i++)
    CHECK(r.m[i].topic != CFG);
  r.m.clear();
  p.on_disconnected();
  p.on_connected();  // odłożone usunięcia idą tylko raz
  CHECK_EQ(count_topic(r, CFG), 0);
}

TEST(rename_meter_moves_selection) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  CHECK_EQ(p.save_selection("10101010", {{"total_energy_consumption_kwh", ""}}), "");
  r.m.clear();
  p.rename_meter("10101010", "30303030");
  const std::string ncfg = "homeassistant/device/wmbox-a1b2c3_30303030/config";
  const int old_cfg = index_of(r, CFG);
  const int new_cfg = index_of(r, ncfg);
  CHECK(old_cfg >= 0);
  CHECK(new_cfg > old_cfg);
  CHECK_EQ(payload_of(r, CFG), "");
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "");
  CHECK(has(payload_of(r, ncfg), "\"total_energy_consumption_kwh\":{\"p\":\"sensor\""));
  CHECK(has(payload_of(r, ncfg), "\"ids\":[\"wmbox-a1b2c3_30303030\"]"));
  HaSelection s = stored(st);
  CHECK(stored_meter(s, "30303030") != nullptr);
  CHECK(stored_meter(s, "10101010") == nullptr);
}

TEST(history_fields_published_when_selected) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  CHECK(!p.wants_history("10101010"));
  r.m.clear();
  CHECK_EQ(p.save_selection("10101010", {{"total_energy_consumption_kwh", ""}, {"history_today", ""},
                                         {"history_yesterday", ""}}),
           "");
  const std::string cfg = payload_of(r, CFG);
  const std::string today = component(cfg, "history_today");
  const std::string yday = component(cfg, "history_yesterday");
  CHECK(has(today, "\"history_today\":{\"p\":\"sensor\",\"name\":\"Energia pobrana dziś\""));
  CHECK(has(today, "\"unit_of_meas\":\"kWh\",\"dev_cla\":\"energy\",\"stat_cla\":\"total_increasing\""));
  CHECK(has(yday, "\"name\":\"Energia pobrana wczoraj\""));
  CHECK(!has(yday, "stat_cla"));
  CHECK(p.wants_history("10101010"));
  r.m.clear();
  HaHistoryValues h = no_history();
  h[static_cast<size_t>(HistoryPeriod::TODAY)] = {2.5, NAN, NAN};
  p.on_history("10101010", h);
  CHECK_EQ(payload_of(r, val("history_today")), "2.5");
  CHECK_EQ(count_topic(r, val("history_yesterday")), 0);
  CHECK_EQ(r.m.size(), 1u);
  CHECK_EQ(p.save_selection("10101010", {{"history_today_t1", ""}}), "Nieznane pole: history_today_t1.");
}

TEST(fields_view_lists_catalog_and_history) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  p.set_meters({ami(), water_info()});
  feed(p);
  auto v = p.fields("10101010", nullptr);
  CHECK_EQ(v.size(), 12u);
  if (v.size() != 12)
    return;
  for (size_t i = 0; i < 8; i++)
    CHECK(!v[i].history);
  for (size_t i = 8; i < 12; i++) {
    CHECK(v[i].history);
    CHECK(!v[i].has_value);
    CHECK(!v[i].selected);
    CHECK_EQ(v[i].unit, "kWh");
  }
  CHECK_EQ(v[8].field, "history_today");
  CHECK_EQ(v[8].label, "Energia pobrana dziś");
  int selected = 0;
  for (const auto &f : v) {
    selected += f.selected ? 1 : 0;
    if (f.field == NET_POWER_FIELD)
      CHECK_EQ(f.label, "Moc netto");
    if (f.field == "total_energy_consumption_kwh") {
      CHECK(f.selected);
      CHECK_EQ(f.unit, "kWh");
      CHECK_NEAR(f.num, 15694.05, 1e-9);
    }
    if (f.field == "current_power_consumption_kw")
      CHECK(f.selected);
    if (f.field == "device_date_time") {
      CHECK(f.kind == FieldKind::TEXT);
      CHECK_EQ(f.text, "2019-03-20 12:57:00");
    }
  }
  CHECK_EQ(selected, 2);
  HaHistoryValues h = no_history();
  h[static_cast<size_t>(HistoryPeriod::YESTERDAY)] = {4.25, NAN, NAN};
  v = p.fields("10101010", &h);
  CHECK(v[9].has_value);
  CHECK_NEAR(v[9].num, 4.25, 1e-9);
  CHECK(p.fields("20202020", nullptr).empty());
  CHECK(p.fields("99999999", nullptr).empty());
}

TEST(clean_prefix_and_offline) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  p.clean_prefix("homeassistant");
  CHECK_EQ(payload_of(r, HUB), "");
  CHECK_EQ(payload_of(r, CFG), "");
  CHECK(last_of(r, HUB)->must_deliver);
  CHECK(last_of(r, CFG)->must_deliver);
  CHECK(no_value_topics(r));
  r.m.clear();
  p.go_offline();
  CHECK_EQ(r.m.size(), 1u);
  CHECK_EQ(payload_of(r, STATUS), "offline");
  CHECK(last_of(r, STATUS)->retain && last_of(r, STATUS)->must_deliver);
}

TEST(remove_all_clears_everything) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  p.on_frames(5);
  r.m.clear();
  p.remove_all();
  CHECK_EQ(payload_of(r, HUB), "");
  CHECK_EQ(payload_of(r, FRAMES), "");
  CHECK_EQ(payload_of(r, CFG), "");
  CHECK_EQ(payload_of(r, val("total_energy_consumption_kwh")), "");
  CHECK_EQ(payload_of(r, val("current_power_consumption_kw")), "");
  CHECK(!r.m.empty());
  if (r.m.empty())
    return;
  CHECK_EQ(r.m.back().topic, STATUS);
  CHECK_EQ(r.m.back().payload, "");
  for (const auto &m : r.m) {
    CHECK(m.payload.empty());
    CHECK(m.must_deliver);
  }
}

TEST(frames_published_when_changed) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  p.on_frames(3);
  CHECK(r.m.empty());
  p.on_connected();
  CHECK_EQ(payload_of(r, FRAMES), "3");
  r.m.clear();
  p.on_frames(10);
  CHECK_EQ(payload_of(r, FRAMES), "10");
  r.m.clear();
  p.on_frames(10);
  CHECK(r.m.empty());
  p.on_frames(11);
  CHECK_EQ(payload_of(r, FRAMES), "11");
  p.on_disconnected();
  r.m.clear();
  p.on_connected();
  CHECK_EQ(payload_of(r, FRAMES), "11");
}

TEST(text_value_and_discard) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  p.on_connected();
  r.m.clear();
  CHECK_EQ(p.save_selection("10101010", {{"device_date_time", ""}}), "");
  CHECK_EQ(payload_of(r, val("device_date_time")), "2019-03-20 12:57:00");
  r.m.clear();
  p.on_telegram(ami(), "{\"device_date_time\":\"" + std::string(40, 'x') + "\"}", no_reading(), {});
  CHECK_EQ(payload_of(r, val("device_date_time")).size(), 32u);
  p.on_telegram(ami(), "{\"device_date_time\":\"" + std::string(31, 'a') + "ąą\"}", no_reading(), {});
  CHECK_EQ(payload_of(r, val("device_date_time")), std::string(31, 'a'));
  r.m.clear();
  p.on_telegram(ami(), R"({"device_date_time":""})", no_reading(), {});  // pusty tekst nie kasuje retained
  CHECK(r.m.empty());
  const int saves = st.saves;
  p.discard();
  feed(p);
  CHECK_EQ(p.save_selection("10101010", {{"total_energy_consumption_kwh", ""}}), "");
  p.remove_meter("10101010");
  CHECK(r.m.empty());
  CHECK_EQ(st.saves, saves);
}

TEST(ha_and_blynk_share_catalog) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  auto p = mk(r, st, cats);
  feed(p);
  CHECK(cats.find("10101010") != nullptr);
  if (cats.find("10101010") == nullptr)
    return;
  CHECK(catalog_find(cats.find("10101010")->catalog, "total_energy_consumption_kwh") != nullptr);
  size_t meter_fields = 0;
  for (const auto &f : p.fields("10101010", nullptr))
    meter_fields += f.history ? 0 : 1;
  CHECK_EQ(meter_fields, cats.find("10101010")->catalog.fields.size());
  // zmiana ID w HA przenosi wpis katalogu (pusty) na nowe ID
  p.rename_meter("10101010", "30303030");
  CHECK(cats.find("10101010") == nullptr);
  CHECK(cats.find("30303030") != nullptr);
}
