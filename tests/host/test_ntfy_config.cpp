#include <cmath>

#include "check.h"
#include "ntfy_config.h"

using namespace esphome::wmbox;

TEST(ntfy_server_normalize) {
  std::string out;
  CHECK(normalize_ntfy_server(" https://ntfy.sh/ ", out));
  CHECK_EQ(out, "https://ntfy.sh");
  CHECK(normalize_ntfy_server("HTTPS://Ntfy.Example.COM:8443/Ntfy/", out));
  CHECK_EQ(out, "https://ntfy.example.com:8443/Ntfy");
  CHECK(normalize_ntfy_server("http://192.168.1.10:8080", out));
  CHECK_EQ(out, "http://192.168.1.10:8080");
  CHECK(normalize_ntfy_server("", out));
  CHECK_EQ(out, "https://ntfy.sh");  // puste = domyślny serwer
  CHECK(!normalize_ntfy_server("ntfy.sh", out));  // bez schematu
  CHECK(!normalize_ntfy_server("ftp://ntfy.sh", out));
  CHECK(!normalize_ntfy_server("https://", out));
  CHECK(!normalize_ntfy_server("https://user:pw@ntfy.sh", out));
  CHECK(!normalize_ntfy_server("https://ntfy.sh/?x=1", out));
  CHECK(!normalize_ntfy_server("https://ntfy..sh", out));
  CHECK(!normalize_ntfy_server("https://ntfy.sh:0", out));
  CHECK(!normalize_ntfy_server("https://ntfy.sh:70000", out));
  CHECK(!normalize_ntfy_server("https://ntfy.sh:", out));
  CHECK(!normalize_ntfy_server("https://ntfy sh", out));
  CHECK(!normalize_ntfy_server("https://" + std::string(90, 'a') + ".sh", out));  // > 96 znaków
}

TEST(ntfy_topic_rules) {
  CHECK(valid_ntfy_topic("wmbox_dom-1"));
  CHECK(valid_ntfy_topic(std::string(64, 'a')));
  CHECK(!valid_ntfy_topic(""));
  CHECK(!valid_ntfy_topic(std::string(65, 'a')));
  CHECK(!valid_ntfy_topic("dom/woda"));
  CHECK(!valid_ntfy_topic("dom woda"));
  CHECK(!valid_ntfy_topic("łazienka"));
}

TEST(ntfy_apply_input) {
  NtfyConfig old, out;
  NtfyConfigInput in;
  in.enabled = true;
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Podaj temat ntfy.");
  in.topic = "dom woda";
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Temat ntfy: litery, cyfry, - i _, najwyżej 64 znaki.");
  in.topic = " wmbox-dom ";
  in.server = "ntfy.sh";
  CHECK_EQ(apply_ntfy_config_input(old, in, out),
           "Adres serwera ntfy: http:// albo https://, nazwa serwera, opcjonalnie port i ścieżka.");
  in.server = "";
  in.has_password = true;
  in.password = "tk_abc";
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "");
  CHECK(out.enabled);
  CHECK_EQ(out.topic, "wmbox-dom");
  CHECK_EQ(out.server, "https://ntfy.sh");
  CHECK_EQ(out.password, "tk_abc");
  CHECK(!out.quiet);

  NtfyConfigInput keep;  // brak hasła w danych: zostaje stare
  keep.enabled = true;
  keep.topic = "wmbox-dom";
  NtfyConfig next;
  CHECK_EQ(apply_ntfy_config_input(out, keep, next), "");
  CHECK_EQ(next.password, "tk_abc");
  keep.has_password = true;  // "" = usuń
  CHECK_EQ(apply_ntfy_config_input(out, keep, next), "");
  CHECK_EQ(next.password, "");

  NtfyConfigInput off;  // wyłączone: temat niepotrzebny
  CHECK_EQ(apply_ntfy_config_input(old, off, next), "");
  CHECK(!next.enabled);

  in.user = std::string(65, 'u');
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Użytkownik może mieć najwyżej 64 znaki.");
  in.user = "jan";
  in.password = std::string(65, 'p');
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Hasło może mieć najwyżej 64 znaki.");
  in.password = "x";
  in.quiet = true;
  in.quiet_from = 1440;
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Godziny ciszy nocnej: od 00:00 do 23:59.");
  in.quiet_from = 600;
  in.quiet_to = 600;
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Początek i koniec ciszy nocnej muszą się różnić.");
  in.quiet_from = 22 * 60;
  in.quiet_to = 7 * 60;
  NtfyConfig before = out;
  in.topic = "";
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Podaj temat ntfy.");
  CHECK_EQ(out.topic, before.topic);  // out tylko przy sukcesie
  in.topic = "t";
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "");
  CHECK(out.quiet);
  CHECK_EQ(out.quiet_from, 22 * 60);
  CHECK_EQ(out.quiet_to, 7 * 60);
  CHECK_EQ(out.user, "jan");
}

TEST(ntfy_config_blob_roundtrip) {
  NtfyConfig c;
  c.enabled = true;
  c.server = "http://10.0.0.2:81/ntfy";
  c.topic = "dom";
  c.user = "jan";
  c.password = "sekret";
  c.quiet = true;
  c.quiet_from = 1380;
  c.quiet_to = 360;
  const auto blob = encode_ntfy_config(c);
  NtfyConfig d;
  CHECK(decode_ntfy_config(blob.data(), blob.size(), d));
  CHECK(d.enabled);
  CHECK_EQ(d.server, c.server);
  CHECK_EQ(d.topic, "dom");
  CHECK_EQ(d.user, "jan");
  CHECK_EQ(d.password, "sekret");
  CHECK(d.quiet);
  CHECK_EQ(d.quiet_from, 1380);
  CHECK_EQ(d.quiet_to, 360);
  auto bad = blob;
  bad[0] = 99;  // nieznana wersja
  CHECK(!decode_ntfy_config(bad.data(), bad.size(), d));
  CHECK(!decode_ntfy_config(blob.data(), blob.size() - 1, d));
  CHECK(!decode_ntfy_config(nullptr, 0, d));
}

TEST(ntfy_in_quiet_hours) {
  NtfyConfig c;
  c.quiet = true;
  c.quiet_from = 22 * 60;
  c.quiet_to = 7 * 60;
  CHECK(in_quiet_hours(c, 23 * 60));
  CHECK(in_quiet_hours(c, 22 * 60));
  CHECK(in_quiet_hours(c, 3 * 60));
  CHECK(!in_quiet_hours(c, 7 * 60));
  CHECK(!in_quiet_hours(c, 12 * 60));
  c.quiet_from = 13 * 60;  // w ciągu dnia, bez przejścia przez północ
  c.quiet_to = 15 * 60;
  CHECK(in_quiet_hours(c, 14 * 60));
  CHECK(!in_quiet_hours(c, 16 * 60));
  c.quiet = false;
  CHECK(!in_quiet_hours(c, 14 * 60));
}

namespace {
NtfyRule rule(RuleKind kind, const std::string &meter = "") {
  NtfyRule r;
  r.kind = kind;
  r.meter = meter;
  return r;
}
}  // namespace

TEST(ntfy_rule_kind_names) {
  RuleKind k;
  CHECK(parse_rule_kind("flow", k));
  CHECK(k == RuleKind::FLOW);
  CHECK(!parse_rule_kind("nope", k));
  CHECK_EQ(std::string(rule_kind_name(RuleKind::SILENT)), "silent");
  CHECK_EQ(std::string(rule_kind_name(RuleKind::BOOT)), "boot");
  UsagePeriod p;
  CHECK(parse_usage_period("month", p));
  CHECK(p == UsagePeriod::MONTH);
  CHECK(!parse_usage_period("year", p));
  CHECK_EQ(std::string(usage_period_name(UsagePeriod::HOUR)), "hour");
}

TEST(ntfy_validate_rules_per_kind) {
  const std::vector<std::string> meters = {"12345678", "abcdef01"};
  std::vector<NtfyRule> rs = {rule(RuleKind::SILENT)};
  rs[0].hours = 0;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Czas bez telegramów: od 1 do 168 godzin.");
  rs[0].hours = 6;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");  // "" = wszystkie liczniki
  rs[0].meter = "1234 5678";
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");
  CHECK_EQ(rs[0].meter, "12345678");  // znormalizowane ID
  rs[0].meter = "99999999";
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Nie ma takiego licznika.");

  rs = {rule(RuleKind::USAGE)};
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Wybierz licznik.");
  rs[0].meter = "12345678";
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Podaj próg zużycia większy od zera.");
  rs[0].high = 0.5;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");

  rs = {rule(RuleKind::FLOW, "12345678")};
  rs[0].hours = 1;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Czas ciągłego zużycia: od 2 do 72 godzin.");
  rs[0].hours = 24;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");

  rs = {rule(RuleKind::VALUE, "12345678")};
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Wybierz pole.");
  rs[0].field = "battery_v";
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Podaj dolną albo górną granicę.");
  rs[0].low = 3.1;
  rs[0].high = 3.0;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Dolna granica musi być mniejsza od górnej.");
  rs[0].high = NAN;
  rs[0].label = "  Bateria  ";
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");
  CHECK_EQ(rs[0].label, "Bateria");

  rs = {rule(RuleKind::SUMMARY)};
  rs[0].hours = 24;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Godzina podsumowania: od 0 do 23.");
  rs[0].hours = 7;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");

  rs = {rule(RuleKind::UPDATE, "12345678")};
  CHECK_EQ(validate_ntfy_rules(rs, meters), "");
  CHECK_EQ(rs[0].meter, "");  // reguła urządzenia: bez licznika
  rs.push_back(rule(RuleKind::UPDATE));
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Reguły nowego firmware i ponownego uruchomienia mogą wystąpić tylko raz.");

  rs = {rule(RuleKind::ALARM)};
  rs[0].priority = 6;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Priorytet musi być od 1 do 5.");
  rs[0].priority = 0;
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Priorytet musi być od 1 do 5.");

  rs.assign(NTFY_MAX_RULES + 1, rule(RuleKind::ALARM));
  CHECK_EQ(validate_ntfy_rules(rs, meters), "Za dużo reguł (najwyżej 24).");
}

TEST(ntfy_validate_rules_assigns_uids) {
  std::vector<NtfyRule> rs = {rule(RuleKind::ALARM), rule(RuleKind::ALARM), rule(RuleKind::ALARM)};
  rs[0].uid = 7;
  rs[1].uid = 7;  // powtórzony: dostaje nowy
  CHECK_EQ(validate_ntfy_rules(rs, {}), "");
  CHECK_EQ(rs[0].uid, 7);
  CHECK(rs[1].uid != 0 && rs[1].uid != 7);
  CHECK(rs[2].uid != 0 && rs[2].uid != 7 && rs[2].uid != rs[1].uid);
}

TEST(ntfy_rules_blob_roundtrip) {
  std::vector<NtfyRule> rs = {rule(RuleKind::VALUE, "12345678"), rule(RuleKind::USAGE, "abcdef01")};
  rs[0].uid = 3;
  rs[0].enabled = false;
  rs[0].field = "battery_v";
  rs[0].label = "Bateria";
  rs[0].low = 3.05;
  rs[0].priority = 4;
  rs[0].recovery = true;
  rs[1].uid = 9;
  rs[1].period = UsagePeriod::HOUR;
  rs[1].high = 0.25;
  rs[1].hours = 12;
  const auto blob = encode_ntfy_rules(rs);
  std::vector<NtfyRule> d;
  CHECK(decode_ntfy_rules(blob.data(), blob.size(), d));
  CHECK_EQ(d.size(), 2u);
  CHECK_EQ(d[0].uid, 3);
  CHECK(d[0].kind == RuleKind::VALUE);
  CHECK(!d[0].enabled);
  CHECK_EQ(d[0].meter, "12345678");
  CHECK_EQ(d[0].field, "battery_v");
  CHECK_EQ(d[0].label, "Bateria");
  CHECK_NEAR(d[0].low, 3.05, 1e-12);
  CHECK(std::isnan(d[0].high));
  CHECK_EQ(d[0].priority, 4);
  CHECK(d[0].recovery);
  CHECK(d[1].period == UsagePeriod::HOUR);
  CHECK_NEAR(d[1].high, 0.25, 1e-12);
  CHECK_EQ(d[1].hours, 12);
  CHECK(!decode_ntfy_rules(blob.data(), blob.size() - 1, d));
  auto bad = blob;
  bad[0] = 42;
  CHECK(!decode_ntfy_rules(bad.data(), bad.size(), d));
}

TEST(ntfy_rule_meter_rename_remove) {
  std::vector<NtfyRule> rs = {rule(RuleKind::USAGE, "12345678"), rule(RuleKind::SILENT), rule(RuleKind::FLOW, "abcdef01")};
  CHECK(ntfy_rules_rename_meter(rs, "12345678", "87654321"));
  CHECK_EQ(rs[0].meter, "87654321");
  CHECK(!ntfy_rules_rename_meter(rs, "00000000", "11111111"));
  CHECK(ntfy_rules_remove_meter(rs, "abcdef01"));
  CHECK_EQ(rs.size(), 2u);  // reguły tego licznika znikają, reguły „wszystkie liczniki” zostają
  CHECK(!ntfy_rules_remove_meter(rs, "abcdef01"));
}

TEST(ntfy_server_change_needs_password_again) {
  NtfyConfig old;
  old.enabled = true;
  old.topic = "dom";
  old.password = "tk_tajny";
  NtfyConfig out;
  NtfyConfigInput in;
  in.enabled = true;
  in.topic = "dom";
  in.server = "https://ntfy.sh/";  // ten sam serwer po normalizacji: hasło zostaje
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "");
  CHECK_EQ(out.password, "tk_tajny");
  in.server = "https://obcy.example.com";  // zapisany token nie może trafić na inny serwer
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Po zmianie serwera wpisz ponownie hasło lub token.");
  in.server = "http://ntfy.sh";  // https → http to też inny serwer (token jawnym tekstem)
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "Po zmianie serwera wpisz ponownie hasło lub token.");
  in.has_password = true;
  in.password = "tk_nowy";
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "");
  CHECK_EQ(out.password, "tk_nowy");
  in.password = "";  // albo usunięcie hasła
  CHECK_EQ(apply_ntfy_config_input(old, in, out), "");
  CHECK_EQ(out.password, "");
  NtfyConfig none = old;
  none.password = "";
  NtfyConfigInput plain;
  plain.server = "https://obcy.example.com";  // bez zapisanego hasła zmiana serwera bez przeszkód
  CHECK_EQ(apply_ntfy_config_input(none, plain, out), "");
}
