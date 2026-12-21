#include "blynk_publisher.h"
#include "check.h"
#include "ha_samples.h"
#include "map_store.h"

#include <cmath>
#include <cstdio>

using namespace esphome::wmbox;

namespace {

struct Rec : MqttSink {
  std::vector<MqttMessage> msgs;
  void publish(const MqttMessage &m) override { this->msgs.push_back(m); }
  int count(const std::string &topic) const {
    int n = 0;
    for (const auto &m : this->msgs)
      n += m.topic == topic ? 1 : 0;
    return n;
  }
};

HaMeterInfo ami() { return {"10101010", "Prąd", "Apator, Poland", "amiplus", "electricity", "total_energy_consumption_kwh"}; }
HaMeterInfo water_info() { return {"20202020", "Woda", "Apator, Poland", "apator162", "water", "total_m3"}; }

BlynkConfig cfg_on() { return BlynkConfig{true, std::string(32, 'a'), "blynk.cloud", 60}; }

void feed(MeterCatalogs &cats) {
  std::vector<JsonScalar> sc;
  cats.merge(ami(), AMI_JSON, {15694.05, NAN, NAN}, {true, false, false}, sc);
}

struct Fixture {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  BlynkPublisher p{r, st, cats};
  Fixture() {
    p.set_identity("1.0.0", "Dec 18 2026, 10:00:00");
    p.set_config(cfg_on());
    p.restore();
    p.set_meters({ami()});
  }
};

// START i połączenie w chwili t
void up(BlynkPublisher &p, uint32_t t) {
  CHECK(p.tick(t, true, 200000, 60000) == BlynkAction::START);
  p.on_connected(t);
}

}  // namespace

TEST(start_needs_wifi_token_memory) {
  Rec r;
  MapStore st;
  MeterCatalogs cats;
  BlynkPublisher p(r, st, cats);
  p.set_config(BlynkConfig{});
  CHECK(p.tick(0, true, 200000, 60000) == BlynkAction::NONE);
  BlynkConfig no_token = cfg_on();
  no_token.token = "";
  p.set_config(no_token);
  CHECK(p.tick(0, true, 200000, 60000) == BlynkAction::NONE);
  p.set_config(cfg_on());
  CHECK(p.tick(0, false, 200000, 60000) == BlynkAction::NONE);
  CHECK(p.tick(0, true, 200000, 60000) == BlynkAction::START);
  CHECK(p.status().link.state == LinkState::CONNECTING);
  CHECK(p.tick(10, true, 200000, 60000) == BlynkAction::NONE);
  CHECK_EQ(p.host(), "blynk.cloud");
  CHECK_EQ(p.port(), 8883);
}

TEST(memory_guard_blocks_start) {  // Review Focus 3
  Fixture f;
  CHECK(f.p.tick(0, true, 90111, 60000) == BlynkAction::NONE);
  CHECK(f.p.status().problem == BlynkProblem::MEMORY);
  CHECK_EQ(std::string(blynk_error_text(f.p.status())), "za mało pamięci");
  CHECK(f.p.status().link.state == LinkState::FAILED);
  CHECK(f.p.tick(0, true, 200000, 18431) == BlynkAction::NONE);
  CHECK(f.p.tick(59999, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.tick(60000, true, 200000, 60000) == BlynkAction::START);
  CHECK(f.p.status().problem == BlynkProblem::NONE);
  Fixture g;  // za mały największy blok
  CHECK(g.p.tick(0, true, 200000, 18431) == BlynkAction::NONE);
  CHECK(g.p.status().problem == BlynkProblem::MEMORY);
  CHECK(g.p.tick(60000, true, 90112, 18432) == BlynkAction::START);
}

TEST(connect_sends_info_then_batch) {
  Fixture f;
  feed(f.cats);
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "Energia pobrana"}}, 0), "");
  CHECK(f.r.msgs.empty());  // bez połączenia nic
  up(f.p, 0);
  CHECK_EQ(f.r.msgs.size(), 2u);
  if (f.r.msgs.size() < 2)
    return;
  CHECK_EQ(f.r.msgs[0].topic, "info/mcu");
  CHECK_EQ(f.r.msgs[0].payload,
           "{\"ver\":\"1.0.0\",\"build\":\"Dec 18 2026, 10:00:00\",\"type\":\"wmbox\",\"rxbuff\":1536}");
  CHECK_EQ(f.r.msgs[1].topic, "batch_ds");
  CHECK_EQ(f.r.msgs[1].payload, "{\"Energia pobrana\":15694.05}");
  CHECK(!f.r.msgs[1].retain);
  CHECK(!f.r.msgs[1].must_deliver);
  CHECK_EQ(f.p.status().sent, 1u);
  CHECK(f.p.status().sent_any);
  CHECK(f.p.status().link.state == LinkState::CONNECTED);
}

TEST(periodic_send_uses_interval) {
  Fixture f;
  feed(f.cats);
  f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "Energia pobrana"}}, 0);
  up(f.p, 0);
  f.r.msgs.clear();
  f.p.tick(59999, true, 200000, 60000);
  CHECK(f.r.msgs.empty());
  f.p.tick(60000, true, 200000, 60000);
  CHECK_EQ(f.r.count("batch_ds"), 1);
  BlynkConfig c = cfg_on();
  c.interval_s = 120;
  f.p.set_config(c);
  f.r.msgs.clear();
  CHECK(f.p.tick(179999, true, 200000, 60000) == BlynkAction::NONE);  // sam odstęp: bez restartu
  CHECK(f.r.msgs.empty());
  f.p.tick(180000, true, 200000, 60000);
  CHECK_EQ(f.r.count("batch_ds"), 1);
  CHECK_EQ(f.p.status().last_send_ms, 180000u);
  CHECK_EQ(f.p.status().sent, 3u);
}

TEST(rejected_reading_keeps_last_accepted) {
  Fixture f;
  feed(f.cats);
  std::string json = AMI_JSON;
  json.replace(json.find("15694.05"), 8, "15000");
  std::vector<JsonScalar> sc;
  f.cats.merge(ami(), json, {15000, NAN, NAN}, {false, false, false}, sc);
  f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "Energia pobrana"}}, 0);
  up(f.p, 0);
  const std::string payload = f.r.msgs.empty() ? "" : f.r.msgs.back().payload;
  CHECK(payload.find("15694.05") != std::string::npos);
  CHECK(payload.find("15000") == std::string::npos);
}

TEST(auth_failure_waits_five_minutes) {  // Review Focus 1
  Fixture f;
  up(f.p, 0);
  f.p.on_failed(LinkError::AUTH, 1000);
  f.p.on_disconnected(1000);  // esp-mqtt zgłasza też rozłączenie: nie skraca przerwy
  CHECK(f.p.tick(1000, true, 200000, 60000) == BlynkAction::STOP);
  CHECK_EQ(std::string(blynk_error_text(f.p.status())), "nieprawidłowy token");
  CHECK(f.p.status().link.state == LinkState::FAILED);
  CHECK(f.p.tick(31000, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.tick(300999, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.tick(301000, true, 200000, 60000) == BlynkAction::START);
  CHECK_EQ(std::string(blynk_error_text(f.p.status())), "");
}

TEST(saved_settings_retry_now) {  // „kolejna próba za 5 minut albo po zapisie ustawień”
  Fixture f;
  up(f.p, 0);
  f.p.on_failed(LinkError::AUTH, 1000);
  CHECK(f.p.tick(1000, true, 200000, 60000) == BlynkAction::STOP);
  BlynkConfig c = cfg_on();
  c.token = std::string(32, 'b');
  f.p.set_config(c);
  CHECK(f.p.tick(2000, true, 200000, 60000) == BlynkAction::START);
}

TEST(disconnect_retries_after_30s) {  // Review Focus 2
  Fixture f;
  up(f.p, 0);
  f.p.on_disconnected(5000);
  CHECK(f.p.tick(5000, true, 200000, 60000) == BlynkAction::STOP);
  CHECK(f.p.status().link.state == LinkState::CONNECTING);
  CHECK(f.p.tick(34999, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.tick(35000, true, 200000, 60000) == BlynkAction::START);
}

TEST(disable_stops_and_turns_off) {
  Fixture f;
  up(f.p, 0);
  BlynkConfig c = cfg_on();
  c.enabled = false;
  f.p.set_config(c);
  CHECK(f.p.tick(100, true, 200000, 60000) == BlynkAction::STOP);
  CHECK(f.p.tick(200, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.status().link.state == LinkState::OFF);
}

TEST(redirect_valid_restarts_to_new_host) {
  Fixture f;
  up(f.p, 0);
  f.p.on_message("downlink/redirect", "mqtts://fra1.blynk.cloud:8883", 100);
  CHECK(f.p.tick(100, true, 200000, 60000) == BlynkAction::STOP);
  CHECK(f.p.tick(100, true, 200000, 60000) == BlynkAction::START);
  CHECK_EQ(f.p.host(), "fra1.blynk.cloud");
  CHECK_EQ(f.p.port(), 8883);
  f.p.on_connected(200);
  f.p.on_message("downlink/redirect", "mqtts://fra1.blynk.cloud:8883", 300);  // ten sam host: bez pętli
  CHECK(f.p.tick(300, true, 200000, 60000) == BlynkAction::NONE);
  f.p.set_config(cfg_on());  // ten sam serwer
  CHECK_EQ(f.p.host(), "fra1.blynk.cloud");
  BlynkConfig c = cfg_on();
  c.server = "lon1.blynk.cloud";
  f.p.set_config(c);
  CHECK_EQ(f.p.host(), "lon1.blynk.cloud");
}

TEST(redirect_invalid_rejected) {
  Fixture f;
  up(f.p, 0);
  f.p.on_message("downlink/redirect", "wss://fra1.blynk.cloud:443/mqtt", 100);
  CHECK(f.p.tick(100, true, 200000, 60000) == BlynkAction::STOP);
  CHECK(f.p.status().problem == BlynkProblem::BAD_REDIRECT);
  CHECK_EQ(std::string(blynk_error_text(f.p.status())), "nieobsługiwane przekierowanie");
  CHECK_EQ(f.p.host(), "blynk.cloud");
  CHECK(f.p.tick(100 + 299999, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.tick(100 + 300000, true, 200000, 60000) == BlynkAction::START);
}

TEST(diag_message_kept_and_clipped) {  // Review Focus 4
  Fixture f;
  up(f.p, 0);
  f.p.on_message("downlink/diag", std::string(300, 'x'), 0);
  CHECK_EQ(f.p.status().diag.size(), 128u);
  f.p.on_message("downlink/diag", "unknown datastream", 0);
  CHECK_EQ(f.p.status().diag, "unknown datastream");
  f.p.on_message("downlink/reboot", "", 0);
  f.p.on_message("downlink/ping", "", 0);
  f.p.on_message("downlink/ds/Liczba", "5", 0);
  CHECK(f.p.tick(10, true, 200000, 60000) == BlynkAction::NONE);
  CHECK(f.p.status().link.state == LinkState::CONNECTED);
}

TEST(token_conflict_hint) {
  Fixture f;
  // drugie urządzenie z tym samym tokenem: Blynk rozłącza starszą sesję przy każdej próbie drugiego (co ok. 30 s)
  uint32_t t = 0;
  for (int i = 0; i < 3; i++) {
    up(f.p, t);
    f.p.on_disconnected(t + 30000);
    CHECK(f.p.tick(t + 30000, true, 200000, 60000) == BlynkAction::STOP);
    t += 60000;
  }
  CHECK(f.p.status().token_conflict);
  up(f.p, t);
  f.p.tick(t + 179999, true, 200000, 60000);
  CHECK(f.p.status().token_conflict);
  f.p.tick(t + 180000, true, 200000, 60000);  // sesja dłuższa niż okno kasuje podpowiedź
  CHECK(!f.p.status().token_conflict);
}

TEST(token_conflict_needs_short_sessions) {
  Fixture f;
  uint32_t t = 0;
  for (int i = 0; i < 3; i++) {
    up(f.p, t);
    f.p.on_disconnected(t + 50000);  // sesje dłuższe niż 40 s: zwykłe zerwania
    f.p.tick(t + 50000, true, 200000, 60000);
    t += 80000;
  }
  CHECK(!f.p.status().token_conflict);
}

TEST(selection_rules) {
  Fixture f;
  feed(f.cats);
  std::vector<JsonScalar> sc;
  f.cats.merge(water_info(), WATER_JSON, {466.472, NAN, NAN}, {true, false, false}, sc);
  f.p.set_meters({ami(), water_info()});
  CHECK_EQ(f.p.save_selection("10101010", {{"nie_ma", "X"}}, 0), "Nieznane pole: nie_ma.");
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "   "}}, 0), "Wpisz nazwę strumienia.");
  CHECK_EQ(f.p.save_selection("99999999", {}, 0), NO_SUCH_METER);
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", " Energia pobrana "}}, 0), "");
  CHECK_EQ(f.st.saves_by_key["bl_sel"], 1);
  CHECK_EQ(f.p.save_selection("20202020", {{"total_m3", "energia pobrana"}}, 0),
           "Nazwa „energia pobrana” jest już użyta: Prąd · Energia pobrana.");
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "A"}, {"voltage_at_phase_1_v", "a"}}, 0),
           "Nazwa „a” jest już użyta: Prąd · Energia pobrana.");
  CHECK_EQ(f.p.save_selection("20202020", {{"total_m3", "Woda Stan licznika"}}, 0), "");
  std::vector<StreamChoice> many;
  for (int i = 0; i < 51; i++) {
    const std::string name = "f" + std::to_string(i);
    f.cats.seed_field("10101010", name, FieldKind::NUMBER);
    many.push_back({name, "S" + std::to_string(i)});
  }
  CHECK_EQ(f.p.save_selection("10101010", many, 0), BL_TOO_MANY);
  many.resize(50);  // 50 + 1 pole wody = 51 na urządzeniu
  CHECK_EQ(f.p.save_selection("10101010", many, 0), BL_TOO_MANY);
  many.resize(49);
  CHECK_EQ(f.p.save_selection("10101010", many, 0), "");
  f.st.fail_saves = true;
  CHECK_EQ(f.p.save_selection("10101010", {}, 0), "Nie udało się zapisać ustawień.");
}

TEST(save_selection_sends_when_connected) {
  Fixture f;
  feed(f.cats);
  up(f.p, 0);
  CHECK_EQ(f.r.count("batch_ds"), 0);  // bez wyboru nic nie idzie
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "Energia pobrana"}}, 5000), "");
  CHECK_EQ(f.r.count("batch_ds"), 1);
  CHECK_EQ(f.p.status().last_send_ms, 5000u);
}

TEST(rename_moves_streams_and_keeps_ha_catalog) {  // Review Focus 5
  Fixture f;
  feed(f.cats);
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "Energia pobrana"}}, 0), "");
  f.p.rename_meter("10101010", "30303030");
  CHECK_EQ(f.st.saves_by_key["bl_sel"], 2);
  std::string stream;
  for (const auto &v : f.p.fields("30303030", nullptr))
    if (v.field == "total_energy_consumption_kwh")
      stream = v.stream;
  CHECK_EQ(stream, "Energia pobrana");
  const CatalogEntry *old = f.cats.find("10101010");  // katalog zmienia tylko HA
  CHECK(old != nullptr);
  if (old != nullptr)
    CHECK(catalog_find(old->catalog, "total_energy_consumption_kwh")->has_value);
  f.p.remove_meter("30303030");
  BlynkSelection s;
  CHECK(decode_blynk_selection(f.st.data["bl_sel"].data(), f.st.data["bl_sel"].size(), s));
  CHECK(s.empty());
  f.p.discard();
  const int saves = f.st.saves;
  CHECK_EQ(f.p.save_selection("10101010", {{"total_energy_consumption_kwh", "X"}}, 0), "");
  CHECK_EQ(f.st.saves, saves);
  CHECK(f.p.tick(0, true, 200000, 60000) == BlynkAction::NONE);
}

TEST(discard_stops_running_link) {
  Fixture f;
  up(f.p, 0);
  f.p.discard();
  CHECK(f.p.tick(10, true, 200000, 60000) == BlynkAction::STOP);
  CHECK(f.p.tick(20, true, 200000, 60000) == BlynkAction::NONE);
}

TEST(restore_seeds_saved_fields) {
  MapStore st;
  BlynkSelection sel{{"10101010", "electricity", "total_energy_consumption_kwh",
                      {{"voltage_at_phase_1_v", FieldKind::NUMBER, "Napięcie L1"}}}};
  st.data["bl_sel"] = encode_blynk_selection(sel);
  Rec r;
  MeterCatalogs cats;
  BlynkPublisher p(r, st, cats);
  p.restore();
  HaMeterInfo bare{"10101010", "Prąd", "", "amiplus", "", ""};
  p.set_meters({bare});
  auto v = p.fields("10101010", nullptr);
  CHECK(!v.empty());
  if (!v.empty()) {
    CHECK_EQ(v[0].field, "voltage_at_phase_1_v");
    CHECK_EQ(v[0].stream, "Napięcie L1");
    CHECK(!v[0].has_value);
  }
  CHECK_EQ(cats.find("10101010")->info.main_field, "total_energy_consumption_kwh");
  CHECK_EQ(p.parts(), 1u);  // wybór bez wartości: jedna część w szacunku
  st.data["bl_sel"] = {1, 2, 3};
  BlynkPublisher q(r, st, cats);
  q.restore();  // nieczytelny: pusty wybór
  CHECK_EQ(q.parts(), 0u);
}

TEST(fields_view_history_and_parts) {
  Fixture f;
  CHECK(f.p.fields("10101010", nullptr).empty());  // przed telegramem: czekam
  feed(f.cats);
  CHECK_EQ(f.p.parts(), 0u);
  CHECK_EQ(f.p.save_selection("10101010", {{"voltage_at_phase_1_v", "Napięcie L1"}, {"history_today", "Dziś"}}, 0), "");
  CHECK_EQ(f.p.parts(), 1u);
  CHECK(f.p.wants_history("10101010"));
  CHECK(!f.p.wants_history("20202020"));
  HaHistoryValues h = no_history();
  h[static_cast<size_t>(HistoryPeriod::TODAY)][0] = 4.21;
  auto v = f.p.fields("10101010", &h);
  CHECK(!v.empty());
  if (v.empty())
    return;
  CHECK(v.back().history);
  CHECK_EQ(v.back().field, "history_last_month");
  bool today = false;
  for (const auto &x : v) {
    if (x.field == "history_today") {
      today = true;
      CHECK(x.has_value);
      CHECK_NEAR(x.num, 4.21, 1e-9);
      CHECK_EQ(x.stream, "Dziś");
      CHECK_EQ(x.unit, "kWh");
    }
    if (x.field == "total_energy_consumption_kwh")
      CHECK_EQ(x.stream, "");
  }
  CHECK(today);
  f.p.on_history("10101010", h);
  up(f.p, 0);
  CHECK_EQ(f.r.msgs.back().payload, "{\"Napięcie L1\":236,\"Dziś\":4.21}");
}
