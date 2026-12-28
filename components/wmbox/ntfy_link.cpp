#include "ntfy_link.h"

#include <new>

#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.ntfy";

namespace {
constexpr uint32_t TIMEOUT_MS = 15000;
constexpr uint32_t STACK = 8192;  // uzgadnianie TLS (mbedTLS) potrzebuje kilku kB stosu
}  // namespace

bool NtfyLink::start(const NtfyRequest &r) {
  if (this->job_ != nullptr)
    return false;
  Job *job = new (std::nothrow) Job();
  if (job == nullptr)
    return false;
  job->req = r;
  this->job_ = job;
  if (xTaskCreate(&NtfyLink::task_, "wmbox_ntfy", STACK, job, 1, nullptr) != pdPASS) {
    job->result.error = NtfyError::MEMORY;
    job->done.store(true, std::memory_order_release);
  }
  return true;
}

bool NtfyLink::poll(NtfyResult &out) {
  if (this->job_ == nullptr || !this->job_->done.load(std::memory_order_acquire))
    return false;
  out = this->job_->result;
  delete this->job_;
  this->job_ = nullptr;
  return true;
}

void NtfyLink::task_(void *arg) {
  auto *job = static_cast<Job *>(arg);
  esp_http_client_config_t cfg = {};
  cfg.url = job->req.url.c_str();
  cfg.method = HTTP_METHOD_POST;
  cfg.timeout_ms = TIMEOUT_MS;
  cfg.disable_auto_redirect = true;
  cfg.keep_alive_enable = false;
  cfg.buffer_size = 1024;
  cfg.buffer_size_tx = 1024;
  cfg.user_agent = "wmbox";
  if (job->req.tls)
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (client == nullptr) {
    job->result.error = NtfyError::MEMORY;
  } else {
    esp_http_client_set_header(client, "Content-Type", "application/json");
    if (!job->req.auth.empty())
      esp_http_client_set_header(client, "Authorization", job->req.auth.c_str());
    esp_http_client_set_post_field(client, job->req.body.data(), static_cast<int>(job->req.body.size()));
    const esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
      job->result.status = esp_http_client_get_status_code(client);
    } else {
      job->result.error = err == ESP_ERR_HTTP_CONNECT ? NtfyError::CONNECT
                          : err == ESP_ERR_NO_MEM     ? NtfyError::MEMORY
                                                      : NtfyError::NO_ANSWER;
      ESP_LOGW(TAG, "ntfy: %s", esp_err_to_name(err));
    }
    esp_http_client_cleanup(client);
  }
  job->done.store(true, std::memory_order_release);
  vTaskDelete(nullptr);
}

}  // namespace esphome::wmbox
