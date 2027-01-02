#include "web_api.h"

#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "esphome/core/defines.h"
#include "esphome/components/json/json_util.h"
#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif

#include "config.h"
#include "history_views.h"
#include "views.h"
#include "web_assets.h"
#include "wmbox_component.h"

namespace esphome::wmbox {

namespace {

constexpr const char *OK_JSON = R"({"ok":true})";
constexpr const char *OK_RESTART_JSON = R"({"ok":true,"restart_required":true})";
constexpr const char *BAD_DATA = "Niepoprawne dane.";
constexpr const char *OTA_NEEDS_PASSWORD = "Wgrywanie firmware wymaga hasła panelu. Ustaw je w zakładce System.";

// Tekstowe pole obiektu JSON; brak pola albo inny typ -> def.
std::string str_field(JsonObject obj, const char *key, const char *def = "") {
  JsonVariant v = obj[key];
  if (v.is<const char *>())
    return v.as<const char *>();
  return def;
}

bool has_str(JsonObject obj, const char *key) { return obj[key].is<const char *>(); }

// Parsuje treść jako obiekt JSON; false = pusta, nie-JSON albo nie obiekt.
template<typename F> bool with_object(const std::string &body, F &&fn) {
  if (body.empty())
    return false;  // parse_json zalogowałby błąd dla pustej treści
  return json::parse_json(body, [&](JsonObject root) -> bool {
    if (root.isNull())
      return false;
    fn(root);
    return true;
  });
}

MeterConfig meter_from(JsonObject root, const std::string &path_id) {
  MeterConfig cfg;
  cfg.id = has_str(root, "id") ? str_field(root, "id") : path_id;
  cfg.key = str_field(root, "key");
  cfg.name = str_field(root, "name");
  cfg.driver = str_field(root, "driver", "auto");
  if (cfg.driver.empty())
    cfg.driver = "auto";
  return cfg;
}

// Zapis ustawień HA czeka na pętlę, a ta przy rozłączaniu do 10 s dostarcza resztę wiadomości.
constexpr uint32_t HA_LINK_TIMEOUT_MS = 15000;
constexpr size_t MAX_FIELD_CHOICES = 64;

// Klucz opcjonalny: brak (albo null) → false; tekst → true; inny typ → bad.
bool optional_str(JsonObject obj, const char *key, std::string &out, bool &bad) {
  JsonVariant v = obj[key];
  if (v.isNull())
    return false;
  if (!v.is<const char *>()) {
    bad = true;
    return false;
  }
  out = v.as<const char *>();
  return true;
}

// {"enabled":bool,"host":str,"port":int,"user":str,"password"?:str,"prefix"?:str}
bool ha_input_from(JsonObject root, HaConfigInput &in) {
  if (!root["enabled"].is<bool>() || !has_str(root, "host") || !root["port"].is<int32_t>() || !has_str(root, "user"))
    return false;
  in.enabled = root["enabled"].as<bool>();
  in.host = str_field(root, "host");
  in.port = root["port"].as<int32_t>();
  in.user = str_field(root, "user");
  bool bad = false;
  in.has_password = optional_str(root, "password", in.password, bad);
  in.has_prefix = optional_str(root, "prefix", in.prefix, bad);
  return !bad;
}

enum class FieldsParse : uint8_t { OK, BAD, TOO_MANY };

// {"fields":[{"field":str,"entity_id"?:str}, ...]}
FieldsParse field_choices_from(JsonObject root, std::vector<FieldChoice> &out) {
  if (!root["fields"].is<JsonArray>())
    return FieldsParse::BAD;
  JsonArray arr = root["fields"].as<JsonArray>();
  if (arr.size() > MAX_FIELD_CHOICES)
    return FieldsParse::TOO_MANY;
  for (JsonVariant v : arr) {
    if (!v.is<JsonObject>())
      return FieldsParse::BAD;
    JsonObject o = v.as<JsonObject>();
    if (!has_str(o, "field"))
      return FieldsParse::BAD;
    FieldChoice c;
    c.field = str_field(o, "field");
    bool bad = false;
    optional_str(o, "entity_id", c.entity_id, bad);
    if (bad)
      return FieldsParse::BAD;
    out.push_back(std::move(c));
  }
  return FieldsParse::OK;
}

// {"enabled":bool,"token"?:str,"server"?:str,"interval_s"?:int}; brak klucza (albo null) = bez zmian
bool blynk_input_from(JsonObject root, BlynkConfigInput &in) {
  if (!root["enabled"].is<bool>())
    return false;
  in.enabled = root["enabled"].as<bool>();
  bool bad = false;
  in.has_token = optional_str(root, "token", in.token, bad);
  in.has_server = optional_str(root, "server", in.server, bad);
  JsonVariant iv = root["interval_s"];
  if (!iv.isNull()) {
    if (!iv.is<int32_t>())
      return false;
    in.has_interval = true;
    in.interval_s = iv.as<int32_t>();
  }
  return !bad;
}

// {"fields":[{"field":str,"stream":str}, ...]}
FieldsParse stream_choices_from(JsonObject root, std::vector<StreamChoice> &out) {
  if (!root["fields"].is<JsonArray>())
    return FieldsParse::BAD;
  JsonArray arr = root["fields"].as<JsonArray>();
  if (arr.size() > BL_MAX_FIELDS)
    return FieldsParse::TOO_MANY;
  for (JsonVariant v : arr) {
    if (!v.is<JsonObject>())
      return FieldsParse::BAD;
    JsonObject o = v.as<JsonObject>();
    if (!has_str(o, "field") || !has_str(o, "stream"))
      return FieldsParse::BAD;
    out.push_back(StreamChoice{str_field(o, "field"), str_field(o, "stream")});
  }
  return FieldsParse::OK;
}

// {"enabled":bool,"server":str,"topic":str,"user":str,"password"?:str,"quiet":bool,"quiet_from":int,
//  "quiet_to":int,"lang"?:str,"decimal"?:str,"texts"?:{klucz:tekst}}; teksty powiadomień w języku panelu
bool ntfy_input_from(JsonObject root, NtfyConfigInput &in, bool &has_texts, std::string &lang, std::string &decimal,
                     TextParams &texts) {
  if (!root["enabled"].is<bool>() || !has_str(root, "server") || !has_str(root, "topic") || !has_str(root, "user") ||
      !root["quiet"].is<bool>() || !root["quiet_from"].is<int32_t>() || !root["quiet_to"].is<int32_t>())
    return false;
  in.enabled = root["enabled"].as<bool>();
  in.server = str_field(root, "server");
  in.topic = str_field(root, "topic");
  in.user = str_field(root, "user");
  in.quiet = root["quiet"].as<bool>();
  in.quiet_from = root["quiet_from"].as<int32_t>();
  in.quiet_to = root["quiet_to"].as<int32_t>();
  bool bad = false;
  in.has_password = optional_str(root, "password", in.password, bad);
  JsonVariant tv = root["texts"];
  has_texts = !tv.isNull();
  if (has_texts) {
    if (!tv.is<JsonObject>() || !has_str(root, "lang") || !has_str(root, "decimal"))
      return false;
    lang = str_field(root, "lang");
    decimal = str_field(root, "decimal");
    for (JsonPair kv : tv.as<JsonObject>()) {
      if (!kv.value().is<const char *>())
        return false;
      texts.emplace_back(kv.key().c_str(), kv.value().as<const char *>());
    }
  }
  return !bad;
}

// Liczba albo null (= bez granicy); inny typ → false.
bool optional_num(JsonObject obj, const char *key, double &out) {
  JsonVariant v = obj[key];
  if (v.isNull()) {
    out = NAN;
    return true;
  }
  if (!v.is<double>())
    return false;
  out = v.as<double>();
  return true;
}

// {"uid"?:int,"kind":str,"enabled":bool,"meter"?:str,"field"?:str,"label"?:str,"period"?:str,"low"?:num|null,
//  "high"?:num|null,"hours"?:int,"priority":int,"recovery"?:bool}
bool ntfy_rule_from(JsonObject o, NtfyRule &r) {
  if (!has_str(o, "kind") || !parse_rule_kind(str_field(o, "kind"), r.kind) || !o["enabled"].is<bool>() ||
      !o["priority"].is<int32_t>())
    return false;
  r.enabled = o["enabled"].as<bool>();
  const int32_t prio = o["priority"].as<int32_t>();
  r.priority = static_cast<uint8_t>(prio >= 0 && prio <= 255 ? prio : 0);  // poza zakresem: komunikat z walidacji
  JsonVariant uid = o["uid"];
  if (!uid.isNull()) {
    if (!uid.is<int32_t>() || uid.as<int32_t>() < 0 || uid.as<int32_t>() > 255)
      return false;
    r.uid = static_cast<uint8_t>(uid.as<int32_t>());
  }
  bool bad = false;
  optional_str(o, "meter", r.meter, bad);
  optional_str(o, "field", r.field, bad);
  optional_str(o, "label", r.label, bad);
  std::string period;
  if (optional_str(o, "period", period, bad) && !parse_usage_period(period, r.period))
    return false;
  if (!optional_num(o, "low", r.low) || !optional_num(o, "high", r.high))
    return false;
  JsonVariant hours = o["hours"];
  if (!hours.isNull()) {
    if (!hours.is<int32_t>() || hours.as<int32_t>() < 0 || hours.as<int32_t>() > 65535)
      return false;
    r.hours = static_cast<uint16_t>(hours.as<int32_t>());
  }
  JsonVariant rec = o["recovery"];
  if (!rec.isNull()) {
    if (!rec.is<bool>())
      return false;
    r.recovery = rec.as<bool>();
  }
  return !bad;
}

// {"rules":[...]}
FieldsParse ntfy_rules_from(JsonObject root, std::vector<NtfyRule> &out) {
  if (!root["rules"].is<JsonArray>())
    return FieldsParse::BAD;
  JsonArray arr = root["rules"].as<JsonArray>();
  if (arr.size() > NTFY_MAX_RULES)
    return FieldsParse::TOO_MANY;
  for (JsonVariant v : arr) {
    NtfyRule r;
    if (!v.is<JsonObject>() || !ntfy_rule_from(v.as<JsonObject>(), r))
      return FieldsParse::BAD;
    out.push_back(std::move(r));
  }
  return FieldsParse::OK;
}

}  // namespace

Route WebApi::route_(AsyncWebServerRequest *request) {
  char buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef url = request->url_to(buf);
  HttpVerb verb = HttpVerb::OTHER;
  if (request->method() == HTTP_GET)
    verb = HttpVerb::GET;
  else if (request->method() == HTTP_POST)
    verb = HttpVerb::POST;
  return route_request(verb, std::string_view(url.c_str(), url.size()));
}

bool WebApi::canHandle(AsyncWebServerRequest *request) const {
  const Route r = route_(request);
  if (r.action == Action::NONE)
    return false;
  // /update obsługuje ota: web_server; my przejmujemy je (i odrzucamy) tylko wtedy, gdy panel nie ma hasła.
  // Ten handler jest rejestrowany przed OTA (setup_priority), więc pierwszy trafia na zapytanie.
  if (r.action == Action::OTA_UPLOAD)
    return !parent_->has_panel_password();
#ifdef USE_CAPTIVE_PORTAL
  // captive portal odpowiada na każdy GET, gdy działa (wykrywanie portalu przez telefon); API zostaje nasze
  if (r.action == Action::PANEL && captive_portal::global_captive_portal != nullptr &&
      captive_portal::global_captive_portal->is_active())
    return false;
#endif
  return true;
}

void WebApi::handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
  if (index == 0) {
    this->body_.clear();
    this->body_complete_ = false;
    if (total <= MAX_BODY)
      this->body_.reserve(total);
  }
  if (total > MAX_BODY)
    return;  // 413 wyśle handleRequest
  this->body_.append(reinterpret_cast<const char *>(data), len);
  if (index + len >= total)
    this->body_complete_ = true;
}

void WebApi::handleRequest(AsyncWebServerRequest *request) {
  const Route r = route_(request);

  // wgrywanie firmware bez hasła panelu: odrzucone przed czytaniem treści (plik jest większy niż MAX_BODY)
  if (r.action == Action::OTA_UPLOAD) {
    this->body_ = std::string();
    this->body_complete_ = false;
    this->send_error_(request, 403, OTA_NEEDS_PASSWORD);
    return;
  }

  // treść tylko z tego zapytania: kompletna i zgodna z Content-Length (przerwane zapytanie jej nie zostawi)
  std::string body;
  if (this->body_complete_ && this->body_.size() == request->contentLength())
    body = std::move(this->body_);
  this->body_ = std::string();
  this->body_complete_ = false;

  if (request->contentLength() > MAX_BODY) {
    this->send_error_(request, 413, "Za duże zapytanie.");
    return;
  }

  // CSRF: POST z obcego źródła (Origin inny niż Host) odrzucamy, zanim cokolwiek zmieni stan
  if (request->method() == HTTP_POST) {
    const optional<std::string> origin = request->get_header("Origin");
    const optional<std::string> host = request->get_header("Host");
    if (!origin_allowed(origin.has_value() ? std::string_view(*origin) : std::string_view(),
                        host.has_value() ? std::string_view(*host) : std::string_view())) {
      this->send_error_(request, 403, "Zapytanie z innej strony zostało odrzucone.");
      return;
    }
  }

  WmboxComponent *p = this->parent_;
  switch (r.action) {
    case Action::PANEL:
      this->serve_panel_(request);
      return;
    case Action::STATUS:
      this->send_json_(request, 200, p->status_json());
      return;
    case Action::METERS_LIST:
      this->send_json_(request, 200, p->cached_meters_json());
      return;
    case Action::NEARBY:
      this->send_json_(request, 200, p->cached_nearby_json());
      return;
    case Action::DRIVERS: {
      static const std::string drivers = drivers_json();  // lista stała dla danego firmware
      this->send_json_(request, 200, drivers);
      return;
    }
    case Action::WIFI_GET:
      this->send_json_(request, 200, p->wifi_json());
      return;

    case Action::METER_ADD:
    case Action::METER_UPDATE: {
      MeterConfig cfg;
      if (!with_object(body, [&](JsonObject root) { cfg = meter_from(root, r.id); })) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      std::string result;
      if (r.action == Action::METER_ADD) {
        result = p->run_in_loop([p, cfg]() { return p->add_meter(cfg); });
      } else {
        std::string id = r.id;
        result = p->run_in_loop([p, id, cfg]() { return p->update_meter(id, cfg); });
      }
      this->send_result_(request, result, OK_JSON);
      return;
    }
    case Action::METER_DELETE: {
      std::string id = r.id;
      this->send_result_(request, p->run_in_loop([p, id]() { return p->remove_meter(id); }), OK_JSON);
      return;
    }

    case Action::WIFI_SAVE: {
      std::string ssid, password;
      if (!with_object(body, [&](JsonObject root) {
            ssid = str_field(root, "ssid");
            password = str_field(root, "password");
          })) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      this->send_result_(request, p->run_in_loop([p, ssid, password]() { return p->save_wifi(ssid, password); }),
                         OK_JSON);
      return;
    }
    case Action::WIFI_SCAN:
      this->send_result_(request, p->run_in_loop([p]() { return p->scan_wifi(); }), OK_JSON);
      return;
    case Action::SYS_PASSWORD:
    case Action::SYS_AP_PASSWORD: {
      std::string pw;
      bool present = false;
      if (!with_object(body, [&](JsonObject root) {
            present = has_str(root, "password");
            pw = str_field(root, "password");
          }) ||
          !present) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      if (r.action == Action::SYS_PASSWORD) {
        this->send_result_(request, p->run_in_loop([p, pw]() { return p->set_panel_password(pw); }), OK_JSON);
      } else {
        this->send_result_(request, p->run_in_loop([p, pw]() { return p->set_ap_password(pw); }), OK_RESTART_JSON);
      }
      return;
    }
    case Action::SYS_BUZZER: {
      bool on = false;
      bool present = false;
      if (!with_object(body, [&](JsonObject root) {
            present = root["enabled"].is<bool>();
            on = root["enabled"].as<bool>();
          }) ||
          !present) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      this->send_result_(request, p->run_in_loop([p, on]() { return p->set_buzzer(on); }), OK_JSON);
      return;
    }
    case Action::SYS_RESTART:
      this->send_result_(request, p->run_in_loop([p]() {
        p->schedule_restart();
        return std::string();
      }),
                         OK_JSON);
      return;
    case Action::SYS_UPDATE_CHECK:
      this->send_result_(request, p->run_in_loop([p]() { return p->check_update(); }), OK_JSON);
      return;
    case Action::SYS_UPDATE_INSTALL:
      this->send_result_(request, p->run_in_loop([p]() { return p->install_update(); }), OK_JSON);
      return;
    case Action::SYS_UPDATE_AUTO: {
      bool on = false;
      bool present = false;
      if (!with_object(body, [&](JsonObject root) {
            present = root["enabled"].is<bool>();
            on = root["enabled"].as<bool>();
          }) ||
          !present) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      this->send_result_(request, p->run_in_loop([p, on]() { return p->set_auto_update(on); }), OK_JSON);
      return;
    }
    case Action::SYS_FACTORY_RESET: {
      std::string confirm;
      if (!body.empty() && !with_object(body, [&](JsonObject root) { confirm = str_field(root, "confirm"); })) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      if (confirm != "USUN") {
        this->send_error_(request, 400, "Potwierdź kasowanie.");
        return;
      }
      this->send_result_(request, p->run_in_loop([p]() {
        p->factory_reset();
        return std::string();
      }),
                         OK_JSON);
      return;
    }

    case Action::HISTORY:
    case Action::HISTORY_CSV: {
      const std::string period = request->arg("period");
      if (period != "days" && period != "months") {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      std::string id;
      if (!normalize_id(request->arg("id"), id)) {
        this->send_error_(request, 404, NO_SUCH_METER);
        return;
      }
      const bool months = period == "months";
      const bool csv = r.action == Action::HISTORY_CSV;
      // historia czytana z NVS i składana w pętli (jedyny wątek, który zna stan otwartego dnia)
      auto out = std::make_shared<std::string>();
      const std::string result = p->run_in_loop(
          [p, id, months, csv, out]() { return p->history_export(id, months, csv, *out); }, 5000);
      if (result == NO_SUCH_METER) {
        this->send_error_(request, 404, NO_SUCH_METER);
      } else if (!result.empty()) {
        this->send_result_(request, result, OK_JSON);
      } else if (!csv) {
        this->send_json_(request, 200, *out);
      } else {
        // httpd zapamiętuje wskaźnik nagłówka: tekst musi żyć do send()
        const std::string disposition = "attachment; filename=\"" + history_csv_filename(id, months) + "\"";
        AsyncWebServerResponse *resp = request->beginResponse(200, "text/csv; charset=utf-8", *out);
        resp->addHeader("Content-Disposition", disposition.c_str());
        resp->addHeader("Cache-Control", "no-store");
        request->send(resp);
      }
      return;
    }

    case Action::INTEGRATIONS:
      this->send_json_(request, 200, p->cached_integrations_json());
      return;
    case Action::HA_SAVE: {
      HaConfigInput in;
      bool ok = false;
      if (!with_object(body, [&](JsonObject root) { ok = ha_input_from(root, in); }) || !ok) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      // wyłączenie albo zmiana brokera czeka do 10 s na dostarczenie statusu "offline"
      this->send_result_(request, p->run_in_loop([p, in]() { return p->ha_save_config(in); }, HA_LINK_TIMEOUT_MS),
                         OK_JSON);
      return;
    }
    case Action::HA_FIELDS: {
      std::string id;
      if (!normalize_id(request->arg("id"), id)) {
        this->send_error_(request, 404, NO_SUCH_METER);
        return;
      }
      auto out = std::make_shared<std::string>();
      const std::string result = p->run_in_loop([p, id, out]() { return p->ha_fields_export(id, *out); }, 5000);
      if (result == NO_SUCH_METER) {
        this->send_error_(request, 404, NO_SUCH_METER);
      } else if (!result.empty()) {
        this->send_result_(request, result, OK_JSON);
      } else {
        this->send_json_(request, 200, *out);
      }
      return;
    }
    case Action::HA_FIELDS_SAVE: {
      std::string id;
      if (!normalize_id(request->arg("id"), id)) {
        this->send_error_(request, 404, NO_SUCH_METER);
        return;
      }
      std::vector<FieldChoice> choices;
      FieldsParse parsed = FieldsParse::BAD;
      if (!with_object(body, [&](JsonObject root) { parsed = field_choices_from(root, choices); }) ||
          parsed == FieldsParse::BAD) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      if (parsed == FieldsParse::TOO_MANY) {
        this->send_error_(request, 400, TOO_MANY_FIELDS);
        return;
      }
      const std::string result = p->run_in_loop([p, id, choices]() { return p->ha_save_fields(id, choices); }, 5000);
      if (result == NO_SUCH_METER) {
        this->send_error_(request, 404, NO_SUCH_METER);
      } else {
        this->send_result_(request, result, OK_JSON);
      }
      return;
    }
    case Action::HA_REMOVE:
      this->send_result_(request, p->run_in_loop([p]() { return p->ha_remove_all(); }, HA_LINK_TIMEOUT_MS), OK_JSON);
      return;

    case Action::BLYNK_SAVE: {
      BlynkConfigInput in;
      bool ok = false;
      if (!with_object(body, [&](JsonObject root) { ok = blynk_input_from(root, in); }) || !ok) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      // stop i start klienta wykona pętla przy następnym tick, więc zapis nie czeka na połączenie
      this->send_result_(request, p->run_in_loop([p, in]() { return p->blynk_save_config(in); }), OK_JSON);
      return;
    }
    case Action::BLYNK_FIELDS: {
      std::string id;
      if (!normalize_id(request->arg("id"), id)) {
        this->send_error_(request, 404, NO_SUCH_METER);
        return;
      }
      auto out = std::make_shared<std::string>();
      const std::string result = p->run_in_loop([p, id, out]() { return p->blynk_fields_export(id, *out); }, 5000);
      if (result == NO_SUCH_METER) {
        this->send_error_(request, 404, NO_SUCH_METER);
      } else if (!result.empty()) {
        this->send_result_(request, result, OK_JSON);
      } else {
        this->send_json_(request, 200, *out);
      }
      return;
    }
    case Action::BLYNK_FIELDS_SAVE: {
      std::string id;
      if (!normalize_id(request->arg("id"), id)) {
        this->send_error_(request, 404, NO_SUCH_METER);
        return;
      }
      std::vector<StreamChoice> choices;
      FieldsParse parsed = FieldsParse::BAD;
      if (!with_object(body, [&](JsonObject root) { parsed = stream_choices_from(root, choices); }) ||
          parsed == FieldsParse::BAD) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      if (parsed == FieldsParse::TOO_MANY) {
        this->send_error_(request, 400, BL_TOO_MANY);
        return;
      }
      const std::string result =
          p->run_in_loop([p, id, choices]() { return p->blynk_save_fields(id, choices); }, 5000);
      if (result == NO_SUCH_METER) {
        this->send_error_(request, 404, NO_SUCH_METER);
      } else {
        this->send_result_(request, result, OK_JSON);
      }
      return;
    }

    case Action::NTFY_SAVE: {
      NtfyConfigInput in;
      bool ok = false, has_texts = false;
      std::string lang, decimal;
      TextParams items;
      if (!with_object(body, [&](JsonObject root) { ok = ntfy_input_from(root, in, has_texts, lang, decimal, items); }) ||
          !ok) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      NtfyTexts texts;
      if (has_texts) {
        const std::string err = apply_ntfy_texts(lang, decimal, items, texts);
        if (!err.empty()) {
          this->send_error_(request, 400, err);
          return;
        }
      }
      this->send_result_(
          request, p->run_in_loop([p, in, has_texts, texts]() { return p->ntfy_save_config(in, has_texts ? &texts : nullptr); }),
          OK_JSON);
      return;
    }
    case Action::NTFY_RULES_SAVE: {
      std::vector<NtfyRule> rules;
      FieldsParse parsed = FieldsParse::BAD;
      if (!with_object(body, [&](JsonObject root) { parsed = ntfy_rules_from(root, rules); }) ||
          parsed == FieldsParse::BAD) {
        this->send_error_(request, 400, BAD_DATA);
        return;
      }
      if (parsed == FieldsParse::TOO_MANY) {
        this->send_error_(request, 400, "Za dużo reguł (najwyżej 24).");
        return;
      }
      this->send_result_(request, p->run_in_loop([p, rules]() { return p->ntfy_save_rules(rules); }), OK_JSON);
      return;
    }
    case Action::NTFY_TEST:
      this->send_result_(request, p->run_in_loop([p]() { return p->ntfy_test(); }), OK_JSON);
      return;

    case Action::METHOD_NOT_ALLOWED:
      this->send_error_(request, 405, "Niedozwolona metoda.");
      return;
    case Action::NOT_FOUND:
    case Action::NONE:
    default:
      this->send_error_(request, 404, "Nie ma takiego adresu.");
      return;
  }
}

void WebApi::serve_panel_(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *resp = request->beginResponse(200, "text/html", WMBOX_PANEL_GZ, WMBOX_PANEL_GZ_LEN);
  resp->addHeader("Content-Encoding", "gzip");
  resp->addHeader("Cache-Control", "no-cache");
  request->send(resp);
}

void WebApi::send_json_(AsyncWebServerRequest *request, int code, const std::string &json) {
  AsyncWebServerResponse *resp = request->beginResponse(code, "application/json", json);
  resp->addHeader("Cache-Control", "no-store");
  request->send(resp);
}

void WebApi::send_error_(AsyncWebServerRequest *request, int code, const std::string &message) {
  this->send_json_(request, code, error_json(message));
}

void WebApi::send_result_(AsyncWebServerRequest *request, const std::string &result, const char *ok_json) {
  if (result.empty()) {
    this->send_json_(request, 200, ok_json);
  } else if (result == RUN_TIMEOUT) {
    this->send_error_(request, 503, "Urządzenie zajęte, spróbuj ponownie.");
  } else {
    this->send_error_(request, 400, result);
  }
}

namespace {

PublicAsset asset_of(AsyncWebServerRequest *request) {
  if (request->method() != HTTP_GET)
    return PublicAsset::NONE;
  char buf[AsyncWebServerRequest::URL_BUF_SIZE];
  StringRef url = request->url_to(buf);
  return public_asset(HttpVerb::GET, std::string_view(url.c_str(), url.size()));
}

}  // namespace

bool PublicAssets::canHandle(AsyncWebServerRequest *request) const { return asset_of(request) != PublicAsset::NONE; }

void PublicAssets::handleRequest(AsyncWebServerRequest *request) {
  const uint8_t *data = nullptr;
  size_t len = 0;
  const char *type = "image/png";
  bool gzip = false;
  switch (asset_of(request)) {
    case PublicAsset::MANIFEST:
      data = WMBOX_MANIFEST;
      len = WMBOX_MANIFEST_LEN;
      type = "application/manifest+json";
      break;
    case PublicAsset::ICON_192:
      data = WMBOX_ICON_192_PNG;
      len = WMBOX_ICON_192_PNG_LEN;
      break;
    case PublicAsset::ICON_512:
      data = WMBOX_ICON_512_PNG;
      len = WMBOX_ICON_512_PNG_LEN;
      break;
    case PublicAsset::APPLE_TOUCH_ICON:
      data = WMBOX_APPLE_TOUCH_PNG;
      len = WMBOX_APPLE_TOUCH_PNG_LEN;
      break;
    case PublicAsset::FAVICON:
      data = WMBOX_FAVICON_SVG;
      len = WMBOX_FAVICON_SVG_LEN;
      type = "image/svg+xml";
      break;
    case PublicAsset::LANG: {
      char buf[AsyncWebServerRequest::URL_BUF_SIZE];
      StringRef url = request->url_to(buf);
      std::string_view code = lang_code(std::string_view(url.c_str(), url.size()));
      for (size_t i = 0; i < WMBOX_LANGS_COUNT; i++) {
        if (code == WMBOX_LANGS[i].code) {
          data = WMBOX_LANGS[i].data;
          len = WMBOX_LANGS[i].len;
          break;
        }
      }
      if (data == nullptr) {
        request->send(404);
        return;
      }
      type = "application/json";
      gzip = true;
      break;
    }
    case PublicAsset::NONE:
    default:
      request->send(404);
      return;
  }
  AsyncWebServerResponse *resp = request->beginResponse(200, type, data, len);
  if (gzip)
    resp->addHeader("Content-Encoding", "gzip");
  resp->addHeader("Cache-Control", "public, max-age=86400");
  request->send(resp);
}

}  // namespace esphome::wmbox
