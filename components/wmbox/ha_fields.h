// Pola licznika dla integracji: płaski JSON telegramu, metadane HA z przyrostka nazwy, polskie etykiety,
// katalog pól licznika, wybór domyślny i grupa „Z historii wmbox”. Czysty C++ (testowany na hoście).
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "reading_filter.h"

namespace esphome::wmbox {

enum class FieldKind : uint8_t { NUMBER = 0, TEXT = 1 };

struct JsonScalar {
  std::string key;
  FieldKind kind;
  double num{NAN};
  std::string text;
};
// Obiekt JSON z wartościami prostymi. false: to nie obiekt albo błąd składni.
// null, true/false, tablice i obiekty są pomijane.
bool parse_flat_json(const std::string &json, std::vector<JsonScalar> &out);
bool is_metadata_key(const std::string &key);    // _, media, meter, name, id, timestamp, device
bool valid_field_name(const std::string &name);  // [A-Za-z0-9_], 1..64 B (bezpieczne w temacie MQTT)

struct FieldMeta {
  std::string unit, device_class, state_class;
  bool diagnostic{false};
};
FieldMeta field_meta(const std::string &field, FieldKind kind, const std::string &media);  // tabela 6.1 spec
std::string field_label(const std::string &field);  // słownik i wzorce; nieznane: nazwa techniczna

inline constexpr size_t MAX_CATALOG_FIELDS = 48;
inline constexpr const char *NET_POWER_FIELD = "power_net_kw";

struct CatalogField {
  std::string name;
  FieldKind kind{FieldKind::NUMBER};
  double num{NAN};
  std::string text;
  bool has_value{false};
};
struct MeterCatalog {
  std::vector<CatalogField> fields;  // kolejność pierwszego pojawienia się
  size_t skipped{0};                 // pola pominięte przez limit (narastająco)
};
struct TrackedInput {
  std::array<std::string, 3> names;  // pole główne, T1, T2 ("" = brak)
  Reading value = no_reading();      // przyjęte przez filtr
  std::array<bool, 3> accepted{};
};
// true: w katalogu przybyło pole.
bool catalog_merge(MeterCatalog &c, const std::vector<JsonScalar> &scalars, const TrackedInput &t);
void catalog_add_known(MeterCatalog &c, const std::string &name, FieldKind kind);  // z zapisanego wyboru
const CatalogField *catalog_find(const MeterCatalog &c, const std::string &name);

std::array<std::string, 3> tracked_fields(const std::string &main_field);  // główne, T1, T2; "" → trzy puste
std::vector<std::string> default_selection(const MeterCatalog &c, const std::string &main_field);

enum class HistoryPeriod : uint8_t { TODAY = 0, YESTERDAY = 1, THIS_MONTH = 2, LAST_MONTH = 3 };
struct HistoryField {
  std::string name;
  uint8_t slot;  // 0 główne, 1 T1, 2 T2
  HistoryPeriod period;
};
std::vector<HistoryField> history_fields(bool t1, bool t2);  // 4, 8 albo 12; kolejność: slot, potem okres
FieldMeta history_meta(const FieldMeta &base, HistoryPeriod p);  // unit i device_class z base
std::string history_label(const std::string &main_field, uint8_t slot, HistoryPeriod p);

inline constexpr size_t TEXT_VALUE_MAX = 32;
std::string format_mqtt_number(double v);  // "%.6f" bez zer na końcu, bez wykładnika, -0 → 0; NaN/Inf → ""

}  // namespace esphome::wmbox
