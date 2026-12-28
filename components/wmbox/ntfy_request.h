// Zapytanie publikacji ntfy (POST JSON na adres główny serwera) i ocena odpowiedzi. Czysty C++ (testowany na hoście).
#pragma once

#include <cstdint>
#include <string>

#include "ntfy_alerts.h"
#include "ntfy_config.h"

namespace esphome::wmbox {

struct NtfyRequest {
  std::string url;   // serwer + "/"
  std::string auth;  // wartość nagłówka Authorization; "" = bez
  std::string body;  // JSON
  bool tls{false};
};

enum class NtfyError : uint8_t { NONE, CONNECT, NO_ANSWER, MEMORY };
struct NtfyResult {
  NtfyError error{NtfyError::NONE};
  int status{0};  // kod HTTP przy NONE
};
enum class NtfyOutcome : uint8_t { SENT, RETRY, LIMITED, REJECTED, NO_MEMORY };

std::string base64_encode(const std::string &s);
uint8_t quiet_priority(uint8_t priority, bool quiet);  // w ciszy nocnej zwykły i niższy bez dźwięku (2)
// click: adres panelu otwierany po dotknięciu powiadomienia ("" = bez)
NtfyRequest ntfy_request(const NtfyConfig &c, const NtfyMessage &m, bool quiet, const std::string &click);
NtfyOutcome ntfy_outcome(const NtfyResult &r);
std::string ntfy_error_text(const NtfyResult &r);  // "" przy sukcesie; po polsku jak inne przyczyny w panelu

}  // namespace esphome::wmbox
