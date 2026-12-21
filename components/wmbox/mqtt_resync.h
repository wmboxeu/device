// Odtwarzanie stanu połączenia MQTT, gdy zdarzenia esp-mqtt nie zmieściły się w kolejce do pętli. Czyste: testy na hoście.
// Zadanie esp-mqtt prowadzi liczniki połączeń i "online" HA oraz ostatnie zdarzenie połączenia (słowo kind << 8 | error);
// pętla porównuje je z tym, co już obsłużyła, i nadrabia to, co przepadło.
#pragma once

#include <cstdint>

namespace esphome::wmbox {

// MQTT_EV_MESSAGE: wiadomość przychodząca (poza słowem połączenia i licznikami; przepełnienie kolejki ją gubi)
enum MqttEv : uint8_t { MQTT_EV_CONNECTED, MQTT_EV_DISCONNECTED, MQTT_EV_FAILED, MQTT_EV_HA_ONLINE, MQTT_EV_MESSAGE };
inline constexpr uint32_t LINK_NONE = 0xFFFF;  // przed pierwszym zdarzeniem połączenia

// Zadanie esp-mqtt: ostatnie zdarzenie połączenia po zdarzeniu kind. Jak link_on_event: rozłączenie po błędzie
// zostawia błąd; HA_ONLINE nie zmienia słowa.
uint32_t link_word_after(uint32_t word, uint8_t kind, uint8_t error);

struct ResyncPlan {
  bool disconnect{false};  // najpierw rozłączenie: między dwoma połączeniami było rozłączenie, którego pętla nie widziała
  bool apply{false};       // potem ostatnie zdarzenie połączenia (kind, error)
  uint8_t kind{0};
  uint8_t error{0};
  bool ha_online{false};   // HA wróciło przy trwającym połączeniu (nowe połączenie i tak publikuje wszystko)
};

// up: pętla uważa klienta za połączonego; seen_*: liczniki z ostatniego obsłużonego zdarzenia.
ResyncPlan plan_resync(bool up, uint32_t word, uint32_t connects, uint32_t seen_connects, uint32_t ha_onlines,
                       uint32_t seen_ha_onlines);

}  // namespace esphome::wmbox
