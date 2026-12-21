// Integracja Home Assistant: ustawienia (blob ha_cfg), wybór pól (blob ha_sel), walidacja, przejścia
// między ustawieniami i stan połączenia z brokerem. Czysty C++ (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ha_fields.h"

namespace esphome::wmbox {

inline constexpr uint8_t HA_CFG_VERSION = 1;
inline constexpr uint8_t HA_SEL_VERSION = 1;
inline constexpr size_t HA_SEL_MAX_BYTES = 8192;

struct HaConfig {
  bool enabled{false};
  std::string host;
  uint16_t port{1883};
  std::string user, password;
  std::string prefix{"homeassistant"};
};

// Dane z API: brak hasła / prefiksu = bez zmian, "" = usuń hasło.
struct HaConfigInput {
  bool enabled{false};
  std::string host;
  int32_t port{1883};
  std::string user;
  bool has_password{false};
  std::string password;
  bool has_prefix{false};
  std::string prefix;
};
// "" i out ustawione albo komunikat po polsku (out bez zmian).
std::string apply_ha_config_input(const HaConfig &old, const HaConfigInput &in, HaConfig &out);
std::string validate_ha_config(const HaConfig &c);
bool valid_prefix(const std::string &p);
bool valid_entity_id(const std::string &e);  // "" też poprawne (brak)
std::vector<uint8_t> encode_ha_config(const HaConfig &c);
bool decode_ha_config(const uint8_t *data, size_t len, HaConfig &out);

struct SelectedField {
  std::string field;
  FieldKind kind{FieldKind::NUMBER};
  std::string entity_id;
};
struct MeterSelection {
  std::string meter_id, media, main_field;
  std::vector<SelectedField> fields;
};
using HaSelection = std::vector<MeterSelection>;
std::vector<uint8_t> encode_ha_selection(const HaSelection &s);
bool decode_ha_selection(const uint8_t *data, size_t len, HaSelection &out);

struct HaTransition {
  bool stop_old{false}, start_new{false}, clean_old_prefix{false};
};
HaTransition ha_transition(const HaConfig &old, const HaConfig &neu);

enum class LinkState : uint8_t { OFF, CONNECTING, CONNECTED, FAILED };
enum class LinkError : uint8_t { NONE, UNKNOWN_HOST, REFUSED, AUTH, NO_ANSWER, TLS, REJECTED };
enum class LinkEventKind : uint8_t { STARTED, CONNECTED, DISCONNECTED, FAILED, STOPPED };
struct HaLinkStatus {
  LinkState state{LinkState::OFF};
  LinkError error{LinkError::NONE};
  uint32_t since_ms{0};  // ostatnia zmiana stanu albo błędu
  uint32_t dropped{0};   // wartości odrzucone przez brak miejsca albo połączenia
};
void link_on_event(HaLinkStatus &s, LinkEventKind e, LinkError err, uint32_t now_ms);
const char *link_state_name(LinkState s);  // "off", "connecting", "connected", "error"
const char *link_error_text(LinkError e);  // "", "nieznany adres", "odmowa połączenia", ...

}  // namespace esphome::wmbox
