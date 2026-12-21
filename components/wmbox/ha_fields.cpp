#include "ha_fields.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace esphome::wmbox {

namespace {

bool is_digit(char c) { return c >= '0' && c <= '9'; }

void append_utf8(std::string &out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Parser JSON bez alokacji drzewa: czyta tylko to, czego potrzebuje parse_flat_json.
struct Parser {
  const std::string &s;
  size_t i{0};

  bool end() const { return this->i >= this->s.size(); }
  char peek() const { return this->end() ? '\0' : this->s[this->i]; }
  void ws() {
    while (!this->end() && (this->s[this->i] == ' ' || this->s[this->i] == '\t' || this->s[this->i] == '\n' ||
                            this->s[this->i] == '\r'))
      this->i++;
  }
  bool lit(const char *w) {
    const size_t n = std::strlen(w);
    if (this->s.compare(this->i, n, w) != 0)
      return false;
    this->i += n;
    return true;
  }
  bool hex4(uint32_t &v) {
    if (this->i + 4 > this->s.size())
      return false;
    v = 0;
    for (int k = 0; k < 4; k++) {
      const char c = this->s[this->i++];
      v <<= 4;
      if (c >= '0' && c <= '9')
        v |= c - '0';
      else if (c >= 'a' && c <= 'f')
        v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F')
        v |= c - 'A' + 10;
      else
        return false;
    }
    return true;
  }
  bool string(std::string &out) {
    if (this->peek() != '"')
      return false;
    this->i++;
    while (!this->end()) {
      const char c = this->s[this->i++];
      if (c == '"')
        return true;
      if (static_cast<unsigned char>(c) < 0x20)
        return false;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (this->end())
        return false;
      const char e = this->s[this->i++];
      switch (e) {
        case '"':
        case '\\':
        case '/':
          out += e;
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'n':
          out += '\n';
          break;
        case 'r':
          out += '\r';
          break;
        case 't':
          out += '\t';
          break;
        case 'u': {
          uint32_t cp;
          if (!this->hex4(cp))
            return false;
          if (cp >= 0xD800 && cp < 0xDC00) {
            uint32_t lo;
            if (!this->lit("\\u") || !this->hex4(lo) || lo < 0xDC00 || lo > 0xDFFF)
              return false;
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            return false;
          }
          append_utf8(out, cp);
          break;
        }
        default:
          return false;
      }
    }
    return false;
  }
  bool number(double &v) {
    const size_t start = this->i;
    if (this->peek() == '-')
      this->i++;
    if (!is_digit(this->peek()))
      return false;
    while (is_digit(this->peek()))
      this->i++;
    if (this->peek() == '.') {
      this->i++;
      if (!is_digit(this->peek()))
        return false;
      while (is_digit(this->peek()))
        this->i++;
    }
    if (this->peek() == 'e' || this->peek() == 'E') {
      this->i++;
      if (this->peek() == '+' || this->peek() == '-')
        this->i++;
      if (!is_digit(this->peek()))
        return false;
      while (is_digit(this->peek()))
        this->i++;
    }
    const std::string tok = this->s.substr(start, this->i - start);
    char *stop = nullptr;
    v = std::strtod(tok.c_str(), &stop);
    return stop == tok.c_str() + tok.size();
  }
  bool skip_value(int depth) {
    if (depth > 16)
      return false;
    this->ws();
    const char c = this->peek();
    if (c == '"') {
      std::string t;
      return this->string(t);
    }
    if (c == '{' || c == '[') {
      const bool obj = c == '{';
      const char close = obj ? '}' : ']';
      this->i++;
      this->ws();
      if (this->peek() == close) {
        this->i++;
        return true;
      }
      while (true) {
        this->ws();
        if (obj) {
          std::string k;
          if (!this->string(k))
            return false;
          this->ws();
          if (this->peek() != ':')
            return false;
          this->i++;
        }
        if (!this->skip_value(depth + 1))
          return false;
        this->ws();
        if (this->peek() == ',') {
          this->i++;
          continue;
        }
        if (this->peek() == close) {
          this->i++;
          return true;
        }
        return false;
      }
    }
    if (this->lit("true") || this->lit("false") || this->lit("null"))
      return true;
    double d;
    return this->number(d);
  }
};

struct Label {
  const char *field;
  const char *label;
};

// Polskie nazwy częstych pól (amiplus, apator162, aventieswm, izar, multical21, kamheat), bez jednostek.
const Label kLabels[] = {
    {"total_energy_consumption_kwh", "Energia pobrana"},
    {"total_energy_production_kwh", "Energia oddana"},
    {"total_energy_backward_kwh", "Energia wsteczna"},
    {"target_energy_kwh", "Energia na dzień rozliczeniowy"},
    {"current_power_consumption_kw", "Moc pobierana"},
    {"current_power_production_kw", "Moc oddawana"},
    {"max_power_consumption_kw", "Moc maksymalna pobierana"},
    {"power_net_kw", "Moc netto"},
    {"power_kw", "Moc"},
    {"max_power_kw", "Moc maksymalna"},
    {"total_m3", "Stan licznika"},
    {"total_volume_m3", "Objętość"},
    {"target_m3", "Stan na dzień rozliczeniowy"},
    {"target_volume_m3", "Objętość na dzień rozliczeniowy"},
    {"last_month_total_m3", "Stan na koniec poprzedniego miesiąca"},
    {"volume_flow_m3h", "Przepływ"},
    {"max_flow_m3h", "Przepływ maksymalny"},
    {"flow_temperature_c", "Temperatura przepływu"},
    {"external_temperature_c", "Temperatura otoczenia"},
    {"t1_temperature_c", "Temperatura zasilania"},
    {"t2_temperature_c", "Temperatura powrotu"},
    {"flow_return_temperature_difference_c", "Różnica temperatur"},
    {"operating_time_h", "Czas pracy"},
    {"on_time_h", "Czas włączenia"},
    {"on_time_at_error_h", "Czas pracy z błędem"},
    {"remaining_battery_life_y", "Pozostały czas pracy baterii"},
    {"transmit_period_s", "Okres nadawania"},
    {"rssi_dbm", "Sygnał licznika"},
    {"device_date_time", "Data i czas licznika"},
    {"meter_datetime", "Data i czas licznika"},
    {"meter_date", "Data licznika"},
    {"target_date", "Data rozliczeniowa"},
    {"last_month_measure_date", "Data odczytu miesięcznego"},
    {"status", "Stan"},
    {"current_status", "Stan bieżący"},
    {"error_flags", "Flagi błędów"},
    {"current_alarms", "Alarmy bieżące"},
    {"previous_alarms", "Alarmy poprzednie"},
    {"time_dry", "Czas bez wody"},
    {"time_leaking", "Czas wycieku"},
    {"time_bursting", "Czas pęknięcia"},
    {"time_reversed", "Czas przepływu wstecznego"},
};

const char *dict_label(const std::string &field) {
  for (const auto &l : kLabels)
    if (field == l.field)
      return l.label;
  return nullptr;
}

bool all_digits(const std::string &s) {
  if (s.empty())
    return false;
  for (char c : s)
    if (!is_digit(c))
      return false;
  return true;
}

bool starts_with(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }
bool ends_with(const std::string &s, const char *p) {
  const size_t n = std::strlen(p);
  return s.size() >= n && s.compare(s.size() - n, n, p) == 0;
}

CatalogField *find_mut(MeterCatalog &c, const std::string &name) {
  for (auto &f : c.fields)
    if (f.name == name)
      return &f;
  return nullptr;
}

size_t limited_count(const MeterCatalog &c) {
  size_t n = 0;
  for (const auto &f : c.fields)
    if (f.name != NET_POWER_FIELD)
      n++;
  return n;
}

}  // namespace

bool parse_flat_json(const std::string &json, std::vector<JsonScalar> &out) {
  out.clear();
  Parser p{json};
  p.ws();
  if (p.peek() != '{')
    return false;
  p.i++;
  p.ws();
  bool ok = false;
  if (p.peek() == '}') {
    p.i++;
    ok = true;
  }
  while (!ok) {
    p.ws();
    JsonScalar v;
    if (!p.string(v.key))
      break;
    p.ws();
    if (p.peek() != ':')
      break;
    p.i++;
    p.ws();
    const char c = p.peek();
    if (c == '"') {
      v.kind = FieldKind::TEXT;
      if (!p.string(v.text))
        break;
      out.push_back(std::move(v));
    } else if (c == '-' || is_digit(c)) {
      v.kind = FieldKind::NUMBER;
      if (!p.number(v.num))
        break;
      out.push_back(std::move(v));
    } else if (!p.skip_value(0)) {
      break;
    }
    p.ws();
    if (p.peek() == ',') {
      p.i++;
      continue;
    }
    if (p.peek() == '}') {
      p.i++;
      ok = true;
    }
    break;
  }
  if (ok) {
    p.ws();
    ok = p.end();
  }
  if (!ok)
    out.clear();
  return ok;
}

bool is_metadata_key(const std::string &key) {
  return key == "_" || key == "media" || key == "meter" || key == "name" || key == "id" || key == "timestamp" ||
         key == "device";
}

bool valid_field_name(const std::string &name) {
  if (name.empty() || name.size() > 64)
    return false;
  for (char c : name) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_';
    if (!ok)
      return false;
  }
  return true;
}

FieldMeta field_meta(const std::string &field, FieldKind kind, const std::string &media) {
  FieldMeta m;
  if (kind != FieldKind::NUMBER)
    return m;
  const size_t p = field.rfind('_');
  if (p == std::string::npos)
    return m;
  const std::string suf = field.substr(p + 1);
  const bool total = starts_with(field, "total_");
  auto set = [&m](const char *unit, const char *dc, const char *sc) {
    m.unit = unit;
    m.device_class = dc;
    m.state_class = sc;
  };
  if (suf == "kwh") {
    set("kWh", "energy", total ? "total_increasing" : "");
  } else if (suf == "kw") {
    set("kW", "power", "measurement");
  } else if (suf == "v") {
    set("V", "voltage", "measurement");
  } else if (suf == "a") {
    set("A", "current", "measurement");
  } else if (suf == "hz") {
    set("Hz", "frequency", "measurement");
  } else if (suf == "m3") {
    const char *dc = media.find("water") != std::string::npos ? "water" : media == "gas" ? "gas" : "";
    set("m³", dc, total ? "total_increasing" : "");
  } else if (suf == "c") {
    set("°C", "temperature", "measurement");
  } else if (suf == "dbm") {
    set("dBm", "signal_strength", "measurement");
    m.diagnostic = true;
  } else {
    m.unit = suf;
  }
  return m;
}

std::string field_label(const std::string &field) {
  if (const char *l = dict_label(field))
    return l;
  // strefa: <podstawa>_tariff_<N>_<jedn.> → etykieta <podstawa>_<jedn.> + " T<N>"
  const size_t p = field.find("_tariff_");
  if (p != std::string::npos) {
    const size_t q = p + 8;
    size_t d = q;
    while (d < field.size() && is_digit(field[d]))
      d++;
    if (d > q && d < field.size() && field[d] == '_') {
      if (const char *l = dict_label(field.substr(0, p) + field.substr(d)))
        return std::string(l) + " T" + field.substr(q, d - q);
    }
  }
  struct Phase {
    const char *prefix, *suffix, *label;
  };
  static const Phase kPhases[] = {
      {"voltage_at_phase_", "_v", "Napięcie L"},
      {"current_at_phase_", "_a", "Prąd L"},
  };
  for (const auto &ph : kPhases) {
    const size_t a = std::strlen(ph.prefix), b = std::strlen(ph.suffix);
    if (field.size() > a + b && starts_with(field, ph.prefix) && ends_with(field, ph.suffix)) {
      const std::string n = field.substr(a, field.size() - a - b);
      if (all_digits(n))
        return ph.label + n;
    }
  }
  return field;
}

bool catalog_merge(MeterCatalog &c, const std::vector<JsonScalar> &scalars, const TrackedInput &t) {
  bool added = false;
  const JsonScalar *cons = nullptr, *prod = nullptr;
  for (const auto &s : scalars) {
    if (is_metadata_key(s.key) || !valid_field_name(s.key) || s.key == NET_POWER_FIELD)
      continue;
    if (s.kind == FieldKind::NUMBER) {
      if (s.key == "current_power_consumption_kw")
        cons = &s;
      else if (s.key == "current_power_production_kw")
        prod = &s;
    }
    CatalogField *f = find_mut(c, s.key);
    if (f == nullptr) {
      if (limited_count(c) >= MAX_CATALOG_FIELDS) {
        c.skipped++;
        continue;
      }
      c.fields.push_back(CatalogField{s.key, s.kind, NAN, "", false});
      f = &c.fields.back();
      added = true;
    }
    if (f->kind != s.kind)
      continue;
    int slot = -1;
    for (size_t i = 0; i < 3; i++)
      if (!t.names[i].empty() && t.names[i] == s.key)
        slot = static_cast<int>(i);
    if (slot >= 0) {
      if (t.accepted[slot] && !std::isnan(t.value[slot])) {
        f->num = t.value[slot];
        f->has_value = true;
      }
      continue;
    }
    if (s.kind == FieldKind::NUMBER)
      f->num = s.num;
    else
      f->text = s.text;
    f->has_value = true;
  }
  if (cons != nullptr && prod != nullptr) {
    CatalogField *n = find_mut(c, NET_POWER_FIELD);
    if (n == nullptr) {
      c.fields.push_back(CatalogField{NET_POWER_FIELD, FieldKind::NUMBER, NAN, "", false});
      n = &c.fields.back();
      added = true;
    }
    n->num = cons->num - prod->num;
    n->has_value = true;
  }
  return added;
}

void catalog_add_known(MeterCatalog &c, const std::string &name, FieldKind kind) {
  if (find_mut(c, name) == nullptr)
    c.fields.push_back(CatalogField{name, kind, NAN, "", false});
}

const CatalogField *catalog_find(const MeterCatalog &c, const std::string &name) {
  for (const auto &f : c.fields)
    if (f.name == name)
      return &f;
  return nullptr;
}

std::array<std::string, 3> tracked_fields(const std::string &main_field) {
  if (main_field.empty())
    return {"", "", ""};
  const size_t p = main_field.rfind('_');
  if (p == std::string::npos)
    return {main_field, "", ""};
  const std::string name = main_field.substr(0, p), unit = main_field.substr(p + 1);
  return {main_field, name + "_tariff_1_" + unit, name + "_tariff_2_" + unit};
}

std::vector<std::string> default_selection(const MeterCatalog &c, const std::string &main_field) {
  std::vector<std::string> out;
  if (main_field.empty())
    return out;
  const auto t = tracked_fields(main_field);
  for (const std::string &name : {t[0], t[1], t[2], std::string("current_power_consumption_kw")}) {
    if (name.empty() || catalog_find(c, name) == nullptr)
      continue;
    bool dup = false;
    for (const auto &o : out)
      dup = dup || o == name;
    if (!dup)
      out.push_back(name);
  }
  return out;
}

std::vector<HistoryField> history_fields(bool t1, bool t2) {
  static const char *kNames[] = {"history_today", "history_yesterday", "history_this_month", "history_last_month"};
  std::vector<HistoryField> out;
  for (uint8_t slot = 0; slot < 3; slot++) {
    if ((slot == 1 && !t1) || (slot == 2 && !t2))
      continue;
    for (uint8_t p = 0; p < 4; p++) {
      std::string name = kNames[p];
      if (slot > 0)
        name += "_t" + std::to_string(slot);
      out.push_back(HistoryField{name, slot, static_cast<HistoryPeriod>(p)});
    }
  }
  return out;
}

FieldMeta history_meta(const FieldMeta &base, HistoryPeriod p) {
  FieldMeta m;
  m.unit = base.unit;
  m.device_class = base.device_class;
  m.state_class = (p == HistoryPeriod::TODAY || p == HistoryPeriod::THIS_MONTH) ? "total_increasing" : "";
  return m;
}

std::string history_label(const std::string &main_field, uint8_t slot, HistoryPeriod p) {
  static const char *kSuffix[] = {" dziś", " wczoraj", " ten miesiąc", " poprzedni miesiąc"};
  const std::string ml = field_label(main_field);
  std::string core;
  if (main_field.empty() || ml == "Stan licznika" || ml == main_field)
    core = slot == 0 ? std::string("Zużycie") : "Zużycie T" + std::to_string(slot);
  else
    core = field_label(tracked_fields(main_field)[slot < 3 ? slot : 0]);
  return core + kSuffix[static_cast<size_t>(p) & 3];
}

std::string format_mqtt_number(double v) {
  if (!std::isfinite(v))
    return "";
  const int n = std::snprintf(nullptr, 0, "%.6f", v);
  if (n <= 0)
    return "";
  std::vector<char> buf(static_cast<size_t>(n) + 1);
  std::snprintf(buf.data(), buf.size(), "%.6f", v);
  std::string s(buf.data(), static_cast<size_t>(n));
  if (s.find('.') != std::string::npos) {
    while (!s.empty() && s.back() == '0')
      s.pop_back();
    if (!s.empty() && s.back() == '.')
      s.pop_back();
  }
  if (s == "-0")
    s = "0";
  return s;
}

}  // namespace esphome::wmbox
