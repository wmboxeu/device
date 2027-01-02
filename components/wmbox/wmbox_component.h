// Komponent ESPHome wmbox: spina silnik liczników z radiem wM-Bus, NVS, Wi-Fi i serwerem www.
#pragma once

#include <array>
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/components/time/real_time_clock.h"
#include "esphome/components/update/update_entity.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/components/wmbus_radio/component.h"

#include "blynk_config.h"
#include "blynk_publisher.h"
#include "config.h"
#include "ha_history.h"
#include "ha_publisher.h"
#include "history_keeper.h"
#include "integrations_config.h"
#include "meter_engine.h"
#include "mqtt_link.h"
#include "ntfy_link.h"
#include "ntfy_notifier.h"
#include "nvs_store.h"
#include "updates.h"
#include "views.h"

namespace esphome::wmbox {

// wynik run_in_loop, gdy pętla nie zdążyła wykonać operacji
inline constexpr const char *RUN_TIMEOUT = "__timeout__";
// instalacja i aktualizacja automatyczna wymagają hasła panelu (bez niego panel jest otwarty dla całej sieci)
inline constexpr const char *UPDATE_NEEDS_PASSWORD = "Ustaw hasło panelu (zakładka System), żeby instalować aktualizacje.";

class WmboxComponent : public Component, public wifi::WiFiScanResultsListener {
 public:
  void set_radio(wmbus_radio::Radio *radio) { this->radio_ = radio; }
  void set_max_meters(uint8_t n);
  void set_time(time::RealTimeClock *clock) { this->time_ = clock; }
  void set_update(update::UpdateEntity *u) { this->update_ = u; }

  float get_setup_priority() const override;  // setup_priority::WIFI + 1: przed Wi-Fi i web_server
  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_shutdown() override;  // zapis rekordu otwartego dnia (restart z panelu, OTA)

  // --- wątek serwera www (bezpieczne) ---
  // Wykonuje fn w głównej pętli i czeka na wynik. "" = OK, "__timeout__" = przekroczony czas.
  std::string run_in_loop(std::function<std::string()> fn, uint32_t timeout_ms = 3000);
  std::string cached_meters_json();
  std::string cached_nearby_json();
  std::string cached_integrations_json();  // /api/integrations
  std::string status_json();  // z pamięci podręcznej budowanej w pętli
  std::string wifi_json();    // j.w.

  // --- tylko główna pętla ---
  MeterEngine &engine() { return *this->engine_; }
  void persist_meters();
  std::string add_meter(const MeterConfig &cfg);  // silnik + lista liczników dla HA
  std::string remove_meter(const std::string &id);                          // licznik i jego historia
  std::string update_meter(const std::string &id, const MeterConfig &cfg);  // przy zmianie ID historia idzie za licznikiem
  // JSON albo CSV historii licznika do out; "" = OK, NO_SUCH_METER gdy brak licznika
  std::string history_export(const std::string &id, bool months, bool csv, std::string &out);
  // Home Assistant przez MQTT
  std::string ha_save_config(const HaConfigInput &in);
  std::string ha_fields_export(const std::string &id, std::string &out);  // "" albo NO_SUCH_METER
  std::string ha_save_fields(const std::string &id, const std::vector<FieldChoice> &choices);
  std::string ha_remove_all();
  // Blynk przez MQTT
  std::string blynk_save_config(const BlynkConfigInput &in);
  std::string blynk_fields_export(const std::string &id, std::string &out);  // "" albo NO_SUCH_METER
  std::string blynk_save_fields(const std::string &id, const std::vector<StreamChoice> &choices);
  // Powiadomienia ntfy (HTTP); texts: teksty w języku panelu albo nullptr = bez zmian
  std::string ntfy_save_config(const NtfyConfigInput &in, const NtfyTexts *texts);
  std::string ntfy_save_rules(const std::vector<NtfyRule> &rules);
  std::string ntfy_test();
  std::string set_panel_password(const std::string &pw);
  std::string set_ap_password(const std::string &pw);  // działa po restarcie
  std::string set_buzzer(bool on);
  // Aktualizacje z wmbox.eu (update: http_request z wmbox.yaml)
  std::string check_update();          // zleca sprawdzenie manifestu; wynik pojawia się w status.update
  std::string install_update();        // instalacja rusza w następnym obiegu pętli (ESPHome blokuje pętlę)
  std::string set_auto_update(bool on);
  bool buzzer_enabled() const { return this->settings_.buzzer; }
  std::string save_wifi(const std::string &ssid, const std::string &password);
  std::string scan_wifi();  // zleca skanowanie w tle; koniec widać po "scanning": false w /api/wifi
  void on_wifi_scan_results(const wifi::wifi_scan_vector_t<wifi::WiFiScanResult> &results) override;
  void reset_passwords();
  void factory_reset();
  void schedule_restart();
  // czytane też z wątku serwera www (canHandle), więc osobna flaga zamiast odczytu napisu z ustawień
  bool has_panel_password() const { return this->panel_password_set_.load(); }
  size_t meter_count() const { return this->engine_->meter_count(); }
  OledCard oled_card(size_t idx) const;
  void add_on_telegram_callback(std::function<void(std::string)> &&cb) { this->telegram_callbacks_.add(std::move(cb)); }

 protected:
  struct PendingOp {
    std::function<std::string()> fn;
    std::string result;
    SemaphoreHandle_t done{nullptr};
    ~PendingOp() {
      if (this->done != nullptr)
        vSemaphoreDelete(this->done);
    }
  };

  static uint32_t now_s_();
  void on_frame_(wmbus_radio::Frame *frame);
  void apply_auth_();
  bool save_settings_();
  void refresh_meters_cache_();
  void refresh_nearby_cache_();
  void refresh_status_cache_();
  std::string build_status_json_();
  std::string build_wifi_json_();
  UpdateView update_view_() const;
  void update_loop_(uint32_t now);
  void history_tick_();
  void history_reading_(const MeterState &m);
  HaMeterInfo meter_info_(const MeterState &m) const;
  std::vector<HaMeterInfo> meter_infos_() const;
  MqttSettings mqtt_settings_() const;
  void ha_loop_(uint32_t now);
  HaHistoryValues history_values_(const std::string &id);  // odniesienia z ha_hist_ (odświeżone, gdy zmienił się dzień)
  bool wants_history_(const std::string &id) const;       // HA albo Blynk wysyła pola historii licznika
  void ha_history_push_(const std::string &id);  // wartości historii do HA i Blynka (każdy, jeśli ich chce)
  void ha_history_push_all_();
  MqttSettings blynk_settings_() const;
  void blynk_loop_(uint32_t now);
  NtfyClock ntfy_clock_() const;
  std::vector<NtfyMeterInfo> ntfy_meters_() const;
  void ntfy_telegram_(const MeterState &m);
  void ntfy_loop_(uint32_t now);
  std::string panel_url_() const;  // "http://<IP>/" albo "" bez Wi-Fi
  void refresh_integrations_cache_();

  wmbus_radio::Radio *radio_{nullptr};
  std::unique_ptr<MeterEngine> engine_{std::make_unique<MeterEngine>(16, 32)};
  NvsStore store_;
  HistoryKeeper keeper_{store_};  // po store_ (kolejność inicjalizacji)
  NvsStore legacy_store_;         // przestrzeń "esphome" starego firmware, tylko do odczytu
  std::array<bool, 2> legacy_available_{};  // stara historia prądu i wody czeka na licznik
  MqttLink link_;
  MeterCatalogs catalogs_;                    // wspólny katalog pól integracji; przed ha_
  HaPublisher ha_{link_, store_, catalogs_};  // po link_, store_ i catalogs_
  HaConfig ha_cfg_;
  std::map<std::string, HaHistoryCache> ha_hist_;
  uint32_t last_frames_ms_{0};
  std::string ha_dev_;            // "wmbox-a1b2c3": client_id i tematy
  bool ha_start_pending_{false};  // start klienta po pierwszym połączeniu Wi-Fi (wcześniej brak stosu TCP/IP)
  LinkState last_link_state_{LinkState::OFF};
  LinkError last_link_error_{LinkError::NONE};
  MqttLink blynk_link_;
  BlynkPublisher blynk_{blynk_link_, store_, catalogs_};  // po blynk_link_, store_ i catalogs_
  BlynkConfig blynk_cfg_;
  uint32_t last_blynk_tick_ms_{0};
  LinkState last_blynk_state_{LinkState::OFF};
  LinkError last_blynk_error_{LinkError::NONE};
  BlynkProblem last_blynk_problem_{BlynkProblem::NONE};
  NtfyNotifier ntfy_{store_};  // po store_
  NtfyLink ntfy_link_;
  uint32_t last_ntfy_tick_ms_{0};
  time::RealTimeClock *time_{nullptr};
  update::UpdateEntity *update_{nullptr};
  bool install_pending_{false};      // panel albo aktualizacja automatyczna zleciły instalację
  std::string auto_tried_version_;   // wersja, której automatyczna instalacja już była próbowana (bez pętli po błędzie)
  uint32_t last_tick_ms_{0};
  uint32_t last_flush_ms_{0};
  Settings settings_;
  std::atomic<bool> panel_password_set_{false};  // ustawiana w apply_auth_
  CallbackManager<void(std::string)> telegram_callbacks_;

  std::mutex queue_mutex_;
  std::deque<std::shared_ptr<PendingOp>> queue_;

  std::mutex cache_mutex_;
  std::string meters_cache_, nearby_cache_, status_cache_, wifi_cache_;
  std::string integrations_cache_;
  uint32_t last_nearby_ms_{0};
  uint32_t last_status_ms_{0};
  bool wifi_scanning_{false};
  uint32_t wifi_scan_start_ms_{0};
  bool nearby_dirty_{false};

  // Hasło panelu: wskaźnik dla web_server_base; podwójny bufor, by nie zmieniać pamięci, którą czyta serwer.
  char pw_buf_[2][65]{};
  uint8_t pw_active_{0};
};

class TelegramTrigger : public Trigger<std::string> {
 public:
  explicit TelegramTrigger(WmboxComponent *parent) {
    parent->add_on_telegram_callback([this](std::string media) { this->trigger(media); });
  }
};

}  // namespace esphome::wmbox
