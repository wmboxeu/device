// Integracja Blynk przez MQTT: sterowanie połączeniem (start, stop, ponowienia, strażnik pamięci), wysyłka wybranych
// pól co odstęp (batch_ds), wiadomości przychodzące (przekierowanie, diag), wybór pól z nazwami strumieni (bl_sel).
// Nie woła esp-mqtt: tick() zwraca akcję START/STOP, a komponent ją wykonuje. Czysty C++ (testowany na hoście).
// Wywoływany tylko z głównej pętli.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "blob_store.h"
#include "blynk_batch.h"
#include "blynk_config.h"
#include "config.h"
#include "ha_history.h"
#include "ha_publisher.h"
#include "integrations_config.h"
#include "meter_catalogs.h"

namespace esphome::wmbox {

inline constexpr size_t BL_HEAP_GUARD = 49152, BL_TLS_RESERVE = 40960, BL_TLS_MIN_BLOCK = 18432, BL_DIAG_MAX = 128,
                        BL_RX_BUFFER = 1536;
inline constexpr uint32_t BL_RETRY_MS = 30000, BL_AUTH_RETRY_MS = 300000, BL_MEMORY_RETRY_MS = 60000;
// Podpowiedź o drugim urządzeniu z tym tokenem (bramka G8: Blynk rozłącza starszą sesję, gdy łączy się nowa,
// więc dwa urządzenia wyrzucają się co próbę ponowienia, ok. 30 s): 3 sesje ≤ 40 s w ciągu 180 s.
inline constexpr uint32_t BL_SHORT_SESSION_MS = 40000, BL_CONFLICT_WINDOW_MS = 180000;

struct StreamChoice {
  std::string field, stream;
};

struct BlynkFieldView {
  std::string field, label;
  FieldKind kind;
  std::string unit;
  double num;
  std::string text;
  bool has_value;
  std::string stream;  // "" = niewybrane
  bool history;
};

enum class BlynkProblem : uint8_t { NONE, MEMORY, BAD_REDIRECT };

struct BlynkStatus {
  HaLinkStatus link;
  BlynkProblem problem{BlynkProblem::NONE};
  bool sent_any{false};
  uint32_t last_send_ms{0}, sent{0};
  std::string diag;  // ostatni downlink/diag, ≤ 128 B
  bool token_conflict{false};
};

const char *blynk_error_text(const BlynkStatus &s);  // problem ma pierwszeństwo przed błędem linku

enum class BlynkAction : uint8_t { NONE, START, STOP };

class BlynkPublisher {
 public:
  BlynkPublisher(MqttSink &sink, BlobStore &store, MeterCatalogs &catalogs)
      : sink_(sink), store_(store), catalogs_(catalogs) {}

  void set_identity(const std::string &version, const std::string &build);
  void set_config(const BlynkConfig &c);  // zmiana serwera kasuje przekierowanie; zapis ustawień = próba od razu
  void restore();                         // bl_sel; nieczytelny → pusty, wpis w logu
  void set_meters(const std::vector<HaMeterInfo> &meters);  // kolejność wysyłki; seed z bl_sel; keep_only

  BlynkAction tick(uint32_t now_ms, bool wifi, size_t free_heap, size_t largest_block);
  void on_connected(uint32_t now_ms);
  void on_disconnected(uint32_t now_ms);
  void on_failed(LinkError err, uint32_t now_ms);
  void on_message(const std::string &topic, const std::string &payload, uint32_t now_ms);
  void on_history(const std::string &id, const HaHistoryValues &h);  // zapamiętane do następnej wysyłki

  std::string save_selection(const std::string &id, const std::vector<StreamChoice> &choices, uint32_t now_ms);
  void remove_meter(const std::string &id);
  void rename_meter(const std::string &old_id, const std::string &new_id);
  void discard();  // po „Kasuj konfigurację”: koniec połączenia i zapisów

  bool wants_history(const std::string &id) const;
  std::vector<BlynkFieldView> fields(const std::string &id, const HaHistoryValues *h) const;  // katalog, potem historia
  size_t parts() const;  // części wysyłki teraz; 1 gdy wybór niepusty, a wartości brak; 0 bez wyboru
  const BlynkStatus &status() const { return this->status_; }
  const std::string &host() const;  // serwer z konfiguracji albo z przekierowania
  uint16_t port() const;

 private:
  const BlynkMeterSel *saved_(const std::string &id) const;
  std::string main_of_(const std::string &id) const;
  std::string media_of_(const std::string &id) const;
  std::vector<HistoryField> history_of_(const std::string &id) const;
  std::string label_of_(const std::string &id, const std::string &field) const;
  std::string meter_name_(const std::string &id) const;
  void seed_(const std::string &id);
  std::vector<BlynkValue> values_() const;
  void send_all_(uint32_t now_ms);
  void defer_(uint32_t now_ms, uint32_t delay_ms);  // zatrzymanie i próba nie wcześniej niż za delay_ms
  void session_end_(uint32_t now_ms);
  bool save_blob_(const BlynkSelection &s);

  MqttSink &sink_;
  BlobStore &store_;
  MeterCatalogs &catalogs_;
  std::string version_, build_;
  BlynkConfig cfg_;
  BlynkSelection selection_;
  std::vector<std::string> order_;  // liczniki w kolejności panelu
  std::map<std::string, HaHistoryValues> history_;
  BlynkStatus status_;
  std::string redirect_host_;
  uint16_t redirect_port_{0};
  bool running_{false};       // klient uruchomiony (START bez STOP)
  bool connected_{false};     // sesja trwa
  bool pending_stop_{false};  // powód do STOP przy następnym tick
  bool retry_now_{false};     // następna próba bez czekania (zapis ustawień, przekierowanie)
  bool waiting_{false};       // next_try_ms_ obowiązuje (przerwa po błędzie, rozłączeniu, braku pamięci)
  bool discarded_{false};
  uint32_t next_try_ms_{0}, connected_at_ms_{0}, last_cycle_ms_{0};
  std::vector<uint32_t> short_sessions_;  // końce krótkich sesji w oknie podpowiedzi
};

}  // namespace esphome::wmbox
