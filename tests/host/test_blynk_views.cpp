#include "blynk_views.h"
#include "check.h"
#include "ha_views.h"

#include <cmath>

using namespace esphome::wmbox;

namespace {
bool has(const std::string &s, const std::string &sub) { return s.find(sub) != std::string::npos; }
}  // namespace

TEST(blynk_json_exact_no_token) {
  BlynkConfig c{true, "abcdefghijklmnopqrstuvwxyz012345", "blynk.cloud", 60};
  BlynkStatus s;
  s.link.state = LinkState::CONNECTED;
  s.link.since_ms = 3000;
  s.sent_any = true;
  s.last_send_ms = 10000;
  s.sent = 7;
  s.diag = "x";
  std::string j = blynk_json(c, s, 1, 2, 15500);
  CHECK_EQ(j, "{\"enabled\":true,\"server\":\"blynk.cloud\",\"interval_s\":60,\"token_set\":true,\"status\":\"connected\","
              "\"error\":\"\",\"status_age_s\":12,\"last_send_age_s\":5,\"parts\":1,\"msgs_month\":43200,\"sent\":7,"
              "\"dropped\":2,\"diag\":\"x\",\"token_conflict\":false}");
  CHECK(!has(j, "abcdefghij"));
  BlynkStatus m;
  m.problem = BlynkProblem::MEMORY;
  BlynkConfig off;
  std::string k = blynk_json(off, m, 0, 0, 1000);
  CHECK(has(k, "\"token_set\":false"));
  CHECK(has(k, "\"status\":\"error\""));
  CHECK(has(k, "\"error\":\"za mało pamięci\""));
  CHECK(has(k, "\"last_send_age_s\":null"));
  CHECK(has(k, "\"msgs_month\":0"));
  BlynkStatus a;
  a.link.state = LinkState::FAILED;
  a.link.error = LinkError::AUTH;
  a.token_conflict = true;
  std::string l = blynk_json(c, a, 3, 0, 0);
  CHECK(has(l, "\"status\":\"error\",\"error\":\"nieprawidłowy token\""));
  CHECK(has(l, "\"msgs_month\":129600"));
  CHECK(has(l, "\"token_conflict\":true"));
}

TEST(integrations_json_with_blynk) {
  const std::string with = integrations_json(HaConfig{}, HaLinkStatus{}, 0, "{\"enabled\":false}");
  const std::string tail = ",\"blynk\":{\"enabled\":false}}";
  CHECK(with.size() > tail.size() && with.compare(with.size() - tail.size(), tail.size(), tail) == 0);
  CHECK(has(with, "{\"ha\":{"));
  const std::string without = integrations_json(HaConfig{}, HaLinkStatus{}, 0);
  CHECK(!has(without, "blynk"));
}

TEST(blynk_fields_json_shape) {
  std::vector<BlynkFieldView> v{
      {"total_energy_consumption_kwh", "Energia pobrana", FieldKind::NUMBER, "kWh", 15694.05, "", true, "Energia pobrana",
       false},
      {"history_today", "Energia pobrana dziś", FieldKind::NUMBER, "kWh", NAN, "", false, "", true},
      {"status", "Stan", FieldKind::TEXT, "", NAN, "OK", true, "Stan \"A\"", false}};
  CHECK_EQ(blynk_fields_json("10101010", "Prąd", v),
           "{\"id\":\"10101010\",\"name\":\"Prąd\",\"fields\":["
           "{\"field\":\"total_energy_consumption_kwh\",\"label\":\"Energia pobrana\",\"value\":15694.05,\"unit\":\"kWh\","
           "\"kind\":\"number\",\"stream\":\"Energia pobrana\",\"group\":\"meter\"},"
           "{\"field\":\"history_today\",\"label\":\"Energia pobrana dziś\",\"value\":null,\"unit\":\"kWh\",\"kind\":\"number\","
           "\"stream\":null,\"group\":\"history\"},"
           "{\"field\":\"status\",\"label\":\"Stan\",\"value\":\"OK\",\"unit\":\"\",\"kind\":\"text\","
           "\"stream\":\"Stan \\\"A\\\"\",\"group\":\"meter\"}]}");
}
