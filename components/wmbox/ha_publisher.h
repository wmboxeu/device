// Wysyłka do Home Assistant przez MQTT: zdarzenia (połączenie, start HA, telegram, zmiana wyboru pól,
// usunięcie licznika, usuń wszystko) → wiadomości MQTT przez interfejs MqttSink. Zapis wyboru pól (ha_sel)
// przez BlobStore. Czysty C++ (testowany na hoście). Wywoływany tylko z głównej pętli.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "blob_store.h"
#include "ha_discovery.h"
#include "ha_fields.h"
#include "ha_history.h"
#include "integrations_config.h"
#include "meter_catalogs.h"

namespace esphome::wmbox {

struct MqttMessage {
  std::string topic, payload;  // payload "" = usunięcie retained
  bool retain{true};
  bool must_deliver{false};  // konfiguracja, usunięcia, status: QoS 1, ponawiane; wartości: QoS 0
};

class MqttSink {
 public:
  virtual ~MqttSink() = default;
  virtual void publish(const MqttMessage &m) = 0;
};

struct FieldChoice {
  std::string field, entity_id;
};

struct FieldView {
  std::string field, label;
  FieldKind kind;
  std::string unit;
  double num;
  std::string text;
  bool has_value, selected;
  std::string entity_id;
  bool history;
};

inline constexpr const char *TOO_MANY_FIELDS = "Za dużo wybranych pól.";
inline constexpr size_t MAX_PENDING_REMOVALS = 256;

class HaPublisher {
 public:
  // katalog pól wspólny z innymi integracjami; scala go tylko on_telegram
  HaPublisher(MqttSink &sink, BlobStore &store, MeterCatalogs &catalogs)
      : sink_(sink), store_(store), catalogs_(catalogs) {}

  void set_identity(const HaIdentity &id) { this->identity_ = id; }
  void set_prefix(const std::string &prefix) { this->prefix_ = prefix; }  // bez wysyłki
  void restore();  // ha_sel; nieczytelny → pusty wybór, wpis w logu
  // Lista z silnika; zmiana info → konfiguracja (gdy połączony). Nic nie usuwa z HA.
  void set_meters(const std::vector<HaMeterInfo> &meters);

  void on_connected();
  void on_disconnected();
  void on_ha_status(const std::string &payload);  // "online" → konfiguracje hub + liczniki, bez wartości
  // Zawsze (katalog żyje też przy wyłączonej integracji).
  void on_telegram(const HaMeterInfo &info, const std::string &fields_json, const Reading &tracked,
                   const std::array<bool, 3> &accepted);
  void on_history(const std::string &id, const HaHistoryValues &h);
  void on_frames(uint32_t frames);

  std::string save_selection(const std::string &id, const std::vector<FieldChoice> &choices);  // "" albo komunikat
  void remove_meter(const std::string &id);
  void rename_meter(const std::string &old_id, const std::string &new_id);
  void clean_prefix(const std::string &old_prefix);  // puste retained na konfiguracje pod starym prefiksem
  void go_offline();                                 // status "offline"
  void remove_all();                                 // konfiguracje, wartości i status: puste retained
  void discard();                                    // po „Kasuj konfigurację”: koniec wysyłek i zapisów

  bool connected() const { return this->connected_; }
  bool wants_history(const std::string &id) const;
  std::vector<FieldView> fields(const std::string &id, const HaHistoryValues *h) const;  // katalog, potem historia

 private:
  struct Meter {  // stan HA licznika; dane licznika i katalog w catalogs_
    std::string id;
    size_t config_hash{0};
    bool config_sent{false};
  };

  Meter *find_(const std::string &id);
  const Meter *find_(const std::string &id) const;
  const MeterSelection *saved_(const std::string &id) const;
  const CatalogEntry &entry_(const Meter &m) const;  // brak wpisu: pusty
  std::string main_of_(const Meter &m) const;
  std::string media_of_(const Meter &m) const;
  std::vector<SelectedField> effective_(const Meter &m) const;
  std::vector<DiscoveryField> build_fields_(const Meter &m, const std::vector<SelectedField> &sel,
                                            const std::vector<std::string> &removed) const;
  std::string config_payload_(const Meter &m, const std::vector<DiscoveryField> &fields) const;
  std::string meter_config_topic_(const std::string &id) const;
  void seed_known_(const std::string &id);
  void maybe_send_config_(Meter &m, bool force);
  void publish_value_(const Meter &m, const CatalogField &f);
  void send_removal_(const MqttMessage &msg);
  void removal_messages_(const std::string &id, const std::vector<SelectedField> &sel);
  bool save_selection_blob_(const HaSelection &s);

  MqttSink &sink_;
  BlobStore &store_;
  MeterCatalogs &catalogs_;
  HaIdentity identity_;
  std::string prefix_{"homeassistant"};
  HaSelection selection_;
  std::vector<Meter> meters_;
  std::vector<MqttMessage> pending_;  // usunięcia odłożone bez połączenia
  bool connected_{false};
  bool discarded_{false};
  bool frames_known_{false}, frames_sent_valid_{false};
  uint32_t frames_{0}, frames_sent_{0};
};

}  // namespace esphome::wmbox
