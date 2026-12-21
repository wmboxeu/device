// Kodowanie blobów NVS integracji: bajty, u16 (little endian), napisy z długością w 1 bajcie (≤ 255 B).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace esphome::wmbox::blob {

inline void put_u8(std::vector<uint8_t> &out, uint8_t v) { out.push_back(v); }
inline void put_u16(std::vector<uint8_t> &out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xFF));
  out.push_back(static_cast<uint8_t>(v >> 8));
}
inline void put_str(std::vector<uint8_t> &out, const std::string &s) {
  const size_t len = std::min<size_t>(s.size(), 255);
  out.push_back(static_cast<uint8_t>(len));
  out.insert(out.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(len));
}

class Reader {
 public:
  Reader(const uint8_t *data, size_t len) : data_(data), len_(len) {}
  bool u8(uint8_t &v) {
    if (this->pos_ >= this->len_)
      return false;
    v = this->data_[this->pos_++];
    return true;
  }
  bool u16(uint16_t &v) {
    uint8_t lo, hi;
    if (!this->u8(lo) || !this->u8(hi))
      return false;
    v = static_cast<uint16_t>(lo | (hi << 8));
    return true;
  }
  bool str(std::string &s) {
    uint8_t n;
    if (!this->u8(n) || this->len_ - this->pos_ < n)
      return false;
    s.assign(reinterpret_cast<const char *>(this->data_ + this->pos_), n);
    this->pos_ += n;
    return true;
  }
  bool at_end() const { return this->pos_ == this->len_; }

 private:
  const uint8_t *data_;
  size_t len_;
  size_t pos_{0};
};

}  // namespace esphome::wmbox::blob
