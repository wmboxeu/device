#include "json_writer.h"

#include <cmath>
#include <cstdio>

namespace esphome::wmbox {

void JsonWriter::before_value_() {
  if (this->after_key_) {
    this->after_key_ = false;
    return;
  }
  if (!this->first_.empty()) {
    if (!this->first_.back())
      this->out_ += ',';
    this->first_.back() = false;
  }
}

void JsonWriter::append_escaped_(const std::string &s) {
  this->out_ += '"';
  for (char ch : s) {
    const unsigned char c = static_cast<unsigned char>(ch);
    switch (c) {
      case '"':
        this->out_ += "\\\"";
        break;
      case '\\':
        this->out_ += "\\\\";
        break;
      case '\n':
        this->out_ += "\\n";
        break;
      case '\r':
        this->out_ += "\\r";
        break;
      case '\t':
        this->out_ += "\\t";
        break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          this->out_ += buf;
        } else {
          this->out_ += ch;
        }
    }
  }
  this->out_ += '"';
}

JsonWriter &JsonWriter::begin_object() {
  this->before_value_();
  this->out_ += '{';
  this->first_.push_back(true);
  return *this;
}

JsonWriter &JsonWriter::end_object() {
  this->out_ += '}';
  if (!this->first_.empty())
    this->first_.pop_back();
  return *this;
}

JsonWriter &JsonWriter::begin_array() {
  this->before_value_();
  this->out_ += '[';
  this->first_.push_back(true);
  return *this;
}

JsonWriter &JsonWriter::end_array() {
  this->out_ += ']';
  if (!this->first_.empty())
    this->first_.pop_back();
  return *this;
}

JsonWriter &JsonWriter::key(const char *k) {
  this->before_value_();
  this->append_escaped_(k);
  this->out_ += ':';
  this->after_key_ = true;
  return *this;
}

JsonWriter &JsonWriter::str_value(const std::string &s) {
  this->before_value_();
  this->append_escaped_(s);
  return *this;
}

JsonWriter &JsonWriter::int_value(int64_t n) {
  this->before_value_();
  this->out_ += std::to_string(n);
  return *this;
}

JsonWriter &JsonWriter::num_value(double v, int decimals) {
  this->before_value_();
  if (!std::isfinite(v)) {
    this->out_ += "null";
    return *this;
  }
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
  // usuń zbędne zera po przecinku (2.500 -> 2.5, 2.000 -> 2, -0.000 -> 0)
  std::string s(buf);
  if (s.find('.') != std::string::npos) {
    while (s.back() == '0')
      s.pop_back();
    if (s.back() == '.')
      s.pop_back();
  }
  if (s == "-0")
    s = "0";
  this->out_ += s;
  return *this;
}

JsonWriter &JsonWriter::bool_value(bool b) {
  this->before_value_();
  this->out_ += b ? "true" : "false";
  return *this;
}

JsonWriter &JsonWriter::null_value() {
  this->before_value_();
  this->out_ += "null";
  return *this;
}

JsonWriter &JsonWriter::raw_value(const std::string &json) {
  this->before_value_();
  this->out_ += json;
  return *this;
}

}  // namespace esphome::wmbox
