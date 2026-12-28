// Teksty powiadomień ntfy (blob nt_texts): szablony z polami {nazwa} w języku panelu, domyślnie po polsku,
// separator dziesiętny, liczby i jednostki w treści. Panel wysyła tłumaczenia przy zapisie ustawień.
// Czysty C++ (testowany na hoście).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace esphome::wmbox {

inline constexpr uint8_t NT_TEXTS_VERSION = 1;
inline constexpr size_t NT_TEXT_MAX = 200;

// Kolejność bez znaczenia dla NVS (zapis po kluczach); klucze są też nazwami pól w API i w paczkach panelu.
enum class TextId : uint8_t {
  T_SILENT, T_USAGE, T_FLOW, T_ALARM, T_VALUE, T_SUMMARY, T_UPDATE, T_BOOT, T_TEST, T_OK,
  SILENT, SILENT_OK, USAGE_HOUR, USAGE_DAY, USAGE_MONTH, FLOW, FLOW_OK, ALARM, ALARM_OK,
  VALUE_LOW, VALUE_HIGH, VALUE_OK, SUMMARY_LINE, SUMMARY_NONE, UPDATE, BOOT,
  BOOT_POWER, BOOT_BROWNOUT, BOOT_CRASH, BOOT_RESTART, BOOT_OTHER, TEST,
  COUNT_
};
inline constexpr size_t NT_TEXT_COUNT = static_cast<size_t>(TextId::COUNT_);

const char *text_key(TextId id);      // "t_silent", "silent", ...
const char *text_default(TextId id);  // polski tekst
bool text_id(const std::string &key, TextId &out);

struct NtfyTexts {
  std::string lang{"pl"};
  std::string decimal{","};
  std::array<std::string, NT_TEXT_COUNT> text{};  // "" = domyślny
  std::string get(TextId id) const;
};

using TextParams = std::vector<std::pair<std::string, std::string>>;

// Nieznane klucze pomijane, pusty tekst = domyślny. "" albo komunikat (t bez zmian po błędzie).
std::string apply_ntfy_texts(const std::string &lang, const std::string &decimal, const TextParams &texts, NtfyTexts &t);
std::vector<uint8_t> encode_ntfy_texts(const NtfyTexts &t);
bool decode_ntfy_texts(const uint8_t *data, size_t len, NtfyTexts &out);

std::string render_text(const std::string &tpl, const TextParams &params);  // {nazwa} → wartość; nieznane zostają
std::string format_ntfy_number(double v, const std::string &decimal);      // do 3 cyfr znaczących po przecinku
std::string ntfy_unit(const std::string &unit);                             // "m3" → "m³", "kwh" → "kWh"

}  // namespace esphome::wmbox
