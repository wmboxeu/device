// Mapowanie metody i ścieżki HTTP na akcję panelu/API (czyste, testowane na hoście).
#pragma once

#include <string>
#include <string_view>

namespace esphome::wmbox {

enum class HttpVerb { GET, POST, OTHER };

enum class Action {
  NONE,  // nie nasz adres: zostaje dla innych obsług serwera www
  PANEL,
  OTA_UPLOAD,  // POST /update (wgrywanie firmware z ota: web_server); nasz handler przejmuje je tylko bez hasła panelu
  STATUS,
  METERS_LIST,
  METER_ADD,
  METER_UPDATE,
  METER_DELETE,
  NEARBY,
  DRIVERS,
  WIFI_GET,
  WIFI_SAVE,
  WIFI_SCAN,  // POST /api/wifi/scan
  SYS_PASSWORD,
  SYS_AP_PASSWORD,
  SYS_BUZZER,
  SYS_RESTART,
  SYS_FACTORY_RESET,
  SYS_UPDATE_CHECK,    // POST /api/system/update/check
  SYS_UPDATE_INSTALL,  // POST /api/system/update/install
  SYS_UPDATE_AUTO,     // POST /api/system/update/auto {enabled}
  HISTORY,      // GET /api/history?id=&period=days|months
  HISTORY_CSV,  // GET /api/history.csv?id=&period=days|months
  INTEGRATIONS,    // GET /api/integrations
  HA_SAVE,         // POST /api/integrations/ha
  HA_FIELDS,       // GET /api/integrations/ha/fields?id=
  HA_FIELDS_SAVE,  // POST /api/integrations/ha/fields?id=
  HA_REMOVE,       // POST /api/integrations/ha/remove
  BLYNK_SAVE,         // POST /api/integrations/blynk
  BLYNK_FIELDS,       // GET /api/integrations/blynk/fields?id=
  BLYNK_FIELDS_SAVE,  // POST /api/integrations/blynk/fields?id=
  NTFY_SAVE,        // POST /api/integrations/ntfy
  NTFY_RULES_SAVE,  // POST /api/integrations/ntfy/rules
  NTFY_TEST,        // POST /api/integrations/ntfy/test
  NOT_FOUND,           // nieznany adres /api/...
  METHOD_NOT_ALLOWED,  // znany adres, zła metoda
};

struct Route {
  Action action{Action::NONE};
  std::string id;  // segment <id> z /api/meters/<id>[/delete], bez normalizacji
};

Route route_request(HttpVerb verb, std::string_view path);

// Ochrona przed CSRF: przeglądarka dokłada do zapytania z innej strony nagłówek Origin. POST jest dozwolony,
// gdy Origin nie ma (curl, skrypty, starsze przeglądarki przy tym samym źródle) albo jego host (z portem) jest
// taki sam jak w nagłówku Host. "null" i obce hosty są odrzucane.
bool origin_allowed(std::string_view origin, std::string_view host);

// Pliki dostępne bez logowania (manifest i ikony: przeglądarka pobiera je bez danych logowania).
enum class PublicAsset { NONE, MANIFEST, ICON_192, ICON_512, APPLE_TOUCH_ICON, FAVICON, LANG };

PublicAsset public_asset(HttpVerb verb, std::string_view path);  // tylko GET

// Kod języka z /lang/<kod>.json (dwie małe litery) albo pusty widok; paczki tłumaczeń panelu.
std::string_view lang_code(std::string_view path);

}  // namespace esphome::wmbox
