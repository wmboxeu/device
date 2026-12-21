// Prowadzenie historii: stan otwartego dnia w RAM (rekord hopen), zamykanie dni i miesięcy w NVS,
// usuwanie i przenoszenie historii licznika. Czysty C++ (magazyn przez BlobStore, testowany na hoście).
// Wywoływany tylko z głównej pętli.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "blob_store.h"
#include "history.h"

namespace esphome::wmbox {

struct OpenMeter {
  std::string id, unit;
  Triple last = nan_triple();         // ostatni przyjęty stan
  Triple first_day = nan_triple();    // pierwszy odczyt otwartego dnia
  Triple first_month = nan_triple();  // pierwszy odczyt otwartego miesiąca
  bool seen_day{false}, seen_month{false};
};

struct HistoryMeta {
  int32_t last_closed{-1};  // ostatnio zamknięty dzień
  std::array<uint8_t, 2> legacy_done{};  // [0] prąd, [1] woda
  std::array<uint16_t, 2> legacy_days{}, legacy_months{};
};

std::string days_key(const std::string &id);    // "hd" + id
std::string months_key(const std::string &id);  // "hm" + id

class HistoryKeeper {
 public:
  explicit HistoryKeeper(BlobStore &store) : store_(store) {}

  void restore();  // hopen + hmeta; nieczytelne → puste, wpis w logu
  void tick(int32_t today);  // tylko przy poprawnym czasie (numer dnia lokalnego)
  void on_reading(const std::string &id, const std::string &unit, const Reading &state);
  void remove_meter(const std::string &id);
  void rename_meter(const std::string &old_id, const std::string &new_id);
  void flush_open();  // zapis hopen, jeśli się zmienił
  void discard();     // po „Kasuj konfigurację”: koniec zapisów do restartu

  bool load_series(const std::string &id, bool months, Series &out);  // false: brak albo nieczytelny blob
  bool import_series(const std::string &id, const Series &older_days, const Series &older_months,
                     uint16_t &days_added, uint16_t &months_added);
  bool last_state(const std::string &id, std::string &unit, Reading &state);
  const OpenMeter *open_meter(const std::string &id) const;

  bool time_known() const { return this->time_known_; }
  int32_t open_day() const { return this->open_day_; }  // -1: brak
  int32_t open_month() const { return this->open_month_; }
  HistoryMeta &meta() { return this->meta_; }
  bool save_meta();
  // "" albo komunikat po polsku (nie error(): wmbus_common/util.h definiuje makro error)
  const std::string &last_error() const { return this->error_; }

 private:
  OpenMeter *find_(const std::string &id);
  bool close_(OpenMeter &m, bool months, int32_t period, int32_t next_period);
  bool save_open_();
  std::vector<uint8_t> encode_open_() const;
  bool decode_open_(const std::vector<uint8_t> &blob);

  BlobStore &store_;
  std::vector<OpenMeter> open_;
  int32_t open_day_{-1};
  int32_t open_month_{-1};
  bool time_known_{false};
  bool open_dirty_{false};
  bool discarded_{false};
  HistoryMeta meta_;
  std::string error_;
};

}  // namespace esphome::wmbox
