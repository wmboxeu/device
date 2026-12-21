#include "blynk_batch.h"

#include "config.h"
#include "json_writer.h"

namespace esphome::wmbox {

namespace {

// "klucz":wartość bez nawiasów; "" gdy pole nie ma wartości
std::string fragment(const BlynkValue &v) {
  std::string value;
  JsonWriter w;
  w.begin_object().key(v.stream.c_str());
  if (v.kind == FieldKind::NUMBER) {
    value = format_mqtt_number(v.num);
    if (value.empty())
      return "";
    w.raw_value(value);
  } else {
    value = clip_utf8(v.text, TEXT_VALUE_MAX);
    if (value.empty())
      return "";
    w.str_value(value);
  }
  w.end_object();
  const std::string &obj = w.str();
  return obj.substr(1, obj.size() - 2);
}

}  // namespace

std::vector<std::string> batch_parts(const std::vector<BlynkValue> &values) {
  std::vector<std::string> parts;
  std::string cur;
  for (const auto &v : values) {
    const std::string f = fragment(v);
    if (f.empty())
      continue;
    // "{" + cur + "," + f + "}"
    if (!cur.empty() && cur.size() + f.size() + 3 > BL_PART_MAX) {
      parts.push_back("{" + cur + "}");
      cur.clear();
    }
    if (!cur.empty())
      cur += ",";
    cur += f;
  }
  if (!cur.empty())
    parts.push_back("{" + cur + "}");
  return parts;
}

uint32_t msgs_month(size_t parts, uint16_t interval_s) {
  if (interval_s == 0)
    return 0;
  return static_cast<uint32_t>(static_cast<uint64_t>(parts) * 2592000u / interval_s);
}

std::string info_mcu_json(const std::string &version, const std::string &build, size_t rxbuff) {
  JsonWriter w;
  w.begin_object();
  w.key("ver").str_value(version);
  w.key("build").str_value(build);
  w.key("type").str_value("wmbox");
  w.key("rxbuff").int_value(static_cast<int64_t>(rxbuff));
  w.end_object();
  return w.str();
}

}  // namespace esphome::wmbox
