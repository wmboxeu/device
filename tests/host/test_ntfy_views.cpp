#include <cmath>

#include "check.h"
#include "ha_views.h"
#include "ntfy_views.h"

using namespace esphome::wmbox;

TEST(ntfy_json_off) {
  NtfyConfig c;
  NtfyStatus s;
  NtfyTexts t;
  CHECK_EQ(ntfy_json(c, {}, t, s, 0, 1000),
           "{\"enabled\":false,\"server\":\"https://ntfy.sh\",\"topic\":\"\",\"user\":\"\",\"password_set\":false,"
           "\"quiet\":false,\"quiet_from\":1320,\"quiet_to\":420,\"lang\":\"pl\",\"status\":\"off\",\"error\":\"\","
           "\"last_sent_age_s\":null,\"sent\":0,\"queued\":0,\"dropped\":0,\"max_rules\":24,\"rules\":[]}");
}

TEST(ntfy_json_status_and_rules) {
  NtfyConfig c;
  c.enabled = true;
  c.topic = "dom";
  c.password = "tk";
  NtfyStatus s;
  NtfyTexts t;
  t.lang = "en";
  NtfyRule v;
  v.uid = 2;
  v.kind = RuleKind::VALUE;
  v.meter = "11111111";
  v.field = "battery_v";
  v.label = "Bateria";
  v.low = 3.05;
  v.priority = 4;
  v.recovery = true;
  NtfyRule u;
  u.uid = 5;
  u.kind = RuleKind::USAGE;
  u.enabled = false;
  u.meter = "11111111";
  u.period = UsagePeriod::MONTH;
  u.high = 12.5;
  std::string j = ntfy_json(c, {v, u}, t, s, 0, 5000);
  CHECK(j.find("\"password_set\":true") != std::string::npos);
  CHECK(j.find("\"lang\":\"en\"") != std::string::npos);
  CHECK(j.find("\"status\":\"connected\"") != std::string::npos);
  CHECK(j.find("\"rules\":[{\"uid\":2,\"kind\":\"value\",\"enabled\":true,\"meter\":\"11111111\",\"field\":"
               "\"battery_v\",\"label\":\"Bateria\",\"period\":\"day\",\"low\":3.05,\"high\":null,\"hours\":0,"
               "\"priority\":4,\"recovery\":true},{\"uid\":5,\"kind\":\"usage\",\"enabled\":false,") != std::string::npos);
  CHECK(j.find("\"period\":\"month\",\"low\":null,\"high\":12.5,") != std::string::npos);
  CHECK(j.find("tk") == std::string::npos);  // hasło i token nigdy w odpowiedzi

  j = ntfy_json(c, {}, t, s, 2, 5000);
  CHECK(j.find("\"status\":\"connecting\"") != std::string::npos);  // czeka w kolejce
  CHECK(j.find("\"queued\":2") != std::string::npos);
  s.error = "brak połączenia z serwerem";
  s.sent_any = true;
  s.last_sent_ms = 2000;
  s.sent = 7;
  j = ntfy_json(c, {}, t, s, 1, 65000);
  CHECK(j.find("\"status\":\"error\",\"error\":\"brak połączenia z serwerem\",\"last_sent_age_s\":63,\"sent\":7") !=
        std::string::npos);
}

TEST(ntfy_in_integrations_json) {
  HaConfig ha;
  HaLinkStatus st;
  const std::string j = integrations_json(ha, st, 0, "", "{\"enabled\":false}");
  CHECK(j.find(",\"ntfy\":{\"enabled\":false}}") != std::string::npos);
  CHECK(j.find("\"blynk\"") == std::string::npos);
}
