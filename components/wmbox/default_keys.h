// Kandydaci kluczy domyślnych do automatycznej próby odszyfrowania, gdy licznik
// jest zaszyfrowany, a użytkownik nie podał klucza. Obejmuje tylko przypadki,
// które realnie się zdarzają w licznikach zostawionych na ustawieniach fabrycznych:
// klucz z samych zer, trywialne wzorce bajtów oraz klucze wyprowadzone z ID.
// NIE jest to atak na AES — poprawnie nadany klucz jest nie do odgadnięcia.
//
// Bajty kandydatów istnieją wyłącznie w default_keys.cpp: nie trafiają do logów,
// API ani JSON-a. Zwracany jest tylko klucz, który zadziałał (jako zwykły klucz licznika).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace esphome::wmbox {

// Lista kandydatów (po 16 bajtów) dla danego ID licznika (8 znaków hex).
// Kolejność: od najczęstszych (same zera) do wyprowadzonych z ID.
std::vector<std::vector<uint8_t>> default_key_candidates(const std::string &id);

}  // namespace esphome::wmbox
