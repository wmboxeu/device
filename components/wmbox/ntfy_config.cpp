#include "ntfy_config.h"

#include <algorithm>
#include <cstring>

#include "blob_codec.h"
#include "config.h"

namespace esphome::wmbox {

namespace {

using blob::put_str;
using blob::put_u16;
using blob::put_u8;
using blob::Reader;

constexpr size_t SERVER_MAX = 96;

std::string trim(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos)
    return "";
  const size_t b = s.find_last_not_of(" \t");
  return s.substr(a, b - a + 1);
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool host_ok(const std::string &h) {
  if (h.empty() || h.front() == '.' || h.back() == '.' || h.find("..") != std::string::npos)
    return false;
  for (char c : h) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-'))
      return false;
  }
  return true;
}

bool port_ok(const std::string &p) {
  if (p.empty() || p.size() > 5)
    return false;
  uint32_t v = 0;
  for (char c : p) {
    if (c < '0' || c > '9')
      return false;
    v = v * 10 + static_cast<uint32_t>(c - '0');
  }
  return v >= 1 && v <= 65535;
}

bool path_ok(const std::string &p) {
  for (char c : p) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' ||
                    c == '-' || c == '_' || c == '.' || c == '~';
    if (!ok)
      return false;
  }
  return p.find("//") == std::string::npos;
}

void put_f64(std::vector<uint8_t> &out, double v) {
  uint64_t bits;
  std::memcpy(&bits, &v, sizeof(bits));
  for (int i = 0; i < 8; i++)
    out.push_back(static_cast<uint8_t>(bits >> (8 * i)));
}

bool get_f64(Reader &r, double &v) {
  uint64_t bits = 0;
  for (int i = 0; i < 8; i++) {
    uint8_t b;
    if (!r.u8(b))
      return false;
    bits |= static_cast<uint64_t>(b) << (8 * i);
  }
  std::memcpy(&v, &bits, sizeof(v));
  return true;
}

constexpr const char *KIND_NAMES[] = {"silent", "usage", "flow", "alarm", "value", "summary", "update", "boot"};
constexpr const char *PERIOD_NAMES[] = {"hour", "day", "month"};
constexpr uint8_t KIND_COUNT = sizeof(KIND_NAMES) / sizeof(KIND_NAMES[0]);
constexpr uint8_t PERIOD_COUNT = sizeof(PERIOD_NAMES) / sizeof(PERIOD_NAMES[0]);

bool meter_optional(RuleKind k) { return k == RuleKind::SILENT || k == RuleKind::ALARM || k == RuleKind::SUMMARY; }
bool device_rule(RuleKind k) { return k == RuleKind::UPDATE || k == RuleKind::BOOT; }

std::string check_rule(NtfyRule &r, const std::vector<std::string> &meter_ids) {
  if (r.priority < 1 || r.priority > 5)
    return "Priorytet musi być od 1 do 5.";
  if (device_rule(r.kind)) {
    r.meter.clear();
  } else if (r.meter.empty()) {
    if (!meter_optional(r.kind))
      return "Wybierz licznik.";
  } else {
    std::string id;
    bool known = normalize_id(r.meter, id);
    if (known) {
      known = false;
      for (const auto &m : meter_ids)
        known = known || m == id;
    }
    if (!known)
      return NO_SUCH_METER;
    r.meter = id;
  }
  switch (r.kind) {
    case RuleKind::SILENT:
      if (r.hours < 1 || r.hours > 168)
        return "Czas bez telegramów: od 1 do 168 godzin.";
      break;
    case RuleKind::USAGE:
      if (!(std::isfinite(r.high) && r.high > 0))
        return "Podaj próg zużycia większy od zera.";
      break;
    case RuleKind::FLOW:
      if (r.hours < 2 || r.hours > 72)
        return "Czas ciągłego zużycia: od 2 do 72 godzin.";
      break;
    case RuleKind::VALUE:
      if (r.field.empty() || r.field.size() > 64)
        return "Wybierz pole.";
      if (!std::isfinite(r.low) && !std::isfinite(r.high))
        return "Podaj dolną albo górną granicę.";
      if (std::isfinite(r.low) && std::isfinite(r.high) && !(r.low < r.high))
        return "Dolna granica musi być mniejsza od górnej.";
      r.label = clip_utf8(trim(r.label), NTFY_LABEL_MAX);
      break;
    case RuleKind::SUMMARY:
      if (r.hours > 23)
        return "Godzina podsumowania: od 0 do 23.";
      break;
    case RuleKind::ALARM:
    case RuleKind::UPDATE:
    case RuleKind::BOOT:
      break;
  }
  if (r.kind != RuleKind::VALUE) {
    r.field.clear();
    r.label.clear();
  }
  return "";
}

}  // namespace

bool normalize_ntfy_server(const std::string &in, std::string &out) {
  std::string s = trim(in);
  if (s.empty()) {
    out = NT_DEFAULT_SERVER;
    return true;
  }
  while (!s.empty() && s.back() == '/')
    s.pop_back();
  std::string scheme;
  for (const char *sch : {"https://", "http://"}) {
    const size_t n = std::strlen(sch);
    if (s.size() >= n) {
      bool eq = true;
      for (size_t i = 0; i < n; i++)
        eq = eq && lower(s[i]) == sch[i];
      if (eq) {
        scheme = sch;
        break;
      }
    }
  }
  if (scheme.empty())
    return false;
  const std::string rest = s.substr(scheme.size());
  const size_t slash = rest.find('/');
  const std::string authority = rest.substr(0, slash);
  const std::string path = slash == std::string::npos ? "" : rest.substr(slash);
  const size_t colon = authority.find(':');
  std::string host = authority.substr(0, colon);
  for (char &c : host)
    c = lower(c);
  if (!host_ok(host))
    return false;
  if (colon != std::string::npos && !port_ok(authority.substr(colon + 1)))
    return false;
  if (!path_ok(path))
    return false;
  std::string norm = scheme + host + (colon != std::string::npos ? authority.substr(colon) : "") + path;
  if (norm.size() > SERVER_MAX)
    return false;
  out = std::move(norm);
  return true;
}

bool valid_ntfy_topic(const std::string &t) {
  if (t.empty() || t.size() > 64)
    return false;
  for (char c : t) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok)
      return false;
  }
  return true;
}

std::string apply_ntfy_config_input(const NtfyConfig &old, const NtfyConfigInput &in, NtfyConfig &out) {
  NtfyConfig c;
  c.enabled = in.enabled;
  if (!normalize_ntfy_server(in.server, c.server))
    return "Adres serwera ntfy: http:// albo https://, nazwa serwera, opcjonalnie port i ścieżka.";
  c.topic = trim(in.topic);
  if (c.enabled && c.topic.empty())
    return "Podaj temat ntfy.";
  if (!c.topic.empty() && !valid_ntfy_topic(c.topic))
    return "Temat ntfy: litery, cyfry, - i _, najwyżej 64 znaki.";
  c.user = trim(in.user);
  if (c.user.size() > 64)
    return "Użytkownik może mieć najwyżej 64 znaki.";
  // zapisane hasło lub token idzie tylko na serwer, dla którego je wpisano (https → http to też inny serwer)
  if (!in.has_password && !old.password.empty() && c.server != old.server)
    return "Po zmianie serwera wpisz ponownie hasło lub token.";
  c.password = in.has_password ? in.password : old.password;
  if (c.password.size() > 64)
    return "Hasło może mieć najwyżej 64 znaki.";
  c.quiet = in.quiet;
  if (in.quiet_from < 0 || in.quiet_from > 1439 || in.quiet_to < 0 || in.quiet_to > 1439)
    return "Godziny ciszy nocnej: od 00:00 do 23:59.";
  if (c.quiet && in.quiet_from == in.quiet_to)
    return "Początek i koniec ciszy nocnej muszą się różnić.";
  c.quiet_from = static_cast<uint16_t>(in.quiet_from);
  c.quiet_to = static_cast<uint16_t>(in.quiet_to);
  out = std::move(c);
  return "";
}

bool in_quiet_hours(const NtfyConfig &c, uint16_t minute) {
  if (!c.quiet || c.quiet_from == c.quiet_to)
    return false;
  if (c.quiet_from < c.quiet_to)
    return minute >= c.quiet_from && minute < c.quiet_to;
  return minute >= c.quiet_from || minute < c.quiet_to;  // przez północ
}

std::vector<uint8_t> encode_ntfy_config(const NtfyConfig &c) {
  std::vector<uint8_t> out;
  put_u8(out, NT_CFG_VERSION);
  put_u8(out, c.enabled ? 1 : 0);
  put_str(out, c.server);
  put_str(out, c.topic);
  put_str(out, c.user);
  put_str(out, c.password);
  put_u8(out, c.quiet ? 1 : 0);
  put_u16(out, c.quiet_from);
  put_u16(out, c.quiet_to);
  return out;
}

bool decode_ntfy_config(const uint8_t *data, size_t len, NtfyConfig &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, enabled, quiet;
  NtfyConfig c;
  if (!r.u8(version) || version != NT_CFG_VERSION || !r.u8(enabled) || enabled > 1 || !r.str(c.server) ||
      !r.str(c.topic) || !r.str(c.user) || !r.str(c.password) || !r.u8(quiet) || quiet > 1 || !r.u16(c.quiet_from) ||
      !r.u16(c.quiet_to) || !r.at_end())
    return false;
  c.enabled = enabled == 1;
  c.quiet = quiet == 1;
  out = std::move(c);
  return true;
}

const char *rule_kind_name(RuleKind k) {
  const auto i = static_cast<uint8_t>(k);
  return i < KIND_COUNT ? KIND_NAMES[i] : "";
}

bool parse_rule_kind(const std::string &s, RuleKind &out) {
  for (uint8_t i = 0; i < KIND_COUNT; i++) {
    if (s == KIND_NAMES[i]) {
      out = static_cast<RuleKind>(i);
      return true;
    }
  }
  return false;
}

const char *usage_period_name(UsagePeriod p) {
  const auto i = static_cast<uint8_t>(p);
  return i < PERIOD_COUNT ? PERIOD_NAMES[i] : "";
}

bool parse_usage_period(const std::string &s, UsagePeriod &out) {
  for (uint8_t i = 0; i < PERIOD_COUNT; i++) {
    if (s == PERIOD_NAMES[i]) {
      out = static_cast<UsagePeriod>(i);
      return true;
    }
  }
  return false;
}

std::string validate_ntfy_rules(std::vector<NtfyRule> &rules, const std::vector<std::string> &meter_ids) {
  if (rules.size() > NTFY_MAX_RULES)
    return "Za dużo reguł (najwyżej 24).";
  std::vector<NtfyRule> rs = rules;
  bool update = false, boot = false;
  for (auto &r : rs) {
    std::string err = check_rule(r, meter_ids);
    if (!err.empty())
      return err;
    bool &seen = r.kind == RuleKind::UPDATE ? update : boot;
    if (device_rule(r.kind)) {
      if (seen)
        return "Reguły nowego firmware i ponownego uruchomienia mogą wystąpić tylko raz.";
      seen = true;
    }
  }
  // numery: pierwszy z danym numerem go zachowuje, pozostałe (i nowe) dostają najmniejszy wolny
  bool used[256] = {};
  std::vector<bool> keep(rs.size(), false);
  for (size_t i = 0; i < rs.size(); i++) {
    if (rs[i].uid != 0 && !used[rs[i].uid]) {
      used[rs[i].uid] = true;
      keep[i] = true;
    }
  }
  uint16_t next = 1;
  for (size_t i = 0; i < rs.size(); i++) {
    if (keep[i])
      continue;
    while (used[next])
      next++;
    rs[i].uid = static_cast<uint8_t>(next);
    used[next] = true;
  }
  rules = std::move(rs);
  return "";
}

std::vector<uint8_t> encode_ntfy_rules(const std::vector<NtfyRule> &rules) {
  std::vector<uint8_t> out;
  put_u8(out, NT_RULES_VERSION);
  const size_t n = std::min<size_t>(rules.size(), 255);
  put_u8(out, static_cast<uint8_t>(n));
  for (size_t i = 0; i < n; i++) {
    const NtfyRule &r = rules[i];
    put_u8(out, r.uid);
    put_u8(out, static_cast<uint8_t>(r.kind));
    put_u8(out, r.enabled ? 1 : 0);
    put_str(out, r.meter);
    put_str(out, r.field);
    put_str(out, r.label);
    put_u8(out, static_cast<uint8_t>(r.period));
    put_f64(out, r.low);
    put_f64(out, r.high);
    put_u16(out, r.hours);
    put_u8(out, r.priority);
    put_u8(out, r.recovery ? 1 : 0);
  }
  return out;
}

bool decode_ntfy_rules(const uint8_t *data, size_t len, std::vector<NtfyRule> &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, n;
  if (!r.u8(version) || version != NT_RULES_VERSION || !r.u8(n))
    return false;
  std::vector<NtfyRule> rs(n);
  for (auto &x : rs) {
    uint8_t kind, enabled, period, recovery;
    if (!r.u8(x.uid) || !r.u8(kind) || kind >= KIND_COUNT || !r.u8(enabled) || enabled > 1 || !r.str(x.meter) ||
        !r.str(x.field) || !r.str(x.label) || !r.u8(period) || period >= PERIOD_COUNT || !get_f64(r, x.low) ||
        !get_f64(r, x.high) || !r.u16(x.hours) || !r.u8(x.priority) || !r.u8(recovery) || recovery > 1)
      return false;
    x.kind = static_cast<RuleKind>(kind);
    x.enabled = enabled == 1;
    x.period = static_cast<UsagePeriod>(period);
    x.recovery = recovery == 1;
  }
  if (!r.at_end())
    return false;
  out = std::move(rs);
  return true;
}

bool ntfy_rules_rename_meter(std::vector<NtfyRule> &rules, const std::string &old_id, const std::string &new_id) {
  bool changed = false;
  for (auto &r : rules) {
    if (!r.meter.empty() && r.meter == old_id) {
      r.meter = new_id;
      changed = true;
    }
  }
  return changed;
}

bool ntfy_rules_remove_meter(std::vector<NtfyRule> &rules, const std::string &id) {
  const size_t before = rules.size();
  rules.erase(std::remove_if(rules.begin(), rules.end(),
                             [&](const NtfyRule &r) { return !r.meter.empty() && r.meter == id; }),
              rules.end());
  return rules.size() != before;
}

}  // namespace esphome::wmbox
