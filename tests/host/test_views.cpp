#include "check.h"
#include "frames.h"
#include "meter_engine.h"
#include "views.h"

#include <cmath>

using namespace esphome::wmbox;

static bool contains(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

TEST(meters_json_never_contains_key) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"61070071", AVENTIES_KEY, "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  e.handle_frame(f, -75, 5);
  auto j = meters_json(e, 10);
  CHECK(!contains(j, "A004EB23"));
  CHECK(!contains(j, "a004eb23"));
  CHECK(contains(j, "\"key_set\":true"));
}

TEST(meters_json_auto_key_not_leaked) {
  MeterEngine e(16, 32);
  e.set_extra_key_candidates({AVENTIES_KEY});  // jak gdyby na liście domyślnych
  CHECK_EQ(e.add({"61070071", "", "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  e.handle_frame(f, -75, 5);
  auto j = meters_json(e, 10);
  CHECK(!contains(j, "A004EB23"));  // dobrany klucz też nie trafia do JSON-a
  CHECK(!contains(j, "a004eb23"));
  CHECK(contains(j, "\"key_set\":true"));
  CHECK(contains(j, "\"key_auto\":true"));
}

TEST(meters_json_escapes_name) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", "Woda \"kuchnia\" \\ ł", "auto", ""}), "");
  CHECK(contains(meters_json(e, 0), "\"name\":\"Woda \\\"kuchnia\\\" \\\\ ł\""));
}

TEST(meters_json_waiting_has_nulls) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", "", "auto", ""}), "");
  auto j = meters_json(e, 0);
  CHECK(contains(j, "\"max\":16"));
  CHECK(contains(j, "\"status\":\"waiting\""));
  CHECK(contains(j, "\"main\":null"));
  CHECK(contains(j, "\"age_s\":null"));
  CHECK(contains(j, "\"fields\":null"));
  CHECK(contains(j, "\"key_set\":false"));
}

TEST(meters_json_ok_has_main_and_fields) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", "Woda", "auto", ""}), "");
  auto f = hex(APATOR162_FRAME);
  e.handle_frame(f, -70, 100);
  auto j = meters_json(e, 105);
  CHECK(contains(j, "\"main\":{\"name\":\"total_m3\",\"value\":3.843,\"unit\":\"m3\"}"));
  CHECK(contains(j, "\"age_s\":5"));
  CHECK(contains(j, "\"fields\":{"));
  CHECK(contains(j, "\"detected\":\"apator162\""));
}

TEST(nearby_sorted_by_rssi) {
  MeterEngine e(16, 32);
  auto weak = with_id(hex(APATOR162_FRAME), "11111111");
  auto strong = with_id(hex(APATOR162_FRAME), "22222222");
  e.handle_frame(weak, -90, 1);
  e.handle_frame(strong, -50, 2);
  auto j = nearby_json(e, 3);
  CHECK(j.find("22222222") < j.find("11111111"));
  CHECK(contains(j, "\"suggested\":\"apator162\""));
}

TEST(ascii_fold_polish) {
  CHECK_EQ(ascii_fold("Łazienka ŻÓŁW ąćęłńóśźż"), "Lazienka ZOLW acelnoszz");
  CHECK_EQ(ascii_fold("€"), "?");
}

TEST(format_value_ranges) {
  CHECK_EQ(format_value(15694.05), "15694");
  CHECK_EQ(format_value(466.472), "466.5");
  CHECK_EQ(format_value(3.843), "3.843");
  CHECK_EQ(format_value(NAN), "--");
}

TEST(oled_card_statuses) {
  MeterState m;
  m.cfg.id = "20202020";
  m.cfg.name = "Łazienka górna";
  CHECK_EQ(oled_card(m, 0).title, "Lazienka g");
  CHECK_EQ(oled_card(m, 0).status, "czekam");
  m.cfg.name = "";
  CHECK_EQ(oled_card(m, 0).title, "20202020");

  m.status = MeterStatus::OK;
  m.telegrams = 1;
  m.last_seen_s = 0;
  m.main_value = 15694.05;
  m.main_unit = "kwh";
  CHECK_EQ(oled_card(m, 30).status, "teraz");
  CHECK_EQ(oled_card(m, 125).status, "2 min");
  CHECK_EQ(oled_card(m, 7200).status, "2 h");
  CHECK_EQ(oled_card(m, 125).value, "15694");
  CHECK_EQ(oled_card(m, 125).unit, "kWh");

  m.status = MeterStatus::DECRYPT_ERROR;
  CHECK_EQ(oled_card(m, 125).status, "zly klucz");
  m.status = MeterStatus::UNKNOWN_DRIVER;
  CHECK_EQ(oled_card(m, 125).status, "nieznany");
  m.status = MeterStatus::NO_DRIVER;
  CHECK_EQ(oled_card(m, 125).status, "nieznany");
}

TEST(meters_json_has_rejected) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"10101010", "", "", "amiplus", ""}), "");
  CHECK(e.seed_filter("10101010", "kwh", {20000, NAN, NAN}));
  auto f = hex(AMIPLUS_FRAME);
  e.handle_frame(f, -60, 5);
  CHECK(contains(meters_json(e, 10), "\"rejected\":1"));
}

// Lista do pola „Sterownik” w Zaawansowanych: wszystkie sterowniki z firmware, bez "auto", posortowane.
TEST(drivers_json_lists_linked_drivers) {
  const std::string j = drivers_json();
  CHECK(contains(j, "\"amiplus\""));
  CHECK(contains(j, "\"apator162\""));
  CHECK(contains(j, "\"aventieswm\""));
  CHECK(!contains(j, "\"auto\""));
  CHECK(j.find("\"amiplus\"") < j.find("\"apator162\""));
}
