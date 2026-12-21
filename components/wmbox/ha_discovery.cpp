#include "ha_discovery.h"

#include <cstdio>

#include "json_writer.h"

namespace esphome::wmbox {

namespace {

void opt(JsonWriter &w, const char *key, const std::string &value) {
  if (!value.empty())
    w.key(key).str_value(value);
}

void origin_and_availability(JsonWriter &w, const HaIdentity &id) {
  w.key("o").begin_object().key("name").str_value("wmbox").key("sw").str_value(id.version).end_object();
  w.key("avty_t").str_value(status_topic(id.dev));
}

}  // namespace

std::string ha_device_id(const uint8_t mac[6]) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "wmbox-%02x%02x%02x", mac[3], mac[4], mac[5]);
  return buf;
}

std::string ha_mac_text(const uint8_t mac[6]) {
  char buf[20];
  std::snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return buf;
}

std::string status_topic(const std::string &dev) { return "wmbox/" + dev + "/status"; }
std::string frames_topic(const std::string &dev) { return "wmbox/" + dev + "/frames"; }
std::string value_topic(const std::string &dev, const std::string &meter_id, const std::string &field) {
  return "wmbox/" + dev + "/" + meter_id + "/" + field;
}
std::string meter_object_id(const std::string &dev, const std::string &meter_id) { return dev + "_" + meter_id; }
std::string config_topic(const std::string &prefix, const std::string &object_id) {
  return prefix + "/device/" + object_id + "/config";
}
std::string ha_status_topic(const std::string &prefix) { return prefix + "/status"; }

std::string meter_config_json(const HaIdentity &id, const HaMeterInfo &m, const std::vector<DiscoveryField> &fields) {
  const std::string object = meter_object_id(id.dev, m.id);
  JsonWriter w;
  w.begin_object();
  w.key("dev").begin_object();
  w.key("ids").begin_array().str_value(object).end_array();
  w.key("name").str_value(m.name.empty() ? m.id : m.name);
  opt(w, "mf", m.manufacturer);
  opt(w, "mdl", m.model);
  w.key("via_device").str_value(id.dev);
  w.end_object();
  origin_and_availability(w, id);
  w.key("cmps").begin_object();
  for (const auto &f : fields) {
    w.key(f.field.c_str()).begin_object().key("p").str_value("sensor");
    if (!f.remove) {
      w.key("name").str_value(f.label);
      w.key("uniq_id").str_value(object + "_" + f.field);
      w.key("stat_t").str_value(value_topic(id.dev, m.id, f.field));
      opt(w, "unit_of_meas", f.meta.unit);
      opt(w, "dev_cla", f.meta.device_class);
      opt(w, "stat_cla", f.meta.state_class);
      if (f.meta.diagnostic)
        w.key("ent_cat").str_value("diagnostic");
      opt(w, "def_ent_id", f.entity_id);
    }
    w.end_object();
  }
  w.end_object();
  w.end_object();
  return w.str();
}

std::string hub_config_json(const HaIdentity &id) {
  JsonWriter w;
  w.begin_object();
  w.key("dev").begin_object();
  w.key("ids").begin_array().str_value(id.dev).end_array();
  w.key("name").str_value("wmbox");
  w.key("mdl").str_value("wmbox");
  w.key("sw").str_value(id.version);
  w.key("cns").begin_array().begin_array().str_value("mac").str_value(id.mac).end_array().end_array();
  w.end_object();
  origin_and_availability(w, id);
  w.key("cmps").begin_object();
  w.key("frames").begin_object();
  w.key("p").str_value("sensor");
  w.key("name").str_value("Odebrane ramki wM-Bus");
  w.key("uniq_id").str_value(id.dev + "_frames");
  w.key("stat_t").str_value(frames_topic(id.dev));
  w.key("stat_cla").str_value("total_increasing");
  w.key("ent_cat").str_value("diagnostic");
  w.end_object();
  w.end_object();
  w.end_object();
  return w.str();
}

}  // namespace esphome::wmbox
