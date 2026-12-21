#include "check.h"
#include "ha_views.h"

#include <cmath>

using namespace esphome::wmbox;

TEST(integrations_json_exact_and_no_password) {
  HaConfig c;
  c.enabled = true;
  c.host = "homeassistant.local";
  c.user = "mqtt";
  c.password = "tajne";
  HaLinkStatus s;
  s.state = LinkState::FAILED;
  s.error = LinkError::AUTH;
  s.since_ms = 3000;
  s.dropped = 3;
  std::string j = integrations_json(c, s, 15500);
  CHECK_EQ(j, "{\"ha\":{\"enabled\":true,\"host\":\"homeassistant.local\",\"port\":1883,\"user\":\"mqtt\",\"password_set\":true,"
              "\"prefix\":\"homeassistant\",\"status\":\"error\",\"error\":\"złe hasło lub brak uprawnień\",\"status_age_s\":12,"
              "\"dropped\":3}}");
  CHECK(j.find("tajne") == std::string::npos);
}

TEST(integrations_json_off) {
  std::string j = integrations_json(HaConfig{}, HaLinkStatus{}, 5000);
  CHECK(j.find("\"enabled\":false") != std::string::npos);
  CHECK(j.find("\"password_set\":false") != std::string::npos);
  CHECK(j.find("\"status\":\"off\"") != std::string::npos);
  CHECK(j.find("\"error\":\"\"") != std::string::npos);
  CHECK(j.find("\"status_age_s\":5") != std::string::npos);
}

TEST(ha_fields_json_shape) {
  std::vector<FieldView> v{
      {"total_energy_consumption_kwh", "Energia pobrana", FieldKind::NUMBER, "kWh", 15694.05, "", true, true, "sensor.x", false},
      {"device_date_time", "device_date_time", FieldKind::TEXT, "", NAN, "2019-03-20 12:57:00", true, false, "", false},
      {"history_today", "Energia pobrana dziś", FieldKind::NUMBER, "kWh", NAN, "", false, false, "", true}};
  CHECK_EQ(ha_fields_json("10101010", "Prąd", v),
           "{\"id\":\"10101010\",\"name\":\"Prąd\",\"fields\":["
           "{\"field\":\"total_energy_consumption_kwh\",\"label\":\"Energia pobrana\",\"value\":15694.05,\"unit\":\"kWh\","
           "\"kind\":\"number\",\"selected\":true,\"entity_id\":\"sensor.x\",\"group\":\"meter\"},"
           "{\"field\":\"device_date_time\",\"label\":\"device_date_time\",\"value\":\"2019-03-20 12:57:00\",\"unit\":\"\","
           "\"kind\":\"text\",\"selected\":false,\"entity_id\":\"\",\"group\":\"meter\"},"
           "{\"field\":\"history_today\",\"label\":\"Energia pobrana dziś\",\"value\":null,\"unit\":\"kWh\",\"kind\":\"number\","
           "\"selected\":false,\"entity_id\":\"\",\"group\":\"history\"}]}");
  CHECK_EQ(ha_fields_json("20202020", "", {}), "{\"id\":\"20202020\",\"name\":\"\",\"fields\":[]}");
}
