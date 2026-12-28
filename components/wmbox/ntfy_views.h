// JSON powiadomień ntfy dla API panelu: ustawienia (bez hasła i tokenu), stan wysyłki i reguły.
// Czysty C++ (testowany na hoście).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ntfy_config.h"
#include "ntfy_notifier.h"
#include "ntfy_texts.h"

namespace esphome::wmbox {

// status: "off" (wyłączone), "error" (ostatnia próba nieudana), "connecting" (czeka w kolejce), "connected" (gotowe)
std::string ntfy_json(const NtfyConfig &c, const std::vector<NtfyRule> &rules, const NtfyTexts &t,
                      const NtfyStatus &s, size_t queued, uint32_t now_ms);

}  // namespace esphome::wmbox
