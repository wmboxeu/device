#include "nvs_store.h"

#include <nvs.h>

#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.nvs";

bool NvsStore::begin(const char *ns, bool read_only) {
  nvs_handle_t h;
  const esp_err_t err = nvs_open(ns, read_only ? NVS_READONLY : NVS_READWRITE, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    ESP_LOGD(TAG, "Brak przestrzeni '%s'", ns);
    return false;
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_open('%s'): %s", ns, esp_err_to_name(err));
    return false;
  }
  this->handle_ = h;
  this->open_ = true;
  this->read_only_ = read_only;
  return true;
}

bool NvsStore::load(const std::string &key, std::vector<uint8_t> &out) {
  if (!this->open_)
    return false;
  size_t len = 0;
  esp_err_t err = nvs_get_blob(this->handle_, key.c_str(), nullptr, &len);
  if (err == ESP_ERR_NVS_NOT_FOUND)
    return false;
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Odczyt '%s': %s", key.c_str(), esp_err_to_name(err));
    return false;
  }
  out.resize(len);
  err = nvs_get_blob(this->handle_, key.c_str(), out.data(), &len);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Odczyt '%s': %s", key.c_str(), esp_err_to_name(err));
    return false;
  }
  ESP_LOGD(TAG, "Odczytano '%s' (%u B)", key.c_str(), static_cast<unsigned>(len));
  return true;
}

bool NvsStore::save(const std::string &key, const std::vector<uint8_t> &data) {
  if (!this->open_ || this->read_only_)
    return false;
  esp_err_t err = nvs_set_blob(this->handle_, key.c_str(), data.data(), data.size());
  if (err == ESP_OK)
    err = nvs_commit(this->handle_);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Zapis '%s' (%u B): %s", key.c_str(), static_cast<unsigned>(data.size()), esp_err_to_name(err));
    return false;
  }
  ESP_LOGD(TAG, "Zapisano '%s' (%u B)", key.c_str(), static_cast<unsigned>(data.size()));
  return true;
}

bool NvsStore::erase(const std::string &key) {
  if (!this->open_ || this->read_only_)
    return false;
  esp_err_t err = nvs_erase_key(this->handle_, key.c_str());
  if (err == ESP_ERR_NVS_NOT_FOUND)
    return true;
  if (err == ESP_OK)
    err = nvs_commit(this->handle_);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Kasowanie '%s': %s", key.c_str(), esp_err_to_name(err));
    return false;
  }
  return true;
}

bool NvsStore::erase_all() {
  if (!this->open_ || this->read_only_)
    return false;
  esp_err_t err = nvs_erase_all(this->handle_);
  if (err == ESP_OK)
    err = nvs_commit(this->handle_);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Kasowanie: %s", esp_err_to_name(err));
    return false;
  }
  return true;
}

bool NvsStore::stats(size_t &used_entries, size_t &free_entries) {
  nvs_stats_t st;
  if (nvs_get_stats(nullptr, &st) != ESP_OK)
    return false;
  used_entries = st.used_entries;
  free_entries = st.free_entries;
  return true;
}

}  // namespace esphome::wmbox
