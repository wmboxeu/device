// Model konfiguracji wmbox: liczniki i ustawienia, walidacja, zapis binarny do NVS.
// Czysty C++ bez nagłówków ESPHome (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace esphome::wmbox {

inline constexpr uint8_t CONFIG_FORMAT_VERSION = 1;
inline constexpr size_t MAX_NAME_BYTES = 32;
// wynik operacji na nieznanym liczniku (historia, pola HA; API: 404)
inline constexpr const char *NO_SUCH_METER = "Nie ma takiego licznika.";

struct MeterConfig {
  std::string id;              // 8 znaków hex, małe litery
  std::string key;             // "" albo 32 znaki hex, wielkie litery
  std::string name;            // nazwa nadana przez użytkownika
  std::string driver{"auto"};  // "auto" albo nazwa sterownika wmbusmeters
  std::string detected;        // zapamiętany wynik wykrywania ("" gdy brak)
};

struct Settings {
  std::string panel_password;  // "" = panel bez hasła
  std::string ap_password;     // "" = otwarte AP
  bool buzzer{false};          // dźwięk przy odebranej ramce; domyślnie wyłączony
  bool auto_update{false};     // sam instaluje nowszą wersję z wmbox.eu; domyślnie wyłączone
};

// Normalizacja: usuwa spacje, '-', prefiks 0x. false gdy wynik niepoprawny (out bez zmian).
bool normalize_id(const std::string &in, std::string &out);
bool normalize_key(const std::string &in, std::string &out);

// Obcina do max_bytes bajtów, nie rozcinając znaku UTF-8.
std::string clip_utf8(const std::string &s, size_t max_bytes);

// "" = poprawne, inaczej komunikat po polsku.
std::string validate_panel_password(const std::string &pw);
std::string validate_ap_password(const std::string &pw);

std::vector<uint8_t> encode_meters(const std::vector<MeterConfig> &meters);
bool decode_meters(const uint8_t *data, size_t len, std::vector<MeterConfig> &out);
std::vector<uint8_t> encode_settings(const Settings &s);
bool decode_settings(const uint8_t *data, size_t len, Settings &out);

}  // namespace esphome::wmbox
