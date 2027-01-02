#include "default_keys.h"

namespace esphome::wmbox {

namespace {

// "aabbccdd" (8 znaków hex) -> 4 bajty {aa,bb,cc,dd}. Zwraca false przy złej długości.
bool id_bytes(const std::string &id, uint8_t out[4]) {
  if (id.size() != 8)
    return false;
  for (int i = 0; i < 4; i++) {
    unsigned hi = id[i * 2], lo = id[i * 2 + 1];
    auto nib = [](unsigned c) -> int {
      if (c >= '0' && c <= '9')
        return c - '0';
      if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
      if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
      return -1;
    };
    int h = nib(hi), l = nib(lo);
    if (h < 0 || l < 0)
      return false;
    out[i] = static_cast<uint8_t>((h << 4) | l);
  }
  return true;
}

// 4 bajty powtórzone czterokrotnie -> klucz 16-bajtowy.
std::vector<uint8_t> repeat4(const uint8_t b[4]) {
  std::vector<uint8_t> k;
  k.reserve(16);
  for (int i = 0; i < 4; i++)
    k.insert(k.end(), b, b + 4);
  return k;
}

}  // namespace

std::vector<std::vector<uint8_t>> default_key_candidates(const std::string &id) {
  std::vector<std::vector<uint8_t>> out;

  // 1. Same zera — najczęstszy klucz fabryczny/„wyłączone szyfrowanie z kluczem".
  out.emplace_back(16, 0x00);
  // 2. Same 0xFF.
  out.emplace_back(16, 0xFF);
  // 3. Bajty rosnące 00 01 ... 0F.
  {
    std::vector<uint8_t> k(16);
    for (int i = 0; i < 16; i++)
      k[i] = static_cast<uint8_t>(i);
    out.push_back(std::move(k));
  }

  // 4–5. Klucze wyprowadzone z ID (leniwe ustawienia): ID powtórzone 4×
  //      w kolejności naturalnej i odwróconej (jak w ramce, od najmłodszego bajtu).
  uint8_t b[4];
  if (id_bytes(id, b)) {
    out.push_back(repeat4(b));
    uint8_t r[4] = {b[3], b[2], b[1], b[0]};
    out.push_back(repeat4(r));
  }

  return out;
}

}  // namespace esphome::wmbox
