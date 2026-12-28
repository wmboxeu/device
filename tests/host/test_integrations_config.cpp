#include "check.h"
#include "integrations_config.h"

using namespace esphome::wmbox;

static HaConfig sample_cfg() {
  HaConfig c;
  c.enabled = true;
  c.host = "homeassistant.local";
  c.port = 1883;
  c.user = "mqtt";
  c.password = "tajne";
  c.prefix = "ha/test";
  return c;
}

TEST(ha_config_round_trip) {
  const HaConfig c = sample_cfg();
  auto b = encode_ha_config(c);
  CHECK_EQ(b[0], HA_CFG_VERSION);
  HaConfig o;
  CHECK(decode_ha_config(b.data(), b.size(), o));
  CHECK(o.enabled);
  CHECK_EQ(o.host, "homeassistant.local");
  CHECK_EQ(o.port, 1883);
  CHECK_EQ(o.user, "mqtt");
  CHECK_EQ(o.password, "tajne");
  CHECK_EQ(o.prefix, "ha/test");
  HaConfig p;
  p.port = 65535;
  b = encode_ha_config(p);
  CHECK(decode_ha_config(b.data(), b.size(), o));
  CHECK(!o.enabled);
  CHECK_EQ(o.port, 65535);
  CHECK_EQ(o.prefix, "homeassistant");
}

TEST(ha_config_decode_rejects) {
  HaConfig o;
  auto b = encode_ha_config(sample_cfg());
  CHECK(!decode_ha_config(nullptr, 0, o));
  CHECK(!decode_ha_config(b.data(), 0, o));
  CHECK(!decode_ha_config(b.data(), b.size() - 1, o));
  auto v = b;
  v[0] = 2;
  CHECK(!decode_ha_config(v.data(), v.size(), o));
  auto x = b;
  x.push_back(0);
  CHECK(!decode_ha_config(x.data(), x.size(), o));
  CHECK_EQ(o.host, "");  // po błędzie bez zmian
}

TEST(ha_config_validation_messages) {
  HaConfig c;
  c.enabled = true;
  CHECK_EQ(validate_ha_config(c), "Podaj adres brokera.");
  c.enabled = false;
  CHECK_EQ(validate_ha_config(c), "");
  c.enabled = true;
  c.host = "mqtt://ha.local";
  CHECK_EQ(validate_ha_config(c), "Podaj sam adres brokera, bez mqtt:// i portu.");
  c.host = "ha.local:1883";
  CHECK_EQ(validate_ha_config(c), "Podaj sam adres brokera, bez mqtt:// i portu.");
  c.host = "ha local";
  CHECK_EQ(validate_ha_config(c), "Podaj sam adres brokera, bez mqtt:// i portu.");
  c.host = std::string(65, 'a');
  CHECK_EQ(validate_ha_config(c), "Adres brokera może mieć najwyżej 64 znaki.");
  c.host = "192.168.1.10";
  c.port = 0;
  CHECK_EQ(validate_ha_config(c), "Port musi być liczbą od 1 do 65535.");
  c.port = 1883;
  c.user = std::string(65, 'u');
  CHECK_EQ(validate_ha_config(c), "Użytkownik może mieć najwyżej 64 znaki.");
  c.user = "";
  c.password = std::string(65, 'p');
  CHECK_EQ(validate_ha_config(c), "Hasło może mieć najwyżej 64 znaki.");
  c.password = "";
  c.prefix = "ha/";
  CHECK_EQ(validate_ha_config(c),
           "Prefiks wykrywania: litery, cyfry, _, - i /, bez / na początku i na końcu, najwyżej 32 znaki.");
  c.prefix = "homeassistant";
  CHECK_EQ(validate_ha_config(c), "");
}

TEST(prefix_rules) {
  CHECK(valid_prefix("homeassistant"));
  CHECK(valid_prefix("ha/test-1_x"));
  CHECK(valid_prefix(std::string(32, 'a')));
  CHECK(!valid_prefix(""));
  CHECK(!valid_prefix("/ha"));
  CHECK(!valid_prefix("ha/"));
  CHECK(!valid_prefix("h a"));
  CHECK(!valid_prefix("ha+"));
  CHECK(!valid_prefix("ha#"));
  CHECK(!valid_prefix(std::string(33, 'a')));
}

TEST(entity_id_rules) {
  CHECK(valid_entity_id(""));
  CHECK(valid_entity_id("sensor.prad_energia"));
  CHECK(valid_entity_id("sensor.c6l_wm_box_prad_energia_calkowita"));
  CHECK(valid_entity_id("sensor." + std::string(57, 'a')));
  CHECK(!valid_entity_id("sensor."));
  CHECK(!valid_entity_id("Sensor.x"));
  CHECK(!valid_entity_id("sensor.Prad"));
  CHECK(!valid_entity_id("light.x"));
  CHECK(!valid_entity_id("sensor.a b"));
  CHECK(!valid_entity_id("sensor._a"));
  CHECK(!valid_entity_id("sensor.a__b"));
  CHECK(!valid_entity_id("sensor.a_"));
  CHECK(!valid_entity_id("sensor." + std::string(58, 'a')));
}

TEST(password_input_semantics) {
  HaConfig old;
  old.password = "stare";
  old.prefix = "ha2";
  HaConfig out;
  HaConfigInput in;  // bez hasła i prefiksu: bez zmian
  CHECK_EQ(apply_ha_config_input(old, in, out), "");
  CHECK_EQ(out.password, "stare");
  CHECK_EQ(out.prefix, "ha2");
  in.has_password = true;
  apply_ha_config_input(old, in, out);
  CHECK_EQ(out.password, "");
  in.password = "nowe";
  apply_ha_config_input(old, in, out);
  CHECK_EQ(out.password, "nowe");
  in.port = 0;
  CHECK_EQ(apply_ha_config_input(old, in, out), "Port musi być liczbą od 1 do 65535.");
  in.port = 65536;
  CHECK_EQ(apply_ha_config_input(old, in, out), "Port musi być liczbą od 1 do 65535.");
  in.port = 1883;
  in.has_prefix = true;
  in.prefix = "/x";
  CHECK_EQ(apply_ha_config_input(old, in, out),
           "Prefiks wykrywania: litery, cyfry, _, - i /, bez / na początku i na końcu, najwyżej 32 znaki.");
  in.prefix = "ha3";
  in.enabled = true;
  in.host = " ha.local ";  // spacje z klawiatury telefonu
  in.user = "u";
  CHECK_EQ(apply_ha_config_input(old, in, out), "");
  CHECK(out.enabled);
  CHECK_EQ(out.host, "ha.local");
  CHECK_EQ(out.port, 1883);
  CHECK_EQ(out.user, "u");
  CHECK_EQ(out.prefix, "ha3");
}

TEST(ha_transition_table) {
  HaConfig off;
  HaConfig on = off;
  on.enabled = true;
  on.host = "ha.local";
  auto t = ha_transition(off, on);
  CHECK(!t.stop_old && t.start_new && !t.clean_old_prefix);
  t = ha_transition(on, off);
  CHECK(t.stop_old && !t.start_new);
  HaConfig h = on;
  h.host = "10.0.0.2";
  t = ha_transition(on, h);
  CHECK(t.stop_old && t.start_new && !t.clean_old_prefix);
  HaConfig p = on;
  p.prefix = "ha2";
  t = ha_transition(on, p);
  CHECK(t.stop_old && t.start_new && t.clean_old_prefix);
  HaConfig hp = h;
  hp.prefix = "ha2";
  CHECK(!ha_transition(on, hp).clean_old_prefix);
  HaConfig pw = on;
  pw.password = "nowe";
  t = ha_transition(on, pw);
  CHECK(t.stop_old && t.start_new);
  HaConfig port = on;
  port.port = 1884;
  CHECK(ha_transition(on, port).start_new);
  HaConfig user = on;
  user.user = "x";
  CHECK(ha_transition(on, user).stop_old);
  t = ha_transition(on, on);
  CHECK(!t.stop_old && !t.start_new);
  HaConfig off2 = off;
  off2.host = "x";
  t = ha_transition(off, off2);
  CHECK(!t.stop_old && !t.start_new);
}

static HaSelection sample_sel() {
  return HaSelection{{"10101010",
                      "electricity",
                      "total_energy_consumption_kwh",
                      {{"total_energy_consumption_kwh", FieldKind::NUMBER, "sensor.c6l_wm_box_prad_energia_calkowita"},
                       {"device_date_time", FieldKind::TEXT, ""}}},
                     {"20202020", "water", "total_m3", {}}};
}

TEST(ha_selection_round_trip) {
  const HaSelection s = sample_sel();
  auto b = encode_ha_selection(s);
  CHECK_EQ(b[0], HA_SEL_VERSION);
  HaSelection o;
  CHECK(decode_ha_selection(b.data(), b.size(), o));
  CHECK_EQ(o.size(), 2u);
  if (o.size() != 2)
    return;
  CHECK_EQ(o[0].meter_id, "10101010");
  CHECK_EQ(o[0].media, "electricity");
  CHECK_EQ(o[0].main_field, "total_energy_consumption_kwh");
  CHECK_EQ(o[0].fields.size(), 2u);
  if (o[0].fields.size() == 2) {
    CHECK_EQ(o[0].fields[0].field, "total_energy_consumption_kwh");
    CHECK(o[0].fields[0].kind == FieldKind::NUMBER);
    CHECK_EQ(o[0].fields[0].entity_id, "sensor.c6l_wm_box_prad_energia_calkowita");
    CHECK_EQ(o[0].fields[1].field, "device_date_time");
    CHECK(o[0].fields[1].kind == FieldKind::TEXT);
    CHECK_EQ(o[0].fields[1].entity_id, "");
  }
  CHECK_EQ(o[1].meter_id, "20202020");
  CHECK_EQ(o[1].media, "water");
  CHECK_EQ(o[1].main_field, "total_m3");
  CHECK(o[1].fields.empty());
  HaSelection e;
  b = encode_ha_selection(e);
  CHECK(decode_ha_selection(b.data(), b.size(), o));
  CHECK(o.empty());
}

TEST(ha_selection_decode_rejects) {
  HaSelection o = sample_sel();
  auto b = encode_ha_selection(sample_sel());
  CHECK(!decode_ha_selection(nullptr, 0, o));
  CHECK(!decode_ha_selection(b.data(), b.size() - 1, o));
  auto v = b;
  v[0] = 2;
  CHECK(!decode_ha_selection(v.data(), v.size(), o));
  auto x = b;
  x.push_back(0);
  CHECK(!decode_ha_selection(x.data(), x.size(), o));
  CHECK_EQ(o.size(), 2u);  // po błędzie bez zmian
}

TEST(link_status_transitions) {
  HaLinkStatus s;
  link_on_event(s, LinkEventKind::STARTED, LinkError::NONE, 1000);
  CHECK(s.state == LinkState::CONNECTING);
  CHECK_EQ(s.since_ms, 1000u);
  link_on_event(s, LinkEventKind::FAILED, LinkError::AUTH, 2000);
  CHECK(s.state == LinkState::FAILED);
  CHECK(s.error == LinkError::AUTH);
  link_on_event(s, LinkEventKind::DISCONNECTED, LinkError::NONE, 2001);  // błąd zostaje
  CHECK(s.state == LinkState::FAILED);
  CHECK_EQ(s.since_ms, 2000u);
  link_on_event(s, LinkEventKind::FAILED, LinkError::AUTH, 12000);
  CHECK_EQ(s.since_ms, 2000u);
  link_on_event(s, LinkEventKind::FAILED, LinkError::NO_ANSWER, 12500);  // inny błąd: nowy czas
  CHECK_EQ(s.since_ms, 12500u);
  link_on_event(s, LinkEventKind::CONNECTED, LinkError::NONE, 13000);
  CHECK(s.state == LinkState::CONNECTED);
  CHECK(s.error == LinkError::NONE);
  link_on_event(s, LinkEventKind::DISCONNECTED, LinkError::NONE, 14000);
  CHECK(s.state == LinkState::CONNECTING);
  link_on_event(s, LinkEventKind::STOPPED, LinkError::NONE, 15000);
  CHECK(s.state == LinkState::OFF);
  CHECK(s.error == LinkError::NONE);
  CHECK_EQ(std::string(link_state_name(LinkState::FAILED)), "error");
  CHECK_EQ(std::string(link_state_name(LinkState::OFF)), "off");
  CHECK_EQ(std::string(link_state_name(LinkState::CONNECTING)), "connecting");
  CHECK_EQ(std::string(link_state_name(LinkState::CONNECTED)), "connected");
  CHECK_EQ(std::string(link_error_text(LinkError::NONE)), "");
  CHECK_EQ(std::string(link_error_text(LinkError::UNKNOWN_HOST)), "nieznany adres");
  CHECK_EQ(std::string(link_error_text(LinkError::REFUSED)), "odmowa połączenia");
  CHECK_EQ(std::string(link_error_text(LinkError::AUTH)), "złe hasło lub brak uprawnień");
  CHECK_EQ(std::string(link_error_text(LinkError::NO_ANSWER)), "brak odpowiedzi");
}

TEST(link_error_texts_new) {
  CHECK_EQ(std::string(link_error_text(LinkError::TLS)), "błąd połączenia szyfrowanego");
  CHECK_EQ(std::string(link_error_text(LinkError::REJECTED)), "broker odrzucił połączenie");
}

TEST(ha_broker_change_needs_password_again) {
  HaConfig old;
  old.enabled = true;
  old.host = "ha.local";
  old.port = 1883;
  old.password = "tajne";
  HaConfig out;
  HaConfigInput in;
  in.enabled = true;
  in.host = " HA.local ";  // ten sam broker (spacje, wielkość liter): hasło zostaje
  in.port = 1883;
  CHECK_EQ(apply_ha_config_input(old, in, out), "");
  CHECK_EQ(out.password, "tajne");
  in.host = "obcy.example.com";  // zapisane hasło nie może trafić do innego brokera
  CHECK_EQ(apply_ha_config_input(old, in, out), "Po zmianie brokera wpisz ponownie hasło.");
  in.host = "ha.local";
  in.port = 1884;  // inny port to też inny broker
  CHECK_EQ(apply_ha_config_input(old, in, out), "Po zmianie brokera wpisz ponownie hasło.");
  in.has_password = true;
  in.password = "nowe";
  CHECK_EQ(apply_ha_config_input(old, in, out), "");
  CHECK_EQ(out.password, "nowe");
  in.password = "";  // albo usunięcie hasła
  CHECK_EQ(apply_ha_config_input(old, in, out), "");
  CHECK_EQ(out.password, "");
  HaConfig none = old;
  none.password = "";
  HaConfigInput plain;
  plain.host = "obcy.example.com";  // bez zapisanego hasła zmiana brokera bez przeszkód
  CHECK_EQ(apply_ha_config_input(none, plain, out), "");
}
