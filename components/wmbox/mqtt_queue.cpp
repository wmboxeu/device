#include "mqtt_queue.h"

#include <algorithm>

namespace esphome::wmbox {

MqttOutQueue::Lost MqttOutQueue::keep(const MqttMessage &m, bool connected) {
  // wartość retained to stan tematu (czeka tylko najnowsza); bez retain każda wiadomość jest osobna (części Blynka)
  auto same_topic = [&m](const MqttMessage &v) { return v.retain && v.topic == m.topic; };
  auto it = m.retain ? std::find_if(this->values_.begin(), this->values_.end(), same_topic) : this->values_.end();
  if (m.must_deliver) {
    if (it != this->values_.end())
      this->values_.erase(it);
    Lost lost = Lost::NOTHING;
    if (this->pending_.size() >= MAX_PENDING) {
      this->pending_.pop_front();
      lost = Lost::OLDEST_PENDING;
    }
    this->pending_.push_back(m);
    return lost;
  }
  if (!connected)
    return Lost::THIS_VALUE;
  if (it != this->values_.end()) {
    *it = m;
    return Lost::NOTHING;
  }
  if (this->values_.size() >= MAX_VALUES)
    return Lost::THIS_VALUE;
  this->values_.push_back(m);
  return Lost::NOTHING;
}

size_t MqttOutQueue::drop_values() {
  const size_t n = this->values_.size();
  this->values_.clear();
  return n;
}

void MqttOutQueue::clear() {
  this->pending_.clear();
  this->values_.clear();
}

}  // namespace esphome::wmbox
