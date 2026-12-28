#include "integrations_config.h"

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

const char *const PORT_MSG = "Port musi być liczbą od 1 do 65535.";

std::string ascii_lower(std::string s) {
  for (char &c : s) {
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

}  // namespace

bool valid_prefix(const std::string &p) {
  if (p.empty() || p.size() > 32 || p.front() == '/' || p.back() == '/')
    return false;
  for (char c : p) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                    c == '-' || c == '/';
    if (!ok)
      return false;
  }
  return true;
}

bool valid_entity_id(const std::string &e) {
  if (e.empty())
    return true;
  static const std::string kDomain = "sensor.";
  if (e.size() > 64 || e.compare(0, kDomain.size(), kDomain) != 0 || e.size() == kDomain.size())
    return false;
  const std::string name = e.substr(kDomain.size());
  if (name.front() == '_' || name.back() == '_' || name.find("__") != std::string::npos)
    return false;
  for (char c : name) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    if (!ok)
      return false;
  }
  return true;
}

std::string validate_ha_config(const HaConfig &c) {
  if (c.enabled && c.host.empty())
    return "Podaj adres brokera.";
  if (c.host.find_first_of("/: ") != std::string::npos)
    return "Podaj sam adres brokera, bez mqtt:// i portu.";
  if (c.host.size() > 64)
    return "Adres brokera może mieć najwyżej 64 znaki.";
  if (c.port == 0)
    return PORT_MSG;
  if (c.user.size() > 64)
    return "Użytkownik może mieć najwyżej 64 znaki.";
  if (c.password.size() > 64)
    return "Hasło może mieć najwyżej 64 znaki.";
  if (!valid_prefix(c.prefix))
    return "Prefiks wykrywania: litery, cyfry, _, - i /, bez / na początku i na końcu, najwyżej 32 znaki.";
  return "";
}

std::string apply_ha_config_input(const HaConfig &old, const HaConfigInput &in, HaConfig &out) {
  if (in.port < 1 || in.port > 65535)
    return PORT_MSG;
  HaConfig c;
  c.enabled = in.enabled;
  c.host = trim(in.host);
  c.port = static_cast<uint16_t>(in.port);
  c.user = in.user;
  // zapisane hasło idzie tylko do brokera, dla którego je wpisano (adres bez wielkości liter i port)
  const bool same_broker = ascii_lower(c.host) == ascii_lower(old.host) && c.port == old.port;
  if (!in.has_password && !old.password.empty() && !same_broker)
    return "Po zmianie brokera wpisz ponownie hasło.";
  c.password = in.has_password ? in.password : old.password;
  c.prefix = in.has_prefix ? in.prefix : old.prefix;
  std::string err = validate_ha_config(c);
  if (err.empty())
    out = std::move(c);
  return err;
}

std::vector<uint8_t> encode_ha_config(const HaConfig &c) {
  std::vector<uint8_t> out;
  put_u8(out, HA_CFG_VERSION);
  put_u8(out, c.enabled ? 1 : 0);
  put_str(out, c.host);
  put_u16(out, c.port);
  put_str(out, c.user);
  put_str(out, c.password);
  put_str(out, c.prefix);
  return out;
}

bool decode_ha_config(const uint8_t *data, size_t len, HaConfig &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, enabled;
  HaConfig c;
  if (!r.u8(version) || version != HA_CFG_VERSION || !r.u8(enabled) || enabled > 1 || !r.str(c.host) ||
      !r.u16(c.port) || !r.str(c.user) || !r.str(c.password) || !r.str(c.prefix) || !r.at_end())
    return false;
  c.enabled = enabled == 1;
  out = std::move(c);
  return true;
}

std::vector<uint8_t> encode_ha_selection(const HaSelection &s) {
  std::vector<uint8_t> out;
  put_u8(out, HA_SEL_VERSION);
  const size_t meters = std::min<size_t>(s.size(), 255);
  put_u8(out, static_cast<uint8_t>(meters));
  for (size_t i = 0; i < meters; i++) {
    const MeterSelection &m = s[i];
    put_str(out, m.meter_id);
    put_str(out, m.media);
    put_str(out, m.main_field);
    const size_t n = std::min<size_t>(m.fields.size(), 255);
    put_u8(out, static_cast<uint8_t>(n));
    for (size_t j = 0; j < n; j++) {
      put_str(out, m.fields[j].field);
      put_u8(out, static_cast<uint8_t>(m.fields[j].kind));
      put_str(out, m.fields[j].entity_id);
    }
  }
  return out;
}

bool decode_ha_selection(const uint8_t *data, size_t len, HaSelection &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, meters;
  if (!r.u8(version) || version != HA_SEL_VERSION || !r.u8(meters))
    return false;
  HaSelection s(meters);
  for (auto &m : s) {
    uint8_t n;
    if (!r.str(m.meter_id) || !r.str(m.media) || !r.str(m.main_field) || !r.u8(n))
      return false;
    m.fields.resize(n);
    for (auto &f : m.fields) {
      uint8_t kind;
      if (!r.str(f.field) || !r.u8(kind) || kind > 1 || !r.str(f.entity_id))
        return false;
      f.kind = static_cast<FieldKind>(kind);
    }
  }
  if (!r.at_end())
    return false;
  out = std::move(s);
  return true;
}

HaTransition ha_transition(const HaConfig &old, const HaConfig &neu) {
  const bool conn = old.host != neu.host || old.port != neu.port || old.user != neu.user || old.password != neu.password;
  const bool pfx = old.prefix != neu.prefix;
  HaTransition t;
  t.stop_old = old.enabled && (!neu.enabled || conn || pfx);
  t.start_new = neu.enabled && (!old.enabled || conn || pfx);
  t.clean_old_prefix = old.enabled && neu.enabled && !conn && pfx;
  return t;
}

void link_on_event(HaLinkStatus &s, LinkEventKind e, LinkError err, uint32_t now_ms) {
  LinkState state = s.state;
  LinkError error = s.error;
  switch (e) {
    case LinkEventKind::STARTED:
      state = LinkState::CONNECTING;
      error = LinkError::NONE;
      break;
    case LinkEventKind::CONNECTED:
      state = LinkState::CONNECTED;
      error = LinkError::NONE;
      break;
    case LinkEventKind::FAILED:
      state = LinkState::FAILED;
      error = err;
      break;
    case LinkEventKind::DISCONNECTED:
      if (state == LinkState::CONNECTED)
        state = LinkState::CONNECTING;
      break;
    case LinkEventKind::STOPPED:
      state = LinkState::OFF;
      error = LinkError::NONE;
      break;
  }
  if (state != s.state || error != s.error)
    s.since_ms = now_ms;
  s.state = state;
  s.error = error;
}

const char *link_state_name(LinkState s) {
  switch (s) {
    case LinkState::OFF:
      return "off";
    case LinkState::CONNECTING:
      return "connecting";
    case LinkState::CONNECTED:
      return "connected";
    case LinkState::FAILED:
      return "error";
  }
  return "off";
}

const char *link_error_text(LinkError e) {
  switch (e) {
    case LinkError::NONE:
      return "";
    case LinkError::UNKNOWN_HOST:
      return "nieznany adres";
    case LinkError::REFUSED:
      return "odmowa połączenia";
    case LinkError::AUTH:
      return "złe hasło lub brak uprawnień";
    case LinkError::NO_ANSWER:
      return "brak odpowiedzi";
    case LinkError::TLS:
      return "błąd połączenia szyfrowanego";
    case LinkError::REJECTED:
      return "broker odrzucił połączenie";
  }
  return "";
}

}  // namespace esphome::wmbox
