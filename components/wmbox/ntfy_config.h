// Powiadomienia ntfy: ustawienia (blob nt_cfg) i reguły (blob nt_rules): walidacja, kodowanie blobów, cisza nocna.
// Czysty C++ (testowany na hoście).
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace esphome::wmbox {

inline constexpr uint8_t NT_CFG_VERSION = 1, NT_RULES_VERSION = 1;
inline constexpr size_t NTFY_MAX_RULES = 24, NTFY_LABEL_MAX = 48;
inline constexpr const char *NT_DEFAULT_SERVER = "https://ntfy.sh";

struct NtfyConfig {
  bool enabled{false};
  std::string server{NT_DEFAULT_SERVER};  // http(s)://serwer[:port][/ścieżka], bez / na końcu
  std::string topic;
  std::string user;      // "" = password to token dostępu (Bearer) albo brak logowania
  std::string password;  // hasło (z user) albo token
  bool quiet{false};
  uint16_t quiet_from{22 * 60}, quiet_to{7 * 60};  // minuty od północy, czas lokalny
};

// Dane z panelu: has_password = false → bez zmian, "" = usuń.
struct NtfyConfigInput {
  bool enabled{false};
  std::string server, topic, user;
  bool has_password{false};
  std::string password;
  bool quiet{false};
  int32_t quiet_from{22 * 60}, quiet_to{7 * 60};
};

// "" i out (tylko przy sukcesie) albo komunikat po polsku
std::string apply_ntfy_config_input(const NtfyConfig &old, const NtfyConfigInput &in, NtfyConfig &out);
bool normalize_ntfy_server(const std::string &in, std::string &out);  // "" → domyślny serwer
bool valid_ntfy_topic(const std::string &t);                           // [A-Za-z0-9_-], 1..64
bool in_quiet_hours(const NtfyConfig &c, uint16_t minute_of_day);
std::vector<uint8_t> encode_ntfy_config(const NtfyConfig &c);
bool decode_ntfy_config(const uint8_t *data, size_t len, NtfyConfig &out);

enum class RuleKind : uint8_t { SILENT = 0, USAGE = 1, FLOW = 2, ALARM = 3, VALUE = 4, SUMMARY = 5, UPDATE = 6, BOOT = 7 };
enum class UsagePeriod : uint8_t { HOUR = 0, DAY = 1, MONTH = 2 };
const char *rule_kind_name(RuleKind k);  // "silent", "usage", "flow", "alarm", "value", "summary", "update", "boot"
bool parse_rule_kind(const std::string &s, RuleKind &out);
const char *usage_period_name(UsagePeriod p);  // "hour", "day", "month"
bool parse_usage_period(const std::string &s, UsagePeriod &out);

// Pola używane zależnie od rodzaju:
//  SILENT  meter ("" = wszystkie), hours = godziny bez telegramu (1..168), recovery
//  USAGE   meter, period, high = próg zużycia w jednostce pola głównego (> 0)
//  FLOW    meter, hours = godziny zużycia bez godzinnej przerwy (2..72), recovery
//  ALARM   meter ("" = wszystkie), recovery
//  VALUE   meter, field, label, low/high (NaN = bez granicy), recovery
//  SUMMARY meter ("" = wszystkie), hours = godzina wysyłki (0..23)
//  UPDATE, BOOT  bez licznika, najwyżej jedna reguła każdego rodzaju
struct NtfyRule {
  uint8_t uid{0};  // stały numer reguły (stan, wysłane okresy); 0 = nowa
  RuleKind kind{RuleKind::SILENT};
  bool enabled{true};
  std::string meter, field, label;
  UsagePeriod period{UsagePeriod::DAY};
  double low{NAN}, high{NAN};
  uint16_t hours{0};
  uint8_t priority{3};  // 1..5 jak w ntfy
  bool recovery{false};
};

// Normalizuje (ID licznika, etykieta) i nadaje numery nowym regułom; "" albo komunikat po polsku.
std::string validate_ntfy_rules(std::vector<NtfyRule> &rules, const std::vector<std::string> &meter_ids);
std::vector<uint8_t> encode_ntfy_rules(const std::vector<NtfyRule> &rules);
bool decode_ntfy_rules(const uint8_t *data, size_t len, std::vector<NtfyRule> &out);
bool ntfy_rules_rename_meter(std::vector<NtfyRule> &rules, const std::string &old_id, const std::string &new_id);
bool ntfy_rules_remove_meter(std::vector<NtfyRule> &rules, const std::string &id);  // reguły tego licznika

}  // namespace esphome::wmbox
