#include <cmath>

#include "check.h"
#include "ntfy_alerts.h"

using namespace esphome::wmbox;

namespace {

constexpr uint32_t MIN = 60000, HOUR = 60 * MIN;
const char *const WATER = "11111111";
const char *const POWER = "22222222";

NtfyAlerts make(std::vector<NtfyRule> rules) {
  NtfyAlerts a;
  a.set_meters({{WATER, "Woda", "m3", "water"}, {POWER, "", "kwh", "electricity"}}, 0);
  CHECK_EQ(validate_ntfy_rules(rules, {WATER, POWER}), "");
  a.set_rules(rules);
  return a;
}

NtfyRule rule(RuleKind kind, const std::string &meter = "") {
  NtfyRule r;
  r.kind = kind;
  r.meter = meter;
  return r;
}

NtfyTelegram tg(const std::string &id, double main = NAN) {
  NtfyTelegram t;
  t.id = id;
  t.main = main;
  return t;
}

NtfyTelegram text_tg(const std::string &id, const std::string &key, const std::string &value) {
  NtfyTelegram t = tg(id, 1.0);
  t.fields.push_back(JsonScalar{key, FieldKind::TEXT, NAN, value});
  return t;
}

NtfyTelegram num_tg(const std::string &id, const std::string &key, double value) {
  NtfyTelegram t = tg(id, 1.0);
  t.fields.push_back(JsonScalar{key, FieldKind::NUMBER, value, ""});
  return t;
}

NtfyClock clock_at(int32_t day, uint16_t minute, int32_t month = 3) {
  NtfyClock c;
  c.valid = true;
  c.day = day;
  c.month = month;
  c.minute = minute;
  return c;
}

const NtfyClock NO_CLOCK{};

}  // namespace

TEST(ntfy_silent_all_meters_with_recovery) {
  NtfyRule r = rule(RuleKind::SILENT);
  r.hours = 2;
  r.priority = 4;
  r.recovery = true;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.tick(HOUR, out);
  CHECK(out.empty());
  a.tick(2 * HOUR, out);
  CHECK_EQ(out.size(), 2u);
  CHECK_EQ(out[0].title, "Brak telegramów");
  CHECK_EQ(out[0].body, "Woda: brak telegramów od 2 h.");
  CHECK_EQ(out[0].priority, 4);
  CHECK_EQ(out[0].tag, "zzz");
  CHECK_EQ(out[1].body, "22222222: brak telegramów od 2 h.");  // bez nazwy: ID
  out.clear();
  a.tick(3 * HOUR, out);
  CHECK(out.empty());  // raz na okres ciszy
  a.on_telegram(tg(WATER), NO_CLOCK, 3 * HOUR + 30 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Powrót do normy");
  CHECK_EQ(out[0].body, "Woda: licznik znowu nadaje (cisza trwała 3 h).");
  CHECK_EQ(out[0].tag, "white_check_mark");
  out.clear();
  a.tick(5 * HOUR, out);
  CHECK(out.empty());
  a.tick(5 * HOUR + 30 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Woda: brak telegramów od 2 h.");
}

TEST(ntfy_silent_one_meter_without_recovery) {
  NtfyRule r = rule(RuleKind::SILENT, POWER);
  r.hours = 1;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.on_telegram(tg(POWER), NO_CLOCK, 30 * MIN, out);
  a.tick(HOUR, out);
  CHECK(out.empty());  // 30 min od telegramu
  a.tick(90 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  out.clear();
  a.on_telegram(tg(POWER), NO_CLOCK, 2 * HOUR, out);
  CHECK(out.empty());  // bez powiadomienia o powrocie
}

TEST(ntfy_usage_last_hour) {
  NtfyRule r = rule(RuleKind::USAGE, WATER);
  r.period = UsagePeriod::HOUR;
  r.high = 0.1;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.on_telegram(tg(WATER, 10.0), NO_CLOCK, 0, out);
  a.on_telegram(tg(WATER, 10.02), NO_CLOCK, 10 * MIN, out);
  a.on_telegram(tg(WATER, 10.05), NO_CLOCK, 20 * MIN, out);
  CHECK(out.empty());
  a.on_telegram(tg(WATER, 10.12), NO_CLOCK, 40 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Duże zużycie");
  CHECK_EQ(out[0].body, "Woda: w ostatniej godzinie zużyto 0,12 m³ (próg 0,1 m³).");
  CHECK_EQ(out[0].tag, "chart_with_upwards_trend");
  out.clear();
  a.on_telegram(tg(WATER, 10.13), NO_CLOCK, 50 * MIN, out);
  CHECK(out.empty());  // nadal powyżej progu: bez powtórki
  a.on_telegram(tg(WATER, 10.13), NO_CLOCK, 100 * MIN, out);
  CHECK(out.empty());  // godzina od 40 min: 0,01 – poniżej progu
  a.on_telegram(tg(WATER, 10.25), NO_CLOCK, 110 * MIN, out);
  CHECK_EQ(out.size(), 1u);  // znowu ponad próg, ponad godzinę od poprzedniego
}

TEST(ntfy_usage_day_and_month_once_per_period) {
  NtfyRule d = rule(RuleKind::USAGE, WATER);
  d.period = UsagePeriod::DAY;
  d.high = 0.5;
  NtfyRule m = rule(RuleKind::USAGE, WATER);
  m.period = UsagePeriod::MONTH;
  m.high = 5;
  NtfyAlerts a = make({d, m});
  CHECK(a.wants_usage(WATER));
  CHECK(!a.wants_usage(POWER));
  std::vector<NtfyMessage> out;
  NtfyTelegram t = tg(WATER, 100);
  t.today = 0.4;
  t.month = 4;
  a.on_telegram(t, clock_at(100, 600), MIN, out);
  CHECK(out.empty());
  t.today = 0.6;
  a.on_telegram(t, NO_CLOCK, 2 * MIN, out);
  CHECK(out.empty());  // bez czasu nie wiadomo, który to dzień
  a.on_telegram(t, clock_at(100, 601), 2 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Woda: dziś zużyto już 0,6 m³ (próg 0,5 m³).");
  CHECK(a.take_memory_dirty());
  CHECK(!a.take_memory_dirty());
  out.clear();
  t.today = 0.7;
  t.month = 5.5;
  a.on_telegram(t, clock_at(100, 602), 3 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Woda: w tym miesiącu zużyto już 5,5 m³ (próg 5 m³).");
  out.clear();
  a.on_telegram(t, clock_at(100, 603), 4 * MIN, out);
  CHECK(out.empty());  // raz na dzień i raz na miesiąc
  a.on_telegram(t, clock_at(101, 10), 5 * MIN, out);
  CHECK_EQ(out.size(), 1u);  // nowy dzień, ten sam miesiąc
  CHECK_EQ(out[0].body, "Woda: dziś zużyto już 0,7 m³ (próg 0,5 m³).");

  // wysłane okresy przetrwają restart (blob nt_state)
  NtfyAlerts b = make({d, m});
  const auto blob = encode_ntfy_memory(a.memory());
  NtfyMemory mem;
  CHECK(decode_ntfy_memory(blob.data(), blob.size(), mem));
  b.set_memory(mem);
  out.clear();
  b.on_telegram(t, clock_at(101, 20), 6 * MIN, out);
  CHECK(out.empty());
}

TEST(ntfy_flow_leak_and_rest) {
  NtfyRule r = rule(RuleKind::FLOW, WATER);
  r.hours = 3;
  r.recovery = true;
  r.priority = 5;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  double v = 50;
  for (uint32_t t = 0; t < 180 * MIN; t += 20 * MIN) {
    a.on_telegram(tg(WATER, v), NO_CLOCK, t, out);
    v += 0.002;
  }
  CHECK(out.empty());
  a.on_telegram(tg(WATER, v), NO_CLOCK, 180 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Możliwy wyciek");
  CHECK_EQ(out[0].body, "Woda: zużycie bez godzinnej przerwy od 3 h.");
  CHECK_EQ(out[0].priority, 5);
  CHECK_EQ(out[0].tag, "droplet");
  out.clear();
  a.on_telegram(tg(WATER, v + 0.001), NO_CLOCK, 200 * MIN, out);
  CHECK(out.empty());  // raz, dopóki nie ma przerwy
  a.on_telegram(tg(WATER, v + 0.001), NO_CLOCK, 230 * MIN, out);
  CHECK(out.empty());  // 30 min bez zmian: jeszcze nie przerwa
  a.on_telegram(tg(WATER, v + 0.001), NO_CLOCK, 260 * MIN, out);
  CHECK_EQ(out.size(), 1u);  // 60 min bez zmian
  CHECK_EQ(out[0].body, "Woda: zużycie ustało na co najmniej godzinę.");
  out.clear();
  a.on_telegram(tg(WATER, v + 0.002), NO_CLOCK, 300 * MIN, out);
  a.on_telegram(tg(WATER, v + 0.003), NO_CLOCK, 400 * MIN, out);
  CHECK(out.empty());  // od przerwy (260 min) dopiero 2 h 20 min
  a.on_telegram(tg(WATER, v + 0.004), NO_CLOCK, 440 * MIN, out);
  CHECK_EQ(out.size(), 1u);
}

TEST(ntfy_flow_sparse_telegrams_and_reset) {
  NtfyRule r = rule(RuleKind::FLOW, WATER);
  r.hours = 2;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.on_telegram(tg(WATER, 5), NO_CLOCK, 0, out);
  a.on_telegram(tg(WATER, 5), NO_CLOCK, 90 * MIN, out);  // długa przerwa bez zmian = przerwa w zużyciu
  a.on_telegram(tg(WATER, 5.1), NO_CLOCK, 150 * MIN, out);
  a.on_telegram(tg(WATER, 5.2), NO_CLOCK, 200 * MIN, out);
  CHECK(out.empty());
  a.on_telegram(tg(WATER, 1), NO_CLOCK, 220 * MIN, out);  // spadek: wymiana licznika, liczenie od nowa
  a.on_telegram(tg(WATER, 1.1), NO_CLOCK, 300 * MIN, out);
  CHECK(out.empty());
  a.on_telegram(tg(WATER, 1.2), NO_CLOCK, 341 * MIN, out);
  CHECK_EQ(out.size(), 1u);
}

TEST(ntfy_alarm_from_meter_fields) {
  NtfyRule r = rule(RuleKind::ALARM);
  r.recovery = true;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.on_telegram(text_tg(WATER, "status", "OK"), NO_CLOCK, MIN, out);
  CHECK(out.empty());
  a.on_telegram(text_tg(WATER, "status", "LEAK"), NO_CLOCK, 2 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Alarm licznika");
  CHECK_EQ(out[0].body, "Woda: status = LEAK.");
  CHECK_EQ(out[0].tag, "rotating_light");
  out.clear();
  a.on_telegram(text_tg(WATER, "status", "LEAK"), NO_CLOCK, 3 * MIN, out);
  a.on_telegram(tg(WATER, 1.0), NO_CLOCK, 4 * MIN, out);  // telegram bez pól alarmu: bez zmian
  CHECK(out.empty());
  a.on_telegram(text_tg(WATER, "status", "LEAK BURST"), NO_CLOCK, 5 * MIN, out);
  CHECK_EQ(out.size(), 1u);  // inny alarm
  out.clear();
  a.on_telegram(text_tg(WATER, "status", "OK"), NO_CLOCK, 6 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Woda: status = OK, alarm ustąpił.");
  out.clear();
  // migotanie: ten sam alarm w ciągu godziny nie wraca, a jego koniec nie jest ogłaszany
  a.on_telegram(text_tg(WATER, "status", "LEAK BURST"), NO_CLOCK, 7 * MIN, out);
  a.on_telegram(text_tg(WATER, "status", "OK"), NO_CLOCK, 8 * MIN, out);
  CHECK(out.empty());
  a.on_telegram(text_tg(WATER, "status", "LEAK BURST"), NO_CLOCK, 70 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  out.clear();
  a.on_telegram(text_tg(POWER, "current_alarms", "no_alarm"), NO_CLOCK, MIN, out);
  CHECK(out.empty());
  a.on_telegram(text_tg(POWER, "current_alarms", "meter_blocked,underflow"), NO_CLOCK, 2 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "22222222: current_alarms = meter_blocked,underflow.");
}

TEST(ntfy_value_out_of_range) {
  NtfyRule low = rule(RuleKind::VALUE, WATER);
  low.field = "battery_v";
  low.label = "Bateria";
  low.low = 3.0;
  low.recovery = true;
  low.priority = 2;
  NtfyRule high = rule(RuleKind::VALUE, WATER);
  high.field = "flow_temperature_c";
  high.high = 60;
  NtfyAlerts a = make({low, high});
  std::vector<NtfyMessage> out;
  a.on_telegram(num_tg(WATER, "battery_v", 3.2), NO_CLOCK, MIN, out);
  CHECK(out.empty());
  a.on_telegram(num_tg(WATER, "battery_v", 2.9), NO_CLOCK, 2 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Wartość poza zakresem");
  CHECK_EQ(out[0].body, "Woda: Bateria = 2,9 V, poniżej 3 V.");
  CHECK_EQ(out[0].priority, 2);
  CHECK_EQ(out[0].tag, "warning");
  out.clear();
  a.on_telegram(num_tg(WATER, "battery_v", 2.8), NO_CLOCK, 3 * MIN, out);
  CHECK(out.empty());
  a.on_telegram(num_tg(WATER, "battery_v", 3.1), NO_CLOCK, 4 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Woda: Bateria = 3,1 V, znowu w zakresie.");
  out.clear();
  a.on_telegram(num_tg(WATER, "flow_temperature_c", 65), NO_CLOCK, 5 * MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Woda: flow_temperature_c = 65 °C, powyżej 60 °C.");
  out.clear();
  a.on_telegram(num_tg(WATER, "flow_temperature_c", 50), NO_CLOCK, 6 * MIN, out);
  CHECK(out.empty());  // bez recovery
}

TEST(ntfy_summary_daily) {
  NtfyRule r = rule(RuleKind::SUMMARY);
  r.hours = 7;
  NtfyAlerts a = make({r});
  CHECK(!a.summary_due(NO_CLOCK));
  CHECK(!a.summary_due(clock_at(100, 6 * 60 + 59)));
  CHECK(a.summary_due(clock_at(100, 7 * 60)));
  std::vector<NtfyMessage> out;
  a.summary(clock_at(100, 7 * 60), {{WATER, 0.32, 4.5}, {POWER, NAN, NAN}}, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Podsumowanie 1970-04-10");  // dzień 99 = wczoraj
  CHECK_EQ(out[0].body, "Woda: wczoraj 0,32 m³, w tym miesiącu 4,5 m³\n22222222: brak danych");
  CHECK_EQ(out[0].tag, "bar_chart");
  CHECK(!a.summary_due(clock_at(100, 7 * 60 + 1)));
  CHECK(!a.summary_due(clock_at(101, 8 * 60)));  // tylko w wybranej godzinie
  CHECK(a.summary_due(clock_at(101, 7 * 60 + 30)));

  NtfyRule one = rule(RuleKind::SUMMARY, POWER);
  one.hours = 7;
  NtfyAlerts b = make({one});
  out.clear();
  b.summary(clock_at(100, 7 * 60), {{WATER, 0.32, 4.5}, {POWER, 5.25, 80}}, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "22222222: wczoraj 5,25 kWh, w tym miesiącu 80 kWh");
}

TEST(ntfy_update_and_boot) {
  NtfyAlerts none = make({});
  std::vector<NtfyMessage> out;
  none.on_update("1.2.0", "1.1.0", out);
  none.on_boot(BootReason::POWER, out);
  CHECK(out.empty());

  NtfyAlerts a = make({rule(RuleKind::UPDATE), rule(RuleKind::BOOT)});
  a.on_update("1.2.0", "1.1.0", out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Nowy firmware");
  CHECK_EQ(out[0].body, "Dostępna jest wersja 1.2.0 (zainstalowana: 1.1.0).");
  CHECK(a.take_memory_dirty());
  out.clear();
  a.on_update("1.2.0", "1.1.0", out);
  a.on_update("", "1.1.0", out);
  CHECK(out.empty());
  a.on_update("1.3.0", "1.1.0", out);
  CHECK_EQ(out.size(), 1u);
  out.clear();
  a.on_boot(BootReason::POWER, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "Ponowne uruchomienie");
  CHECK_EQ(out[0].body, "Urządzenie uruchomiło się ponownie: włączenie zasilania.");
  CHECK_EQ(out[0].tag, "electric_plug");
  out.clear();
  a.on_boot(BootReason::CRASH, out);
  CHECK_EQ(out[0].body, "Urządzenie uruchomiło się ponownie: błąd programu lub watchdog.");
}

TEST(ntfy_disabled_rule_is_silent) {
  NtfyRule r = rule(RuleKind::SILENT);
  r.hours = 1;
  r.enabled = false;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.tick(5 * HOUR, out);
  CHECK(out.empty());
}

TEST(ntfy_set_rules_keeps_state_of_unchanged) {
  NtfyRule r = rule(RuleKind::SILENT);
  r.hours = 1;
  std::vector<NtfyRule> rs = {r};
  CHECK_EQ(validate_ntfy_rules(rs, {WATER, POWER}), "");
  NtfyAlerts a = make(rs);
  std::vector<NtfyMessage> out;
  a.tick(HOUR, out);
  CHECK_EQ(out.size(), 2u);
  out.clear();
  rs[0].priority = 5;  // priorytet nie zmienia warunku
  a.set_rules(rs);
  a.tick(2 * HOUR, out);
  CHECK(out.empty());
  rs[0].hours = 2;  // zmiana warunku: liczenie od nowa
  a.set_rules(rs);
  a.tick(3 * HOUR, out);
  CHECK_EQ(out.size(), 2u);
}

TEST(ntfy_texts_in_panel_language) {
  NtfyRule r = rule(RuleKind::SILENT, WATER);
  r.hours = 1;
  NtfyAlerts a = make({r});
  NtfyTexts en;
  CHECK_EQ(apply_ntfy_texts("en", ".", {{"t_silent", "No telegrams"}, {"silent", "{meter}: silent for {hours} h."}}, en),
           "");
  a.set_texts(en);
  std::vector<NtfyMessage> out;
  a.tick(HOUR, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].title, "No telegrams");
  CHECK_EQ(out[0].body, "Woda: silent for 1 h.");
  const NtfyMessage t = a.test_message();
  CHECK_EQ(t.title, "Test powiadomień");  // bez tłumaczenia: polski
  CHECK_EQ(t.body, "Powiadomienia z wmbox działają.");
  CHECK_EQ(t.rule, 0);
}

TEST(ntfy_rename_and_remove_meter) {
  NtfyRule r = rule(RuleKind::SILENT);
  r.hours = 1;
  r.recovery = true;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.tick(HOUR, out);
  CHECK_EQ(out.size(), 2u);
  out.clear();
  a.rename_meter(WATER, "33333333");
  a.set_meters({{"33333333", "Woda", "m3", "water"}, {POWER, "", "kwh", "electricity"}}, 2 * HOUR);
  a.on_telegram(tg("33333333"), NO_CLOCK, 2 * HOUR, out);
  CHECK_EQ(out.size(), 1u);  // stan ciszy przeszedł na nowe ID
  CHECK_EQ(out[0].body, "Woda: licznik znowu nadaje (cisza trwała 2 h).");
}

TEST(ntfy_reset_states_reannounces) {
  NtfyRule r = rule(RuleKind::SILENT, WATER);
  r.hours = 1;
  NtfyAlerts a = make({r});
  std::vector<NtfyMessage> out;
  a.tick(HOUR, out);
  CHECK_EQ(out.size(), 1u);
  out.clear();
  a.reset_states();
  a.tick(HOUR + MIN, out);
  CHECK_EQ(out.size(), 1u);  // cisza liczona dalej od ostatniego telegramu, ogłoszona od nowa
  CHECK_EQ(out[0].body, "Woda: brak telegramów od 1 h.");
}

TEST(ntfy_telegram_fills_meter_unit) {
  NtfyRule r = rule(RuleKind::USAGE, "33333333");
  r.period = UsagePeriod::DAY;
  r.high = 1;
  NtfyAlerts a;
  a.set_meters({{"33333333", "Gaz", "", ""}}, 0);  // po restarcie jednostka nieznana do pierwszego telegramu
  std::vector<NtfyRule> rs = {r};
  CHECK_EQ(validate_ntfy_rules(rs, {"33333333"}), "");
  a.set_rules(rs);
  NtfyTelegram t = tg("33333333", 10);
  t.unit = "m3";
  t.media = "gas";
  t.today = 1.5;
  std::vector<NtfyMessage> out;
  a.on_telegram(t, clock_at(100, 600), MIN, out);
  CHECK_EQ(out.size(), 1u);
  CHECK_EQ(out[0].body, "Gaz: dziś zużyto już 1,5 m³ (próg 1 m³).");
  out.clear();
  a.summary(clock_at(101, 0), {{"33333333", 2, 3}}, out);  // bez reguły podsumowania: nic
  CHECK(out.empty());
}
