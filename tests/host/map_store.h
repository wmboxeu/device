// Magazyn blobów w pamięci do testów (zlicza zapisy, umie udawać pełne NVS).
#pragma once

#include <map>
#include <string>
#include <vector>

#include "blob_store.h"

struct MapStore : esphome::wmbox::BlobStore {
  std::map<std::string, std::vector<uint8_t>> data;
  bool fail_saves{false};
  int saves{0};
  std::map<std::string, int> saves_by_key;

  bool load(const std::string &key, std::vector<uint8_t> &out) override {
    auto it = this->data.find(key);
    if (it == this->data.end())
      return false;
    out = it->second;
    return true;
  }
  bool save(const std::string &key, const std::vector<uint8_t> &blob) override {
    this->saves++;
    this->saves_by_key[key]++;
    if (this->fail_saves)
      return false;
    this->data[key] = blob;
    return true;
  }
  bool erase(const std::string &key) override {
    this->data.erase(key);
    return true;
  }
};
