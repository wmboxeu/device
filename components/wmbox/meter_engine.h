// Silnik liczników: lista liczników w trakcie działania, wykrywanie sterownika,
// dekodowanie telegramów (wmbusmeters) i lista „Wykryte w pobliżu”.
// Czysty C++ (bez ESPHome poza biblioteką wmbus_common). Wywoływany tylko z jednego wątku.
#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "config.h"
#include "reading_filter.h"

class Meter;  // wmbusmeters (przestrzeń globalna)
struct AboutTelegram;
struct Telegram;
struct Address;

namespace esphome::wmbox {

enum class MeterStatus { WAITING, OK, UNKNOWN_DRIVER, DECRYPT_ERROR, NO_DRIVER, NO_MEMORY };
const char *status_name(MeterStatus s);  // "waiting","ok","unknown_driver","decrypt_error","no_driver","no_memory"

struct MeterState {
  MeterConfig cfg;
  MeterStatus status{MeterStatus::WAITING};
  std::string driver_in_use;
  bool key_auto{false};     // klucz dobrany automatycznie z listy domyślnych (nie podany przez użytkownika)
  std::string fields_json;  // obiekt JSON z printMeter, "" gdy brak
  std::string main_name, main_unit;
  double main_value{NAN};
  std::string media;
  int rssi{0};
  uint32_t last_seen_s{0};
  uint32_t telegrams{0};
  std::string hint, analyze_hex;  // dla UNKNOWN_DRIVER
  Reading tracked = no_reading();  // przyjęte przez filtr: główna, T1, T2 (displayUnit pola głównego)
  ReadingFilter filter;
};

struct NearbyEntry {
  std::string id, mfct, media, suggested;
  int version{0};
  int rssi{0};
  uint32_t last_seen_s{0};
  uint32_t count{0};
  bool encrypted{false};
  bool configured{false};
};

class MeterEngine {
 public:
  MeterEngine(size_t max_meters, size_t max_nearby);
  ~MeterEngine();

  void load(const std::vector<MeterConfig> &cfgs);
  std::string add(MeterConfig cfg);
  std::string update(const std::string &id, MeterConfig cfg);
  std::string remove(const std::string &id);
  std::vector<MeterConfig> configs() const;
  bool take_dirty();

  // Licznik wmbusmeters zajmuje kilka-kilkanaście kB: nowy obiekt powstaje tylko, gdy free_bytes() >= reserve.
  // Bez strażnika (domyślnie) pamięć nie jest sprawdzana.
  void set_memory_guard(std::function<size_t()> free_bytes, size_t reserve) {
    this->free_bytes_ = std::move(free_bytes);
    this->reserve_ = reserve;
  }

  const MeterState *handle_frame(std::vector<uint8_t> &frame, int rssi, uint32_t now_s);

  // Automatyczne próbowanie kluczy domyślnych, gdy licznik jest zaszyfrowany, a klucz pusty (domyślnie włączone).
  void set_auto_default_keys(bool on) { this->auto_default_keys_ = on; }
  // Dodatkowi kandydaci kluczy (32 znaki hex) próbowani przed listą wbudowaną — używane przez testy.
  void set_extra_key_candidates(std::vector<std::string> keys) { this->extra_key_candidates_ = std::move(keys); }

  const MeterState *find(const std::string &id) const;  // normalizuje ID; nullptr gdy brak
  // Odniesienie filtra po restarcie (stan z historii); false dla nieznanego ID.
  bool seed_filter(const std::string &id, const std::string &unit, const Reading &ref);

  size_t meter_count() const { return this->slots_.size(); }
  const MeterState &meter(size_t i) const { return this->slots_[i].state; }
  size_t max_meters() const { return this->max_meters_; }
  const std::vector<NearbyEntry> &nearby() const { return this->nearby_; }
  uint32_t frames_total() const { return this->frames_total_; }
  int last_rssi() const { return this->last_rssi_; }

 private:
  struct Slot {
    MeterState state;
    std::shared_ptr<::Meter> meter;
  };

  // Normalizuje cfg w miejscu; "" gdy poprawne. self_id: ID edytowanego licznika (pomijany przy duplikatach).
  std::string validate_(MeterConfig &cfg, const std::string *self_id) const;
  Slot *find_(const std::string &id);
  void create_meter_(Slot &slot);
  // Próbuje kluczy domyślnych (i dodatkowych z testów) na zaszyfrowanej ramce. Po trafieniu ustawia
  // out/ok na udane parsowanie, zapisuje klucz w slot.state.cfg.key, oznacza key_auto i dirty_.
  bool try_default_keys_(Slot &slot, AboutTelegram &about, std::vector<uint8_t> &frame,
                         std::vector<Address> &addresses, bool &id_match, Telegram &out, bool &ok);
  void set_configured_(const std::string &id, bool configured);
  bool memory_low_() const { return this->free_bytes_ && this->free_bytes_() < this->reserve_; }

  size_t max_meters_;
  size_t max_nearby_;
  std::vector<Slot> slots_;
  std::vector<NearbyEntry> nearby_;
  bool dirty_{false};
  bool auto_default_keys_{true};
  std::vector<std::string> extra_key_candidates_;
  uint32_t frames_total_{0};
  int last_rssi_{0};
  std::function<size_t()> free_bytes_;
  size_t reserve_{0};
};

}  // namespace esphome::wmbox
