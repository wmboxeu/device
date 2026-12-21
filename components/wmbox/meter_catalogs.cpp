#include "meter_catalogs.h"

#include <algorithm>

namespace esphome::wmbox {

CatalogEntry &MeterCatalogs::upsert(const HaMeterInfo &info) {
  CatalogEntry *e = this->find(info.id);
  if (e == nullptr) {
    this->entries_.push_back(CatalogEntry{info, MeterCatalog{}});
    return this->entries_.back();
  }
  const std::string media = info.media.empty() ? e->info.media : info.media;
  const std::string main = info.main_field.empty() ? e->info.main_field : info.main_field;
  e->info = info;
  e->info.media = media;
  e->info.main_field = main;
  return *e;
}

void MeterCatalogs::seed_info(const std::string &id, const std::string &media, const std::string &main_field) {
  CatalogEntry *e = this->find(id);
  if (e == nullptr)
    return;
  if (e->info.media.empty())
    e->info.media = media;
  if (e->info.main_field.empty())
    e->info.main_field = main_field;
}

void MeterCatalogs::seed_field(const std::string &id, const std::string &field, FieldKind kind) {
  if (field.rfind("history_", 0) == 0)
    return;
  CatalogEntry *e = this->find(id);
  if (e == nullptr) {
    HaMeterInfo info;
    info.id = id;
    e = &this->upsert(info);
  }
  catalog_add_known(e->catalog, field, kind);
}

bool MeterCatalogs::merge(const HaMeterInfo &info, const std::string &fields_json, const Reading &tracked,
                          const std::array<bool, 3> &accepted, std::vector<JsonScalar> &scalars) {
  CatalogEntry &e = this->upsert(info);
  scalars.clear();
  if (!parse_flat_json(fields_json, scalars))
    return false;
  catalog_merge(e.catalog, scalars, TrackedInput{tracked_fields(e.info.main_field), tracked, accepted});
  return true;
}

CatalogEntry *MeterCatalogs::find(const std::string &id) {
  for (auto &e : this->entries_)
    if (e.info.id == id)
      return &e;
  return nullptr;
}

const CatalogEntry *MeterCatalogs::find(const std::string &id) const {
  for (const auto &e : this->entries_)
    if (e.info.id == id)
      return &e;
  return nullptr;
}

void MeterCatalogs::keep_only(const std::vector<std::string> &ids) {
  this->entries_.erase(std::remove_if(this->entries_.begin(), this->entries_.end(),
                                      [&ids](const CatalogEntry &e) {
                                        return std::find(ids.begin(), ids.end(), e.info.id) == ids.end();
                                      }),
                       this->entries_.end());
}

void MeterCatalogs::remove(const std::string &id) {
  this->entries_.erase(std::remove_if(this->entries_.begin(), this->entries_.end(),
                                      [&id](const CatalogEntry &e) { return e.info.id == id; }),
                       this->entries_.end());
}

void MeterCatalogs::reset(const std::string &old_id, const std::string &new_id) {
  if (old_id == new_id || this->find(old_id) == nullptr)
    return;
  this->remove(new_id);
  CatalogEntry *e = this->find(old_id);
  e->info.id = new_id;
  e->catalog = MeterCatalog{};
}

}  // namespace esphome::wmbox
