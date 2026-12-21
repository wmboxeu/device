#include "check.h"
#include "ha_samples.h"
#include "meter_catalogs.h"

#include <cmath>

using namespace esphome::wmbox;

namespace {

HaMeterInfo ami_info() { return {"10101010", "Prąd", "", "amiplus", "electricity", "total_energy_consumption_kwh"}; }

}  // namespace

TEST(catalogs_merge_creates_and_tracks) {
  MeterCatalogs c;
  std::vector<JsonScalar> sc;
  HaMeterInfo info = ami_info();
  CHECK(c.merge(info, AMI_JSON, {15694.05, NAN, NAN}, {true, false, false}, sc));
  const CatalogEntry *e = c.find("10101010");
  CHECK(e != nullptr);
  CHECK(!sc.empty());
  if (e == nullptr)
    return;
  const CatalogField *f = catalog_find(e->catalog, "total_energy_consumption_kwh");
  CHECK(f != nullptr);
  if (f != nullptr)
    CHECK_NEAR(f->num, 15694.05, 1e-9);
  const size_t before = e->catalog.fields.size();
  CHECK(!c.merge(info, "nie json", {NAN, NAN, NAN}, {}, sc));
  CHECK_EQ(c.find("10101010")->catalog.fields.size(), before);
}

TEST(catalogs_keep_known_media_and_main) {
  MeterCatalogs c;
  c.upsert(ami_info());
  HaMeterInfo bare{"10101010", "Prąd 2", "", "amiplus", "", ""};
  CatalogEntry &e = c.upsert(bare);
  CHECK_EQ(e.info.name, "Prąd 2");
  CHECK_EQ(e.info.media, "electricity");
  CHECK_EQ(e.info.main_field, "total_energy_consumption_kwh");
  HaMeterInfo other = ami_info();
  other.media = "gas";
  CHECK_EQ(c.upsert(other).info.media, "gas");
}

TEST(catalogs_seed_fills_only_empty) {
  MeterCatalogs c;
  HaMeterInfo a{"10101010", "Prąd", "", "amiplus", "", "a"};
  c.upsert(a);
  c.seed_info("10101010", "electricity", "b");
  CHECK_EQ(c.find("10101010")->info.main_field, "a");
  CHECK_EQ(c.find("10101010")->info.media, "electricity");
  HaMeterInfo empty{"20202020", "Woda", "", "apator162", "", ""};
  c.upsert(empty);
  c.seed_info("20202020", "water", "total_m3");
  CHECK_EQ(c.find("20202020")->info.main_field, "total_m3");
  CHECK_EQ(c.find("20202020")->info.media, "water");
  c.seed_field("10101010", "voltage_at_phase_1_v", FieldKind::NUMBER);
  const CatalogField *f = catalog_find(c.find("10101010")->catalog, "voltage_at_phase_1_v");
  CHECK(f != nullptr);
  if (f != nullptr)
    CHECK(!f->has_value);
  c.seed_field("10101010", "history_today", FieldKind::NUMBER);
  CHECK(catalog_find(c.find("10101010")->catalog, "history_today") == nullptr);
  CHECK_EQ(c.find("10101010")->catalog.fields.size(), 1u);
}

TEST(catalogs_reset_on_rename) {
  MeterCatalogs c;
  std::vector<JsonScalar> sc;
  c.merge(ami_info(), AMI_JSON, {15694.05, NAN, NAN}, {true, false, false}, sc);
  c.reset("nie_ma", "x");
  CHECK(c.find("x") == nullptr);
  CHECK(!c.find("10101010")->catalog.fields.empty());
  c.reset("10101010", "30303030");
  CHECK(c.find("10101010") == nullptr);
  const CatalogEntry *e = c.find("30303030");
  CHECK(e != nullptr);
  if (e == nullptr)
    return;
  CHECK(e->catalog.fields.empty());
  CHECK_EQ(e->info.id, "30303030");
  CHECK_EQ(e->info.name, "Prąd");
  c.keep_only({"20202020"});
  CHECK(c.find("30303030") == nullptr);
  c.upsert(ami_info());
  c.remove("10101010");
  CHECK(c.find("10101010") == nullptr);
}
