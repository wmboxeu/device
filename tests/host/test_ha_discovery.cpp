#include "check.h"
#include "ha_discovery.h"
#include "ha_samples.h"

#include <cstdio>

using namespace esphome::wmbox;

static const HaIdentity ID{"wmbox-a1b2c3", "24:58:7c:a1:b2:c3", "2.2.0-dev"};

static bool has(const std::string &s, const std::string &sub) { return s.find(sub) != std::string::npos; }

TEST(device_id_from_mac) {
  const uint8_t mac[6] = {0x24, 0x58, 0x7C, 0xA1, 0xB2, 0xC3};
  CHECK_EQ(ha_device_id(mac), "wmbox-a1b2c3");
  CHECK_EQ(ha_mac_text(mac), "24:58:7c:a1:b2:c3");
  const uint8_t z[6] = {0, 0, 0, 0x00, 0x0A, 0xFF};
  CHECK_EQ(ha_device_id(z), "wmbox-000aff");
}

TEST(topics) {
  CHECK_EQ(status_topic("wmbox-a1b2c3"), "wmbox/wmbox-a1b2c3/status");
  CHECK_EQ(frames_topic("wmbox-a1b2c3"), "wmbox/wmbox-a1b2c3/frames");
  CHECK_EQ(value_topic("wmbox-a1b2c3", "56914504", "total_m3"), "wmbox/wmbox-a1b2c3/56914504/total_m3");
  CHECK_EQ(meter_object_id("wmbox-a1b2c3", "56914504"), "wmbox-a1b2c3_56914504");
  CHECK_EQ(config_topic("homeassistant", "wmbox-a1b2c3_56914504"), "homeassistant/device/wmbox-a1b2c3_56914504/config");
  CHECK_EQ(ha_status_topic("ha/test"), "ha/test/status");
}

TEST(meter_config_json_exact) {
  HaMeterInfo m{"56914504", "Prąd", "Apator, Poland", "amiplus", "electricity", "total_energy_consumption_kwh"};
  std::vector<DiscoveryField> f{
      {"total_energy_consumption_kwh", "Energia pobrana", "sensor.c6l_wm_box_prad_energia_calkowita",
       field_meta("total_energy_consumption_kwh", FieldKind::NUMBER, "electricity"), false},
      {"voltage_at_phase_1_v", "", "", {}, true}};
  CHECK_EQ(meter_config_json(ID, m, f),
           "{\"dev\":{\"ids\":[\"wmbox-a1b2c3_56914504\"],\"name\":\"Prąd\",\"mf\":\"Apator, Poland\",\"mdl\":\"amiplus\","
           "\"via_device\":\"wmbox-a1b2c3\"},\"o\":{\"name\":\"wmbox\",\"sw\":\"2.2.0-dev\"},\"avty_t\":\"wmbox/wmbox-a1b2c3/status\","
           "\"cmps\":{\"total_energy_consumption_kwh\":{\"p\":\"sensor\",\"name\":\"Energia pobrana\","
           "\"uniq_id\":\"wmbox-a1b2c3_56914504_total_energy_consumption_kwh\","
           "\"stat_t\":\"wmbox/wmbox-a1b2c3/56914504/total_energy_consumption_kwh\",\"unit_of_meas\":\"kWh\",\"dev_cla\":\"energy\","
           "\"stat_cla\":\"total_increasing\",\"def_ent_id\":\"sensor.c6l_wm_box_prad_energia_calkowita\"},"
           "\"voltage_at_phase_1_v\":{\"p\":\"sensor\"}}}");
}

TEST(meter_config_omits_empty_keys_and_escapes) {
  HaMeterInfo m{"56914504", "", "", "", "electricity", "total_energy_consumption_kwh"};
  std::vector<DiscoveryField> f{
      {"rssi_dbm", field_label("rssi_dbm"), "", field_meta("rssi_dbm", FieldKind::NUMBER, "electricity"), false},
      {"device_date_time", field_label("device_date_time"), "",
       field_meta("device_date_time", FieldKind::TEXT, "electricity"), false}};
  std::string j = meter_config_json(ID, m, f);
  CHECK(has(j, "\"dev\":{\"ids\":[\"wmbox-a1b2c3_56914504\"],\"name\":\"56914504\",\"via_device\":\"wmbox-a1b2c3\"}"));
  CHECK(!has(j, "\"mf\""));
  CHECK(!has(j, "\"mdl\""));
  CHECK(has(j, "\"ent_cat\":\"diagnostic\"}"));
  CHECK(has(j, "\"device_date_time\":{\"p\":\"sensor\",\"name\":\"Data i czas licznika\","
               "\"uniq_id\":\"wmbox-a1b2c3_56914504_device_date_time\","
               "\"stat_t\":\"wmbox/wmbox-a1b2c3/56914504/device_date_time\"}"));
  CHECK(!has(j, "def_ent_id"));
  m.name = "Kuchnia \"góra\"";
  j = meter_config_json(ID, m, f);
  CHECK(has(j, "\"name\":\"Kuchnia \\\"góra\\\"\""));
}

TEST(hub_config_json_exact) {
  CHECK_EQ(hub_config_json(ID),
           "{\"dev\":{\"ids\":[\"wmbox-a1b2c3\"],\"name\":\"wmbox\",\"mdl\":\"wmbox\",\"sw\":\"2.2.0-dev\","
           "\"cns\":[[\"mac\",\"24:58:7c:a1:b2:c3\"]]},\"o\":{\"name\":\"wmbox\",\"sw\":\"2.2.0-dev\"},"
           "\"avty_t\":\"wmbox/wmbox-a1b2c3/status\",\"cmps\":{\"frames\":{\"p\":\"sensor\",\"name\":\"Odebrane ramki wM-Bus\","
           "\"uniq_id\":\"wmbox-a1b2c3_frames\",\"stat_t\":\"wmbox/wmbox-a1b2c3/frames\",\"stat_cla\":\"total_increasing\","
           "\"ent_cat\":\"diagnostic\"}}}");
}

static void add_history(std::vector<DiscoveryField> &f, const std::string &main, const std::string &entity) {
  for (const auto &h : history_fields(true, true)) {
    FieldMeta base = field_meta(tracked_fields(main)[h.slot], FieldKind::NUMBER, "electricity");
    f.push_back({h.name, history_label(main, h.slot, h.period), entity, history_meta(base, h.period), false});
  }
}

TEST(config_size_bounds) {
  const std::string main = "total_energy_consumption_kwh";
  HaMeterInfo m{"56914504", std::string(32, 'N'), "Apator, Poland", "amiplus", "electricity", main};
  MeterCatalog c;
  catalog_merge(c, parse(AMI_TARIFF_JSON), {});
  std::vector<DiscoveryField> f;
  for (const auto &cf : c.fields)
    f.push_back({cf.name, field_label(cf.name), "", field_meta(cf.name, cf.kind, "electricity"), false});
  add_history(f, main, "");
  const size_t typical = meter_config_json(ID, m, f).size();
  CHECK(typical < MAX_CONFIG_BYTES);
  const std::string entity = "sensor." + std::string(57, 'e');
  std::vector<DiscoveryField> big;
  for (int i = 0; i < 48; i++) {
    char name[48];
    std::snprintf(name, sizeof(name), "f%02d_%s_kwh", i, std::string(32, 'x').c_str());  // 40 znaków
    big.push_back({name, name, entity, field_meta(name, FieldKind::NUMBER, "electricity"), false});
  }
  big.push_back({NET_POWER_FIELD, field_label(NET_POWER_FIELD), entity,
                 field_meta(NET_POWER_FIELD, FieldKind::NUMBER, "electricity"), false});
  add_history(big, main, entity);
  const size_t worst = meter_config_json(ID, m, big).size();
  CHECK_EQ(big[0].field.size(), 40u);
  CHECK(worst > MAX_CONFIG_BYTES);
  std::printf("config_size_bounds: typowa %zu B (25 pól), najgorsza %zu B (61 pól z ID encji)\n", typical, worst);
}
