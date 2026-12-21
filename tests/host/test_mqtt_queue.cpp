#include "check.h"
#include "mqtt_queue.h"

#include <string>
#include <vector>

using namespace esphome::wmbox;

namespace {

MqttMessage must(const std::string &topic, const std::string &payload = "x") {
  return MqttMessage{topic, payload, true, true};
}
MqttMessage value(const std::string &topic, const std::string &payload) {
  return MqttMessage{topic, payload, true, false};
}

// Wysyła do `out` najwyżej `room` wiadomości (miejsce w outboxie).
std::vector<MqttMessage> flush_some(MqttOutQueue &q, size_t room) {
  std::vector<MqttMessage> out;
  q.flush([&](const MqttMessage &m) {
    if (out.size() >= room)
      return false;
    out.push_back(m);
    return true;
  });
  return out;
}

std::string topics(const std::vector<MqttMessage> &v) {
  std::string s;
  for (const auto &m : v)
    s += (s.empty() ? "" : ",") + m.topic + "=" + m.payload;
  return s;
}

}  // namespace

TEST(mqtt_queue_without_connection_keeps_must_deliver_drops_values) {
  MqttOutQueue q;
  CHECK(q.keep(must("cfg/a"), false) == MqttOutQueue::Lost::NOTHING);
  CHECK(q.keep(value("val/a", "1"), false) == MqttOutQueue::Lost::THIS_VALUE);
  CHECK_EQ(topics(flush_some(q, 10)), std::string("cfg/a=x"));
  CHECK(q.empty());
}

TEST(mqtt_queue_flushes_must_deliver_first_then_values_and_resumes) {
  MqttOutQueue q;
  q.keep(must("cfg/a"), true);
  q.keep(value("val/a", "1"), true);
  q.keep(must("cfg/b"), true);
  q.keep(value("val/b", "2"), true);
  CHECK_EQ(topics(flush_some(q, 3)), std::string("cfg/a=x,cfg/b=x,val/a=1"));
  CHECK(!q.empty());
  CHECK_EQ(topics(flush_some(q, 0)), std::string(""));
  CHECK_EQ(topics(flush_some(q, 10)), std::string("val/b=2"));
  CHECK(q.empty());
}

TEST(mqtt_queue_keeps_only_latest_value_per_topic) {
  MqttOutQueue q;
  q.keep(value("val/a", "1"), true);
  q.keep(value("val/b", "5"), true);
  CHECK(q.keep(value("val/a", "2"), true) == MqttOutQueue::Lost::NOTHING);
  CHECK_EQ(topics(flush_some(q, 10)), std::string("val/a=2,val/b=5"));
}

TEST(mqtt_queue_removal_discards_older_value_of_same_topic) {
  MqttOutQueue q;
  q.keep(value("val/a", "1"), true);
  q.keep(must("val/a", ""), true);
  CHECK_EQ(topics(flush_some(q, 10)), std::string("val/a="));
}

TEST(mqtt_queue_full_pending_drops_oldest) {
  MqttOutQueue q;
  for (size_t i = 0; i < MqttOutQueue::MAX_PENDING; i++)
    CHECK(q.keep(must("cfg/" + std::to_string(i)), true) == MqttOutQueue::Lost::NOTHING);
  CHECK(q.keep(must("cfg/last"), true) == MqttOutQueue::Lost::OLDEST_PENDING);
  const auto out = flush_some(q, 1000);
  CHECK_EQ(out.size(), MqttOutQueue::MAX_PENDING);
  CHECK_EQ(out.front().topic, std::string("cfg/1"));
  CHECK_EQ(out.back().topic, std::string("cfg/last"));
}

TEST(mqtt_queue_full_values_drop_new_topics_but_update_known) {
  MqttOutQueue q;
  for (size_t i = 0; i < MqttOutQueue::MAX_VALUES; i++)
    q.keep(value("val/" + std::to_string(i), "1"), true);
  CHECK(q.keep(value("val/new", "1"), true) == MqttOutQueue::Lost::THIS_VALUE);
  CHECK(q.keep(value("val/0", "2"), true) == MqttOutQueue::Lost::NOTHING);
  const auto out = flush_some(q, 1000);
  CHECK_EQ(out.size(), MqttOutQueue::MAX_VALUES);
  CHECK_EQ(out.front().payload, std::string("2"));
}

TEST(mqtt_queue_disconnect_drops_values_keeps_must_deliver) {
  MqttOutQueue q;
  q.keep(must("cfg/a"), true);
  q.keep(value("val/a", "1"), true);
  q.keep(value("val/b", "1"), true);
  CHECK_EQ(q.drop_values(), static_cast<size_t>(2));
  CHECK_EQ(topics(flush_some(q, 10)), std::string("cfg/a=x"));
  q.keep(must("cfg/b"), true);
  q.clear();
  CHECK(q.empty());
}

TEST(mqtt_queue_keeps_non_retained_parts_separately) {
  // części batch_ds Blynka (bez retain) to różne treści na jednym temacie: żadna nie może nadpisać innej
  MqttOutQueue q;
  CHECK(q.keep(MqttMessage{"batch_ds", "{\"a\":1}", false, false}, true) == MqttOutQueue::Lost::NOTHING);
  CHECK(q.keep(MqttMessage{"batch_ds", "{\"b\":2}", false, false}, true) == MqttOutQueue::Lost::NOTHING);
  CHECK(q.keep(value("t", "1"), true) == MqttOutQueue::Lost::NOTHING);
  CHECK(q.keep(value("t", "2"), true) == MqttOutQueue::Lost::NOTHING);  // retained: najnowsza wartość tematu
  CHECK_EQ(topics(flush_some(q, 10)), "batch_ds={\"a\":1},batch_ds={\"b\":2},t=2");
}
