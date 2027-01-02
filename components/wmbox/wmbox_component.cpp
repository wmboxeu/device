#include "wmbox_component.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_wifi.h>

#include "esphome/core/application.h"
#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/components/wifi/wifi_component.h"

#include "blynk_views.h"
#include "detect.h"
#include "ha_discovery.h"
#include "ha_views.h"
#include "history.h"
#include "history_views.h"
#include "json_writer.h"
#include "legacy_import.h"
#include "ntfy_views.h"
#include "web_api.h"

#ifndef USE_WEBSERVER_AUTH
#error "wmbox: ustaw web_server.auth (haslo nadpisuje panel wmbox)"
#endif

#ifndef ESPHOME_PROJECT_VERSION
#define ESPHOME_PROJECT_VERSION "dev"
#endif

namespace esphome::wmbox {

static const char *const TAG = "wmbox";
static constexpr uint32_t WIFI_SCAN_TIMEOUT_MS = 15000;
static const char *const TIMEOUT = RUN_TIMEOUT;
static const size_t MAX_NEARBY = 32;
// Zapas pamięci, poniżej którego nie powstaje nowy obiekt licznika (licznik wmbusmeters: kilka-kilkanaście kB).
// Zostaje na Wi-Fi, serwer www, JSON-y i API; do sprawdzenia pomiarem na urządzeniu (Task 9).
static const size_t MEMORY_RESERVE = 48 * 1024;
// ntfy przez HTTPS: nowa sesja TLS (jak Blynk) i stos zadania wysyłki; bez tego zapasu wiadomość czeka
static const size_t NTFY_TLS_FREE = 40960 + 8192, NTFY_TLS_BLOCK = 18432;

namespace {

BootReason boot_reason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
      return BootReason::POWER;
    case ESP_RST_BROWNOUT:
      return BootReason::BROWNOUT;
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
      return BootReason::CRASH;
    case ESP_RST_SW:
      return BootReason::RESTART;
    default:
      return BootReason::OTHER;
  }
}

}  // namespace

uint32_t WmboxComponent::now_s_() { return millis() / 1000; }

void WmboxComponent::set_max_meters(uint8_t n) { this->engine_ = std::make_unique<MeterEngine>(n, MAX_NEARBY); }

float WmboxComponent::get_setup_priority() const { return setup_priority::WIFI + 1.0f; }

void WmboxComponent::setup() {
  this->store_.begin();

  std::vector<uint8_t> blob;
  if (this->store_.load("settings", blob) && !decode_settings(blob.data(), blob.size(), this->settings_)) {
    ESP_LOGW(TAG, "Ustawienia nieczytelne (%u B) - domyslne", static_cast<unsigned>(blob.size()));
    this->settings_ = Settings{};
  }

  // hasło AP przed startem Wi-Fi (nasz priorytet jest wyższy niż WIFI)
  if (!this->settings_.ap_password.empty() && wifi::global_wifi_component != nullptr) {
    wifi::WiFiAP ap = wifi::global_wifi_component->get_ap();
    ap.set_password(this->settings_.ap_password);
    wifi::global_wifi_component->set_ap(ap);
  }
  this->apply_auth_();

  std::vector<MeterConfig> meters;
  blob.clear();
  if (this->store_.load("meters", blob) && !decode_meters(blob.data(), blob.size(), meters)) {
    // bez zapisu: blob zostaje, dopóki użytkownik czegoś nie zmieni
    ESP_LOGW(TAG, "Konfiguracja licznikow nieczytelna (%u B) - start bez licznikow", static_cast<unsigned>(blob.size()));
    meters.clear();
  }
  this->engine_->set_memory_guard([]() { return heap_caps_get_free_size(MALLOC_CAP_8BIT); }, MEMORY_RESERVE);
  this->engine_->load(meters);

  // historia: rekord otwartego dnia, odniesienia filtra z ostatnich stanów, stara historia z wmbox.yaml
  this->keeper_.restore();
  for (size_t i = 0; i < this->engine_->meter_count(); i++) {
    const std::string id = this->engine_->meter(i).cfg.id;
    std::string unit;
    Reading last;
    if (this->keeper_.last_state(id, unit, last))
      this->engine_->seed_filter(id, unit, last);
  }
  float legacy_energy = 0, legacy_water = 0;
  if (this->legacy_store_.begin("esphome", true) &&
      legacy_totals(this->legacy_store_, legacy_energy, legacy_water)) {
    this->legacy_available_ = {legacy_energy > 0, legacy_water > 0};
    ESP_LOGI(TAG, "Stara historia: prad %s, woda %s", legacy_energy > 0 ? "jest" : "brak",
             legacy_water > 0 ? "jest" : "brak");
  }

  // Home Assistant przez MQTT: ustawienia, tożsamość, wybór pól; klient startuje po połączeniu Wi-Fi
  blob.clear();
  if (this->store_.load("ha_cfg", blob) && !decode_ha_config(blob.data(), blob.size(), this->ha_cfg_)) {
    ESP_LOGW(TAG, "Ustawienia Home Assistant nieczytelne - domyslne");
    this->ha_cfg_ = HaConfig{};
  }
  uint8_t mac[6];
  get_mac_address_raw(mac);
  this->ha_dev_ = ha_device_id(mac);
  this->ha_.set_identity(HaIdentity{this->ha_dev_, ha_mac_text(mac), ESPHOME_PROJECT_VERSION});
  this->ha_.set_prefix(this->ha_cfg_.prefix);
  this->ha_.restore();
  this->ha_.set_meters(this->meter_infos_());
  this->link_.setup();
  this->ha_start_pending_ = true;

  // Blynk przez MQTT: ustawienia, tożsamość (info/mcu), wybór pól; klient startuje z tick() po połączeniu Wi-Fi
  blob.clear();
  if (this->store_.load("bl_cfg", blob) && !decode_blynk_config(blob.data(), blob.size(), this->blynk_cfg_)) {
    ESP_LOGW(TAG, "Ustawienia Blynk nieczytelne - domyslne");
    this->blynk_cfg_ = BlynkConfig{};
  }
  char build[Application::BUILD_TIME_STR_SIZE];
  App.get_build_time_string(build);
  this->blynk_.set_identity(ESPHOME_PROJECT_VERSION, build);
  this->blynk_.set_config(this->blynk_cfg_);
  this->blynk_.restore();
  this->blynk_.set_meters(this->meter_infos_());
  this->blynk_link_.setup();

  // Powiadomienia ntfy: ustawienia, reguły i teksty; wysyłka (także o tym starcie) po połączeniu Wi-Fi
  this->ntfy_.restore();
  this->ntfy_.set_meters(this->ntfy_meters_(), millis());
  this->ntfy_.on_boot(boot_reason(), millis());

  if (this->radio_ != nullptr)
    this->radio_->add_frame_handler([this](wmbus_radio::Frame *frame) { this->on_frame_(frame); });

  // panel i API: zarejestrowane przed web_server i captive_portal, więc mają pierwszeństwo dla swoich adresów
  if (web_server_base::global_web_server_base != nullptr) {
    web_server_base::global_web_server_base->add_handler(new WebApi(this));  // NOLINT(cppcoreguidelines-owning-memory)
    // manifest i ikony bez logowania (patrz PublicAssets)
    web_server_base::global_web_server_base->add_handler_without_auth(
        new PublicAssets());  // NOLINT(cppcoreguidelines-owning-memory)
  }

  this->refresh_meters_cache_();
  this->refresh_nearby_cache_();
  this->refresh_integrations_cache_();
  this->refresh_status_cache_();
  if (wifi::global_wifi_component != nullptr)
    wifi::global_wifi_component->add_scan_results_listener(this);
  // wynik sprawdzenia manifestu i postęp od razu w panelu (bez czekania na 5 s odświeżania)
  if (this->update_ != nullptr)
    this->update_->add_on_state_callback([this]() { this->refresh_status_cache_(); });
}

void WmboxComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "wmbox:");
  ESP_LOGCONFIG(TAG, "  Liczniki: %u / %u", static_cast<unsigned>(this->engine_->meter_count()),
                static_cast<unsigned>(this->engine_->max_meters()));
  ESP_LOGCONFIG(TAG, "  Haslo panelu: %s", this->has_panel_password() ? "ustawione" : "brak");
  ESP_LOGCONFIG(TAG, "  Haslo AP: %s", this->settings_.ap_password.empty() ? "brak (otwarte)" : "ustawione");
  if (this->ha_cfg_.enabled) {
    ESP_LOGCONFIG(TAG, "  Home Assistant: broker %s:%u", this->ha_cfg_.host.c_str(), static_cast<unsigned>(this->ha_cfg_.port));
  } else {
    ESP_LOGCONFIG(TAG, "  Home Assistant: wylaczone");
  }
  if (this->blynk_cfg_.enabled) {
    ESP_LOGCONFIG(TAG, "  Blynk: serwer %s, co %u s", this->blynk_cfg_.server.c_str(),
                  static_cast<unsigned>(this->blynk_cfg_.interval_s));
  } else {
    ESP_LOGCONFIG(TAG, "  Blynk: wylaczone");
  }
  if (this->ntfy_.config().enabled) {
    ESP_LOGCONFIG(TAG, "  ntfy: %s, temat %s, reguly %u", this->ntfy_.config().server.c_str(),
                  this->ntfy_.config().topic.c_str(), static_cast<unsigned>(this->ntfy_.rules().size()));
  } else {
    ESP_LOGCONFIG(TAG, "  ntfy: wylaczone");
  }
}

void WmboxComponent::loop() {
  std::deque<std::shared_ptr<PendingOp>> ops;
  {
    std::lock_guard<std::mutex> lock(this->queue_mutex_);
    ops.swap(this->queue_);
  }
  for (auto &op : ops)
    op->result = op->fn();
  if (!ops.empty()) {
    this->refresh_meters_cache_();
    this->refresh_nearby_cache_();
    this->refresh_status_cache_();
    this->refresh_integrations_cache_();
  }

  if (this->engine_->take_dirty())
    this->persist_meters();

  // dopiero teraz budzimy wątek www: odpowiedź "ok" znaczy, że cache i NVS są już po zmianie
  // (wątek httpd ma wyższy priorytet niż pętla i od razu obsłużyłby kolejne GET /api/meters)
  for (auto &op : ops)
    xSemaphoreGive(op->done);

  const uint32_t now = millis();
  if (this->nearby_dirty_ && now - this->last_nearby_ms_ >= 1000)
    this->refresh_nearby_cache_();
  // ESPHome nie powiadamia o skanie z błędem ani bez żadnej sieci
  if (this->wifi_scanning_ && now - this->wifi_scan_start_ms_ >= WIFI_SCAN_TIMEOUT_MS) {
    this->wifi_scanning_ = false;
    this->refresh_status_cache_();
  }
  if (now - this->last_status_ms_ >= 5000) {
    // wiek odczytów, stan Wi-Fi i pamięci
    this->refresh_meters_cache_();
    this->refresh_status_cache_();
    this->refresh_integrations_cache_();  // wiek stanu połączenia
  }
  if (now - this->last_tick_ms_ >= 1000) {
    this->last_tick_ms_ = now;
    this->history_tick_();
  }
  if (now - this->last_flush_ms_ >= 3600UL * 1000UL) {
    this->last_flush_ms_ = now;
    this->keeper_.flush_open();  // zanik zasilania gubi najwyżej ostatnią godzinę
  }
  this->ha_loop_(now);
  this->blynk_loop_(now);
  this->ntfy_loop_(now);
  this->update_loop_(now);
}

void WmboxComponent::on_shutdown() { this->keeper_.flush_open(); }

void WmboxComponent::history_tick_() {
  if (this->time_ == nullptr)
    return;
  const ESPTime t = this->time_->now();
  if (!t.is_valid())
    return;
  const bool known = this->keeper_.time_known();
  const int32_t day = this->keeper_.open_day();
  this->keeper_.tick(day_number(t.year, t.month, t.day_of_month));
  if (!known || day != this->keeper_.open_day()) {
    this->refresh_status_cache_();
    this->ha_history_push_all_();  // nowy dzień: dziś od zera, wczoraj z zamkniętego dnia
  }
}

void WmboxComponent::history_reading_(const MeterState &m) {
  if (m.status != MeterStatus::OK || !std::isfinite(m.tracked[0]))
    return;
  this->keeper_.on_reading(m.cfg.id, m.main_unit, m.tracked);
  const HistoryMeta &meta = this->keeper_.meta();
  const bool pending = (this->legacy_available_[0] && !meta.legacy_done[0]) ||
                       (this->legacy_available_[1] && !meta.legacy_done[1]);
  if (pending && legacy_try_import(this->legacy_store_, this->keeper_, m.cfg.id, m.media, m.main_unit, m.tracked[0]))
    this->refresh_status_cache_();
}

void WmboxComponent::on_frame_(wmbus_radio::Frame *frame) {
  const MeterState *m = this->engine_->handle_frame(frame->data(), frame->rssi(), now_s_());
  this->nearby_dirty_ = true;
  if (m == nullptr)
    return;
  frame->mark_as_handled();
  this->history_reading_(*m);
  if (m->status == MeterStatus::OK) {
    const HaMeterInfo info = this->meter_info_(*m);
    this->ha_.on_telegram(info, m->fields_json, m->tracked, m->filter.accepted);
    const auto &acc = m->filter.accepted;
    if ((acc[0] || acc[1] || acc[2]) && this->keeper_.time_known() && this->wants_history_(info.id))
      this->ha_history_push_(info.id);
  }
  this->ntfy_telegram_(*m);
  const std::string media = m->media;
  this->refresh_meters_cache_();
  this->telegram_callbacks_.call(media);
}

std::string WmboxComponent::run_in_loop(std::function<std::string()> fn, uint32_t timeout_ms) {
  auto op = std::make_shared<PendingOp>();
  op->fn = std::move(fn);
  op->done = xSemaphoreCreateBinary();
  if (op->done == nullptr)
    return TIMEOUT;
  {
    std::lock_guard<std::mutex> lock(this->queue_mutex_);
    this->queue_.push_back(op);
  }
  if (xSemaphoreTake(op->done, pdMS_TO_TICKS(timeout_ms)) != pdTRUE)
    return TIMEOUT;
  return op->result;
}

std::string WmboxComponent::cached_meters_json() {
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  return this->meters_cache_;
}

std::string WmboxComponent::cached_nearby_json() {
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  return this->nearby_cache_;
}

std::string WmboxComponent::status_json() {
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  return this->status_cache_;
}

std::string WmboxComponent::wifi_json() {
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  return this->wifi_cache_;
}

void WmboxComponent::refresh_meters_cache_() {
  std::string j = meters_json(*this->engine_, now_s_());
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  this->meters_cache_ = std::move(j);
}

void WmboxComponent::refresh_nearby_cache_() {
  std::string j = nearby_json(*this->engine_, now_s_());
  this->nearby_dirty_ = false;
  this->last_nearby_ms_ = millis();
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  this->nearby_cache_ = std::move(j);
}

void WmboxComponent::refresh_status_cache_() {
  std::string s = this->build_status_json_();
  std::string w = this->build_wifi_json_();
  this->last_status_ms_ = millis();
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  this->status_cache_ = std::move(s);
  this->wifi_cache_ = std::move(w);
}

std::string WmboxComponent::build_status_json_() {
  JsonWriter w;
  w.begin_object();
  w.key("version").str_value(ESPHOME_PROJECT_VERSION);
  w.key("uptime_s").int_value(now_s_());
  w.key("heap_free").int_value(static_cast<int64_t>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
  w.key("heap_min").int_value(static_cast<int64_t>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
  w.key("frames").int_value(this->engine_->frames_total());
  w.key("last_rssi").int_value(this->engine_->last_rssi());
  w.key("password_set").bool_value(this->has_panel_password());
  w.key("buzzer").bool_value(this->settings_.buzzer);
  w.key("update").raw_value(update_json(this->update_view_()));
  w.key("meters").int_value(static_cast<int64_t>(this->engine_->meter_count()));
  w.key("max_meters").int_value(static_cast<int64_t>(this->engine_->max_meters()));
  w.key("time_valid").bool_value(this->time_ != nullptr && this->time_->now().is_valid());
  w.key("history_error").str_value(this->keeper_.last_error());
  w.key("history_last_day");
  if (this->keeper_.meta().last_closed >= 0)
    w.str_value(period_label(this->keeper_.meta().last_closed, false));
  else
    w.null_value();
  w.key("history_import");
  write_import_status(w, this->keeper_.meta(), this->legacy_available_[0], this->legacy_available_[1]);
  size_t nvs_used = 0, nvs_free = 0;
  if (NvsStore::stats(nvs_used, nvs_free)) {
    w.key("nvs_used").int_value(static_cast<int64_t>(nvs_used));
    w.key("nvs_free").int_value(static_cast<int64_t>(nvs_free));
  }
  w.end_object();
  return w.str();
}

std::string WmboxComponent::build_wifi_json_() {
  JsonWriter w;
  w.begin_object();
  auto *wifi = wifi::global_wifi_component;
  const bool connected = wifi != nullptr && wifi->is_connected();
  w.key("connected").bool_value(connected);
  char ssid[wifi::SSID_BUFFER_SIZE] = {0};
  if (connected)
    wifi->wifi_ssid_to(ssid);
  w.key("ssid").str_value(ssid);
  std::string ip;
  if (connected) {
    for (auto &addr : wifi->get_ip_addresses()) {
      if (!addr.is_set())
        continue;
      char buf[network::IP_ADDRESS_BUFFER_SIZE];
      ip = addr.str_to(buf);
      break;
    }
  }
  w.key("ip").str_value(ip);
  w.key("rssi");
  if (connected)
    w.int_value(wifi->wifi_rssi());
  else
    w.null_value();
  w.key("ap_active").bool_value(wifi != nullptr && wifi->is_ap_active());
  w.key("ap_password_set").bool_value(!this->settings_.ap_password.empty());
  w.key("scanning").bool_value(this->wifi_scanning_);
  w.key("networks").begin_array();
  if (wifi != nullptr) {
    // od najsilniejszego: ESPHome daje na początek zapisaną sieć, a skanów roamingu nie sortuje wcale
    std::vector<const wifi::WiFiScanResult *> results;
    for (const auto &r : wifi->get_scan_result())
      results.push_back(&r);
    std::sort(results.begin(), results.end(),
              [](const auto *a, const auto *b) { return a->get_rssi() > b->get_rssi(); });
    std::vector<std::string> seen;
    for (const auto *r : results) {
      std::string name = r->get_ssid().str();
      if (name.empty() || std::find(seen.begin(), seen.end(), name) != seen.end() || seen.size() >= 20)
        continue;
      seen.push_back(name);
      w.begin_object()
          .key("ssid")
          .str_value(name)
          .key("rssi")
          .int_value(r->get_rssi())
          .key("secure")
          .bool_value(r->get_with_auth())
          .end_object();
    }
  }
  w.end_array();
  w.end_object();
  return w.str();
}

void WmboxComponent::persist_meters() {
  if (!this->store_.save("meters", encode_meters(this->engine_->configs())))
    ESP_LOGE(TAG, "Nie zapisano konfiguracji licznikow");
  this->refresh_meters_cache_();
  this->refresh_nearby_cache_();
}

std::string WmboxComponent::add_meter(const MeterConfig &cfg) {
  std::string err = this->engine_->add(cfg);
  if (err.empty()) {
    const auto infos = this->meter_infos_();
    this->ha_.set_meters(infos);
    this->blynk_.set_meters(infos);
    this->ntfy_.set_meters(this->ntfy_meters_(), millis());
  }
  return err;
}

std::string WmboxComponent::remove_meter(const std::string &id) {
  std::string norm;
  const bool valid = normalize_id(id, norm);
  std::string err = this->engine_->remove(id);
  if (err.empty() && valid) {
    this->keeper_.remove_meter(norm);
    this->ha_.remove_meter(norm);  // encje znikają z HA (albo po połączeniu)
    this->blynk_.remove_meter(norm);
    this->ntfy_.remove_meter(norm);  // reguły tego licznika
    this->ha_hist_.erase(norm);
    const auto infos = this->meter_infos_();
    this->ha_.set_meters(infos);
    this->blynk_.set_meters(infos);
    this->ntfy_.set_meters(this->ntfy_meters_(), millis());
  }
  return err;
}

std::string WmboxComponent::update_meter(const std::string &id, const MeterConfig &cfg) {
  std::string old_id, new_id;
  const bool old_valid = normalize_id(id, old_id);
  std::string err = this->engine_->update(id, cfg);
  if (!err.empty())
    return err;
  if (old_valid && normalize_id(cfg.id, new_id) && new_id != old_id) {
    this->keeper_.rename_meter(old_id, new_id);  // wymiana licznika: historia idzie pod nowe ID
    this->ha_.rename_meter(old_id, new_id);      // wybór pól i ID encji też; resetuje katalog, więc przed Blynkiem
    this->blynk_.rename_meter(old_id, new_id);   // wybór pól z nazwami strumieni
    this->ntfy_.rename_meter(old_id, new_id);    // reguły powiadomień i ich stan
    this->ha_hist_.erase(old_id);
    this->ha_hist_.erase(new_id);
  }
  const auto infos = this->meter_infos_();  // nazwa, sterownik
  this->ha_.set_meters(infos);
  this->blynk_.set_meters(infos);
  this->ntfy_.set_meters(this->ntfy_meters_(), millis());
  return "";
}

// --- Home Assistant ---

HaMeterInfo WmboxComponent::meter_info_(const MeterState &m) const {
  HaMeterInfo i;
  i.id = m.cfg.id;
  i.name = m.cfg.name;
  i.model = !m.driver_in_use.empty() ? m.driver_in_use : m.cfg.driver != "auto" ? m.cfg.driver : m.cfg.detected;
  i.manufacturer = i.model.empty() ? "" : driver_manufacturer(i.model);
  i.media = m.media;
  i.main_field = m.main_name;
  return i;
}

std::vector<HaMeterInfo> WmboxComponent::meter_infos_() const {
  std::vector<HaMeterInfo> out;
  for (size_t i = 0; i < this->engine_->meter_count(); i++)
    out.push_back(this->meter_info_(this->engine_->meter(i)));
  return out;
}

MqttSettings WmboxComponent::mqtt_settings_() const {
  MqttSettings s;
  s.log_name = "HA";
  s.host = this->ha_cfg_.host;
  s.port = this->ha_cfg_.port;
  s.user = this->ha_cfg_.user;
  s.password = this->ha_cfg_.password;
  s.client_id = this->ha_dev_;
  s.lwt_topic = status_topic(this->ha_dev_);
  const std::string st = ha_status_topic(this->ha_cfg_.prefix);
  s.subscribe = {st};
  s.online_topic = st;
  return s;
}

void WmboxComponent::ha_loop_(uint32_t now) {
  if (this->ha_start_pending_ && wifi::global_wifi_component != nullptr &&
      wifi::global_wifi_component->is_connected()) {
    this->ha_start_pending_ = false;
    if (this->ha_cfg_.enabled)
      this->link_.start(this->mqtt_settings_());
  }

  std::vector<LinkSignal> signals;
  this->link_.loop(signals);
  for (const LinkSignal &s : signals) {
    switch (s.kind) {
      case LinkSignalKind::CONNECTED: {
        // odniesienia „Z historii wmbox” z NVS przed wysyłką; wartości po konfiguracjach
        std::vector<std::string> ids;
        if (this->keeper_.time_known()) {
          for (size_t i = 0; i < this->engine_->meter_count(); i++) {
            const std::string &id = this->engine_->meter(i).cfg.id;
            if (this->ha_.wants_history(id)) {
              ha_history_refresh(this->keeper_, id, this->ha_hist_[id]);
              ids.push_back(id);
            }
          }
        }
        this->ha_.on_connected();
        for (const auto &id : ids)
          this->ha_.on_history(id, ha_history_values(this->ha_hist_[id], this->keeper_.open_meter(id)));
        break;
      }
      case LinkSignalKind::DISCONNECTED:
        this->ha_.on_disconnected();
        break;
      case LinkSignalKind::MESSAGE:
        if (s.topic == ha_status_topic(this->ha_cfg_.prefix))
          this->ha_.on_ha_status(s.payload);
        break;
      case LinkSignalKind::FAILED:
        break;  // stan HA z link_.status()
    }
  }

  if (now - this->last_frames_ms_ >= 60000) {
    this->last_frames_ms_ = now;
    this->ha_.on_frames(this->engine_->frames_total());
  }

  const HaLinkStatus &st = this->link_.status();
  if (!signals.empty() || st.state != this->last_link_state_ || st.error != this->last_link_error_) {
    this->last_link_state_ = st.state;
    this->last_link_error_ = st.error;
    this->refresh_integrations_cache_();
  }
}

HaHistoryValues WmboxComponent::history_values_(const std::string &id) {
  HaHistoryCache &c = this->ha_hist_[id];
  if (ha_history_stale(this->keeper_, c))
    ha_history_refresh(this->keeper_, id, c);
  return ha_history_values(c, this->keeper_.open_meter(id));
}

bool WmboxComponent::wants_history_(const std::string &id) const {
  return this->ha_.wants_history(id) || this->blynk_.wants_history(id);
}

void WmboxComponent::ha_history_push_(const std::string &id) {
  const HaHistoryValues v = this->history_values_(id);
  if (this->ha_.wants_history(id))
    this->ha_.on_history(id, v);
  if (this->blynk_.wants_history(id))
    this->blynk_.on_history(id, v);  // zapamiętane do następnej wysyłki
}

void WmboxComponent::ha_history_push_all_() {
  if (!this->keeper_.time_known())
    return;
  for (size_t i = 0; i < this->engine_->meter_count(); i++) {
    const std::string &id = this->engine_->meter(i).cfg.id;
    if (this->wants_history_(id))
      this->ha_history_push_(id);
  }
}

// --- Blynk ---

MqttSettings WmboxComponent::blynk_settings_() const {
  MqttSettings s;
  s.log_name = "Blynk";
  s.host = this->blynk_.host();  // serwer z ustawień albo z przekierowania
  s.port = this->blynk_.port();
  s.user = "device";
  s.password = this->blynk_cfg_.token;
  s.client_id = this->ha_dev_;
  s.tls = true;
  s.subscribe = {"downlink/#"};
  s.keepalive_s = 45;
  s.auto_reconnect = false;  // ponowienia i przerwy decyduje BlynkPublisher
  s.reconnect_ms = 30000;
  s.buffer_size = 1536;
  s.out_buffer_size = 1536;
  s.outbox_limit = 4096;
  return s;
}

void WmboxComponent::blynk_loop_(uint32_t now) {
  // tick co sekundę: odstępy Blynka liczone są w dziesiątkach sekund, a największy wolny blok sterty
  // wymaga przejścia po całej stercie (nie przy każdym obiegu pętli)
  BlynkAction action = BlynkAction::NONE;
  if (now - this->last_blynk_tick_ms_ >= 1000) {
    this->last_blynk_tick_ms_ = now;
    auto *wifi = wifi::global_wifi_component;
    action = this->blynk_.tick(now, wifi != nullptr && wifi->is_connected(), heap_caps_get_free_size(MALLOC_CAP_8BIT),
                               heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  }
  switch (action) {
    case BlynkAction::START:
      this->blynk_link_.start(this->blynk_settings_());
      break;
    case BlynkAction::STOP:
      this->blynk_link_.stop(false);  // QoS 0 bez testamentu: nic do dostarczenia
      break;
    case BlynkAction::NONE:
      break;
  }

  std::vector<LinkSignal> signals;
  this->blynk_link_.loop(signals);
  for (const LinkSignal &s : signals) {
    switch (s.kind) {
      case LinkSignalKind::CONNECTED:
        // wartości historii przed on_connected: pierwsza wysyłka po połączeniu już je ma
        if (this->keeper_.time_known()) {
          for (size_t i = 0; i < this->engine_->meter_count(); i++) {
            const std::string &id = this->engine_->meter(i).cfg.id;
            if (this->blynk_.wants_history(id)) {
              ha_history_refresh(this->keeper_, id, this->ha_hist_[id]);
              this->blynk_.on_history(id, ha_history_values(this->ha_hist_[id], this->keeper_.open_meter(id)));
            }
          }
        }
        this->blynk_.on_connected(now);
        break;
      case LinkSignalKind::DISCONNECTED:
        this->blynk_.on_disconnected(now);
        break;
      case LinkSignalKind::FAILED:
        this->blynk_.on_failed(s.error, now);
        break;
      case LinkSignalKind::MESSAGE:
        this->blynk_.on_message(s.topic, s.payload, now);
        break;
    }
  }

  const BlynkStatus &st = this->blynk_.status();
  if (action != BlynkAction::NONE || !signals.empty() || st.link.state != this->last_blynk_state_ ||
      st.link.error != this->last_blynk_error_ || st.problem != this->last_blynk_problem_) {
    this->last_blynk_state_ = st.link.state;
    this->last_blynk_error_ = st.link.error;
    this->last_blynk_problem_ = st.problem;
    this->refresh_integrations_cache_();
  }
}

std::string WmboxComponent::blynk_save_config(const BlynkConfigInput &in) {
  BlynkConfig neu;
  std::string err = apply_blynk_config_input(this->blynk_cfg_, in, neu);
  if (!err.empty())
    return err;
  if (!this->store_.save("bl_cfg", encode_blynk_config(neu)))
    return "Nie udało się zapisać ustawień.";
  this->blynk_cfg_ = neu;
  this->blynk_.set_config(neu);  // start, restart albo stop przy następnym tick
  if (neu.enabled) {
    ESP_LOGI(TAG, "Blynk: wlaczone, serwer %s, co %u s", neu.server.c_str(), static_cast<unsigned>(neu.interval_s));
  } else {
    ESP_LOGI(TAG, "Blynk: wylaczone");
  }
  this->refresh_integrations_cache_();
  return "";
}

std::string WmboxComponent::blynk_fields_export(const std::string &id, std::string &out) {
  const MeterState *m = this->engine_->find(id);
  if (m == nullptr)
    return NO_SUCH_METER;
  HaHistoryValues values = no_history();
  if (this->keeper_.time_known()) {
    HaHistoryCache c;  // czytanie NVS na żądanie użytkownika
    ha_history_refresh(this->keeper_, m->cfg.id, c);
    values = ha_history_values(c, this->keeper_.open_meter(m->cfg.id));
  }
  out = blynk_fields_json(m->cfg.id, m->cfg.name, this->blynk_.fields(m->cfg.id, &values));
  return "";
}

std::string WmboxComponent::blynk_save_fields(const std::string &id, const std::vector<StreamChoice> &choices) {
  const MeterState *m = this->engine_->find(id);
  if (m == nullptr)
    return NO_SUCH_METER;
  const std::string norm = m->cfg.id;
  // wartości historii przed zapisem: wysyłka zaraz po zapisie ma już nowo wybrane pola historii
  if (this->keeper_.time_known())
    this->blynk_.on_history(norm, this->history_values_(norm));
  return this->blynk_.save_selection(norm, choices, millis());
}

std::string WmboxComponent::ha_save_config(const HaConfigInput &in) {
  HaConfig neu;
  std::string err = apply_ha_config_input(this->ha_cfg_, in, neu);
  if (!err.empty())
    return err;
  if (!this->store_.save("ha_cfg", encode_ha_config(neu)))
    return "Nie udało się zapisać ustawień.";
  const HaConfig old = this->ha_cfg_;
  this->ha_cfg_ = neu;
  const HaTransition t = ha_transition(old, neu);
  if (t.clean_old_prefix && this->ha_.connected())
    this->ha_.clean_prefix(old.prefix);
  this->ha_.set_prefix(neu.prefix);
  if (t.stop_old) {
    if (this->ha_.connected())
      this->ha_.go_offline();
    this->link_.stop(true);
  }
  if (t.start_new && !this->ha_start_pending_)  // przed pierwszym Wi-Fi start i tak nastąpi z nowymi ustawieniami
    this->link_.start(this->mqtt_settings_());
  if (neu.enabled) {
    ESP_LOGI(TAG, "Home Assistant: wlaczone, broker %s:%u", neu.host.c_str(), static_cast<unsigned>(neu.port));
  } else {
    ESP_LOGI(TAG, "Home Assistant: wylaczone");
  }
  this->refresh_integrations_cache_();
  return "";
}

std::string WmboxComponent::ha_remove_all() {
  if (!this->ha_cfg_.enabled)
    return "Integracja Home Assistant jest wyłączona.";
  if (!this->ha_.connected())
    return "Brak połączenia z brokerem MQTT. Spróbuj ponownie, gdy stan to „połączono”.";
  this->ha_.remove_all();
  HaConfig neu = this->ha_cfg_;
  neu.enabled = false;
  const bool saved = this->store_.save("ha_cfg", encode_ha_config(neu));
  this->ha_cfg_ = neu;
  this->link_.stop(true);  // najpierw dostarcz usunięcia
  ESP_LOGW(TAG, "Home Assistant: usunieto wszystko z HA, integracja wylaczona");
  this->refresh_integrations_cache_();
  return saved ? "" : "Nie udało się zapisać ustawień.";
}

std::string WmboxComponent::ha_fields_export(const std::string &id, std::string &out) {
  const MeterState *m = this->engine_->find(id);
  if (m == nullptr)
    return NO_SUCH_METER;
  HaHistoryValues values = no_history();
  if (this->keeper_.time_known()) {
    HaHistoryCache c;  // czytanie NVS na żądanie użytkownika
    ha_history_refresh(this->keeper_, m->cfg.id, c);
    values = ha_history_values(c, this->keeper_.open_meter(m->cfg.id));
  }
  out = ha_fields_json(m->cfg.id, m->cfg.name, this->ha_.fields(m->cfg.id, &values));
  return "";
}

std::string WmboxComponent::ha_save_fields(const std::string &id, const std::vector<FieldChoice> &choices) {
  const MeterState *m = this->engine_->find(id);
  if (m == nullptr)
    return NO_SUCH_METER;
  const std::string norm = m->cfg.id;
  std::string err = this->ha_.save_selection(norm, choices);
  // nowo wybrane pola historii dostają wartość od razu, nie przy następnym telegramie
  if (err.empty() && this->keeper_.time_known() && this->ha_.wants_history(norm))
    this->ha_history_push_(norm);
  return err;
}

// --- ntfy ---

std::vector<NtfyMeterInfo> WmboxComponent::ntfy_meters_() const {
  std::vector<NtfyMeterInfo> out;
  for (size_t i = 0; i < this->engine_->meter_count(); i++) {
    const MeterState &m = this->engine_->meter(i);
    out.push_back(NtfyMeterInfo{m.cfg.id, m.cfg.name, m.main_unit, m.media});
  }
  return out;
}

NtfyClock WmboxComponent::ntfy_clock_() const {
  NtfyClock c;
  if (this->time_ == nullptr)
    return c;
  const ESPTime t = this->time_->now();
  if (!t.is_valid())
    return c;
  c.valid = true;
  c.day = day_number(t.year, t.month, t.day_of_month);
  c.month = month_number(t.year, t.month);
  c.minute = static_cast<uint16_t>(t.hour * 60 + t.minute);
  return c;
}

void WmboxComponent::ntfy_telegram_(const MeterState &m) {
  NtfyTelegram t;
  t.id = m.cfg.id;
  if (m.status == MeterStatus::OK) {
    t.unit = m.main_unit;
    t.media = m.media;
    // tylko wartość przyjęta teraz: odrzucona przez filtr nie może udawać braku zużycia
    if (m.filter.accepted[0] && std::isfinite(m.tracked[0]))
      t.main = m.tracked[0];
    if (this->ntfy_.wants_fields(t.id))
      parse_flat_json(m.fields_json, t.fields);
    if (this->ntfy_.wants_usage(t.id) && this->keeper_.time_known()) {
      const HaHistoryValues v = this->history_values_(t.id);
      t.today = v[static_cast<size_t>(HistoryPeriod::TODAY)][0];
      t.month = v[static_cast<size_t>(HistoryPeriod::THIS_MONTH)][0];
    }
  }
  this->ntfy_.on_telegram(t, this->ntfy_clock_(), millis());
}

std::string WmboxComponent::panel_url_() const {
  auto *wifi = wifi::global_wifi_component;
  if (wifi == nullptr || !wifi->is_connected())
    return "";
  for (auto &addr : wifi->get_ip_addresses()) {
    if (!addr.is_set())
      continue;
    char buf[network::IP_ADDRESS_BUFFER_SIZE];
    return std::string("http://") + addr.str_to(buf) + "/";
  }
  return "";
}

void WmboxComponent::ntfy_loop_(uint32_t now) {
  bool changed = false;
  NtfyResult res;
  if (this->ntfy_link_.poll(res)) {
    this->ntfy_.on_result(res, now);
    changed = true;
  }
  // co sekundę: reguły liczone są w minutach i godzinach, a wolny blok sterty wymaga przejścia po całej stercie
  if (now - this->last_ntfy_tick_ms_ >= 1000) {
    this->last_ntfy_tick_ms_ = now;
    const size_t queued = this->ntfy_.queued();
    const NtfyClock c = this->ntfy_clock_();
    this->ntfy_.tick(now, c);
    if (this->ntfy_.summary_due(c) && this->keeper_.time_known()) {
      std::vector<NtfySummaryRow> rows;
      for (size_t i = 0; i < this->engine_->meter_count(); i++) {
        const std::string id = this->engine_->meter(i).cfg.id;
        const HaHistoryValues v = this->history_values_(id);
        rows.push_back(NtfySummaryRow{id, v[static_cast<size_t>(HistoryPeriod::YESTERDAY)][0],
                                      v[static_cast<size_t>(HistoryPeriod::THIS_MONTH)][0]});
      }
      this->ntfy_.summary(c, rows, now);
    }
    if (this->update_ != nullptr && this->update_->state == update::UPDATE_STATE_AVAILABLE)
      this->ntfy_.on_update(this->update_->update_info.latest_version, ESPHOME_PROJECT_VERSION, now);
    auto *wifi = wifi::global_wifi_component;
    if (this->ntfy_.queued() > 0 && wifi != nullptr && wifi->is_connected() && !this->ntfy_link_.busy()) {
      this->ntfy_.set_click(this->panel_url_());
      NtfyRequest req;
      if (this->ntfy_.next(now, this->ntfy_.quiet_now(c), req)) {
        const bool low = req.tls && (heap_caps_get_free_size(MALLOC_CAP_8BIT) < NTFY_TLS_FREE ||
                                     heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < NTFY_TLS_BLOCK);
        if (low || !this->ntfy_link_.start(req)) {
          ESP_LOGW(TAG, "ntfy: za malo pamieci na wysylke (wolne %u B)",
                   static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT)));
          this->ntfy_.on_result(NtfyResult{NtfyError::MEMORY, 0}, now);
        }
        changed = true;
      }
    }
    changed = changed || queued != this->ntfy_.queued();
  }
  if (changed)
    this->refresh_integrations_cache_();
}

std::string WmboxComponent::ntfy_save_config(const NtfyConfigInput &in, const NtfyTexts *texts) {
  return this->ntfy_.save_config(in, texts);  // stan w panelu odświeża pętla po operacji
}

std::string WmboxComponent::ntfy_save_rules(const std::vector<NtfyRule> &rules) {
  std::vector<std::string> ids;
  for (size_t i = 0; i < this->engine_->meter_count(); i++)
    ids.push_back(this->engine_->meter(i).cfg.id);
  return this->ntfy_.save_rules(rules, ids);
}

std::string WmboxComponent::ntfy_test() { return this->ntfy_.send_test(millis()); }

std::string WmboxComponent::cached_integrations_json() {
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  return this->integrations_cache_;
}

void WmboxComponent::refresh_integrations_cache_() {
  const uint32_t now = millis();
  std::string j = integrations_json(this->ha_cfg_, this->link_.status(), now,
                                    blynk_json(this->blynk_cfg_, this->blynk_.status(), this->blynk_.parts(),
                                               this->blynk_link_.status().dropped, now),
                                    ntfy_json(this->ntfy_.config(), this->ntfy_.rules(), this->ntfy_.texts(),
                                              this->ntfy_.status(), this->ntfy_.queued(), now));
  std::lock_guard<std::mutex> lock(this->cache_mutex_);
  this->integrations_cache_ = std::move(j);
}

std::string WmboxComponent::history_export(const std::string &id, bool months, bool csv, std::string &out) {
  const MeterState *m = this->engine_->find(id);
  if (m == nullptr)
    return NO_SUCH_METER;
  Series s;
  this->keeper_.load_series(m->cfg.id, months, s);  // brak albo nieczytelna = pusta
  if (csv) {
    out = history_csv(months, s);
  } else {
    // bez poprawnego czasu otwarty okres jest nieznany: bez wiersza „do teraz”
    const int32_t open = !this->keeper_.time_known() ? -1
                         : months                    ? this->keeper_.open_month()
                                                     : this->keeper_.open_day();
    out = history_json(m->cfg.id, months, s, this->keeper_.open_meter(m->cfg.id), open);
  }
  return "";
}

bool WmboxComponent::save_settings_() { return this->store_.save("settings", encode_settings(this->settings_)); }

void WmboxComponent::apply_auth_() {
  this->panel_password_set_.store(!this->settings_.panel_password.empty());
  auto *base = web_server_base::global_web_server_base;
  if (base == nullptr)
    return;
  if (this->settings_.panel_password.empty()) {
    base->set_auth_username(nullptr);  // panel bez logowania
    return;
  }
  const uint8_t next = this->pw_active_ ^ 1;
  std::strncpy(this->pw_buf_[next], this->settings_.panel_password.c_str(), 64);
  this->pw_buf_[next][64] = '\0';
  base->set_auth_password(this->pw_buf_[next]);
  base->set_auth_username("admin");
  this->pw_active_ = next;
}

std::string WmboxComponent::set_panel_password(const std::string &pw) {
  std::string err = validate_panel_password(pw);
  if (!err.empty())
    return err;
  this->settings_.panel_password = pw;
  if (!this->save_settings_())
    return "Nie udało się zapisać ustawień.";
  this->apply_auth_();
  ESP_LOGI(TAG, "Ustawiono haslo panelu");
  return "";
}

std::string WmboxComponent::set_ap_password(const std::string &pw) {
  std::string err = validate_ap_password(pw);
  if (!err.empty())
    return err;
  this->settings_.ap_password = pw;
  if (!this->save_settings_())
    return "Nie udało się zapisać ustawień.";
  ESP_LOGI(TAG, "Zmieniono haslo AP (po restarcie)");
  return "";
}

UpdateView WmboxComponent::update_view_() const {
  UpdateView v;
  v.auto_update = this->settings_.auto_update;
  v.current = ESPHOME_PROJECT_VERSION;
  if (this->update_ == nullptr) {
    v.available = false;
    return v;
  }
  const auto &info = this->update_->update_info;
  switch (this->update_->state) {
    case update::UPDATE_STATE_NO_UPDATE:
      v.state = UpdateState::NO_UPDATE;
      break;
    case update::UPDATE_STATE_AVAILABLE:
      v.state = UpdateState::AVAILABLE;
      break;
    case update::UPDATE_STATE_INSTALLING:
      v.state = UpdateState::INSTALLING;
      break;
    default:
      break;
  }
  if (this->install_pending_ && v.state == UpdateState::AVAILABLE)
    v.state = UpdateState::INSTALLING;
  v.latest = info.latest_version;
  v.summary = info.summary;
  v.release_url = info.release_url;
  v.progress_known = info.has_progress;
  v.progress_pct = static_cast<int>(info.progress);
  return v;
}

std::string WmboxComponent::check_update() {
  if (this->update_ == nullptr)
    return "Aktualizacje nie są dostępne w tym firmware.";
  if (this->update_->state == update::UPDATE_STATE_INSTALLING || this->install_pending_)
    return "Trwa instalacja aktualizacji.";
  this->update_->check();
  ESP_LOGI(TAG, "Sprawdzam aktualizacje (wmbox.eu)");
  return "";
}

std::string WmboxComponent::install_update() {
  if (this->update_ == nullptr)
    return "Aktualizacje nie są dostępne w tym firmware.";
  if (!this->has_panel_password())
    return UPDATE_NEEDS_PASSWORD;
  if (this->update_->state != update::UPDATE_STATE_AVAILABLE)
    return "Brak nowszej wersji do zainstalowania.";
  this->install_pending_ = true;
  this->refresh_status_cache_();
  return "";
}

std::string WmboxComponent::set_auto_update(bool on) {
  if (on && !this->has_panel_password())
    return UPDATE_NEEDS_PASSWORD;
  this->settings_.auto_update = on;
  if (!this->save_settings_())
    return "Nie udało się zapisać ustawień.";
  this->auto_tried_version_.clear();
  this->refresh_status_cache_();
  ESP_LOGI(TAG, "Aktualizacja automatyczna: %s", on ? "wlaczona" : "wylaczona");
  return "";
}

void WmboxComponent::update_loop_(uint32_t now) {
  if (this->update_ == nullptr)
    return;
  // bez hasła panelu nic się nie instaluje samo (np. po jego usunięciu przy włączonej aktualizacji automatycznej)
  if (!this->has_panel_password()) {
    this->install_pending_ = false;
    return;
  }
  if (!this->install_pending_ && this->settings_.auto_update && now > 60000 &&
      this->update_->state == update::UPDATE_STATE_AVAILABLE) {
    // jedna próba na wersję: po błędzie nie wracamy do instalacji w kółko (kolejna wersja albo przycisk w panelu)
    const std::string &latest = this->update_->update_info.latest_version;
    if (!latest.empty() && latest != this->auto_tried_version_) {
      this->auto_tried_version_ = latest;
      this->install_pending_ = true;
      ESP_LOGI(TAG, "Aktualizacja automatyczna do %s", latest.c_str());
    }
  }
  if (!this->install_pending_)
    return;
  this->install_pending_ = false;
  if (this->update_->state != update::UPDATE_STATE_AVAILABLE)
    return;
  this->keeper_.flush_open();  // zapis rekordu otwartego dnia przed restartem po wgraniu
  ESP_LOGI(TAG, "Instaluję aktualizację");
  this->update_->perform();
}

std::string WmboxComponent::set_buzzer(bool on) {
  this->settings_.buzzer = on;
  if (!this->save_settings_())
    return "Nie udało się zapisać ustawień.";
  this->refresh_status_cache_();
  ESP_LOGI(TAG, "Buzzer przy ramce: %s", on ? "wlaczony" : "wylaczony");
  return "";
}

std::string WmboxComponent::save_wifi(const std::string &ssid, const std::string &password) {
  if (ssid.empty() || ssid.size() > 32)
    return "Podaj nazwę sieci (do 32 znaków).";
  if (!password.empty() && (password.size() < 8 || password.size() > 63))
    return "Hasło Wi-Fi musi być puste albo mieć od 8 do 63 znaków.";
  if (wifi::global_wifi_component == nullptr)
    return "Wi-Fi niedostępne.";
  wifi::global_wifi_component->save_wifi_sta(ssid, password);
  ESP_LOGI(TAG, "Zapisano siec Wi-Fi '%s'", ssid.c_str());
  return "";
}

std::string WmboxComponent::scan_wifi() {
  auto *wifi = wifi::global_wifi_component;
  if (wifi == nullptr || wifi->is_disabled())
    return "Wi-Fi niedostępne.";
  if (this->wifi_scanning_)
    return "";
  // Nie WiFiComponent::start_scanning(): po nim ESPHome łączy się z siecią od nowa. Zwykły skan sterownika
  // wraca między kanałami na kanał sieci, a wyniki i tak odbiera ESPHome (WIFI_EVENT_SCAN_DONE).
  if (!wifi->is_roaming_scan_active()) {
    wifi_scan_config_t config{};
    const esp_err_t err = esp_wifi_scan_start(&config, false);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "Skanowanie Wi-Fi nie ruszylo: %s", esp_err_to_name(err));
      return "Urządzenie zajęte, spróbuj ponownie.";
    }
  }
  this->wifi_scanning_ = true;
  this->wifi_scan_start_ms_ = millis();
  return "";
}

void WmboxComponent::on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) {
  if (!this->wifi_scanning_)
    return;
  this->wifi_scanning_ = false;
  this->refresh_status_cache_();
}

void WmboxComponent::reset_passwords() {
  this->settings_.panel_password.clear();
  this->settings_.ap_password.clear();
  this->save_settings_();
  this->apply_auth_();
  this->refresh_status_cache_();
  ESP_LOGW(TAG, "Hasla panelu i AP skasowane przyciskiem");
}

void WmboxComponent::factory_reset() {
  this->keeper_.discard();  // inaczej on_shutdown przy restarcie zapisałby rekord otwartego dnia z powrotem
  this->ha_.discard();      // do HA nic już nie idzie
  this->blynk_.discard();   // koniec połączenia z Blynkiem i zapisów bl_sel
  this->ntfy_.discard();    // bez wysyłki powiadomień i zapisów
  this->store_.erase_all();
  ESP_LOGW(TAG, "Konfiguracja wmbox skasowana - restart");
  this->set_timeout("wmbox_restart", 1000, []() { App.safe_reboot(); });
}

void WmboxComponent::schedule_restart() {
  this->set_timeout("wmbox_restart", 500, []() { App.safe_reboot(); });
}

OledCard WmboxComponent::oled_card(size_t idx) const {
  if (idx >= this->engine_->meter_count())
    return OledCard{};
  return wmbox::oled_card(this->engine_->meter(idx), now_s_());
}

}  // namespace esphome::wmbox
