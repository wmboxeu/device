// Powiadomienia ntfy: ustawienia, reguły i teksty w NVS (nt_cfg, nt_rules, nt_texts, nt_state), kolejka wiadomości
// z ponowieniami i limitem, stan dla panelu. Nie wysyła sam: next() podaje zapytanie, komponent je wykonuje
// (NtfyLink) i zwraca wynik przez on_result(). Czysty C++ (testowany na hoście). Tylko główna pętla.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "blob_store.h"
#include "ntfy_alerts.h"
#include "ntfy_config.h"
#include "ntfy_request.h"
#include "ntfy_texts.h"

namespace esphome::wmbox {

inline constexpr size_t NTFY_QUEUE_MAX = 8, NTFY_RATE_MAX = 20;  // limit: wiadomości na godzinę
inline constexpr uint32_t NTFY_MAX_AGE_MS = 12 * NTFY_HOUR_MS, NTFY_LIMITED_MS = 10 * 60000UL,
                          NTFY_MEMORY_RETRY_MS = 60000UL;

struct NtfyStatus {
  uint32_t sent{0}, dropped{0};
  bool sent_any{false};
  uint32_t last_sent_ms{0};
  std::string error;  // przyczyna ostatniej nieudanej próby; "" po udanej
  uint32_t error_ms{0};
};

class NtfyNotifier {
 public:
  explicit NtfyNotifier(BlobStore &store) : store_(store) {}

  void restore();  // nieczytelne bloby → domyślne
  const NtfyConfig &config() const { return this->cfg_; }
  const std::vector<NtfyRule> &rules() const { return this->alerts_.rules(); }
  const NtfyTexts &texts() const { return this->alerts_.texts(); }
  // texts: teksty w języku panelu (już sprawdzone) albo nullptr = bez zmian
  std::string save_config(const NtfyConfigInput &in, const NtfyTexts *texts);
  std::string save_rules(std::vector<NtfyRule> rules, const std::vector<std::string> &meter_ids);
  std::string send_test(uint32_t now_ms);

  void set_meters(const std::vector<NtfyMeterInfo> &meters, uint32_t now_ms);
  void rename_meter(const std::string &old_id, const std::string &new_id);  // reguły i stan
  void remove_meter(const std::string &id);                                 // reguły tego licznika
  void set_click(const std::string &url) { this->click_ = url; }
  void discard();  // po „Kasuj konfigurację”: bez wysyłki i zapisów

  bool wants_usage(const std::string &id) const { return this->alerts_.wants_usage(id); }
  bool wants_fields(const std::string &id) const { return this->alerts_.wants_fields(id); }
  void on_telegram(const NtfyTelegram &t, const NtfyClock &c, uint32_t now_ms);
  void tick(uint32_t now_ms, const NtfyClock &c);
  bool summary_due(const NtfyClock &c) const { return this->cfg_.enabled && this->alerts_.summary_due(c); }
  void summary(const NtfyClock &c, const std::vector<NtfySummaryRow> &rows, uint32_t now_ms);
  void on_update(const std::string &latest, const std::string &current, uint32_t now_ms = 0);
  void on_boot(BootReason reason, uint32_t now_ms = 0);

  bool quiet_now(const NtfyClock &c) const { return c.valid && in_quiet_hours(this->cfg_, c.minute); }
  // zapytanie do wysłania teraz (kolejność, przerwy po błędach, limit); false = nic albo czekamy
  bool next(uint32_t now_ms, bool quiet, NtfyRequest &out);
  void on_result(const NtfyResult &r, uint32_t now_ms);
  bool busy() const { return this->in_flight_; }
  size_t queued() const { return this->queue_.size(); }
  const NtfyStatus &status() const { return this->status_; }

 private:
  struct Pending {
    NtfyMessage msg;
    uint32_t created_ms{0}, next_ms{0};
    uint8_t attempts{0};
  };

  void push_(std::vector<NtfyMessage> &msgs, uint32_t now_ms);
  void persist_memory_();
  bool save_rules_blob_(const std::vector<NtfyRule> &rules);

  BlobStore &store_;
  NtfyConfig cfg_;
  NtfyAlerts alerts_;
  std::deque<Pending> queue_;
  std::deque<uint32_t> sends_;  // czasy wysyłek w ostatniej godzinie
  NtfyStatus status_;
  std::string click_;
  bool in_flight_{false};
  bool discarded_{false};
};

}  // namespace esphome::wmbox
