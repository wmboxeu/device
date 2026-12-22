// Aktualizacje firmware z wmbox.eu: widok stanu dla panelu (JSON). Czysty C++ (testowany na hoście).
#pragma once

#include <string>

namespace esphome::wmbox {

enum class UpdateState { UNKNOWN, NO_UPDATE, AVAILABLE, INSTALLING };

struct UpdateView {
  UpdateState state{UpdateState::UNKNOWN};  // UNKNOWN = jeszcze nie sprawdzono albo sprawdzenie się nie udało
  std::string current;                      // wersja działającego firmware
  std::string latest;                       // najnowsza wersja z manifestu ("" gdy nieznana)
  std::string summary;                      // opis zmian z manifestu (może być pusty)
  std::string release_url;                  // strona wydania (może być pusta)
  bool progress_known{false};
  int progress_pct{0};  // 0..100, tylko przy INSTALLING
  bool auto_update{false};
  bool available{true};  // false: firmware zbudowano bez obsługi aktualizacji
};

const char *update_state_name(UpdateState s);  // "unknown" | "up_to_date" | "available" | "installing"

// {"update":{...}} bez obiektu nadrzędnego: sam obiekt, wstawiany do /api/status jako pole "update".
std::string update_json(const UpdateView &v);

}  // namespace esphome::wmbox
