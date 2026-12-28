#include "ntfy_views.h"

#include "json_writer.h"

namespace esphome::wmbox {

std::string ntfy_json(const NtfyConfig &c, const std::vector<NtfyRule> &rules, const NtfyTexts &t,
                      const NtfyStatus &s, size_t queued, uint32_t now_ms) {
  const char *status = !c.enabled ? "off" : !s.error.empty() ? "error" : queued > 0 ? "connecting" : "connected";
  JsonWriter w;
  w.begin_object();
  w.key("enabled").bool_value(c.enabled);
  w.key("server").str_value(c.server);
  w.key("topic").str_value(c.topic);
  w.key("user").str_value(c.user);
  w.key("password_set").bool_value(!c.password.empty());
  w.key("quiet").bool_value(c.quiet);
  w.key("quiet_from").int_value(c.quiet_from);
  w.key("quiet_to").int_value(c.quiet_to);
  w.key("lang").str_value(t.lang);
  w.key("status").str_value(status);
  w.key("error").str_value(c.enabled ? s.error : "");
  w.key("last_sent_age_s");
  if (s.sent_any)
    w.int_value(static_cast<uint32_t>(now_ms - s.last_sent_ms) / 1000);
  else
    w.null_value();
  w.key("sent").int_value(s.sent);
  w.key("queued").int_value(static_cast<int64_t>(queued));
  w.key("dropped").int_value(s.dropped);
  w.key("max_rules").int_value(static_cast<int64_t>(NTFY_MAX_RULES));
  w.key("rules").begin_array();
  for (const auto &r : rules) {
    w.begin_object();
    w.key("uid").int_value(r.uid);
    w.key("kind").str_value(rule_kind_name(r.kind));
    w.key("enabled").bool_value(r.enabled);
    w.key("meter").str_value(r.meter);
    w.key("field").str_value(r.field);
    w.key("label").str_value(r.label);
    w.key("period").str_value(usage_period_name(r.period));
    w.key("low").num_value(r.low, 6);
    w.key("high").num_value(r.high, 6);
    w.key("hours").int_value(r.hours);
    w.key("priority").int_value(r.priority);
    w.key("recovery").bool_value(r.recovery);
    w.end_object();
  }
  w.end_array();
  w.end_object();
  return w.str();
}

}  // namespace esphome::wmbox
