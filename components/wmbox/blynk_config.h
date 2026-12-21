// Ustawienia integracji Blynk (bl_cfg) i wybór pól z nazwami strumieni (bl_sel): walidacja, kodowanie blobów,
// zasady nazw strumieni i adresu przekierowania. Czysty C++ (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ha_fields.h"

namespace esphome::wmbox {

inline constexpr uint8_t BL_CFG_VERSION = 1, BL_SEL_VERSION = 1;
inline constexpr size_t BL_SEL_MAX_BYTES = 8192, BL_MAX_FIELDS = 50, BL_STREAM_MAX = 64;
inline constexpr uint16_t BL_INTERVAL_MIN = 30, BL_INTERVAL_MAX = 3600, BL_INTERVAL_DEFAULT = 60, BL_PORT = 8883;
inline constexpr const char *BL_DEFAULT_SERVER = "blynk.cloud";
inline constexpr const char *BL_TOO_MANY = "Za dużo wybranych pól (najwyżej 50).";

struct BlynkConfig {
  bool enabled{false};
  std::string token;
  std::string server{BL_DEFAULT_SERVER};
  uint16_t interval_s{BL_INTERVAL_DEFAULT};
};

// Dane z panelu: brak klucza (has_* = false) = bez zmian; token "" = usuń.
struct BlynkConfigInput {
  bool enabled{false};
  bool has_token{false};
  std::string token;
  bool has_server{false};
  std::string server;
  bool has_interval{false};
  int32_t interval_s{0};
};

// "" i out (tylko przy sukcesie) albo komunikat po polsku
std::string apply_blynk_config_input(const BlynkConfig &old, const BlynkConfigInput &in, BlynkConfig &out);
bool valid_token(const std::string &t);   // 32 znaki [A-Za-z0-9_-]
bool valid_server(const std::string &s);  // ≤ 64 B, [a-z0-9.-], etykiety niepuste
std::string stream_error(const std::string &trimmed);  // "" albo komunikat
std::string trim_stream(const std::string &s);
std::string stream_key(const std::string &s);  // do porównań: małe litery ASCII i ĄĆĘŁŃÓŚŹŻ
// tylko mqtts://blynk.cloud albo mqtts://<etykiety>.blynk.cloud, opcjonalnie :port (domyślnie 8883)
bool parse_blynk_redirect(const std::string &uri, std::string &host, uint16_t &port);

std::vector<uint8_t> encode_blynk_config(const BlynkConfig &c);
bool decode_blynk_config(const uint8_t *data, size_t len, BlynkConfig &out);

struct BlynkField {
  std::string field;
  FieldKind kind{FieldKind::NUMBER};
  std::string stream;
};
struct BlynkMeterSel {
  std::string meter_id, media, main_field;
  std::vector<BlynkField> fields;
};
using BlynkSelection = std::vector<BlynkMeterSel>;
std::vector<uint8_t> encode_blynk_selection(const BlynkSelection &s);
bool decode_blynk_selection(const uint8_t *data, size_t len, BlynkSelection &out);

struct BlynkTransition {
  bool stop_old{false}, start_new{false};
};
BlynkTransition blynk_transition(const BlynkConfig &old, const BlynkConfig &neu);  // sam odstęp: nic

}  // namespace esphome::wmbox
