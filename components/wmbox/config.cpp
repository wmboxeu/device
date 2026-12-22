#include "config.h"

#include <algorithm>
#include <cctype>

namespace esphome::wmbox {

namespace {

// Usuwa spacje i '-' oraz prefiks 0x/0X; zwraca false, gdy zostały znaki spoza hex.
bool clean_hex(const std::string &in, std::string &hex) {
  std::string s;
  s.reserve(in.size());
  for (char c : in) {
    if (c == ' ' || c == '-' || c == '\t')
      continue;
    s.push_back(c);
  }
  if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
    s.erase(0, 2);
  for (char c : s) {
    if (!std::isxdigit(static_cast<unsigned char>(c)))
      return false;
  }
  hex = s;
  return true;
}

void put_str(std::vector<uint8_t> &out, const std::string &s) {
  const size_t len = std::min<size_t>(s.size(), 255);
  out.push_back(static_cast<uint8_t>(len));
  out.insert(out.end(), s.begin(), s.begin() + len);
}

class Reader {
 public:
  Reader(const uint8_t *data, size_t len) : data_(data), len_(len) {}
  bool u8(uint8_t &v) {
    if (pos_ >= len_)
      return false;
    v = data_[pos_++];
    return true;
  }
  bool str(std::string &s) {
    uint8_t n;
    if (!u8(n) || len_ - pos_ < n)
      return false;
    s.assign(reinterpret_cast<const char *>(data_ + pos_), n);
    pos_ += n;
    return true;
  }
  bool at_end() const { return pos_ == len_; }

 private:
  const uint8_t *data_;
  size_t len_;
  size_t pos_{0};
};

}  // namespace

bool normalize_id(const std::string &in, std::string &out) {
  std::string hex;
  if (!clean_hex(in, hex) || hex.size() != 8)
    return false;
  std::transform(hex.begin(), hex.end(), hex.begin(), [](unsigned char c) { return std::tolower(c); });
  out = hex;
  return true;
}

bool normalize_key(const std::string &in, std::string &out) {
  std::string hex;
  if (!clean_hex(in, hex))
    return false;
  if (!hex.empty() && hex.size() != 32)
    return false;
  std::transform(hex.begin(), hex.end(), hex.begin(), [](unsigned char c) { return std::toupper(c); });
  out = hex;
  return true;
}

std::string clip_utf8(const std::string &s, size_t max_bytes) {
  if (s.size() <= max_bytes)
    return s;
  size_t end = max_bytes;
  // cofnij się, jeśli bajt na granicy jest kontynuacją znaku (10xxxxxx)
  while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80)
    end--;
  return s.substr(0, end);
}

std::string validate_panel_password(const std::string &pw) {
  if (pw.size() < 6 || pw.size() > 64)
    return "Hasło panelu musi mieć od 6 do 64 znaków.";
  return "";
}

std::string validate_ap_password(const std::string &pw) {
  if (!pw.empty() && (pw.size() < 8 || pw.size() > 63))
    return "Hasło AP musi być puste albo mieć od 8 do 63 znaków.";
  return "";
}

std::vector<uint8_t> encode_meters(const std::vector<MeterConfig> &meters) {
  std::vector<uint8_t> out;
  out.push_back(CONFIG_FORMAT_VERSION);
  out.push_back(static_cast<uint8_t>(std::min<size_t>(meters.size(), 255)));
  size_t n = 0;
  for (const auto &m : meters) {
    if (n++ == 255)
      break;
    put_str(out, m.id);
    put_str(out, m.key);
    put_str(out, m.name);
    put_str(out, m.driver);
    put_str(out, m.detected);
  }
  return out;
}

bool decode_meters(const uint8_t *data, size_t len, std::vector<MeterConfig> &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, count;
  if (!r.u8(version) || version != CONFIG_FORMAT_VERSION || !r.u8(count))
    return false;
  std::vector<MeterConfig> meters(count);
  for (auto &m : meters) {
    if (!r.str(m.id) || !r.str(m.key) || !r.str(m.name) || !r.str(m.driver) || !r.str(m.detected))
      return false;
  }
  if (!r.at_end())
    return false;
  out = std::move(meters);
  return true;
}

std::vector<uint8_t> encode_settings(const Settings &s) {
  std::vector<uint8_t> out;
  out.push_back(CONFIG_FORMAT_VERSION);
  put_str(out, s.panel_password);
  put_str(out, s.ap_password);
  out.push_back(s.buzzer ? 1 : 0);
  out.push_back(s.auto_update ? 1 : 0);
  return out;
}

bool decode_settings(const uint8_t *data, size_t len, Settings &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version;
  Settings s;
  if (!r.u8(version) || version != CONFIG_FORMAT_VERSION || !r.str(s.panel_password) || !r.str(s.ap_password))
    return false;
  // bajt buzzera doszedł później: starszy zapis go nie ma (buzzer wyłączony)
  if (!r.at_end()) {
    uint8_t b;
    if (!r.u8(b) || b > 1)
      return false;
    s.buzzer = b == 1;
    // bajt aktualizacji automatycznej doszedł jeszcze później
    if (!r.at_end()) {
      uint8_t a;
      if (!r.u8(a) || a > 1 || !r.at_end())
        return false;
      s.auto_update = a == 1;
    }
  }
  out = std::move(s);
  return true;
}

}  // namespace esphome::wmbox
