// Połączenie z brokerem MQTT przez esp-mqtt (ESP-IDF), opcjonalnie z TLS (pakiet certyfikatów ESP-IDF). Tylko ESP.
// Dwa egzemplarze: HA (broker użytkownika) i Blynk (mqtts://blynk.cloud).
// Klient działa we własnym zadaniu FreeRTOS; jego zdarzenia trafiają do pętli przez kolejkę, a pętla woła
// API esp-mqtt (enqueue, get_outbox_size) tylko w stanie CONNECTED: przy łączeniu zadanie esp-mqtt trzyma
// MQTT_API_LOCK nawet kilkadziesiąt sekund (DNS, TCP, CONNECT). Niszczenie klienta (esp_mqtt_client_stop czeka
// bez limitu) dzieje się w osobnym, jednorazowym zadaniu. Wszystkie metody: tylko główna pętla.
// Gdy kolejka zdarzeń była pełna, pętla odtwarza stan połączenia z liczników klienta (resync_).
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "ha_publisher.h"
#include "integrations_config.h"
#include "mqtt_queue.h"

namespace esphome::wmbox {

inline constexpr size_t MQTT_RX_TOPIC_MAX = 64, MQTT_RX_PAYLOAD_MAX = 256;  // dłuższe wiadomości przychodzące pomijane

struct MqttSettings {
  std::string log_name{"MQTT"};  // "HA" / "Blynk" w logach
  std::string host;
  uint16_t port{1883};
  std::string user, password, client_id;  // hasło nigdy w logu
  bool tls{false};                        // MQTT_TRANSPORT_OVER_SSL + pakiet certyfikatów
  std::string lwt_topic;                  // "" = bez testamentu
  std::vector<std::string> subscribe;     // po CONNECTED, QoS 0
  std::string online_topic;  // "online" na tym temacie: zliczane i odtwarzane po przepełnieniu kolejki (status HA)
  uint16_t keepalive_s{60};
  bool auto_reconnect{true};  // false: ponowienie decyduje właściciel (stop i start)
  int reconnect_ms{10000}, buffer_size{2048}, out_buffer_size{2048}, outbox_limit{16384};
};

enum class LinkSignalKind : uint8_t { CONNECTED, DISCONNECTED, FAILED, MESSAGE };
struct LinkSignal {
  LinkSignalKind kind;
  LinkError error{LinkError::NONE};  // FAILED
  std::string topic, payload;        // MESSAGE
};

class MqttLink : public MqttSink {
 public:
  void setup();                       // kolejka zdarzeń (16 wpisów)
  void start(const MqttSettings &s);  // gdy stary klient jeszcze żyje: start po jego zniszczeniu
  void stop(bool drain);              // drain: najpierw opróżnij oczekujące i outbox (do 10 s)
  void publish(const MqttMessage &m) override;
  void loop(std::vector<LinkSignal> &out);
  const HaLinkStatus &status() const { return this->status_; }

 private:
  struct ClientCtx;
  struct InMsg {
    std::string topic, payload;
  };
  struct Event {
    uint32_t gen;
    uint32_t connects;    // liczniki klienta po tym zdarzeniu (ClientCtx)
    uint32_t ha_onlines;
    uint8_t kind;   // MqttEv
    uint8_t error;  // LinkError
    InMsg *msg;     // MQTT_EV_MESSAGE: na stercie; zwalnia pętla po odczycie z kolejki
  };

  static void on_event_(void *arg, const char *base, int32_t id, void *data);
  static void destroy_task_(void *arg);
  void create_client_(const MqttSettings &s);
  void begin_destroy_();
  void finish_destroy_();
  void drain_();
  void read_events_();
  void resync_();
  void handle_event_(const Event &e);
  void set_down_();
  bool enqueue_(const MqttMessage &m);
  void flush_pending_();

  QueueHandle_t queue_{nullptr};
  ClientCtx *ctx_{nullptr};  // bieżący klient (nullptr: brak albo w trakcie niszczenia)
  uint32_t gen_{0};          // numer klienta; zdarzenia starszych są pomijane
  HaLinkStatus status_;
  bool up_{false};  // połączony bieżący klient (to, co komponent wie z sygnałów)
  uint32_t seen_connects_{0};  // liczniki bieżącego klienta z ostatniego obsłużonego zdarzenia
  uint32_t seen_ha_onlines_{0};
  std::vector<LinkSignal> signals_;
  MqttOutQueue out_;  // czeka na połączenie albo miejsce w outboxie; żyje do zniszczenia klienta
  bool stopping_{false};
  std::atomic<bool> destroyed_{false};
  bool has_next_{false};
  MqttSettings next_;
  std::string name_{"MQTT"};  // log_name bieżącego albo ostatniego klienta
};

}  // namespace esphome::wmbox
