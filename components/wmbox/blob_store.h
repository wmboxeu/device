// Interfejs magazynu blobów (NVS na urządzeniu, mapa w pamięci w testach).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace esphome::wmbox {

class BlobStore {
 public:
  virtual ~BlobStore() = default;
  virtual bool load(const std::string &key, std::vector<uint8_t> &out) = 0;  // false: brak klucza lub błąd
  virtual bool save(const std::string &key, const std::vector<uint8_t> &data) = 0;
  virtual bool erase(const std::string &key) = 0;  // true także gdy klucza nie było
};

}  // namespace esphome::wmbox
