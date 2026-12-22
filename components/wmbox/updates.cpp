#include "updates.h"

#include <algorithm>

#include "json_writer.h"

namespace esphome::wmbox {

const char *update_state_name(UpdateState s) {
  switch (s) {
    case UpdateState::NO_UPDATE:
      return "up_to_date";
    case UpdateState::AVAILABLE:
      return "available";
    case UpdateState::INSTALLING:
      return "installing";
    default:
      return "unknown";
  }
}

std::string update_json(const UpdateView &v) {
  JsonWriter w;
  w.begin_object();
  w.key("supported").bool_value(v.available);
  w.key("state").str_value(update_state_name(v.state));
  w.key("current").str_value(v.current);
  w.key("latest").str_value(v.latest);
  w.key("summary").str_value(v.summary);
  w.key("release_url").str_value(v.release_url);
  w.key("progress");
  if (v.state == UpdateState::INSTALLING && v.progress_known)
    w.int_value(std::clamp(v.progress_pct, 0, 100));
  else
    w.null_value();
  w.key("auto").bool_value(v.auto_update);
  w.end_object();
  return w.str();
}

}  // namespace esphome::wmbox
