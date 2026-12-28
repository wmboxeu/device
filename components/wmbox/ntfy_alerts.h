// Reguły powiadomień ntfy: ocena warunków na telegramach i w czasie, stan reguł (bez powtórek, powrót do normy,
// przerwa po migotaniu), wysłane okresy w blobie nt_state. Wynik: gotowe wiadomości (tytuł i treść z szablonów).
// Czysty C++ (testowany na hoście). Wywoływany tylko z głównej pętli; czasy w ms z millis() (różnice odporne
// na przepełnienie licznika, okresy do 7 dni).
#pragma once

#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "ha_fields.h"
#include "ntfy_config.h"
#include "ntfy_texts.h"

namespace esphome::wmbox {

inline constexpr uint8_t NT_STATE_VERSION = 1;
inline constexpr uint32_t NTFY_HOUR_MS = 3600000UL;
inline constexpr uint32_t NTFY_COOLDOWN_MS = NTFY_HOUR_MS;  // ten sam alarm / wartość nie wraca częściej
inline constexpr uint32_t NTFY_SAMPLE_MS = 5 * 60000UL;     // odstęp próbek zużycia godzinowego

struct NtfyMessage {
  uint8_t rule{0};  // numer reguły; 0 = test
  std::string title, body;
  uint8_t priority{3};
  std::string tag;  // nazwa emoji ntfy
};

struct NtfyMeterInfo {
  std::string id, name, unit, media;  // unit: jednostka pola głównego ("m3", "kwh")
};

struct NtfyClock {
  bool valid{false};
  int32_t day{-1}, month{-1};  // numery okresów jak w history.h (czas lokalny)
  uint16_t minute{0};          // minuta doby
};

struct NtfyTelegram {
  std::string id;
  std::string unit, media;          // z dekodowania; niepuste uzupełniają dane licznika
  double main{NAN};                 // przyjęty stan główny; NaN = brak albo odrzucony przez filtr
  std::vector<JsonScalar> fields;   // pola telegramu; puste, gdy reguły ich nie potrzebują albo brak dekodowania
  double today{NAN}, month{NAN};    // zużycie dziś i w tym miesiącu (z historii); NaN = nieznane
};

struct NtfySummaryRow {
  std::string id;
  double yesterday{NAN}, month{NAN};
};

enum class BootReason : uint8_t { POWER, BROWNOUT, CRASH, RESTART, OTHER };

struct NtfyFired {
  uint8_t rule{0};
  std::string meter;  // "" dla podsumowania
  int32_t period{-1};
};
struct NtfyMemory {
  std::string update_version;    // ostatnia ogłoszona wersja firmware
  std::vector<NtfyFired> fired;  // zużycie dzienne/miesięczne i podsumowanie: okres, za który już poszło
};
std::vector<uint8_t> encode_ntfy_memory(const NtfyMemory &m);
bool decode_ntfy_memory(const uint8_t *data, size_t len, NtfyMemory &out);

class NtfyAlerts {
 public:
  void set_rules(const std::vector<NtfyRule> &rules);  // stan reguł o niezmienionym warunku zostaje
  const std::vector<NtfyRule> &rules() const { return this->rules_; }
  void set_texts(const NtfyTexts &t) { this->texts_ = t; }
  const NtfyTexts &texts() const { return this->texts_; }
  void set_meters(const std::vector<NtfyMeterInfo> &meters, uint32_t now_ms);  // nowe liczniki: cisza od teraz
  void rename_meter(const std::string &old_id, const std::string &new_id);   // stan idzie za licznikiem
  void reset_states() { this->states_.clear(); }  // po włączeniu: trwające stany ogłaszane od nowa
  void set_memory(const NtfyMemory &m) { this->memory_ = m; }
  const NtfyMemory &memory() const { return this->memory_; }
  bool take_memory_dirty();

  bool wants_usage(const std::string &id) const;   // reguła zużycia dziennego albo miesięcznego
  bool wants_fields(const std::string &id) const;  // reguła alarmu albo wartości pola

  void on_telegram(const NtfyTelegram &t, const NtfyClock &c, uint32_t now_ms, std::vector<NtfyMessage> &out);
  void tick(uint32_t now_ms, std::vector<NtfyMessage> &out);  // brak telegramów
  bool summary_due(const NtfyClock &c) const;
  void summary(const NtfyClock &c, const std::vector<NtfySummaryRow> &rows, std::vector<NtfyMessage> &out);
  void on_update(const std::string &latest, const std::string &current, std::vector<NtfyMessage> &out);
  void on_boot(BootReason reason, std::vector<NtfyMessage> &out);
  NtfyMessage test_message() const;

 private:
  struct State {
    bool active{false};     // SILENT, USAGE (godzina), FLOW: warunek trwa i był ogłoszony
    std::string sig;        // ALARM, VALUE: bieżący stan poza normą ("" = w normie)
    std::string last_sig;   // ostatnio ogłoszony
    bool notified{false};   // ostatnia wiadomość tego stanu to alarm (powrót do normy ma sens)
    bool fired_before{false};
    uint32_t last_fire_ms{0};
  };
  struct Track {
    uint32_t heard_ms{0};
    bool flow_init{false};
    double last{NAN};
    uint32_t stable_since_ms{0}, last_rest_ms{0};
    std::vector<std::pair<uint32_t, double>> samples;  // zużycie godzinowe: (czas, stan) co ≥ 5 min
  };
  using Key = std::pair<uint8_t, std::string>;

  std::string meter_name_(const std::string &id) const;
  const NtfyMeterInfo *meter_(const std::string &id) const;
  NtfyMessage message_(const NtfyRule &r, TextId title, TextId body, const TextParams &p, const char *tag) const;
  NtfyMessage recovery_(const NtfyRule &r, TextId body, const TextParams &p) const;
  bool fired_(uint8_t rule, const std::string &meter, int32_t period) const;
  void mark_fired_(uint8_t rule, const std::string &meter, int32_t period);
  // FIRE: nowy stan poza normą do ogłoszenia; RECOVER: powrót do normy po ogłoszonym alarmie
  enum class Step : uint8_t { NONE, FIRE, RECOVER };
  Step step_(State &s, const std::string &sig, uint32_t now_ms);
  double hour_usage_(Track &tr, double main, uint32_t now_ms);
  void flow_(const NtfyRule &r, Track &tr, bool changed, bool rested, const std::string &id, uint32_t now_ms,
             std::vector<NtfyMessage> &out);

  std::vector<NtfyRule> rules_;
  std::vector<NtfyMeterInfo> meters_;
  std::map<std::string, Track> tracks_;
  std::map<Key, State> states_;
  NtfyMemory memory_;
  bool memory_dirty_{false};
  NtfyTexts texts_;
};

}  // namespace esphome::wmbox
