#include "check.h"
#include "json_writer.h"

#include <cmath>

using namespace esphome::wmbox;

TEST(json_nested_and_commas) {
  JsonWriter w;
  w.begin_object()
      .key("a")
      .begin_array()
      .int_value(1)
      .int_value(2)
      .end_array()
      .key("b")
      .begin_object()
      .key("c")
      .bool_value(true)
      .end_object()
      .end_object();
  CHECK_EQ(w.str(), "{\"a\":[1,2],\"b\":{\"c\":true}}");
}

TEST(json_escapes_strings) {
  JsonWriter w;
  w.str_value("a\"b\\c\n\x01ł");
  CHECK_EQ(w.str(), "\"a\\\"b\\\\c\\n\\u0001ł\"");
}

TEST(json_numbers) {
  JsonWriter w;
  w.begin_array().num_value(NAN, 3).num_value(3.14159, 2).num_value(INFINITY, 1).end_array();
  CHECK_EQ(w.str(), "[null,3.14,null]");
}

TEST(json_trims_trailing_zeros) {
  JsonWriter w;
  w.begin_array().num_value(2.5, 3).num_value(2.0, 3).num_value(15694.05, 3).num_value(-0.0001, 3).end_array();
  CHECK_EQ(w.str(), "[2.5,2,15694.05,0]");
}

TEST(json_raw_value) {
  JsonWriter w;
  w.begin_array().raw_value("{\"x\":1}").int_value(2).end_array();
  CHECK_EQ(w.str(), "[{\"x\":1},2]");
}
