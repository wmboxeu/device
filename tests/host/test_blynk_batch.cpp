#include "blynk_batch.h"
#include "check.h"

#include <cmath>
#include <cstdio>

using namespace esphome::wmbox;

TEST(batch_numbers_and_text) {
  auto p = batch_parts({{"Energia pobrana", FieldKind::NUMBER, 15694.05, ""}, {"Stan", FieldKind::TEXT, NAN, "OK \"x\""}});
  CHECK_EQ(p.size(), 1u);
  if (p.size() == 1)
    CHECK_EQ(p[0], "{\"Energia pobrana\":15694.05,\"Stan\":\"OK \\\"x\\\"\"}");
  auto q = batch_parts({{"Napięcie L1", FieldKind::NUMBER, 230.0, ""}, {"Ujemna", FieldKind::NUMBER, -0.000001, ""},
                        {"Ścieżka", FieldKind::TEXT, NAN, "a\\b"}});
  CHECK_EQ(q.size(), 1u);
  if (q.size() == 1)
    CHECK_EQ(q[0], "{\"Napięcie L1\":230,\"Ujemna\":-0.000001,\"Ścieżka\":\"a\\\\b\"}");
}

TEST(batch_skips_missing_and_clips_text) {
  CHECK(batch_parts({}).empty());
  CHECK(batch_parts({{"A", FieldKind::NUMBER, NAN, ""}, {"B", FieldKind::TEXT, NAN, ""},
                     {"C", FieldKind::NUMBER, INFINITY, ""}})
            .empty());
  auto p = batch_parts({{"T", FieldKind::TEXT, NAN, std::string(40, 'x')}});
  CHECK_EQ(p.size(), 1u);
  if (p.size() == 1)
    CHECK_EQ(p[0], "{\"T\":\"" + std::string(32, 'x') + "\"}");
  auto q = batch_parts({{"A", FieldKind::NUMBER, NAN, ""}, {"B", FieldKind::NUMBER, 0.0, ""}});
  CHECK_EQ(q.size(), 1u);
  if (q.size() == 1)
    CHECK_EQ(q[0], "{\"B\":0}");  // zero tylko gdy licznik je podał
}

TEST(batch_splits_under_limit) {
  std::vector<BlynkValue> in;
  for (int i = 0; i < 50; i++) {
    char head[8];
    std::snprintf(head, sizeof head, "s%02d", i);
    std::string name = head;
    name += std::string(64 - name.size(), 'x');
    in.push_back({name, FieldKind::NUMBER, 123456.789, ""});
  }
  auto parts = batch_parts(in);
  CHECK(parts.size() >= 4);
  std::vector<std::string> keys;
  for (const auto &p : parts) {
    CHECK(p.size() <= BL_PART_MAX);
    std::vector<JsonScalar> sc;
    CHECK(parse_flat_json(p, sc));
    for (const auto &s : sc) {
      keys.push_back(s.key);
      CHECK(s.kind == FieldKind::NUMBER);
    }
  }
  CHECK_EQ(keys.size(), 50u);
  for (size_t i = 0; i < keys.size() && i < in.size(); i++)
    CHECK_EQ(keys[i], in[i].stream);
}

TEST(msgs_month_and_info) {
  CHECK_EQ(msgs_month(1, 60), 43200u);
  CHECK_EQ(msgs_month(3, 60), 129600u);
  CHECK_EQ(msgs_month(1, 30), 86400u);
  CHECK_EQ(msgs_month(0, 60), 0u);
  CHECK_EQ(msgs_month(1, 0), 0u);
  CHECK_EQ(info_mcu_json("1.0.0", "Dec 18 2026, 10:00:00", 1536),
           "{\"ver\":\"1.0.0\",\"build\":\"Dec 18 2026, 10:00:00\",\"type\":\"wmbox\",\"rxbuff\":1536}");
}
