#include "check.h"
#include "routes.h"

using namespace esphome::wmbox;

static Route get(const char *p) { return route_request(HttpVerb::GET, p); }
static Route post(const char *p) { return route_request(HttpVerb::POST, p); }

TEST(routes_panel_only_on_get) {
  CHECK(get("/").action == Action::PANEL);
  CHECK(get("/index.html").action == Action::PANEL);
  // POST na "/" i obce adresy (np. /events serwera www) zostają dla innych obsług
  CHECK(post("/").action == Action::NONE);
  CHECK(get("/events").action == Action::NONE);
  CHECK(get("/sensor/uptime").action == Action::NONE);
  CHECK(get("/apix").action == Action::NONE);
}

TEST(routes_simple_api) {
  CHECK(get("/api/status").action == Action::STATUS);
  CHECK(get("/api/meters").action == Action::METERS_LIST);
  CHECK(post("/api/meters").action == Action::METER_ADD);
  CHECK(get("/api/nearby").action == Action::NEARBY);
  CHECK(get("/api/drivers").action == Action::DRIVERS);
  CHECK(get("/api/wifi").action == Action::WIFI_GET);
  CHECK(post("/api/wifi").action == Action::WIFI_SAVE);
  CHECK(post("/api/wifi/scan").action == Action::WIFI_SCAN);
  CHECK(get("/api/wifi/scan").action == Action::METHOD_NOT_ALLOWED);
  CHECK(post("/api/system/password").action == Action::SYS_PASSWORD);
  CHECK(post("/api/system/ap-password").action == Action::SYS_AP_PASSWORD);
  CHECK(post("/api/system/buzzer").action == Action::SYS_BUZZER);
  CHECK(get("/api/system/buzzer").action == Action::METHOD_NOT_ALLOWED);
  CHECK(post("/api/system/restart").action == Action::SYS_RESTART);
  CHECK(post("/api/system/factory-reset").action == Action::SYS_FACTORY_RESET);
  CHECK(post("/api/system/update/check").action == Action::SYS_UPDATE_CHECK);
  CHECK(post("/api/system/update/install").action == Action::SYS_UPDATE_INSTALL);
  CHECK(post("/api/system/update/auto").action == Action::SYS_UPDATE_AUTO);
  CHECK(get("/api/system/update/install").action == Action::METHOD_NOT_ALLOWED);  // instalacja tylko POST-em
}

TEST(routes_ota_upload_tylko_post) {
  CHECK(post("/update").action == Action::OTA_UPLOAD);
  CHECK(get("/update").action == Action::NONE);  // reszta należy do serwera www ESPHome
  CHECK(post("/updates").action == Action::NONE);
}

TEST(origin_allowed_blokuje_obce_zrodla) {
  CHECK(origin_allowed("", "wmbox.local"));                     // bez Origin: curl, skrypty
  CHECK(origin_allowed("http://wmbox.local", "wmbox.local"));   // panel z tego samego adresu
  CHECK(origin_allowed("http://WMBOX.local", "wmbox.local"));   // wielkość liter bez znaczenia
  CHECK(origin_allowed("http://192.168.1.20:80", "192.168.1.20:80"));
  CHECK(origin_allowed("https://wmbox.local", "wmbox.local"));
  CHECK(!origin_allowed("http://zlosliwa.example", "wmbox.local"));
  CHECK(!origin_allowed("http://wmbox.local.zlosliwa.example", "wmbox.local"));
  CHECK(!origin_allowed("http://wmbox.local:8080", "wmbox.local"));  // inny port to inne źródło
  CHECK(!origin_allowed("null", "wmbox.local"));                // np. strona z file:// albo sandbox
  CHECK(!origin_allowed("file://", "wmbox.local"));
  CHECK(!origin_allowed("http://wmbox.local", ""));             // brak Host: nie ufamy
}

TEST(routes_meter_id_from_path) {
  Route r = post("/api/meters/12345678");
  CHECK(r.action == Action::METER_UPDATE);
  CHECK_EQ(r.id, std::string("12345678"));
  r = post("/api/meters/12345678/delete");
  CHECK(r.action == Action::METER_DELETE);
  CHECK_EQ(r.id, std::string("12345678"));
}

TEST(routes_wrong_method_is_405) {
  CHECK(post("/api/status").action == Action::METHOD_NOT_ALLOWED);
  CHECK(get("/api/meters/12345678").action == Action::METHOD_NOT_ALLOWED);
  CHECK(get("/api/meters/12345678/delete").action == Action::METHOD_NOT_ALLOWED);
  CHECK(get("/api/system/restart").action == Action::METHOD_NOT_ALLOWED);
  CHECK(route_request(HttpVerb::OTHER, "/api/meters").action == Action::METHOD_NOT_ALLOWED);
}

TEST(routes_unknown_api_is_404) {
  CHECK(get("/api").action == Action::NOT_FOUND);
  CHECK(get("/api/").action == Action::NOT_FOUND);
  CHECK(get("/api/status/").action == Action::NOT_FOUND);
  CHECK(post("/api/meters/").action == Action::NOT_FOUND);
  CHECK(post("/api/meters//delete").action == Action::NOT_FOUND);
  CHECK(post("/api/meters/a/b").action == Action::NOT_FOUND);
  CHECK(post("/api/meters/12345678/delete/x").action == Action::NOT_FOUND);
  CHECK(get("/api/system").action == Action::NOT_FOUND);
  CHECK(post("/api/system/nope").action == Action::NOT_FOUND);
}

TEST(history_routes) {
  CHECK(route_request(HttpVerb::GET, "/api/history").action == Action::HISTORY);
  CHECK(route_request(HttpVerb::GET, "/api/history.csv").action == Action::HISTORY_CSV);
  CHECK(route_request(HttpVerb::POST, "/api/history").action == Action::METHOD_NOT_ALLOWED);
}

TEST(public_assets_outside_auth_router) {
  CHECK(route_request(HttpVerb::GET, "/manifest.webmanifest").action == Action::NONE);
  CHECK(public_asset(HttpVerb::GET, "/manifest.webmanifest") == PublicAsset::MANIFEST);
  CHECK(public_asset(HttpVerb::GET, "/icon-192.png") == PublicAsset::ICON_192);
  CHECK(public_asset(HttpVerb::GET, "/icon-512.png") == PublicAsset::ICON_512);
  CHECK(public_asset(HttpVerb::GET, "/apple-touch-icon.png") == PublicAsset::APPLE_TOUCH_ICON);
  CHECK(public_asset(HttpVerb::GET, "/favicon.svg") == PublicAsset::FAVICON);
  CHECK(public_asset(HttpVerb::POST, "/favicon.svg") == PublicAsset::NONE);
  CHECK(public_asset(HttpVerb::GET, "/api/status") == PublicAsset::NONE);
}

TEST(lang_packs_are_public_assets) {
  CHECK(public_asset(HttpVerb::GET, "/lang/de.json") == PublicAsset::LANG);
  CHECK(lang_code("/lang/de.json") == "de");
  CHECK(public_asset(HttpVerb::POST, "/lang/de.json") == PublicAsset::NONE);
  CHECK(route_request(HttpVerb::GET, "/lang/de.json").action == Action::NONE);
  CHECK(lang_code("/lang/DE.json").empty());
  CHECK(lang_code("/lang/deu.json").empty());
  CHECK(lang_code("/lang/d.json").empty());
  CHECK(lang_code("/lang/../a.json").empty());
  CHECK(lang_code("/lang/de.json.gz").empty());
  CHECK(lang_code("/api/de.json").empty());
}

TEST(integration_routes) {
  CHECK(route_request(HttpVerb::GET, "/api/integrations").action == Action::INTEGRATIONS);
  CHECK(route_request(HttpVerb::POST, "/api/integrations").action == Action::METHOD_NOT_ALLOWED);
  CHECK(route_request(HttpVerb::POST, "/api/integrations/ha").action == Action::HA_SAVE);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/ha").action == Action::METHOD_NOT_ALLOWED);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/ha/fields").action == Action::HA_FIELDS);
  CHECK(route_request(HttpVerb::POST, "/api/integrations/ha/fields").action == Action::HA_FIELDS_SAVE);
  CHECK(route_request(HttpVerb::POST, "/api/integrations/ha/remove").action == Action::HA_REMOVE);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/ha/remove").action == Action::METHOD_NOT_ALLOWED);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/blynk").action == Action::METHOD_NOT_ALLOWED);
}

TEST(blynk_routes) {
  CHECK(route_request(HttpVerb::POST, "/api/integrations/blynk").action == Action::BLYNK_SAVE);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/blynk/fields").action == Action::BLYNK_FIELDS);
  CHECK(route_request(HttpVerb::POST, "/api/integrations/blynk/fields").action == Action::BLYNK_FIELDS_SAVE);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/blynk/remove").action == Action::NOT_FOUND);
}

TEST(ntfy_routes) {
  CHECK(route_request(HttpVerb::POST, "/api/integrations/ntfy").action == Action::NTFY_SAVE);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/ntfy").action == Action::METHOD_NOT_ALLOWED);
  CHECK(route_request(HttpVerb::POST, "/api/integrations/ntfy/rules").action == Action::NTFY_RULES_SAVE);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/ntfy/rules").action == Action::METHOD_NOT_ALLOWED);
  CHECK(route_request(HttpVerb::POST, "/api/integrations/ntfy/test").action == Action::NTFY_TEST);
  CHECK(route_request(HttpVerb::GET, "/api/integrations/ntfy/test").action == Action::METHOD_NOT_ALLOWED);
}
