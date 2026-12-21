// Widoki historii dla API: JSON (panel) i CSV (Excel w polskiej wersji). Czysty C++ (testowany na hoście).
#pragma once

#include <cstdint>
#include <string>

#include "history.h"
#include "history_keeper.h"
#include "json_writer.h"

namespace esphome::wmbox {

std::string unit_label(const std::string &unit);  // kwh→kWh, mwh→MWh, gj→GJ, m3→m³, l→L, hca→HCA, inne bez zmian

// {"id","unit","tariffs","period","dates","state":[3][n],"use":[3][n],"since","current"}; NaN → null.
// open: rekord otwartego okresu (nullptr = brak); open_period: otwarty dzień albo miesiąc.
std::string history_json(const std::string &id, bool months, const Series &s, const OpenMeter *open,
                         int32_t open_period);
// BOM, separator ';', przecinek dziesiętny, tylko zamknięte okresy, najnowsze na górze.
std::string history_csv(bool months, const Series &s);
std::string history_csv_filename(const std::string &id, bool months);  // wmbox-<id>-dni.csv / -miesiace.csv

// {"energy":"done|waiting|none","energy_days":n,"energy_months":n,"water":...,"water_days":n,"water_months":n}
void write_import_status(JsonWriter &w, const HistoryMeta &meta, bool energy_available, bool water_available);

}  // namespace esphome::wmbox
