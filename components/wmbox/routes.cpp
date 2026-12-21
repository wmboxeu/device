#include "routes.h"

namespace esphome::wmbox {

namespace {

struct Fixed {
  std::string_view path;
  Action on_get;
  Action on_post;
};

// Action::METHOD_NOT_ALLOWED = metoda nieobsługiwana pod tym adresem
constexpr Fixed kFixed[] = {
    {"/api/status", Action::STATUS, Action::METHOD_NOT_ALLOWED},
    {"/api/meters", Action::METERS_LIST, Action::METER_ADD},
    {"/api/nearby", Action::NEARBY, Action::METHOD_NOT_ALLOWED},
    {"/api/drivers", Action::DRIVERS, Action::METHOD_NOT_ALLOWED},
    {"/api/wifi", Action::WIFI_GET, Action::WIFI_SAVE},
    {"/api/system/password", Action::METHOD_NOT_ALLOWED, Action::SYS_PASSWORD},
    {"/api/system/ap-password", Action::METHOD_NOT_ALLOWED, Action::SYS_AP_PASSWORD},
    {"/api/system/buzzer", Action::METHOD_NOT_ALLOWED, Action::SYS_BUZZER},
    {"/api/system/restart", Action::METHOD_NOT_ALLOWED, Action::SYS_RESTART},
    {"/api/system/factory-reset", Action::METHOD_NOT_ALLOWED, Action::SYS_FACTORY_RESET},
    {"/api/history", Action::HISTORY, Action::METHOD_NOT_ALLOWED},
    {"/api/history.csv", Action::HISTORY_CSV, Action::METHOD_NOT_ALLOWED},
    {"/api/integrations", Action::INTEGRATIONS, Action::METHOD_NOT_ALLOWED},
    {"/api/integrations/ha", Action::METHOD_NOT_ALLOWED, Action::HA_SAVE},
    {"/api/integrations/ha/fields", Action::HA_FIELDS, Action::HA_FIELDS_SAVE},
    {"/api/integrations/ha/remove", Action::METHOD_NOT_ALLOWED, Action::HA_REMOVE},
    {"/api/integrations/blynk", Action::METHOD_NOT_ALLOWED, Action::BLYNK_SAVE},
    {"/api/integrations/blynk/fields", Action::BLYNK_FIELDS, Action::BLYNK_FIELDS_SAVE},
};

Action pick(HttpVerb verb, Action on_get, Action on_post) {
  switch (verb) {
    case HttpVerb::GET:
      return on_get;
    case HttpVerb::POST:
      return on_post;
    default:
      return Action::METHOD_NOT_ALLOWED;
  }
}

bool starts_with(std::string_view s, std::string_view prefix) { return s.substr(0, prefix.size()) == prefix; }

}  // namespace

Route route_request(HttpVerb verb, std::string_view path) {
  Route r;
  if (path == "/" || path == "/index.html") {
    r.action = verb == HttpVerb::GET ? Action::PANEL : Action::NONE;
    return r;
  }
  if (path != "/api" && !starts_with(path, "/api/"))
    return r;  // NONE

  for (const auto &f : kFixed) {
    if (path == f.path) {
      r.action = pick(verb, f.on_get, f.on_post);
      return r;
    }
  }

  constexpr std::string_view kMeters = "/api/meters/";
  if (starts_with(path, kMeters)) {
    std::string_view rest = path.substr(kMeters.size());
    const size_t slash = rest.find('/');
    std::string_view id = rest.substr(0, slash);
    if (!id.empty()) {
      if (slash == std::string_view::npos) {
        r.action = pick(verb, Action::METHOD_NOT_ALLOWED, Action::METER_UPDATE);
        r.id = std::string(id);
        return r;
      }
      if (rest.substr(slash) == "/delete") {
        r.action = pick(verb, Action::METHOD_NOT_ALLOWED, Action::METER_DELETE);
        r.id = std::string(id);
        return r;
      }
    }
  }

  r.action = Action::NOT_FOUND;
  return r;
}

PublicAsset public_asset(HttpVerb verb, std::string_view path) {
  if (verb != HttpVerb::GET)
    return PublicAsset::NONE;
  if (path == "/manifest.webmanifest")
    return PublicAsset::MANIFEST;
  if (path == "/icon-192.png")
    return PublicAsset::ICON_192;
  if (path == "/icon-512.png")
    return PublicAsset::ICON_512;
  if (path == "/apple-touch-icon.png")
    return PublicAsset::APPLE_TOUCH_ICON;
  if (path == "/favicon.svg")
    return PublicAsset::FAVICON;
  if (!lang_code(path).empty())
    return PublicAsset::LANG;
  return PublicAsset::NONE;
}

std::string_view lang_code(std::string_view path) {
  constexpr std::string_view PREFIX = "/lang/";
  constexpr std::string_view SUFFIX = ".json";
  if (path.size() != PREFIX.size() + 2 + SUFFIX.size() || path.substr(0, PREFIX.size()) != PREFIX ||
      path.substr(PREFIX.size() + 2) != SUFFIX)
    return {};
  std::string_view code = path.substr(PREFIX.size(), 2);
  for (char c : code) {
    if (c < 'a' || c > 'z')
      return {};
  }
  return code;
}

}  // namespace esphome::wmbox
