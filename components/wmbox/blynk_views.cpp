#include "blynk_views.h"

#include "json_writer.h"

namespace esphome::wmbox {

std::string blynk_json(const BlynkConfig &c, const BlynkStatus &s, size_t parts, uint32_t dropped, uint32_t now_ms) {
  JsonWriter w;
  w.begin_object();
  w.key("enabled").bool_value(c.enabled);
  w.key("server").str_value(c.server);
  w.key("interval_s").int_value(c.interval_s);
  w.key("token_set").bool_value(!c.token.empty());  // token nigdy w odpowiedzi
  w.key("status").str_value(s.problem != BlynkProblem::NONE ? "error" : link_state_name(s.link.state));
  w.key("error").str_value(blynk_error_text(s));
  w.key("status_age_s").int_value(static_cast<uint32_t>(now_ms - s.link.since_ms) / 1000);
  w.key("last_send_age_s");
  if (s.sent_any)
    w.int_value(static_cast<uint32_t>(now_ms - s.last_send_ms) / 1000);
  else
    w.null_value();
  w.key("parts").int_value(static_cast<int64_t>(parts));
  w.key("msgs_month").int_value(msgs_month(parts, c.interval_s));
  w.key("sent").int_value(s.sent);
  w.key("dropped").int_value(dropped);
  w.key("diag").str_value(s.diag);
  w.key("token_conflict").bool_value(s.token_conflict);
  w.end_object();
  return w.str();
}

std::string blynk_fields_json(const std::string &id, const std::string &name, const std::vector<BlynkFieldView> &fields) {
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
    w.key("stream");
    if (f.stream.empty())
      w.null_value();
    else
      w.str_value(f.stream);
    w.key("group").str_value(f.history ? "history" : "meter");
    w.end_object();
  }
  w.end_array();
  w.end_object();
  return w.str();
}

}  // namespace esphome::wmbox
