// Telegramy testowe z komentarzy sterowników wmbusmeters (esphome-components @1bf7738).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// driver_apator162.cpp:266 — id 20202020, bez klucza, total_m3 = 3.843
inline const char *APATOR162_FRAME =
    "6E4401062020202005077A9A006085|2F2F0F0A734393CC0000435B0183001A54E06F630291342510|"
    "030F00007B013E0B00003E0B00003E0B00003E0B00003E0B00003E0B00003E0B0000650000003D0000003D0000003D00000000"
    "000000A0910CB003FFFFFFFFFFFFFFFFFFFFA62B|";

// driver_amiplus.cpp:311 — id 10101010, bez klucza, total_energy_consumption_kwh = 15694.05
inline const char *AMIPLUS_FRAME =
    "4E4401061010101002027A00004005_2F2F0E035040691500000B2B300300066D00790C7423400C78371204860BABC8FC1000"
    "00000E833C8074000000000BAB3C0000000AFDC9FC0136022F2F2F2F2F";

// driver_amiplus.cpp:338 — MyElectricity5, id 56914504, bez klucza: total 308.82, tariff_1 308.82, tariff_2 0
inline const char *AMIPLUS_TARIFF_FRAME =
    "9e4401060445915601027a3d0390052f2f066dc076091935800c78044591560e032088300000008e10032088300000008e2003000000"
    "0000008e30030000000000008e8010030000000000000e833c2702000000008e10833c2702000000008e20833c0000000000008e3083"
    "3c0000000000008e8010833c0000000000000afdc8fc0136240afdc8fc0262240afdc8fc0389222f2f2f2f2f2f2f2f2f2f2f2f";

// driver_aventieswm.cpp:121 — id 61070071, klucz A004EB23329A477F1DD2D7820B56EB3D, total_m3 = 466.472
inline const char *AVENTIES_KEY = "A004EB23329A477F1DD2D7820B56EB3D";
inline const char *AVENTIES_FRAME =
    "76442104710007612507727100076121042507B5006005E2E95A3C2A1279A5415E6732679B43369FD5FDDDD783EEEBB48236"
    "D34E7C94AF0A18A5FDA5F7D64111EB42D4D891622139F2952F9D12A20088DFA4CF8123871123EE1F6C1DCEA414879DDB4E05"
    "E508F1826D7EFBA6964DF804C9261EA23BBF03";

// Pomija '_' i '|'.
inline std::vector<uint8_t> hex(const char *s) {
  std::vector<uint8_t> out;
  while (*s) {
    if (*s == '_' || *s == '|') {
      s++;
      continue;
    }
    unsigned b = 0;
    std::sscanf(s, "%2x", &b);
    out.push_back(static_cast<uint8_t>(b));
    s += 2;
  }
  return out;
}

// ID w ramce jest zapisane od najmłodszego bajtu (bajty 4–7): "aabbccdd" -> dd cc bb aa.
inline std::vector<uint8_t> with_id(std::vector<uint8_t> frame, const std::string &id) {
  for (int i = 0; i < 4; i++) {
    unsigned b = 0;
    std::sscanf(id.c_str() + 2 * (3 - i), "%2x", &b);
    frame[4 + i] = static_cast<uint8_t>(b);
  }
  return frame;
}

// APATOR162_FRAME z producentem 0x1234 (bajty 2–3), którego nie wykrywa żaden sterownik.
inline std::vector<uint8_t> unknown_frame() {
  auto f = hex(APATOR162_FRAME);
  f[2] = 0x34;
  f[3] = 0x12;
  return f;
}
