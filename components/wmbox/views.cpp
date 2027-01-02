#include "views.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "detect.h"
#include "json_writer.h"

namespace esphome::wmbox {

namespace {

uint32_t age(uint32_t now_s, uint32_t then_s) { return now_s >= then_s ? now_s - then_s : 0; }

char fold_codepoint(uint32_t cp) {
  switch (cp) {
    case 0x0105: return 'a';
    case 0x0104: return 'A';
    case 0x0107: return 'c';
    case 0x0106: return 'C';
    case 0x0119: return 'e';
    case 0x0118: return 'E';
    case 0x0142: return 'l';
    case 0x0141: return 'L';
    case 0x0144: return 'n';
    case 0x0143: return 'N';
    case 0x00F3: return 'o';
    case 0x00D3: return 'O';
    case 0x015B: return 's';
    case 0x015A: return 'S';
    case 0x017A: return 'z';
    case 0x0179: return 'Z';
    case 0x017C: return 'z';
    case 0x017B: return 'Z';
    default: return '?';
  }
}

std::string pretty_unit(const std::string &u) {
  if (u == "kwh")
    return "kWh";
  if (u == "mwh")
    return "MWh";
  if (u == "gj")
    return "GJ";
  if (u == "l")
    return "L";
  return u;
}

}  // namespace

std::string ascii_fold(const std::string &utf8) {
  std::string out;
  size_t i = 0;
  while (i < utf8.size()) {
    const unsigned char c = static_cast<unsigned char>(utf8[i]);
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
      i++;
      continue;
    }
    size_t len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
    uint32_t cp = len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
    for (size_t k = 1; k < len && i + k < utf8.size(); k++)
      cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
    out.push_back(len == 1 ? '?' : fold_codepoint(cp));
    i += len;
  }
  return out;
}

std::string format_value(double v) {
  if (!std::isfinite(v))
    return "--";
  char buf[32];
  const double a = std::fabs(v);
  std::snprintf(buf, sizeof(buf), a >= 10000 ? "%.0f" : a >= 100 ? "%.1f" : "%.3f", v);
  return buf;
}

std::string meters_json(const MeterEngine &e, uint32_t now_s) {
  JsonWriter w;
  w.begin_object().key("max").int_value(static_cast<int64_t>(e.max_meters())).key("meters").begin_array();
  for (size_t i = 0; i < e.meter_count(); i++) {
    const MeterState &m = e.meter(i);
    w.begin_object();
    w.key("id").str_value(m.cfg.id);
    w.key("name").str_value(m.cfg.name);
    w.key("driver").str_value(m.cfg.driver);
    w.key("detected").str_value(m.cfg.detected);
    w.key("driver_in_use").str_value(m.driver_in_use);
    w.key("key_set").bool_value(!m.cfg.key.empty());
    w.key("key_auto").bool_value(m.key_auto);  // klucz dobrany automatycznie z listy domyślnych
    w.key("status").str_value(status_name(m.status));
    w.key("media").str_value(m.media);
    w.key("main");
    if (std::isfinite(m.main_value)) {
      w.begin_object()
          .key("name")
          .str_value(m.main_name)
          .key("value")
          .num_value(m.main_value, 3)
          .key("unit")
          .str_value(m.main_unit)
          .end_object();
    } else {
      w.null_value();
    }
    w.key("rssi").int_value(m.rssi);
    w.key("age_s");
    if (m.telegrams == 0)
      w.null_value();
    else
      w.int_value(age(now_s, m.last_seen_s));
    w.key("telegrams").int_value(m.telegrams);
    w.key("rejected").int_value(m.filter.rejected);
    w.key("hint").str_value(m.hint);
    w.key("analyze_hex").str_value(m.analyze_hex);
    w.key("fields");
    if (m.fields_json.empty())
      w.null_value();
    else
      w.raw_value(m.fields_json);
    w.end_object();
  }
  w.end_array().end_object();
  return w.str();
}

std::string nearby_json(const MeterEngine &e, uint32_t now_s) {
  std::vector<const NearbyEntry *> list;
  for (const auto &n : e.nearby())
    list.push_back(&n);
  std::stable_sort(list.begin(), list.end(), [](const NearbyEntry *a, const NearbyEntry *b) { return a->rssi > b->rssi; });
  JsonWriter w;
  w.begin_object().key("nearby").begin_array();
  for (const NearbyEntry *n : list) {
    w.begin_object();
    w.key("id").str_value(n->id);
    w.key("mfct").str_value(n->mfct);
    w.key("media").str_value(n->media);
    w.key("version").int_value(n->version);
    w.key("rssi").int_value(n->rssi);
    w.key("age_s").int_value(age(now_s, n->last_seen_s));
    w.key("count").int_value(n->count);
    w.key("suggested").str_value(n->suggested);
    w.key("encrypted").bool_value(n->encrypted);
    w.key("configured").bool_value(n->configured);
    w.end_object();
  }
  w.end_array().end_object();
  return w.str();
}

std::string drivers_json() {
  JsonWriter w;
  w.begin_object().key("drivers").begin_array();
  for (const auto &n : driver_names())
    w.str_value(n);
  w.end_array().end_object();
  return w.str();
}

std::string error_json(const std::string &message) {
  JsonWriter w;
  w.begin_object().key("error").str_value(message).end_object();
  return w.str();
}

OledCard oled_card(const MeterState &m, uint32_t now_s) {
  OledCard c;
  c.title = (m.cfg.name.empty() ? m.cfg.id : ascii_fold(m.cfg.name)).substr(0, 10);
  c.value = format_value(m.main_value);
  c.unit = pretty_unit(m.main_unit);
  char buf[24];
  switch (m.status) {
    case MeterStatus::WAITING:
      c.status = "czekam";
      break;
    case MeterStatus::OK: {
      const uint32_t a = age(now_s, m.last_seen_s);
      if (a < 60) {
        c.status = "teraz";
      } else if (a < 3600) {
        std::snprintf(buf, sizeof(buf), "%u min", static_cast<unsigned>(a / 60));
        c.status = buf;
      } else {
        std::snprintf(buf, sizeof(buf), "%u h", static_cast<unsigned>(a / 3600));
        c.status = buf;
      }
      break;
    }
    case MeterStatus::DECRYPT_ERROR:
      c.status = "zly klucz";
      break;
    case MeterStatus::UNKNOWN_DRIVER:
    case MeterStatus::NO_DRIVER:
      c.status = "nieznany";
      break;
    case MeterStatus::NO_MEMORY:
      c.status = "brak RAM";
      break;
  }
  return c;
}

}  // namespace esphome::wmbox
