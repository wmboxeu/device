// Wybór sterownika wmbusmeters na podstawie nagłówka telegramu.
// Czysty C++ (bez ESPHome poza biblioteką wmbus_common).
#pragma once

#include <string>
#include <vector>

#include "esphome/components/wmbus_common/wmbus.h"

namespace esphome::wmbox {

// Liczniki czytane innym sterownikiem niż ten, który wykrywa wmbusmeters.
struct DetectionOverride {
  int mfct;
  int media;
  int version;  // -1 = dowolna
  const char *driver;
};

// hdr: po Telegram::parseHeader. Najpierw tabela własna, potem pickMeterDriver. "" gdy brak.
std::string detect_driver(Telegram &hdr);
bool driver_exists(const std::string &name);
// Posortowane nazwy sterowników, bez "auto" i bez duplikatów.
std::vector<std::string> driver_names();
// Producent z pierwszego wpisu wykrywania sterownika ("Apator, Poland"); "" gdy brak sterownika,
// brak wykrywania albo producent nieznany.
std::string driver_manufacturer(const std::string &driver);

}  // namespace esphome::wmbox
