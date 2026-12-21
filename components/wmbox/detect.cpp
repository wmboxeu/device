#include "detect.h"

#include <algorithm>
#include <iterator>

#include "esphome/components/wmbus_common/meters.h"

namespace esphome::wmbox {

namespace {

// Pozycje dopisywane po sprawdzeniu na prawdziwych licznikach (kod producenta, rodzaj, wersja z „Wykryte w pobliżu”).
const DetectionOverride kOverrides[] = {
    {0, 0, 0, nullptr},  // wartownik (pusta tabela)
};

}  // namespace

std::string detect_driver(Telegram &hdr) {
  int mfct = hdr.dll_mfct, media = hdr.dll_type, version = hdr.dll_version;
  if (hdr.tpl_id_found) {
    mfct = hdr.tpl_mfct;
    media = hdr.tpl_type;
    version = hdr.tpl_version;
  }
  for (const auto &o : kOverrides) {
    if (o.driver == nullptr)
      continue;
    if (o.mfct == mfct && o.media == media && (o.version < 0 || o.version == version))
      return o.driver;
  }
  DriverInfo di = pickMeterDriver(&hdr);
  std::string name = di.name().str();
  if (name == "auto" || name == "unknown")
    return "";
  return name;
}

bool driver_exists(const std::string &name) {
  if (name.empty() || name == "auto")
    return false;
  DriverInfo di;
  return lookupDriverInfo(name, &di);
}

std::vector<std::string> driver_names() {
  std::vector<std::string> names;
  for (DriverInfo *di : allDrivers()) {
    std::string n = di->name().str();
    if (!n.empty() && n != "auto")
      names.push_back(n);
  }
  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  return names;
}

std::string driver_manufacturer(const std::string &driver) {
  if (driver.empty() || driver == "auto")
    return "";
  DriverInfo *di = lookupDriver(driver);
  if (di == nullptr || di->detect().empty())
    return "";
  std::string m = manufacturer(di->detect()[0].mfct);
  return m == "Unknown" ? "" : m;
}

}  // namespace esphome::wmbox
