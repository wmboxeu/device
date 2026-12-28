#include "ntfy_alerts.h"

#include <algorithm>
#include <cctype>

#include "blob_codec.h"
#include "history.h"

namespace esphome::wmbox {

namespace {

using blob::put_str;
using blob::put_u8;
using blob::Reader;

const char *const TAG_OK = "white_check_mark";

void put_i32(std::vector<uint8_t> &out, int32_t v) {
  const auto u = static_cast<uint32_t>(v);
  for (int i = 0; i < 4; i++)
    out.push_back(static_cast<uint8_t>(u >> (8 * i)));
}

bool get_i32(Reader &r, int32_t &v) {
  uint32_t u = 0;
  for (int i = 0; i < 4; i++) {
    uint8_t b;
    if (!r.u8(b))
      return false;
    u |= static_cast<uint32_t>(b) << (8 * i);
  }
  v = static_cast<int32_t>(u);
  return true;
}

bool same_number(double a, double b) { return (std::isnan(a) && std::isnan(b)) || a == b; }

// warunek reguły (bez priorytetu, etykiety i powiadomienia o powrocie)
bool same_condition(const NtfyRule &a, const NtfyRule &b) {
  return a.kind == b.kind && a.enabled == b.enabled && a.meter == b.meter && a.field == b.field &&
         a.period == b.period && same_number(a.low, b.low) && same_number(a.high, b.high) && a.hours == b.hours;
}

bool applies(const NtfyRule &r, RuleKind kind, const std::string &id) {
  return r.enabled && r.kind == kind && (r.meter.empty() || r.meter == id);
}

bool is_alarm_field(const std::string &k) {
  return k == "status" || k == "current_status" || k == "current_alarms" || k == "error_flags" || k == "alarm_flags";
}

bool alarm_ok(const std::string &v) {
  std::string l;
  for (char c : v)
    l.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  return l.empty() || l == "ok" || l == "no_alarm" || l == "null" || l == "none" || l == "no_error";
}

uint32_t hours_of(uint32_t ms) { return ms / NTFY_HOUR_MS; }

}  // namespace

std::vector<uint8_t> encode_ntfy_memory(const NtfyMemory &m) {
  std::vector<uint8_t> out;
  put_u8(out, NT_STATE_VERSION);
  put_str(out, m.update_version);
  const size_t n = std::min<size_t>(m.fired.size(), 255);
  put_u8(out, static_cast<uint8_t>(n));
  for (size_t i = 0; i < n; i++) {
    put_u8(out, m.fired[i].rule);
    put_str(out, m.fired[i].meter);
    put_i32(out, m.fired[i].period);
  }
  return out;
}

bool decode_ntfy_memory(const uint8_t *data, size_t len, NtfyMemory &out) {
  if (data == nullptr || len == 0)
    return false;
  Reader r(data, len);
  uint8_t version, n;
  NtfyMemory m;
  if (!r.u8(version) || version != NT_STATE_VERSION || !r.str(m.update_version) || !r.u8(n))
    return false;
  m.fired.resize(n);
  for (auto &f : m.fired) {
    if (!r.u8(f.rule) || !r.str(f.meter) || !get_i32(r, f.period))
      return false;
  }
  if (!r.at_end())
    return false;
  out = std::move(m);
  return true;
}

void NtfyAlerts::set_rules(const std::vector<NtfyRule> &rules) {
  std::vector<uint8_t> reset;
  for (const auto &old : this->rules_) {
    bool kept = false;
    for (const auto &r : rules)
      kept = kept || (r.uid == old.uid && same_condition(r, old));
    if (!kept)
      reset.push_back(old.uid);
  }
  for (const auto &r : rules) {
    bool known = false;
    for (const auto &old : this->rules_)
      known = known || old.uid == r.uid;
    if (!known)
      reset.push_back(r.uid);  // nowa reguła z numerem starej, już usuniętej (np. po restarcie)
  }
  for (uint8_t uid : reset) {
    for (auto it = this->states_.begin(); it != this->states_.end();)
      it = it->first.first == uid ? this->states_.erase(it) : std::next(it);
  }
  // wysłane okresy tylko dla istniejących reguł o tym samym warunku
  auto &fired = this->memory_.fired;
  const size_t before = fired.size();
  fired.erase(std::remove_if(fired.begin(), fired.end(),
                             [&](const NtfyFired &f) {
                               bool exists = false;
                               for (const auto &r : rules)
                                 exists = exists || r.uid == f.rule;
                               return !exists || std::find(reset.begin(), reset.end(), f.rule) != reset.end();
                             }),
              fired.end());
  this->memory_dirty_ = this->memory_dirty_ || fired.size() != before;
  this->rules_ = rules;
}

void NtfyAlerts::set_meters(const std::vector<NtfyMeterInfo> &meters, uint32_t now_ms) {
  this->meters_ = meters;
  for (const auto &m : meters) {
    if (this->tracks_.find(m.id) == this->tracks_.end())
      this->tracks_[m.id].heard_ms = now_ms;
  }
  for (auto it = this->tracks_.begin(); it != this->tracks_.end();) {
    const bool known = std::any_of(meters.begin(), meters.end(), [&](const NtfyMeterInfo &m) { return m.id == it->first; });
    it = known ? std::next(it) : this->tracks_.erase(it);
  }
  for (auto it = this->states_.begin(); it != this->states_.end();) {
    const std::string &id = it->first.second;
    const bool known = id.empty() || this->tracks_.count(id) > 0;
    it = known ? std::next(it) : this->states_.erase(it);
  }
}

void NtfyAlerts::rename_meter(const std::string &old_id, const std::string &new_id) {
  auto t = this->tracks_.find(old_id);
  if (t != this->tracks_.end()) {
    Track tr = t->second;
    this->tracks_.erase(t);
    this->tracks_[new_id] = tr;
  }
  std::map<Key, State> moved;
  for (auto it = this->states_.begin(); it != this->states_.end();) {
    if (it->first.second == old_id) {
      moved[{it->first.first, new_id}] = it->second;
      it = this->states_.erase(it);
    } else {
      ++it;
    }
  }
  for (auto &kv : moved)
    this->states_[kv.first] = kv.second;
  for (auto &f : this->memory_.fired) {
    if (f.meter == old_id) {
      f.meter = new_id;
      this->memory_dirty_ = true;
    }
  }
  for (auto &m : this->meters_) {
    if (m.id == old_id)
      m.id = new_id;
  }
  ntfy_rules_rename_meter(this->rules_, old_id, new_id);  // set_rules po zmianie nazw widzi ten sam warunek
}

bool NtfyAlerts::take_memory_dirty() {
  const bool d = this->memory_dirty_;
  this->memory_dirty_ = false;
  return d;
}

bool NtfyAlerts::wants_usage(const std::string &id) const {
  return std::any_of(this->rules_.begin(), this->rules_.end(), [&](const NtfyRule &r) {
    return applies(r, RuleKind::USAGE, id) && r.period != UsagePeriod::HOUR;
  });
}

bool NtfyAlerts::wants_fields(const std::string &id) const {
  return std::any_of(this->rules_.begin(), this->rules_.end(), [&](const NtfyRule &r) {
    return applies(r, RuleKind::ALARM, id) || applies(r, RuleKind::VALUE, id);
  });
}

const NtfyMeterInfo *NtfyAlerts::meter_(const std::string &id) const {
  for (const auto &m : this->meters_) {
    if (m.id == id)
      return &m;
  }
  return nullptr;
}

std::string NtfyAlerts::meter_name_(const std::string &id) const {
  const NtfyMeterInfo *m = this->meter_(id);
  return m != nullptr && !m->name.empty() ? m->name : id;
}

NtfyMessage NtfyAlerts::message_(const NtfyRule &r, TextId title, TextId body, const TextParams &p,
                                 const char *tag) const {
  NtfyMessage m;
  m.rule = r.uid;
  m.title = render_text(this->texts_.get(title), p);
  m.body = render_text(this->texts_.get(body), p);
  m.priority = r.priority;
  m.tag = tag;
  return m;
}

NtfyMessage NtfyAlerts::recovery_(const NtfyRule &r, TextId body, const TextParams &p) const {
  NtfyMessage m = this->message_(r, TextId::T_OK, body, p, TAG_OK);
  m.priority = std::min<uint8_t>(r.priority, 3);  // koniec alarmu nie musi budzić
  return m;
}

bool NtfyAlerts::fired_(uint8_t rule, const std::string &meter, int32_t period) const {
  return std::any_of(this->memory_.fired.begin(), this->memory_.fired.end(), [&](const NtfyFired &f) {
    return f.rule == rule && f.meter == meter && f.period == period;
  });
}

void NtfyAlerts::mark_fired_(uint8_t rule, const std::string &meter, int32_t period) {
  for (auto &f : this->memory_.fired) {
    if (f.rule == rule && f.meter == meter) {
      f.period = period;
      this->memory_dirty_ = true;
      return;
    }
  }
  this->memory_.fired.push_back(NtfyFired{rule, meter, period});
  this->memory_dirty_ = true;
}

NtfyAlerts::Step NtfyAlerts::step_(State &s, const std::string &sig, uint32_t now_ms) {
  if (sig.empty()) {
    if (s.sig.empty())
      return Step::NONE;
    s.sig.clear();
    const bool was = s.notified;
    s.notified = false;
    return was ? Step::RECOVER : Step::NONE;
  }
  if (sig == s.sig)
    return Step::NONE;
  s.sig = sig;
  // ten sam stan, który niedawno był ogłoszony (migotanie), czeka na koniec przerwy
  if (s.fired_before && sig == s.last_sig && now_ms - s.last_fire_ms < NTFY_COOLDOWN_MS) {
    s.notified = false;
    return Step::NONE;
  }
  s.last_sig = sig;
  s.last_fire_ms = now_ms;
  s.fired_before = true;
  s.notified = true;
  return Step::FIRE;
}

double NtfyAlerts::hour_usage_(Track &tr, double main, uint32_t now_ms) {
  auto &s = tr.samples;
  double use = 0;
  if (!s.empty()) {
    size_t base = 0;
    for (size_t i = s.size(); i-- > 0;) {
      if (now_ms - s[i].first >= NTFY_HOUR_MS) {
        base = i;
        break;
      }
    }
    use = main - s[base].second;
    if (use < 0) {  // wymiana albo kasowanie licznika
      s.clear();
      use = 0;
    } else {
      s.erase(s.begin(), s.begin() + static_cast<std::ptrdiff_t>(base));
    }
  }
  if (s.empty() || now_ms - s.back().first >= NTFY_SAMPLE_MS)
    s.emplace_back(now_ms, main);
  return use;
}

void NtfyAlerts::flow_(const NtfyRule &r, Track &tr, bool changed, bool rested, const std::string &id,
                       uint32_t now_ms, std::vector<NtfyMessage> &out) {
  State &s = this->states_[{r.uid, id}];
  const uint32_t since_rest = now_ms - tr.last_rest_ms;
  if (changed && !s.active && since_rest >= static_cast<uint32_t>(r.hours) * NTFY_HOUR_MS) {
    s.active = true;
    out.push_back(this->message_(r, TextId::T_FLOW, TextId::FLOW,
                                 {{"meter", this->meter_name_(id)}, {"hours", std::to_string(hours_of(since_rest))}},
                                 "droplet"));
  } else if (rested && s.active) {
    s.active = false;
    if (r.recovery)
      out.push_back(this->recovery_(r, TextId::FLOW_OK, {{"meter", this->meter_name_(id)}}));
  }
}

void NtfyAlerts::on_telegram(const NtfyTelegram &t, const NtfyClock &c, uint32_t now_ms,
                             std::vector<NtfyMessage> &out) {
  for (auto &m : this->meters_) {
    if (m.id != t.id)
      continue;
    if (!t.unit.empty())
      m.unit = t.unit;
    if (!t.media.empty())
      m.media = t.media;
  }
  Track &tr = this->tracks_[t.id];
  const uint32_t silence = now_ms - tr.heard_ms;
  tr.heard_ms = now_ms;
  const std::string name = this->meter_name_(t.id);
  const NtfyMeterInfo *info = this->meter_(t.id);
  const std::string unit = info != nullptr ? ntfy_unit(info->unit) : "";
  const std::string &dec = this->texts_.decimal;

  for (const auto &r : this->rules_) {
    if (!applies(r, RuleKind::SILENT, t.id))
      continue;
    State &s = this->states_[{r.uid, t.id}];
    if (!s.active)
      continue;
    s.active = false;
    if (r.recovery)
      out.push_back(this->recovery_(r, TextId::SILENT_OK, {{"meter", name}, {"hours", std::to_string(hours_of(silence))}}));
  }

  if (std::isfinite(t.main)) {
    bool hour_rule = false, flow_rule = false;
    for (const auto &r : this->rules_) {
      hour_rule = hour_rule || (applies(r, RuleKind::USAGE, t.id) && r.period == UsagePeriod::HOUR);
      flow_rule = flow_rule || applies(r, RuleKind::FLOW, t.id);
    }
    if (hour_rule) {
      const double use = this->hour_usage_(tr, t.main, now_ms);
      for (const auto &r : this->rules_) {
        if (!applies(r, RuleKind::USAGE, t.id) || r.period != UsagePeriod::HOUR)
          continue;
        State &s = this->states_[{r.uid, t.id}];
        if (use < r.high) {
          s.active = false;
        } else if (!s.active && (!s.fired_before || now_ms - s.last_fire_ms >= NTFY_COOLDOWN_MS)) {
          s.active = true;
          s.fired_before = true;
          s.last_fire_ms = now_ms;
          out.push_back(this->message_(r, TextId::T_USAGE, TextId::USAGE_HOUR,
                                       {{"meter", name},
                                        {"value", format_ntfy_number(use, dec)},
                                        {"limit", format_ntfy_number(r.high, dec)},
                                        {"unit", unit}},
                                       "chart_with_upwards_trend"));
        }
      }
    }
    if (flow_rule) {
      const double eps = 1e-9 * std::max(1.0, std::fabs(t.main));
      bool changed = false, rested = false;
      if (!tr.flow_init || t.main < tr.last - eps) {
        tr.flow_init = true;
        tr.last = t.main;
        tr.stable_since_ms = now_ms;
        tr.last_rest_ms = now_ms;
        for (const auto &r : this->rules_) {  // od nowa: wyciek z poprzedniego licznika nie trwa
          if (applies(r, RuleKind::FLOW, t.id))
            this->states_[{r.uid, t.id}].active = false;
        }
      } else if (t.main > tr.last + eps) {
        tr.last = t.main;
        tr.stable_since_ms = now_ms;
        changed = true;
      } else if (now_ms - tr.stable_since_ms >= NTFY_HOUR_MS) {
        tr.last_rest_ms = now_ms;
        rested = true;
      }
      for (const auto &r : this->rules_) {
        if (applies(r, RuleKind::FLOW, t.id))
          this->flow_(r, tr, changed, rested, t.id, now_ms, out);
      }
    }
  }

  if (c.valid) {
    for (const auto &r : this->rules_) {
      if (!applies(r, RuleKind::USAGE, t.id) || r.period == UsagePeriod::HOUR)
        continue;
      const bool day = r.period == UsagePeriod::DAY;
      const double use = day ? t.today : t.month;
      const int32_t period = day ? c.day : c.month;
      if (!std::isfinite(use) || use < r.high || this->fired_(r.uid, t.id, period))
        continue;
      this->mark_fired_(r.uid, t.id, period);
      out.push_back(this->message_(r, TextId::T_USAGE, day ? TextId::USAGE_DAY : TextId::USAGE_MONTH,
                                   {{"meter", name},
                                    {"value", format_ntfy_number(use, dec)},
                                    {"limit", format_ntfy_number(r.high, dec)},
                                    {"unit", unit}},
                                   "chart_with_upwards_trend"));
    }
  }

  if (t.fields.empty())
    return;
  for (const auto &r : this->rules_) {
    if (applies(r, RuleKind::ALARM, t.id)) {
      bool present = false;
      std::string field, value;
      for (const auto &f : t.fields) {
        if (f.kind != FieldKind::TEXT || !is_alarm_field(f.key))
          continue;
        present = true;
        if (field.empty() && !alarm_ok(f.text)) {
          field = f.key;
          value = f.text;
        }
      }
      if (!present)
        continue;
      State &s = this->states_[{r.uid, t.id}];
      const std::string prev = s.sig.substr(0, s.sig.find('='));
      switch (this->step_(s, field.empty() ? "" : field + "=" + value, now_ms)) {
        case Step::FIRE:
          out.push_back(this->message_(r, TextId::T_ALARM, TextId::ALARM,
                                       {{"meter", name}, {"field", field}, {"value", value}}, "rotating_light"));
          break;
        case Step::RECOVER:
          if (r.recovery) {
            std::string now_value = "OK";
            for (const auto &f : t.fields) {
              if (f.key == prev && f.kind == FieldKind::TEXT)
                now_value = f.text.empty() ? "OK" : f.text;
            }
            out.push_back(this->recovery_(r, TextId::ALARM_OK, {{"meter", name}, {"field", prev}, {"value", now_value}}));
          }
          break;
        case Step::NONE:
          break;
      }
    } else if (applies(r, RuleKind::VALUE, t.id)) {
      const JsonScalar *f = nullptr;
      for (const auto &x : t.fields) {
        if (x.key == r.field && x.kind == FieldKind::NUMBER && std::isfinite(x.num))
          f = &x;
      }
      if (f == nullptr)
        continue;
      const bool low = std::isfinite(r.low) && f->num < r.low;
      const bool high = std::isfinite(r.high) && f->num > r.high;
      State &s = this->states_[{r.uid, t.id}];
      const std::string label = r.label.empty() ? r.field : r.label;
      const std::string funit = field_meta(r.field, FieldKind::NUMBER, info != nullptr ? info->media : "").unit;
      TextParams p = {{"meter", name}, {"field", label}, {"value", format_ntfy_number(f->num, dec)}, {"unit", funit}};
      switch (this->step_(s, low ? "low" : high ? "high" : "", now_ms)) {
        case Step::FIRE:
          p.emplace_back("limit", format_ntfy_number(low ? r.low : r.high, dec));
          out.push_back(this->message_(r, TextId::T_VALUE, low ? TextId::VALUE_LOW : TextId::VALUE_HIGH, p, "warning"));
          break;
        case Step::RECOVER:
          if (r.recovery)
            out.push_back(this->recovery_(r, TextId::VALUE_OK, p));
          break;
        case Step::NONE:
          break;
      }
    }
  }
}

void NtfyAlerts::tick(uint32_t now_ms, std::vector<NtfyMessage> &out) {
  for (const auto &r : this->rules_) {
    if (!r.enabled || r.kind != RuleKind::SILENT)
      continue;
    for (const auto &m : this->meters_) {
      if (!r.meter.empty() && r.meter != m.id)
        continue;
      const Track &tr = this->tracks_[m.id];
      const uint32_t silence = now_ms - tr.heard_ms;
      if (silence < static_cast<uint32_t>(r.hours) * NTFY_HOUR_MS)
        continue;
      State &s = this->states_[{r.uid, m.id}];
      if (s.active)
        continue;
      s.active = true;
      out.push_back(this->message_(r, TextId::T_SILENT, TextId::SILENT,
                                   {{"meter", this->meter_name_(m.id)}, {"hours", std::to_string(hours_of(silence))}},
                                   "zzz"));
    }
  }
}

bool NtfyAlerts::summary_due(const NtfyClock &c) const {
  if (!c.valid)
    return false;
  return std::any_of(this->rules_.begin(), this->rules_.end(), [&](const NtfyRule &r) {
    return r.enabled && r.kind == RuleKind::SUMMARY && c.minute / 60 == r.hours && !this->fired_(r.uid, "", c.day);
  });
}

void NtfyAlerts::summary(const NtfyClock &c, const std::vector<NtfySummaryRow> &rows, std::vector<NtfyMessage> &out) {
  if (!c.valid)
    return;
  const std::string &dec = this->texts_.decimal;
  for (const auto &r : this->rules_) {
    if (!r.enabled || r.kind != RuleKind::SUMMARY || c.minute / 60 != r.hours || this->fired_(r.uid, "", c.day))
      continue;
    this->mark_fired_(r.uid, "", c.day);
    std::string body;
    for (const auto &m : this->meters_) {
      if (!r.meter.empty() && r.meter != m.id)
        continue;
      const NtfySummaryRow *row = nullptr;
      for (const auto &x : rows) {
        if (x.id == m.id)
          row = &x;
      }
      const std::string name = m.name.empty() ? m.id : m.name;
      std::string line;
      if (row != nullptr && std::isfinite(row->yesterday)) {
        line = render_text(this->texts_.get(TextId::SUMMARY_LINE), {{"meter", name},
                                                                    {"value", format_ntfy_number(row->yesterday, dec)},
                                                                    {"month", format_ntfy_number(row->month, dec)},
                                                                    {"unit", ntfy_unit(m.unit)}});
      } else {
        line = render_text(this->texts_.get(TextId::SUMMARY_NONE), {{"meter", name}});
      }
      body += (body.empty() ? "" : "\n") + line;
    }
    if (body.empty())
      continue;
    NtfyMessage msg = this->message_(r, TextId::T_SUMMARY, TextId::SUMMARY_NONE, {{"date", period_label(c.day - 1, false)}},
                                     "bar_chart");
    msg.body = body;
    out.push_back(std::move(msg));
  }
}

void NtfyAlerts::on_update(const std::string &latest, const std::string &current, std::vector<NtfyMessage> &out) {
  if (latest.empty() || latest == this->memory_.update_version)
    return;
  for (const auto &r : this->rules_) {
    if (!r.enabled || r.kind != RuleKind::UPDATE)
      continue;
    this->memory_.update_version = latest;
    this->memory_dirty_ = true;
    out.push_back(
        this->message_(r, TextId::T_UPDATE, TextId::UPDATE, {{"version", latest}, {"current", current}}, "arrow_up"));
  }
}

void NtfyAlerts::on_boot(BootReason reason, std::vector<NtfyMessage> &out) {
  TextId why = TextId::BOOT_OTHER;
  switch (reason) {
    case BootReason::POWER:
      why = TextId::BOOT_POWER;
      break;
    case BootReason::BROWNOUT:
      why = TextId::BOOT_BROWNOUT;
      break;
    case BootReason::CRASH:
      why = TextId::BOOT_CRASH;
      break;
    case BootReason::RESTART:
      why = TextId::BOOT_RESTART;
      break;
    case BootReason::OTHER:
      break;
  }
  for (const auto &r : this->rules_) {
    if (r.enabled && r.kind == RuleKind::BOOT)
      out.push_back(this->message_(r, TextId::T_BOOT, TextId::BOOT, {{"reason", this->texts_.get(why)}}, "electric_plug"));
  }
}

NtfyMessage NtfyAlerts::test_message() const {
  NtfyRule r;
  r.uid = 0;
  r.priority = 3;
  return this->message_(r, TextId::T_TEST, TextId::TEST, {}, TAG_OK);
}

}  // namespace esphome::wmbox
