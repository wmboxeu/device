// Przykładowe JSON-y telegramów (z komentarzy sterowników wmbusmeters) dla testów integracji HA.
// Na końcu dopisane pola, które dodaje MeterEngine: "device":"wmbox","rssi_dbm":-60.
#pragma once

#include <string>
#include <vector>

#include "ha_fields.h"

// driver_amiplus.cpp:312 — MyElectricity1, id 10101010
inline const char *AMI_JSON =
    R"({"_":"telegram","media":"electricity","meter":"amiplus","name":"MyElectricity1","id":"10101010",)"
    R"("total_energy_consumption_kwh":15694.05,"current_power_consumption_kw":0.33,"total_energy_production_kwh":7.48,)"
    R"("current_power_production_kw":0,"voltage_at_phase_1_v":236,"device_date_time":"2019-03-20 12:57:00",)"
    R"("timestamp":"1111-11-11T11:11:11Z","device":"wmbox","rssi_dbm":-60})";

// driver_amiplus.cpp:340 — MyElectricity5, id 56914504 (strefy, trzy fazy)
inline const char *AMI_TARIFF_JSON =
    R"({"_":"telegram","media":"electricity","meter":"amiplus","name":"MyElectricity5","id":"56914504",)"
    R"("total_energy_consumption_kwh":308.82,"total_energy_consumption_tariff_1_kwh":308.82,)"
    R"("total_energy_consumption_tariff_2_kwh":0,"total_energy_consumption_tariff_3_kwh":0,)"
    R"("total_energy_production_kwh":0.227,"total_energy_production_tariff_1_kwh":0.227,)"
    R"("total_energy_production_tariff_2_kwh":0,"total_energy_production_tariff_3_kwh":0,)"
    R"("voltage_at_phase_1_v":243.6,"voltage_at_phase_2_v":246.2,"voltage_at_phase_3_v":228.9,)"
    R"("device_date_time":"2024-05-25 09:54:00","timestamp":"1111-11-11T11:11:11Z","device":"wmbox","rssi_dbm":-60})";

// driver_aventieswm.cpp:122 — Votten, id 61070071 (woda)
inline const char *WATER_JSON =
    R"({"_":"telegram","media":"water","meter":"aventieswm","name":"Votten","id":"61070071","total_m3":466.472,)"
    R"("consumption_at_set_date_1_m3":465.96,"consumption_at_set_date_2_m3":458.88,"consumption_at_set_date_3_m3":449.65,)"
    R"("consumption_at_set_date_4_m3":442.35,"consumption_at_set_date_5_m3":431.07,"consumption_at_set_date_6_m3":423.98,)"
    R"("consumption_at_set_date_7_m3":415.23,"consumption_at_set_date_8_m3":409.03,"consumption_at_set_date_9_m3":400.79,)"
    R"("consumption_at_set_date_10_m3":393.2,"consumption_at_set_date_11_m3":388.63,"consumption_at_set_date_12_m3":379.26,)"
    R"("consumption_at_set_date_13_m3":371.26,"consumption_at_set_date_14_m3":357.84,"status":"OK","error_flags":"",)"
    R"("timestamp":"1111-11-11T11:11:11Z","device":"wmbox","rssi_dbm":-60})";

inline std::vector<esphome::wmbox::JsonScalar> parse(const char *json) {
  std::vector<esphome::wmbox::JsonScalar> out;
  esphome::wmbox::parse_flat_json(json, out);
  return out;
}
