// Wspólny katalog pól liczników dla integracji (HA, Blynk): dane licznika i pola z telegramów.
// Scala telegram tylko HaPublisher::on_telegram (przez merge); Blynk tylko czyta. Czysty C++ (testowany na hoście).
#pragma once

#include <array>
#include <string>
#include <vector>

#include "ha_discovery.h"
#include "ha_fields.h"
#include "reading_filter.h"

namespace esphome::wmbox {

struct CatalogEntry {
  HaMeterInfo info;  // media i main_field: ostatnie niepuste
  MeterCatalog catalog;
};

class MeterCatalogs {
 public:
  // nowy albo aktualizacja; puste media/main_field nie kasują znanych
  CatalogEntry &upsert(const HaMeterInfo &info);
  // tylko puste pola wpisu (z zapisanego wyboru integracji); brak wpisu: nic
  void seed_info(const std::string &id, const std::string &media, const std::string &main_field);
  // pole znane z zapisanego wyboru (bez wartości); history_* pomijane; brak wpisu: tworzy pusty wpis
  void seed_field(const std::string &id, const std::string &field, FieldKind kind);
  // upsert + parse_flat_json + catalog_merge (śledzone: tracked_fields(main_field wpisu));
  // false: zły JSON, katalog bez zmian
  bool merge(const HaMeterInfo &info, const std::string &fields_json, const Reading &tracked,
             const std::array<bool, 3> &accepted, std::vector<JsonScalar> &scalars);
  CatalogEntry *find(const std::string &id);
  const CatalogEntry *find(const std::string &id) const;
  void keep_only(const std::vector<std::string> &ids);
  void remove(const std::string &id);
  // brak old: nic; inaczej wpis new usunięty, old → id new, pusty katalog (dane licznika zostają)
  void reset(const std::string &old_id, const std::string &new_id);

 private:
  std::vector<CatalogEntry> entries_;
};

}  // namespace esphome::wmbox
