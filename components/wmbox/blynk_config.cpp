#include "blynk_config.h"

#include <algorithm>

#include "blob_codec.h"

namespace esphome::wmbox {

namespace {

using blob::put_str;
using blob::put_u16;
using blob::put_u8;
using blob::Reader;

std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos)
    return "";
  const size_t b = s.find_last_not_of(" \t");
  return s.substr(a, b - a + 1);
}

std::string ascii_lower(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  return s;
}

// poprawny UTF-8 (bez znaków sterujących C0 i DEL)
bool clean_utf8(const std::string &s) {
  size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<uint8_t>(s[i]);
    size_t n;
    if (c < 0x20 || c == 0x7F)
      return false;
    if (c < 0x80)
      n = 1;
    else if (c >= 0xC2 && c <= 0xDF)
      n = 2;
    else if (c >= 0xE0 && c <= 0xEF)
      n = 3;
    else if (c >= 0xF0 && c <= 0xF4)
      n = 4;
    else
      return false;
    if (i + n > s.size())
      return false;
    for (size_t k = 1; k < n; k++)
      if ((static_cast<uint8_t>(s[i + k]) & 0xC0) != 0x80)
        return false;
    i += n;
  }
  return true;
}

const char *const INTERVAL_MSG = "Odstęp musi być od 30 do 3600 s.";

}  // namespace

bool valid_token(const std::string &t) {
  if (t.size() != 32)
    return false;
  for (char c : t) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok)
      return false;
  }
  return true;
}

bool valid_server(const std::string &s) {
  if (s.empty() || s.size() > 64 || s.front() == '.' || s.back() == '.' || s.find("..") != std::string::npos)
    return false;
  for (char c : s) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
    if (!ok)
      return false;
  }
  return true;
}

std::string apply_blynk_config_input(const BlynkConfig &old, const BlynkConfigInput &in, BlynkConfig &out) {
  BlynkConfig c;
  c.enabled = in.enabled;
  c.token = in.has_token ? trim(in.token) : old.token;
  if (in.has_server) {
    c.server = ascii_lower(trim(in.server));
    if (c.server.empty())
      c.server = BL_DEFAULT_SERVER;
  } else {
    c.server = old.server;
  }
  // zapisany token idzie tylko na serwer, dla którego go wpisano (przekierowanie Blynka tego nie zmienia)
  if (!in.has_token && !old.token.empty() && c.server != old.server)
    return "Po zmianie serwera Blynka wpisz ponownie token.";
  if (in.has_interval) {
    if (in.interval_s < BL_INTERVAL_MIN || in.interval_s > BL_INTERVAL_MAX)
      return INTERVAL_MSG;
    c.interval_s = static_cast<uint16_t>(in.interval_s);
  } else {
    c.interval_s = old.interval_s;
  }
  if (!c.token.empty() && !valid_token(c.token))
    return "Token Blynka ma 32 znaki: litery, cyfry, - i _.";
  if (!valid_server(c.server))
    return "Zły adres serwera Blynka.";
  if (c.enabled && c.token.empty())
    return "Podaj token Blynka.";
  out = std::move(c);
  return "";
}

std::string trim_stream(const std::string &s) { return trim(s); }

std::string stream_error(const std::string &trimmed) {
  if (trimmed.empty())
    return "Wpisz nazwę strumienia.";
  if (trimmed.size() > BL_STREAM_MAX)
    return "Nazwa strumienia może mieć najwyżej 64 bajty.";
  if (!clean_utf8(trimmed))
    return "Nazwa strumienia zawiera niedozwolone znaki.";
  return "";
}

std::string stream_key(const std::string &s) {
  // wielkie polskie litery w UTF-8 (2 bajty) → małe
  static const struct {
    uint8_t a, b, la, lb;
  } kPolish[] = {{0xC4, 0x84, 0xC4, 0x85}, {0xC4, 0x86, 0xC4, 0x87}, {0xC4, 0x98, 0xC4, 0x99},
                 {0xC5, 0x81, 0xC5, 0x82}, {0xC5, 0x83, 0xC5, 0x84}, {0xC3, 0x93, 0xC3, 0xB3},
                 {0xC5, 0x9A, 0xC5, 0x9B}, {0xC5, 0xB9, 0xC5, 0xBA}, {0xC5, 0xBB, 0xC5, 0xBC}};
  std::string out = ascii_lower(s);
  for (size_t i = 0; i + 1 < out.size(); i++) {
    for (const auto &p : kPolish) {
      if (static_cast<uint8_t>(out[i]) == p.a && static_cast<uint8_t>(out[i + 1]) == p.b) {
        out[i] = static_cast<char>(p.la);
        out[i + 1] = static_cast<char>(p.lb);
        i++;
        break;
      }
    }
  }
  return out;
}

bool parse_blynk_redirect(const std::string &uri, std::string &host, uint16_t &port) {
  static const std::string kScheme = "mqtts://", kDomain = "blynk.cloud";
  if (uri.compare(0, kScheme.size(), kScheme) != 0)
    return false;
  std::string rest = uri.substr(kScheme.size());
  if (!rest.empty() && rest.back() == '/')
    rest.pop_back();
  std::string h = rest;
  uint32_t p = BL_PORT;
  const size_t colon = rest.find(':');
  if (colon != std::string::npos) {
    h = rest.substr(0, colon);
    const std::string digits = rest.substr(colon + 1);
    if (digits.empty() || digits.size() > 5)
      return false;
    p = 0;
    for (char c : digits) {
      if (c < '0' || c > '9')
        return false;
      p = p * 10 + static_cast<uint32_t>(c - '0');
    }
    if (p == 0 || p > 65535)
      return false;
  }
  h = ascii_lower(h);
  if (!valid_server(h))
    return false;
  const bool exact = h == kDomain;
  const bool sub = h.size() > kDomain.size() + 1 && h.compare(h.size() - kDomain.size(), kDomain.size(), kDomain) == 0 &&
                   h[h.size() - kDomain.size() - 1] == '.';
  if (!exact && !sub)
    return false;
  host = h;
  port = static_cast<uint16_t>(p);
  return true;
}

std::vector<uint8_t> encode_blynk_config(const BlynkConfig &c) {
  std::vector<uint8_t> out;
  put_u8(out, BL_CFG_VERSION);
  put_u8(out, c.enabled ? 1 : 0);
  put_str(out, c.token);
  put_str(out, c.server);
  put_u16(out, c.interval_s);
  return out;
}

bool decode_blynk_config(const uint8_t *data, size_t len, BlynkConfig &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, enabled;
  BlynkConfig c;
  if (!r.u8(version) || version != BL_CFG_VERSION || !r.u8(enabled) || enabled > 1 || !r.str(c.token) ||
      !r.str(c.server) || !r.u16(c.interval_s) || !r.at_end())
    return false;
  if ((!c.token.empty() && !valid_token(c.token)) || !valid_server(c.server) || c.interval_s < BL_INTERVAL_MIN ||
      c.interval_s > BL_INTERVAL_MAX)
    return false;
  c.enabled = enabled == 1 && !c.token.empty();
  out = std::move(c);
  return true;
}

std::vector<uint8_t> encode_blynk_selection(const BlynkSelection &s) {
  std::vector<uint8_t> out;
  put_u8(out, BL_SEL_VERSION);
  const size_t meters = std::min<size_t>(s.size(), 255);
  put_u8(out, static_cast<uint8_t>(meters));
  for (size_t i = 0; i < meters; i++) {
    const BlynkMeterSel &m = s[i];
    put_str(out, m.meter_id);
    put_str(out, m.media);
    put_str(out, m.main_field);
    const size_t n = std::min<size_t>(m.fields.size(), 255);
    put_u8(out, static_cast<uint8_t>(n));
    for (size_t j = 0; j < n; j++) {
      put_str(out, m.fields[j].field);
      put_u8(out, static_cast<uint8_t>(m.fields[j].kind));
      put_str(out, m.fields[j].stream);
    }
  }
  return out;
}

bool decode_blynk_selection(const uint8_t *data, size_t len, BlynkSelection &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, meters;
  if (!r.u8(version) || version != BL_SEL_VERSION || !r.u8(meters))
    return false;
  BlynkSelection s(meters);
  for (auto &m : s) {
    uint8_t n;
    if (!r.str(m.meter_id) || !r.str(m.media) || !r.str(m.main_field) || !r.u8(n))
      return false;
    m.fields.resize(n);
    for (auto &f : m.fields) {
      uint8_t kind;
      if (!r.str(f.field) || !r.u8(kind) || kind > 1 || !r.str(f.stream))
        return false;
      f.kind = static_cast<FieldKind>(kind);
    }
  }
  if (!r.at_end())
    return false;
  out = std::move(s);
  return true;
}

BlynkTransition blynk_transition(const BlynkConfig &old, const BlynkConfig &neu) {
  const bool conn = old.token != neu.token || old.server != neu.server;
  BlynkTransition t;
  t.stop_old = old.enabled && (!neu.enabled || conn);
  t.start_new = neu.enabled && (!old.enabled || conn);
  return t;
}

}  // namespace esphome::wmbox
