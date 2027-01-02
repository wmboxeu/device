#include "check.h"
#include "default_keys.h"
#include "detect.h"
#include "frames.h"
#include "meter_engine.h"

#include <algorithm>
#include <cmath>

using namespace esphome::wmbox;

TEST(auto_detects_apator162) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", "Woda", "auto", ""}), "");
  auto f = hex(APATOR162_FRAME);
  auto *m = e.handle_frame(f, -70, 100);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "ok");
  CHECK_EQ(m->cfg.detected, "apator162");
  CHECK_EQ(m->driver_in_use, "apator162");
  CHECK_EQ(m->main_name, "total_m3");
  CHECK_EQ(m->main_unit, "m3");
  CHECK_NEAR(m->main_value, 3.843, 1e-6);
  CHECK_EQ(m->media, "water");
  CHECK(e.take_dirty());
  CHECK(!e.take_dirty());
}

TEST(amiplus_main_value_and_fields) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"10101010", "", "", "amiplus", ""}), "");
  auto f = hex(AMIPLUS_FRAME);
  auto *m = e.handle_frame(f, -60, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(m->main_name, "total_energy_consumption_kwh");
  CHECK_NEAR(m->main_value, 15694.05, 0.01);
  CHECK(m->fields_json.find("\"voltage_at_phase_1_v\":236") != std::string::npos);
}

TEST(encrypted_with_right_key) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"61070071", AVENTIES_KEY, "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  auto *m = e.handle_frame(f, -75, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "ok");
  CHECK_EQ(m->main_name, "total_m3");
  CHECK_NEAR(m->main_value, 466.472, 1e-6);
}

TEST(encrypted_with_wrong_key_is_decrypt_error) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"61070071", "00000000000000000000000000000001", "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  auto *m = e.handle_frame(f, -80, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "decrypt_error");
  CHECK(std::isnan(m->main_value));
  CHECK_EQ(m->telegrams, 1u);
}

// Zaszyfrowany licznik bez podanego klucza: silnik sam próbuje kluczy domyślnych.
// Klucz prawidłowy podstawiony jako dodatkowy kandydat (test-seam) — tak jakby był na liście domyślnych.
TEST(encrypted_auto_default_key_adopted) {
  MeterEngine e(16, 32);
  e.set_extra_key_candidates({AVENTIES_KEY});
  CHECK_EQ(e.add({"61070071", "", "", "aventieswm", ""}), "");
  CHECK(e.take_dirty());  // wyczyść dirty po dodaniu
  auto f = hex(AVENTIES_FRAME);
  auto *m = e.handle_frame(f, -75, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "ok");
  CHECK_EQ(m->main_name, "total_m3");
  CHECK_NEAR(m->main_value, 466.472, 1e-6);
  CHECK(m->key_auto);                 // oznaczony jako dobrany automatycznie
  CHECK_EQ(m->cfg.key, AVENTIES_KEY);  // klucz zapisany jak zwykły klucz licznika
  CHECK(e.take_dirty());               // zmiana konfiguracji do zapisania
}

// Drugi telegram po dobraniu klucza dekoduje się już bez ponownej próby (klucz w cfg).
TEST(encrypted_auto_default_key_sticks) {
  MeterEngine e(16, 32);
  e.set_extra_key_candidates({AVENTIES_KEY});
  CHECK_EQ(e.add({"61070071", "", "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  e.handle_frame(f, -75, 5);
  auto f2 = hex(AVENTIES_FRAME);
  auto *m = e.handle_frame(f2, -75, 6);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "ok");
  CHECK_NEAR(m->main_value, 466.472, 1e-6);
}

// Wyłączone automatyczne klucze: zaszyfrowany licznik bez klucza zostaje błędem.
TEST(encrypted_auto_default_key_can_be_disabled) {
  MeterEngine e(16, 32);
  e.set_extra_key_candidates({AVENTIES_KEY});
  e.set_auto_default_keys(false);
  CHECK_EQ(e.add({"61070071", "", "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  auto *m = e.handle_frame(f, -75, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "decrypt_error");
  CHECK(!m->key_auto);
  CHECK_EQ(m->cfg.key, "");
}

// Żaden kandydat nie pasuje: zostaje błąd odszyfrowania, klucz pusty.
TEST(encrypted_auto_default_key_none_matches) {
  MeterEngine e(16, 32);  // bez extra: same wbudowane (zera, wzorce, z ID) nie pasują do aventies
  CHECK_EQ(e.add({"61070071", "", "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  auto *m = e.handle_frame(f, -75, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "decrypt_error");
  CHECK(!m->key_auto);
  CHECK_EQ(m->cfg.key, "");
}

TEST(default_key_candidates_shape) {
  auto c = default_key_candidates("12345678");
  CHECK_EQ(c.size(), 5u);              // zera, 0xFF, rosnące, ID×4, ID×4 odwrócone
  for (const auto &k : c)
    CHECK_EQ(k.size(), 16u);
  bool all_zero = !c.empty() && c[0].size() == 16;  // najpierw same zera
  for (uint8_t b : c[0])
    all_zero = all_zero && b == 0;
  CHECK(all_zero);
  auto bad = default_key_candidates("xyz");        // złe ID: bez kluczy z ID
  CHECK_EQ(bad.size(), 3u);
}

TEST(unknown_driver_gives_hint) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", "", "auto", ""}), "");
  auto f = unknown_frame();
  auto *m = e.handle_frame(f, -70, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "unknown_driver");
  CHECK(!m->hint.empty());
  CHECK(!m->analyze_hex.empty());
  CHECK_EQ(m->cfg.detected, "");
}

TEST(foreign_frame_goes_to_nearby) {
  MeterEngine e(16, 32);
  auto f = hex(APATOR162_FRAME);
  CHECK(e.handle_frame(f, -70, 1) == nullptr);
  auto f2 = hex(APATOR162_FRAME);
  e.handle_frame(f2, -65, 2);
  CHECK_EQ(e.nearby().size(), 1u);
  if (e.nearby().empty())
    return;
  const auto &n = e.nearby()[0];
  CHECK_EQ(n.id, "20202020");
  CHECK_EQ(n.mfct, "APA");
  CHECK_EQ(n.media, "water");
  CHECK_EQ(n.suggested, "apator162");
  CHECK(!n.configured);
  CHECK_EQ(n.count, 2u);
  CHECK_EQ(n.rssi, -65);
}

TEST(garbage_frames_are_ignored) {
  MeterEngine e(16, 32);
  std::vector<uint8_t> a{0x01, 0x02}, b{};
  CHECK(e.handle_frame(a, -90, 1) == nullptr);
  CHECK(e.handle_frame(b, -90, 1) == nullptr);
  CHECK_EQ(e.frames_total(), 2u);
  CHECK_EQ(e.nearby().size(), 0u);
}

TEST(add_validation_messages) {
  MeterEngine e(2, 32);
  CHECK_EQ(e.add({"xyz", "", "", "auto", ""}), "ID licznika musi mieć 8 znaków szesnastkowych (np. 12345678).");
  CHECK_EQ(e.add({"20202020", "abc", "", "auto", ""}), "Klucz AES musi mieć 32 znaki szesnastkowe albo zostać pusty.");
  CHECK_EQ(e.add({"20202020", "", "", "nieistnieje", ""}), "Nieznany sterownik: nieistnieje.");
  CHECK_EQ(e.add({"20202020", "", "", "auto", ""}), "");
  CHECK_EQ(e.add({"0x20202020", "", "", "auto", ""}), "Licznik o tym ID jest już dodany.");
  CHECK_EQ(e.add({"10101010", "", "", "auto", ""}), "");
  CHECK_EQ(e.add({"30303030", "", "", "auto", ""}), "Osiągnięto limit liczników (2).");
  CHECK_EQ(e.remove("99999999"), "Nie ma takiego licznika.");
}

TEST(update_with_empty_key_keeps_key_and_state) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"61070071", AVENTIES_KEY, "", "aventieswm", ""}), "");
  auto f = hex(AVENTIES_FRAME);
  e.handle_frame(f, -75, 5);
  CHECK_EQ(e.update("61070071", {"61070071", "", "Kuchnia", "aventieswm", ""}), "");
  CHECK_EQ(e.configs()[0].key, AVENTIES_KEY);
  CHECK_EQ(e.configs()[0].name, "Kuchnia");
  CHECK_EQ(std::string(status_name(e.meter(0).status)), "ok");
}

TEST(update_driver_resets_state) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", "", "auto", ""}), "");
  auto f = hex(APATOR162_FRAME);
  e.handle_frame(f, -70, 5);
  CHECK_EQ(e.meter(0).cfg.detected, "apator162");
  CHECK_EQ(e.update("20202020", {"20202020", "", "", "apator162", ""}), "");
  CHECK_EQ(std::string(status_name(e.meter(0).status)), "waiting");
  CHECK_EQ(e.meter(0).cfg.detected, "");
  CHECK_EQ(e.meter(0).fields_json, "");
}

TEST(load_skips_invalid_and_duplicates) {
  MeterEngine e(16, 32);
  e.load({{"20202020", "", "", "auto", ""}, {"xyz", "", "", "auto", ""}, {"20202020", "", "", "auto", ""}});
  CHECK_EQ(e.meter_count(), 1u);
}

TEST(nearby_evicts_oldest) {
  MeterEngine e(16, 2);
  auto f1 = with_id(hex(APATOR162_FRAME), "11111111");
  auto f2 = with_id(hex(APATOR162_FRAME), "22222222");
  auto f3 = with_id(hex(APATOR162_FRAME), "33333333");
  e.handle_frame(f1, -70, 1);
  e.handle_frame(f2, -70, 2);
  e.handle_frame(f3, -70, 3);
  CHECK_EQ(e.nearby().size(), 2u);
  for (const auto &n : e.nearby())
    CHECK(n.id != "11111111");
}

TEST(driver_names_sorted_without_auto) {
  auto names = driver_names();
  CHECK(std::find(names.begin(), names.end(), "amiplus") != names.end());
  CHECK(std::find(names.begin(), names.end(), "apator162") != names.end());
  CHECK(std::find(names.begin(), names.end(), "auto") == names.end());
  CHECK(std::is_sorted(names.begin(), names.end()));
}

TEST(long_name_is_clipped) {
  std::string name;
  for (int i = 0; i < 40; i++)
    name += "ł";
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"20202020", "", name, "auto", ""}), "");
  CHECK_EQ(e.configs()[0].name.size(), 32u);
}

TEST(amiplus_tariffs_tracked) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"56914504", "", "", "amiplus", ""}), "");
  auto f = hex(AMIPLUS_TARIFF_FRAME);
  auto *m = e.handle_frame(f, -60, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_NEAR(m->tracked[0], 308.82, 1e-6);
  CHECK_NEAR(m->tracked[1], 308.82, 1e-6);
  CHECK_NEAR(m->tracked[2], 0.0, 1e-9);
  CHECK_NEAR(m->main_value, 308.82, 1e-6);
}

TEST(amiplus_without_tariffs_tracks_nan) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"10101010", "", "", "amiplus", ""}), "");
  auto f = hex(AMIPLUS_FRAME);
  auto *m = e.handle_frame(f, -60, 5);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_NEAR(m->tracked[0], 15694.05, 0.01);
  CHECK(std::isnan(m->tracked[1]));
  CHECK(std::isnan(m->tracked[2]));
}

// licznik 10101010 (amiplus) z odniesieniem filtra 20000 kWh
static void seeded_amiplus(MeterEngine &e) {
  CHECK_EQ(e.add({"10101010", "", "", "amiplus", ""}), "");
  CHECK(e.seed_filter("10101010", "kwh", {20000, NAN, NAN}));
}

TEST(filter_applies_to_display_value) {
  MeterEngine e(16, 32);
  seeded_amiplus(e);
  auto f = hex(AMIPLUS_FRAME);
  auto *m = e.handle_frame(f, -60, 5);  // 15694.05 < 20000: odrzucone
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "ok");
  CHECK_EQ(m->main_value, 20000.0);
  CHECK_EQ(m->filter.rejected, 1u);
}

TEST(update_same_id_keeps_filter) {
  MeterEngine e(16, 32);
  seeded_amiplus(e);
  CHECK_EQ(e.update("10101010", {"10101010", "00112233445566778899AABBCCDDEEFF", "x", "amiplus", ""}), "");
  CHECK_EQ(e.meter(0).filter.slot[0].ref, 20000.0);
}

TEST(update_new_id_resets_filter) {
  MeterEngine e(16, 32);
  seeded_amiplus(e);
  CHECK_EQ(e.update("10101010", {"30303030", "", "", "amiplus", ""}), "");
  CHECK(std::isnan(e.meter(0).filter.slot[0].ref));
}

TEST(find_normalizes_id) {
  MeterEngine e(16, 32);
  CHECK_EQ(e.add({"10101010", "", "", "amiplus", ""}), "");
  CHECK(e.find("0x1010 1010") != nullptr);
  CHECK(e.find("10101011") == nullptr);
  CHECK(e.find("zz") == nullptr);
}

TEST(driver_manufacturer_from_detection) {
  CHECK_EQ(driver_manufacturer("apator162"), "Apator, Poland");
  CHECK_EQ(driver_manufacturer("amiplus"), "Apator, Poland");
  CHECK_EQ(driver_manufacturer("aventieswm"), "Aventies, Germany");
  CHECK_EQ(driver_manufacturer("nie_ma"), "");
  CHECK_EQ(driver_manufacturer(""), "");
}
