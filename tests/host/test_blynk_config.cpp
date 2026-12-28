#include "blynk_config.h"
#include "check.h"

using namespace esphome::wmbox;

TEST(blynk_token_and_server_rules) {
  CHECK(valid_token("abcdefghijklmnopqrstuvwxyz01-_AB"));
  CHECK(!valid_token("abc"));
  CHECK(!valid_token(std::string(31, 'a') + " "));
  CHECK(!valid_token(std::string(33, 'a')));
  CHECK(valid_server("blynk.cloud"));
  CHECK(valid_server("fra1.blynk.cloud"));
  CHECK(!valid_server("https://blynk.cloud"));
  CHECK(!valid_server(""));
  CHECK(!valid_server(".blynk.cloud"));
  CHECK(!valid_server("blynk..cloud"));
  CHECK(!valid_server("Blynk.cloud"));
  CHECK(!valid_server(std::string(65, 'a')));
}

TEST(blynk_apply_input) {
  BlynkConfig old, out;
  BlynkConfigInput in;
  in.enabled = true;
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Podaj token Blynka.");
  in.has_token = true;
  in.token = "abc";
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Token Blynka ma 32 znaki: litery, cyfry, - i _.");
  in.token = " " + std::string(32, 'a') + " ";
  CHECK_EQ(apply_blynk_config_input(old, in, out), "");
  CHECK_EQ(out.token, std::string(32, 'a'));
  CHECK(out.enabled);
  CHECK_EQ(out.server, "blynk.cloud");
  CHECK_EQ(out.interval_s, 60);
  in.has_interval = true;
  in.interval_s = 29;
  BlynkConfig untouched = out;
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Odstęp musi być od 30 do 3600 s.");
  CHECK_EQ(out.token, untouched.token);  // out tylko przy sukcesie
  in.interval_s = 3601;
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Odstęp musi być od 30 do 3600 s.");
  in.interval_s = 3600;
  in.has_server = true;
  in.server = " FRA1.Blynk.Cloud ";
  CHECK_EQ(apply_blynk_config_input(old, in, out), "");
  CHECK_EQ(out.server, "fra1.blynk.cloud");
  CHECK_EQ(out.interval_s, 3600);
  in.server = "https://x";
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Zły adres serwera Blynka.");
  in.server = "   ";
  CHECK_EQ(apply_blynk_config_input(old, in, out), "");
  CHECK_EQ(out.server, "blynk.cloud");
  BlynkConfigInput keep;  // brak tokenu w danych: zostaje stary
  keep.enabled = true;
  CHECK_EQ(apply_blynk_config_input(out, keep, old), "");
  CHECK_EQ(old.token, std::string(32, 'a'));
  CHECK_EQ(old.interval_s, 3600);
  BlynkConfigInput del;  // "" = usuń token; wyłączone, więc bez błędu
  del.has_token = true;
  CHECK_EQ(apply_blynk_config_input(out, del, old), "");
  CHECK_EQ(old.token, "");
  CHECK(!old.enabled);
}

TEST(blynk_stream_rules) {
  CHECK_EQ(trim_stream("  Energia pobrana \t"), "Energia pobrana");
  CHECK_EQ(stream_error(trim_stream("   ")), "Wpisz nazwę strumienia.");
  CHECK_EQ(stream_error(std::string(65, 'a')), "Nazwa strumienia może mieć najwyżej 64 bajty.");
  CHECK_EQ(stream_error(std::string(64, 'a')), "");
  CHECK_EQ(stream_error("a\x01"), "Nazwa strumienia zawiera niedozwolone znaki.");
  CHECK_EQ(stream_error("a\xC4"), "Nazwa strumienia zawiera niedozwolone znaki.");  // urwany UTF-8
  CHECK_EQ(stream_error("Napięcie L1"), "");
  CHECK_EQ(stream_key("NAPIĘCIE l1"), stream_key("Napięcie L1"));
  CHECK_EQ(stream_key("ĄĆĘŁŃÓŚŹŻ Abc"), "ąćęłńóśźż abc");
  CHECK(stream_key("Energia") != stream_key("Energia 2"));
}

TEST(blynk_redirect_parse) {
  std::string h;
  uint16_t p = 0;
  CHECK(parse_blynk_redirect("mqtts://fra1.blynk.cloud:8883", h, p));
  CHECK_EQ(h, "fra1.blynk.cloud");
  CHECK_EQ(p, 8883);
  CHECK(parse_blynk_redirect("mqtts://ny3.blynk.cloud", h, p));
  CHECK_EQ(h, "ny3.blynk.cloud");
  CHECK_EQ(p, 8883);
  CHECK(!parse_blynk_redirect("wss://fra1.blynk.cloud:443/mqtt", h, p));
  CHECK(!parse_blynk_redirect("mqtts://evil.example:8883", h, p));
  CHECK(!parse_blynk_redirect("mqtts://blynk.cloud.evil.com:8883", h, p));
  CHECK(!parse_blynk_redirect("mqtts://evilblynk.cloud:8883", h, p));
  CHECK(!parse_blynk_redirect("mqtt://fra1.blynk.cloud:1883", h, p));
  CHECK(!parse_blynk_redirect("mqtts://fra1.blynk.cloud:0", h, p));
  CHECK(!parse_blynk_redirect("mqtts://fra1.blynk.cloud:99999", h, p));
  CHECK(!parse_blynk_redirect("mqtts://fra1.blynk.cloud:88a3", h, p));
  CHECK(!parse_blynk_redirect("mqtts://", h, p));
  CHECK(!parse_blynk_redirect("", h, p));
}

TEST(blynk_blobs_roundtrip) {
  BlynkConfig c{true, "abcdefghijklmnopqrstuvwxyz012345", "fra1.blynk.cloud", 120};
  auto blob = encode_blynk_config(c);
  BlynkConfig d;
  CHECK(decode_blynk_config(blob.data(), blob.size(), d));
  CHECK(d.enabled);
  CHECK_EQ(d.token, c.token);
  CHECK_EQ(d.server, c.server);
  CHECK_EQ(d.interval_s, 120);
  blob[0] = BL_CFG_VERSION + 1;
  BlynkConfig e;
  CHECK(!decode_blynk_config(blob.data(), blob.size(), e));
  CHECK(!decode_blynk_config(nullptr, 0, e));

  BlynkSelection s{{"10101010", "electricity", "total_energy_consumption_kwh",
                    {{"total_energy_consumption_kwh", FieldKind::NUMBER, "Energia pobrana"},
                     {"voltage_at_phase_1_v", FieldKind::NUMBER, "Napięcie L1"}}},
                   {"61070071", "water", "total_m3", {{"status", FieldKind::TEXT, "Stan"}}}};
  auto sb = encode_blynk_selection(s);
  BlynkSelection t;
  CHECK(decode_blynk_selection(sb.data(), sb.size(), t));
  CHECK_EQ(t.size(), 2u);
  if (t.size() == 2) {
    CHECK_EQ(t[0].meter_id, "10101010");
    CHECK_EQ(t[0].main_field, "total_energy_consumption_kwh");
    CHECK_EQ(t[0].fields.size(), 2u);
    CHECK_EQ(t[0].fields[1].stream, "Napięcie L1");
    CHECK_EQ(t[1].media, "water");
    CHECK(t[1].fields[0].kind == FieldKind::TEXT);
    CHECK_EQ(t[1].fields[0].stream, "Stan");
  }
  BlynkSelection u;
  CHECK(!decode_blynk_selection(sb.data(), sb.size() - 1, u));
  sb[0] = BL_SEL_VERSION + 1;
  CHECK(!decode_blynk_selection(sb.data(), sb.size(), u));
}

TEST(blynk_transition_cases) {
  BlynkConfig on{true, std::string(32, 'a'), "blynk.cloud", 60};
  BlynkConfig x = on;
  x.interval_s = 300;
  BlynkTransition t = blynk_transition(on, x);
  CHECK(!t.stop_old);
  CHECK(!t.start_new);
  x = on;
  x.token = std::string(32, 'b');
  t = blynk_transition(on, x);
  CHECK(t.stop_old);
  CHECK(t.start_new);
  x = on;
  x.enabled = false;
  t = blynk_transition(on, x);
  CHECK(t.stop_old);
  CHECK(!t.start_new);
  t = blynk_transition(x, on);
  CHECK(!t.stop_old);
  CHECK(t.start_new);
  BlynkConfig off = x, off2 = x;
  off2.server = "fra1.blynk.cloud";
  t = blynk_transition(off, off2);
  CHECK(!t.stop_old);
  CHECK(!t.start_new);
}

TEST(blynk_server_change_needs_token_again) {
  BlynkConfig old;
  old.enabled = true;
  old.token = std::string(32, 'a');
  BlynkConfig out;
  BlynkConfigInput in;
  in.enabled = true;
  in.has_server = true;
  in.server = " Blynk.Cloud ";  // ten sam serwer po normalizacji: token zostaje
  CHECK_EQ(apply_blynk_config_input(old, in, out), "");
  CHECK_EQ(out.token, std::string(32, 'a'));
  in.server = "";  // puste = domyślny blynk.cloud, czyli bez zmiany
  CHECK_EQ(apply_blynk_config_input(old, in, out), "");
  in.server = "obcy.example.com";  // zapisany token nie może trafić na inny serwer
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Po zmianie serwera Blynka wpisz ponownie token.");
  in.server = "fra1.blynk.cloud";  // także na inny serwer Blynka (wpis z panelu, nie przekierowanie)
  CHECK_EQ(apply_blynk_config_input(old, in, out), "Po zmianie serwera Blynka wpisz ponownie token.");
  in.has_token = true;
  in.token = std::string(32, 'b');
  CHECK_EQ(apply_blynk_config_input(old, in, out), "");
  CHECK_EQ(out.token, std::string(32, 'b'));
  BlynkConfig none;
  BlynkConfigInput plain;
  plain.has_server = true;
  plain.server = "obcy.example.com";  // bez zapisanego tokenu zmiana serwera bez przeszkód
  CHECK_EQ(apply_blynk_config_input(none, plain, out), "");
}
