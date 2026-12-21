// Minimalny zapis JSON do std::string (przecinki i ucieczki znaków automatycznie).
// Czysty C++ bez nagłówków ESPHome.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace esphome::wmbox {

class JsonWriter {
 public:
  JsonWriter &begin_object();
  JsonWriter &end_object();
  JsonWriter &begin_array();
  JsonWriter &end_array();
  JsonWriter &key(const char *k);
  JsonWriter &str_value(const std::string &s);
  JsonWriter &int_value(int64_t n);
  JsonWriter &num_value(double v, int decimals);  // NaN/Inf -> null
  JsonWriter &bool_value(bool b);
  JsonWriter &null_value();
  JsonWriter &raw_value(const std::string &json);  // gotowy fragment JSON
  const std::string &str() const { return out_; }

 private:
  void before_value_();
  void append_escaped_(const std::string &s);

  std::string out_;
  std::vector<bool> first_;  // dla każdego otwartego kontenera: czy następny element jest pierwszy
  bool after_key_{false};
};

}  // namespace esphome::wmbox
