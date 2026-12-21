// Panel i API JSON komponentu wmbox na serwerze www ESPHome (za logowaniem web_server_base).
#pragma once

#include <string>

#include "esphome/components/web_server_base/web_server_base.h"

#include "routes.h"

namespace esphome::wmbox {

class WmboxComponent;

class WebApi : public AsyncWebHandler {
 public:
  static constexpr size_t MAX_BODY = 8192;  // wybór pól HA: do 64 pól z ID encji

  explicit WebApi(WmboxComponent *parent) : parent_(parent) {}

  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  void handleBody(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) override;
  bool isRequestHandlerTrivial() const override { return false; }

 protected:
  static Route route_(AsyncWebServerRequest *request);
  void serve_panel_(AsyncWebServerRequest *request);
  void send_json_(AsyncWebServerRequest *request, int code, const std::string &json);
  void send_error_(AsyncWebServerRequest *request, int code, const std::string &message);
  // wynik run_in_loop: "" -> 200 ok_json, RUN_TIMEOUT -> 503, inny tekst -> 400 z tym komunikatem
  void send_result_(AsyncWebServerRequest *request, const std::string &result, const char *ok_json);

  WmboxComponent *parent_;
  // Treść POST (application/json) zbierana w handleBody; serwer ESP-IDF obsługuje zapytania jednym wątkiem.
  std::string body_;
  bool body_complete_{false};
};

// Manifest i ikony bez logowania: przeglądarka pobiera manifest bez danych logowania (crossorigin).
// Rejestrowane przez add_handler_without_auth; dane są stałe i jawne.
class PublicAssets : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;
  bool isRequestHandlerTrivial() const override { return true; }
};

}  // namespace esphome::wmbox
