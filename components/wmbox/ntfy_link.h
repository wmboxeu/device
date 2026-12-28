// Wysyłka powiadomienia ntfy przez esp_http_client (ESP-IDF), HTTPS z pakietem certyfikatów ESP-IDF. Tylko ESP.
// Jedno zapytanie naraz w jednorazowym zadaniu FreeRTOS (DNS, TCP i TLS trwają do kilkunastu sekund, więc nie
// w pętli). Pętla zleca start() i odbiera wynik przez poll(). Wszystkie metody: tylko główna pętla.
#pragma once

#include <atomic>

#include "ntfy_request.h"

namespace esphome::wmbox {

class NtfyLink {
 public:
  // false: brak pamięci na zlecenie (wyniku nie będzie); gdy nie powstanie zadanie, poll() zwraca błąd pamięci
  bool start(const NtfyRequest &r);
  bool poll(NtfyResult &out);         // true raz na start(), po zakończeniu zapytania
  bool busy() const { return this->job_ != nullptr; }

 private:
  struct Job {
    NtfyRequest req;
    NtfyResult result;
    std::atomic<bool> done{false};
  };
  static void task_(void *arg);

  Job *job_{nullptr};
};

}  // namespace esphome::wmbox
