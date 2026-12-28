#include "ha_views.h"

#include "json_writer.h"

namespace esphome::wmbox {

std::string integrations_json(const HaConfig &c, const HaLinkStatus &s, uint32_t now_ms, const std::string &blynk,
                              const std::string &ntfy) {
  JsonWriter w;
  w.begin_object().key("ha").begin_object();
  w.key("enabled").bool_value(c.enabled);
  w.key("host").str_value(c.host);
  w.key("port").int_value(c.port);
  w.key("user").str_value(c.user);
  w.key("password_set").bool_value(!c.password.empty());  // hasło nigdy w odpowiedzi
  w.key("prefix").str_value(c.prefix);
  w.key("status").str_value(link_state_name(s.state));
  w.key("error").str_value(link_error_text(s.error));
  w.key("status_age_s").int_value(static_cast<uint32_t>(now_ms - s.since_ms) / 1000);
  w.key("dropped").int_value(s.dropped);
  w.end_object();
  if (!blynk.empty())
    w.key("blynk").raw_value(blynk);
  if (!ntfy.empty())
    w.key("ntfy").raw_value(ntfy);
  w.end_object();
  return w.str();
}

std::string ha_fields_json(const std::string &id, const std::string &name, const std::vector<FieldView> &fields) {
  JsonWriter w;
  w.begin_object();
  w.key("id").str_value(id);
  w.key("name").str_value(name);
  w.key("fields").begin_array();
  for (const auto &f : fields) {
    w.begin_object();
    w.key("field").str_value(f.field);
    w.key("label").str_value(f.label);
    w.key("value");
    if (!f.has_value)
      w.null_value();
    else if (f.kind == FieldKind::TEXT)
      w.str_value(f.text);
    else
      w.num_value(f.num, 6);
    w.key("unit").str_value(f.unit);
    w.key("kind").str_value(f.kind == FieldKind::TEXT ? "text" : "number");
    w.key("selected").bool_value(f.selected);
    w.key("entity_id").str_value(f.entity_id);
    w.key("group").str_value(f.history ? "history" : "meter");
    w.end_object();
  }
  w.end_array();
  w.end_object();
  return w.str();
}

}  // namespace esphome::wmbox
