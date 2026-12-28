#include "ntfy_texts.h"

#include <cmath>
#include <cstdio>

#include "blob_codec.h"

namespace esphome::wmbox {

namespace {

using blob::put_str;
using blob::put_u8;
using blob::Reader;

struct TextDef {
  const char *key, *def;
};

// w kolejności TextId
constexpr TextDef TEXTS[] = {
    {"t_silent", "Brak telegramów"},
    {"t_usage", "Duże zużycie"},
    {"t_flow", "Możliwy wyciek"},
    {"t_alarm", "Alarm licznika"},
    {"t_value", "Wartość poza zakresem"},
    {"t_summary", "Podsumowanie {date}"},
    {"t_update", "Nowy firmware"},
    {"t_boot", "Ponowne uruchomienie"},
    {"t_test", "Test powiadomień"},
    {"t_ok", "Powrót do normy"},
    {"silent", "{meter}: brak telegramów od {hours} h."},
    {"silent_ok", "{meter}: licznik znowu nadaje (cisza trwała {hours} h)."},
    {"usage_hour", "{meter}: w ostatniej godzinie zużyto {value} {unit} (próg {limit} {unit})."},
    {"usage_day", "{meter}: dziś zużyto już {value} {unit} (próg {limit} {unit})."},
    {"usage_month", "{meter}: w tym miesiącu zużyto już {value} {unit} (próg {limit} {unit})."},
    {"flow", "{meter}: zużycie bez godzinnej przerwy od {hours} h."},
    {"flow_ok", "{meter}: zużycie ustało na co najmniej godzinę."},
    {"alarm", "{meter}: {field} = {value}."},
    {"alarm_ok", "{meter}: {field} = {value}, alarm ustąpił."},
    {"value_low", "{meter}: {field} = {value} {unit}, poniżej {limit} {unit}."},
    {"value_high", "{meter}: {field} = {value} {unit}, powyżej {limit} {unit}."},
    {"value_ok", "{meter}: {field} = {value} {unit}, znowu w zakresie."},
    {"summary_line", "{meter}: wczoraj {value} {unit}, w tym miesiącu {month} {unit}"},
    {"summary_none", "{meter}: brak danych"},
    {"update", "Dostępna jest wersja {version} (zainstalowana: {current})."},
    {"boot", "Urządzenie uruchomiło się ponownie: {reason}."},
    {"boot_power", "włączenie zasilania"},
    {"boot_brownout", "spadek napięcia zasilania"},
    {"boot_crash", "błąd programu lub watchdog"},
    {"boot_restart", "restart programowy lub aktualizacja"},
    {"boot_other", "inna przyczyna"},
    {"test", "Powiadomienia z wmbox działają."},
};
static_assert(sizeof(TEXTS) / sizeof(TEXTS[0]) == NT_TEXT_COUNT, "TEXTS i TextId muszą się zgadzać");

const char *const BAD_TEXTS = "Niepoprawne teksty powiadomień.";

// poprawny UTF-8 bez znaków sterujących
bool text_ok(const std::string &s) {
  if (s.size() > NT_TEXT_MAX)
    return false;
  size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c < 0x20 || c == 0x7F)
      return false;
    const size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    if (len == 0 || i + len > s.size())
      return false;
    for (size_t k = 1; k < len; k++) {
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80)
        return false;
    }
    i += len;
  }
  return true;
}

bool lang_ok(const std::string &l) { return l.size() == 2 && l[0] >= 'a' && l[0] <= 'z' && l[1] >= 'a' && l[1] <= 'z'; }
bool decimal_ok(const std::string &d) { return d == "," || d == "."; }

}  // namespace

const char *text_key(TextId id) {
  const auto i = static_cast<size_t>(id);
  return i < NT_TEXT_COUNT ? TEXTS[i].key : "";
}

const char *text_default(TextId id) {
  const auto i = static_cast<size_t>(id);
  return i < NT_TEXT_COUNT ? TEXTS[i].def : "";
}

bool text_id(const std::string &key, TextId &out) {
  for (size_t i = 0; i < NT_TEXT_COUNT; i++) {
    if (key == TEXTS[i].key) {
      out = static_cast<TextId>(i);
      return true;
    }
  }
  return false;
}

std::string NtfyTexts::get(TextId id) const {
  const auto i = static_cast<size_t>(id);
  if (i >= NT_TEXT_COUNT)
    return "";
  return this->text[i].empty() ? TEXTS[i].def : this->text[i];
}

std::string apply_ntfy_texts(const std::string &lang, const std::string &decimal, const TextParams &texts,
                             NtfyTexts &t) {
  if (!lang_ok(lang) || !decimal_ok(decimal))
    return BAD_TEXTS;
  NtfyTexts n;
  n.lang = lang;
  n.decimal = decimal;
  for (const auto &kv : texts) {
    TextId id;
    if (!text_id(kv.first, id))
      continue;  // tekst z nowszego panelu
    if (!text_ok(kv.second))
      return BAD_TEXTS;
    n.text[static_cast<size_t>(id)] = kv.second;
  }
  t = std::move(n);
  return "";
}

std::vector<uint8_t> encode_ntfy_texts(const NtfyTexts &t) {
  std::vector<uint8_t> out;
  put_u8(out, NT_TEXTS_VERSION);
  put_str(out, t.lang);
  put_str(out, t.decimal);
  uint8_t n = 0;
  for (const auto &s : t.text)
    n += s.empty() ? 0 : 1;
  put_u8(out, n);
  for (size_t i = 0; i < NT_TEXT_COUNT; i++) {
    if (t.text[i].empty())
      continue;
    put_str(out, TEXTS[i].key);
    put_str(out, t.text[i]);
  }
  return out;
}

bool decode_ntfy_texts(const uint8_t *data, size_t len, NtfyTexts &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, n;
  NtfyTexts t;
  if (!r.u8(version) || version != NT_TEXTS_VERSION || !r.str(t.lang) || !r.str(t.decimal) || !r.u8(n))
    return false;
  for (uint8_t i = 0; i < n; i++) {
    std::string key, text;
    if (!r.str(key) || !r.str(text))
      return false;
    TextId id;
    if (text_id(key, id))
      t.text[static_cast<size_t>(id)] = std::move(text);
  }
  if (!r.at_end() || !lang_ok(t.lang) || !decimal_ok(t.decimal))
    return false;
  out = std::move(t);
  return true;
}

std::string render_text(const std::string &tpl, const TextParams &params) {
  std::string out;
  out.reserve(tpl.size() + 32);
  size_t i = 0;
  while (i < tpl.size()) {
    if (tpl[i] == '{') {
      const size_t end = tpl.find('}', i + 1);
      if (end != std::string::npos) {
        const std::string name = tpl.substr(i + 1, end - i - 1);
        bool found = false;
        for (const auto &p : params) {
          if (p.first == name) {
            out += p.second;
            found = true;
            break;
          }
        }
        if (found) {
          i = end + 1;
          continue;
        }
      }
    }
    out.push_back(tpl[i]);
    i++;
  }
  return out;
}

std::string format_ntfy_number(double v, const std::string &decimal) {
  if (!std::isfinite(v))
    return "?";
  const double a = std::fabs(v);
  const int decimals = a >= 100 ? 0 : a >= 10 ? 2 : 3;
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
  std::string s(buf);
  if (s.find('.') != std::string::npos) {
    while (s.back() == '0')
      s.pop_back();
    if (s.back() == '.')
      s.pop_back();
  }
  if (s == "-0")
    s = "0";
  const size_t dot = s.find('.');
  if (dot != std::string::npos)
    s.replace(dot, 1, decimal);
  return s;
}

std::string ntfy_unit(const std::string &u) {
  static const std::pair<const char *, const char *> UNITS[] = {
      {"m3", "m³"}, {"kwh", "kWh"}, {"mwh", "MWh"}, {"gj", "GJ"}, {"l", "L"},   {"w", "W"},  {"kw", "kW"},
      {"c", "°C"},  {"v", "V"},     {"a", "A"},     {"hz", "Hz"}, {"m3h", "m³/h"}, {"hca", ""}, {"bar", "bar"},
  };
  for (const auto &p : UNITS) {
    if (u == p.first)
      return p.second;
  }
  return u;
}

}  // namespace esphome::wmbox
