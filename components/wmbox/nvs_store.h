// Bloby w NVS (partycja "nvs"): przestrzeń "wmbox" do zapisu, "esphome" (stary firmware) tylko do odczytu.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "blob_store.h"

namespace esphome::wmbox {

class NvsStore : public BlobStore {
 public:
  bool begin(const char *ns = "wmbox", bool read_only = false);  // false: brak przestrzeni lub błąd
  bool load(const std::string &key, std::vector<uint8_t> &out) override;
  bool save(const std::string &key, const std::vector<uint8_t> &data) override;  // false też przy read_only
  bool erase(const std::string &key) override;                                   // brak klucza = sukces
  bool erase_all();
  static bool stats(size_t &used_entries, size_t &free_entries);  // nvs_get_stats dla partycji "nvs"

 private:
  uint32_t handle_{0};
  bool open_{false};
  bool read_only_{false};
};

}  // namespace esphome::wmbox
