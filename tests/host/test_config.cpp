#include "check.h"
#include "config.h"

using namespace esphome::wmbox;

TEST(normalize_id_accepts_variants) {
  std::string o;
  CHECK(normalize_id("0x1234ABCD", o));
  CHECK_EQ(o, "1234abcd");
  CHECK(normalize_id(" 20202020 ", o));
  CHECK_EQ(o, "20202020");
  CHECK(normalize_id("1234 abcd", o));
  CHECK_EQ(o, "1234abcd");
}

TEST(normalize_id_rejects) {
  std::string o;
  CHECK(!normalize_id("1234567", o));
  CHECK(!normalize_id("123456789", o));
  CHECK(!normalize_id("1234567g", o));
  CHECK(!normalize_id("", o));
}

TEST(normalize_key) {
  std::string o;
  CHECK(normalize_key("", o));
  CHECK_EQ(o, "");
  CHECK(normalize_key("00112233 44556677-8899aabb ccddeeff", o));
  CHECK_EQ(o, "00112233445566778899AABBCCDDEEFF");
  CHECK(!normalize_key("0011223344556677889AABBCCDDEEFF", o));  // 31 znaków
  CHECK(!normalize_key("ZZ112233445566778899AABBCCDDEEFF", o));
}

TEST(clip_utf8_keeps_whole_chars) {
  CHECK_EQ(clip_utf8("Łazienka", 2), "Ł");
  CHECK_EQ(clip_utf8("abcŁ", 4), "abc");
  CHECK_EQ(clip_utf8("abc", 32), "abc");
}

TEST(password_rules) {
  CHECK(validate_panel_password("12345") != "");
  CHECK_EQ(validate_panel_password("123456"), "");
  CHECK(validate_panel_password(std::string(65, 'a')) != "");
  CHECK_EQ(validate_ap_password(""), "");
  CHECK(validate_ap_password("1234567") != "");
  CHECK_EQ(validate_ap_password("12345678"), "");
  CHECK(validate_ap_password(std::string(64, 'a')) != "");
}

TEST(meters_roundtrip) {
  std::vector<MeterConfig> in{{"20202020", "", "Woda \"kuchnia\" ł", "auto", "apator162"},
                              {"10101010", "00112233445566778899AABBCCDDEEFF", "", "amiplus", ""}};
  auto blob = encode_meters(in);
  CHECK_EQ(blob[0], 1);
  std::vector<MeterConfig> out;
  CHECK(decode_meters(blob.data(), blob.size(), out));
  CHECK_EQ(out.size(), 2u);
  CHECK_EQ(out[0].name, in[0].name);
  CHECK_EQ(out[0].detected, "apator162");
  CHECK_EQ(out[1].key, in[1].key);
  CHECK_EQ(out[1].driver, "amiplus");
}

TEST(decode_rejects_bad_blobs) {
  auto blob = encode_meters({{"20202020", "", "x", "auto", ""}});
  std::vector<MeterConfig> out;
  CHECK(!decode_meters(nullptr, 0, out));
  CHECK(!decode_meters(blob.data(), blob.size() - 1, out));  // obcięty
  auto v2 = blob;
  v2[0] = 2;  // nowszy format
  CHECK(!decode_meters(v2.data(), v2.size(), out));
  auto extra = blob;
  extra.push_back(0);
  CHECK(!decode_meters(extra.data(), extra.size(), out));
}

TEST(settings_roundtrip) {
  Settings in{"tajne123", "apaphaslo"}, out;
  auto blob = encode_settings(in);
  CHECK(decode_settings(blob.data(), blob.size(), out));
  CHECK_EQ(out.panel_password, "tajne123");
  CHECK_EQ(out.ap_password, "apaphaslo");
}

TEST(settings_buzzer_domyslnie_wylaczony_i_zgodnosc_wsteczna) {
  Settings def, out;
  CHECK(!def.buzzer);
  // zapis sprzed dodania buzzera (bez ostatniego bajtu) wczytuje się z buzzerem wyłączonym
  std::vector<uint8_t> old = encode_settings(Settings{"tajne123", "apaphaslo", true});
  old.pop_back();  // bajt aktualizacji automatycznej
  old.pop_back();  // bajt buzzera
  CHECK(decode_settings(old.data(), old.size(), out));
  CHECK(!out.buzzer);
  CHECK_EQ(out.ap_password, "apaphaslo");
  // roundtrip z włączonym buzzerem
  auto blob = encode_settings(Settings{"", "", true});
  CHECK(decode_settings(blob.data(), blob.size(), out));
  CHECK(out.buzzer);
  // aktualizacja automatyczna: domyślnie wyłączona, zapis sprzed jej dodania się wczytuje
  CHECK(!def.auto_update);
  Settings with_auto{"", "", true, true};
  auto ab = encode_settings(with_auto);
  CHECK(decode_settings(ab.data(), ab.size(), out));
  CHECK(out.auto_update && out.buzzer);
  ab.pop_back();
  CHECK(decode_settings(ab.data(), ab.size(), out));
  CHECK(!out.auto_update && out.buzzer);
  ab.push_back(2);
  CHECK(!decode_settings(ab.data(), ab.size(), out));
  // zła wartość bajtu
  blob.back() = 2;
  CHECK(!decode_settings(blob.data(), blob.size(), out));
}
