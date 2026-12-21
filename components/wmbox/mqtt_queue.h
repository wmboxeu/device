// Wiadomości MQTT czekające na połączenie albo na miejsce w outboxie esp-mqtt. Czyste: testy na hoście.
// must_deliver (konfiguracje, usunięcia, status): wszystkie, po kolei, do MAX_PENDING; czekają też bez połączenia.
// Wartości (QoS 0): retained tylko ostatnia na temat, bez retain każda osobno; do MAX_VALUES, tylko przy połączeniu;
// idą po must_deliver.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>

#include "ha_publisher.h"

namespace esphome::wmbox {

class MqttOutQueue {
 public:
  static constexpr size_t MAX_PENDING = 256;
  static constexpr size_t MAX_VALUES = 256;

  // Co przepadło przez keep: nic, ta wartość (bez połączenia albo ponad MAX_VALUES tematów)
  // albo najstarsza must_deliver (lista pełna).
  enum class Lost : uint8_t { NOTHING, THIS_VALUE, OLDEST_PENDING };

  // Wiadomość, której nie dało się wysłać od razu. must_deliver usuwa czekającą wartość tego samego tematu
  // (np. usunięcie retained jest nowsze niż wartość). Wartość retained zastępuje czekającą wartość tematu;
  // wiadomości bez retain (części batch_ds Blynka) czekają każda osobno.
  Lost keep(const MqttMessage &m, bool connected);

  // Wysyła po kolei (najpierw must_deliver, potem wartości) i kończy na pierwszym send(m) == false.
  template<typename Send> void flush(Send &&send) {
    while (!this->pending_.empty()) {
      if (!send(this->pending_.front()))
        return;
      this->pending_.pop_front();
    }
    while (!this->values_.empty()) {
      if (!send(this->values_.front()))
        return;
      this->values_.pop_front();
    }
  }

  size_t drop_values();  // rozłączenie: wartości przepadają (po połączeniu publisher wysyła bieżące); zwraca ile
  void clear();
  bool empty() const { return this->pending_.empty() && this->values_.empty(); }

 private:
  std::deque<MqttMessage> pending_;
  std::deque<MqttMessage> values_;
};

}  // namespace esphome::wmbox
