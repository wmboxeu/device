#include "mqtt_link.h"

#include <cerrno>
#include <cstring>
#include <new>

#include <esp_crt_bundle.h>
#include <esp_tls_errors.h>
#include <freertos/task.h>
#include <mqtt_client.h>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include "mqtt_resync.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.mqtt";

namespace {
constexpr uint32_t DRAIN_MS = 10000;
}  // namespace

// Żyje od startu do zniszczenia klienta; zadanie esp-mqtt czyta z niego tylko pola stałe i atomowe.
struct MqttLink::ClientCtx {
  MqttSettings s;
  QueueHandle_t queue{nullptr};
  uint32_t gen{0};
  esp_mqtt_client_handle_t client{nullptr};
  std::atomic<bool> *done{nullptr};
  // Na wypadek pełnej kolejki zdarzeń (resync_). Zadanie esp-mqtt najpierw zwiększa licznik, potem zapisuje
  // stan; pętla czyta odwrotnie (stan, potem liczniki), więc nie zobaczy stanu bez jego licznika.
  std::atomic<uint32_t> connects{0};      // MQTT_EVENT_CONNECTED
  std::atomic<uint32_t> ha_onlines{0};    // "online" na temacie statusu HA
  std::atomic<uint32_t> link{LINK_NONE};  // ostatnie zdarzenie połączenia: kind << 8 | error
  std::atomic<uint32_t> lost{0};          // zdarzenie nie zmieściło się w kolejce
};

void MqttLink::setup() {
  if (this->queue_ == nullptr)
    this->queue_ = xQueueCreate(16, sizeof(Event));
}

void MqttLink::start(const MqttSettings &s) {
  if (this->stopping_ || this->ctx_ != nullptr) {
    this->next_ = s;
    this->has_next_ = true;
    if (this->ctx_ != nullptr)
      this->begin_destroy_();
    return;
  }
  this->create_client_(s);
}

void MqttLink::stop(bool drain) {
  this->has_next_ = false;
  this->next_ = MqttSettings{};
  if (this->ctx_ == nullptr) {
    if (!this->stopping_)
      this->out_.clear();
    return;
  }
  if (drain)
    this->drain_();
  this->begin_destroy_();
}

void MqttLink::create_client_(const MqttSettings &s) {
  if (this->queue_ == nullptr) {
    ESP_LOGW(TAG, "%s: brak kolejki zdarzeń", s.log_name.c_str());
    this->signals_.push_back(LinkSignal{LinkSignalKind::FAILED, LinkError::NO_ANSWER});
    return;
  }
  auto *ctx = new ClientCtx();
  ctx->s = s;
  ctx->queue = this->queue_;
  ctx->gen = this->gen_;
  ctx->done = &this->destroyed_;
  this->name_ = s.log_name;
  this->seen_connects_ = 0;
  this->seen_ha_onlines_ = 0;

  esp_mqtt_client_config_t cfg = {};
  cfg.broker.address.hostname = ctx->s.host.c_str();
  cfg.broker.address.port = ctx->s.port;
  cfg.broker.address.transport = ctx->s.tls ? MQTT_TRANSPORT_OVER_SSL : MQTT_TRANSPORT_OVER_TCP;
  if (ctx->s.tls)
    cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.credentials.client_id = ctx->s.client_id.c_str();
  if (!ctx->s.user.empty())
    cfg.credentials.username = ctx->s.user.c_str();
  if (!ctx->s.password.empty())
    cfg.credentials.authentication.password = ctx->s.password.c_str();
  cfg.session.keepalive = ctx->s.keepalive_s;
  if (!ctx->s.lwt_topic.empty()) {
    cfg.session.last_will.topic = ctx->s.lwt_topic.c_str();
    cfg.session.last_will.msg = "offline";
    cfg.session.last_will.msg_len = 7;
    cfg.session.last_will.qos = 1;
    cfg.session.last_will.retain = 1;
  }
  cfg.network.reconnect_timeout_ms = ctx->s.reconnect_ms;
  cfg.network.disable_auto_reconnect = !ctx->s.auto_reconnect;
  cfg.buffer.size = ctx->s.buffer_size;
  cfg.buffer.out_size = ctx->s.out_buffer_size;
  cfg.outbox.limit = ctx->s.outbox_limit;

  ctx->client = esp_mqtt_client_init(&cfg);
  if (ctx->client == nullptr) {
    ESP_LOGW(TAG, "%s: nie udało się utworzyć klienta", s.log_name.c_str());
    delete ctx;
    link_on_event(this->status_, LinkEventKind::FAILED, LinkError::NO_ANSWER, millis());
    this->signals_.push_back(LinkSignal{LinkSignalKind::FAILED, LinkError::NO_ANSWER});  // właściciel ponowi
    return;
  }
  esp_mqtt_client_register_event(ctx->client, MQTT_EVENT_ANY, &MqttLink::on_event_, ctx);
  if (esp_mqtt_client_start(ctx->client) != ESP_OK) {
    ESP_LOGW(TAG, "%s: nie udało się uruchomić klienta", s.log_name.c_str());
    esp_mqtt_client_destroy(ctx->client);  // nieuruchomiony: bez czekania
    delete ctx;
    link_on_event(this->status_, LinkEventKind::FAILED, LinkError::NO_ANSWER, millis());
    this->signals_.push_back(LinkSignal{LinkSignalKind::FAILED, LinkError::NO_ANSWER});  // właściciel ponowi
    return;
  }
  this->ctx_ = ctx;
  link_on_event(this->status_, LinkEventKind::STARTED, LinkError::NONE, millis());
  ESP_LOGI(TAG, "%s: łączenie z %s:%u%s", ctx->s.log_name.c_str(), ctx->s.host.c_str(), (unsigned) ctx->s.port,
           ctx->s.tls ? " (TLS)" : "");
}

// Zadanie esp-mqtt.
void MqttLink::on_event_(void *arg, const char *base, int32_t id, void *data) {
  auto *ctx = static_cast<ClientCtx *>(arg);
  auto *ev = static_cast<esp_mqtt_event_handle_t>(data);
  Event e{ctx->gen, 0, 0, 0, static_cast<uint8_t>(LinkError::NONE), nullptr};
  switch (static_cast<esp_mqtt_event_id_t>(id)) {
    case MQTT_EVENT_CONNECTED:
      for (const auto &t : ctx->s.subscribe)
        esp_mqtt_client_subscribe_single(ctx->client, t.c_str(), 0);
      e.kind = MQTT_EV_CONNECTED;
      break;
    case MQTT_EVENT_DISCONNECTED:
      e.kind = MQTT_EV_DISCONNECTED;
      break;
    case MQTT_EVENT_DATA: {
      // tylko całe wiadomości w jednym zdarzeniu, z tematem ≤ 64 B i treścią ≤ 256 B
      if (ev == nullptr || ev->current_data_offset != 0 || ev->data_len != ev->total_data_len || ev->topic_len <= 0 ||
          ev->topic_len > (int) MQTT_RX_TOPIC_MAX || ev->data_len < 0 || ev->data_len > (int) MQTT_RX_PAYLOAD_MAX)
        return;
      const std::string &t = ctx->s.online_topic;
      if (!t.empty() && ev->topic_len == (int) t.size() && std::memcmp(ev->topic, t.data(), t.size()) == 0) {
        if (ev->data_len != 6 || std::memcmp(ev->data, "online", 6) != 0)
          return;
        e.kind = MQTT_EV_HA_ONLINE;
        break;
      }
      auto *m = new (std::nothrow) InMsg{std::string(ev->topic, ev->topic_len),
                                         ev->data_len > 0 ? std::string(ev->data, ev->data_len) : std::string()};
      if (m == nullptr)
        return;
      e.kind = MQTT_EV_MESSAGE;
      e.msg = m;
      if (xQueueSend(ctx->queue, &e, 0) != pdTRUE)
        delete m;  // wiadomość przepada; stanu połączenia nie zmienia
      return;
    }
    case MQTT_EVENT_ERROR: {
      const esp_mqtt_error_codes_t *eh = ev != nullptr ? ev->error_handle : nullptr;
      if (eh == nullptr)
        return;
      LinkError err;
      if (eh->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
        if (eh->esp_tls_last_esp_err == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME)
          err = LinkError::UNKNOWN_HOST;
        else if (eh->esp_transport_sock_errno == ECONNREFUSED)
          err = LinkError::REFUSED;
        else if (eh->esp_tls_stack_err != 0 || eh->esp_tls_cert_verify_flags != 0)
          err = LinkError::TLS;  // uzgadnianie TLS albo certyfikat
        else
          err = LinkError::NO_ANSWER;
      } else if (eh->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
        err = (eh->connect_return_code == MQTT_CONNECTION_REFUSE_BAD_USERNAME ||
               eh->connect_return_code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED)
                  ? LinkError::AUTH
                  : LinkError::REJECTED;
      } else {
        return;  // np. odmowa subskrypcji: połączenie trwa
      }
      e.kind = MQTT_EV_FAILED;
      e.error = static_cast<uint8_t>(err);
      break;
    }
    default:
      return;
  }
  if (e.kind == MQTT_EV_CONNECTED)
    ctx->connects.fetch_add(1);
  else if (e.kind == MQTT_EV_HA_ONLINE)
    ctx->ha_onlines.fetch_add(1);
  ctx->link.store(link_word_after(ctx->link.load(), e.kind, e.error));  // po liczniku (ClientCtx)
  e.connects = ctx->connects.load();
  e.ha_onlines = ctx->ha_onlines.load();
  if (xQueueSend(ctx->queue, &e, 0) != pdTRUE)
    ctx->lost.store(1);
}

void MqttLink::loop(std::vector<LinkSignal> &out) {
  if (this->stopping_ && this->destroyed_.load())
    this->finish_destroy_();
  this->read_events_();
  if (this->up_)
    this->flush_pending_();
  out.insert(out.end(), this->signals_.begin(), this->signals_.end());
  this->signals_.clear();
}

void MqttLink::read_events_() {
  if (this->queue_ == nullptr)
    return;
  Event e;
  while (xQueueReceive(this->queue_, &e, 0) == pdTRUE) {
    this->handle_event_(e);
    delete e.msg;  // także wiadomość starego klienta
  }
  if (this->ctx_ != nullptr && this->ctx_->lost.exchange(0) != 0)
    this->resync_();
}

// Część zdarzeń bieżącego klienta przepadła (pełna kolejka): stan połączenia z jego liczników.
void MqttLink::resync_() {
  const uint32_t link = this->ctx_->link.load();  // przed licznikami (ClientCtx)
  Event e{this->gen_, this->ctx_->connects.load(), this->ctx_->ha_onlines.load(), 0,
          static_cast<uint8_t>(LinkError::NONE), nullptr};
  ESP_LOGW(TAG, "%s: przepełniona kolejka zdarzeń, odtwarzanie stanu połączenia", this->name_.c_str());
  const ResyncPlan p =
      plan_resync(this->up_, link, e.connects, this->seen_connects_, e.ha_onlines, this->seen_ha_onlines_);
  if (p.disconnect) {
    e.kind = MQTT_EV_DISCONNECTED;
    this->handle_event_(e);
  }
  if (p.apply) {
    e.kind = p.kind;
    e.error = p.error;
    this->handle_event_(e);
  }
  e.kind = MQTT_EV_HA_ONLINE;
  if (p.ha_online)
    this->handle_event_(e);
  this->seen_connects_ = e.connects;
  this->seen_ha_onlines_ = e.ha_onlines;
}

void MqttLink::handle_event_(const Event &e) {
  if (this->ctx_ == nullptr || e.gen != this->gen_)
    return;  // zdarzenie klienta, który już jest niszczony
  this->seen_connects_ = e.connects;
  this->seen_ha_onlines_ = e.ha_onlines;
  const uint32_t now = millis();
  switch (e.kind) {
    case MQTT_EV_CONNECTED:
      link_on_event(this->status_, LinkEventKind::CONNECTED, LinkError::NONE, now);
      if (!this->up_) {
        ESP_LOGI(TAG, "%s: połączono z %s:%u", this->name_.c_str(), this->ctx_->s.host.c_str(),
                 (unsigned) this->ctx_->s.port);
        this->up_ = true;
        this->flush_pending_();  // najpierw to, co czekało, potem wiadomości z on_connected
        this->signals_.push_back(LinkSignal{LinkSignalKind::CONNECTED});
      }
      break;
    case MQTT_EV_DISCONNECTED:
      link_on_event(this->status_, LinkEventKind::DISCONNECTED, LinkError::NONE, now);
      if (this->up_) {
        ESP_LOGW(TAG, "%s: rozłączono", this->name_.c_str());
        this->set_down_();
      }
      break;
    case MQTT_EV_FAILED: {
      const LinkError err = static_cast<LinkError>(e.error);
      const bool changed = this->status_.state != LinkState::FAILED || this->status_.error != err;
      link_on_event(this->status_, LinkEventKind::FAILED, err, now);
      if (changed)
        ESP_LOGW(TAG, "%s: błąd połączenia z %s:%u: %s", this->name_.c_str(), this->ctx_->s.host.c_str(),
                 (unsigned) this->ctx_->s.port, link_error_text(err));
      this->signals_.push_back(LinkSignal{LinkSignalKind::FAILED, err});
      if (this->up_)
        this->set_down_();
      break;
    }
    case MQTT_EV_HA_ONLINE:
      if (this->up_)
        this->signals_.push_back(LinkSignal{LinkSignalKind::MESSAGE, LinkError::NONE, this->ctx_->s.online_topic, "online"});
      break;
    case MQTT_EV_MESSAGE:
      if (this->up_ && e.msg != nullptr)
        this->signals_.push_back(LinkSignal{LinkSignalKind::MESSAGE, LinkError::NONE, e.msg->topic, e.msg->payload});
      break;
    default:
      break;
  }
}

void MqttLink::set_down_() {
  this->up_ = false;
  this->signals_.push_back(LinkSignal{LinkSignalKind::DISCONNECTED});
  this->status_.dropped += this->out_.drop_values();  // po połączeniu publisher wysyła bieżące wartości
}

void MqttLink::publish(const MqttMessage &m) {
  if (this->up_ && this->out_.empty() && this->enqueue_(m))
    return;
  switch (this->out_.keep(m, this->up_)) {
    case MqttOutQueue::Lost::THIS_VALUE:
      this->status_.dropped++;
      break;
    case MqttOutQueue::Lost::OLDEST_PENDING:
      ESP_LOGW(TAG, "%s: za dużo oczekujących wiadomości, pominięto najstarszą", this->name_.c_str());
      break;
    case MqttOutQueue::Lost::NOTHING:
      break;
  }
}

bool MqttLink::enqueue_(const MqttMessage &m) {
  if (!this->up_ || this->ctx_ == nullptr || this->status_.state != LinkState::CONNECTED)
    return false;
  const int id = esp_mqtt_client_enqueue(this->ctx_->client, m.topic.c_str(),
                                         m.payload.empty() ? nullptr : m.payload.data(), (int) m.payload.size(),
                                         m.must_deliver ? 1 : 0, m.retain ? 1 : 0, true);
  return id >= 0;
}

void MqttLink::flush_pending_() {
  // pełny outbox albo brak połączenia: reszta w następnej pętli
  this->out_.flush([this](const MqttMessage &m) { return this->enqueue_(m); });
}

void MqttLink::drain_() {
  const uint32_t start = millis();
  while (millis() - start < DRAIN_MS) {
    this->read_events_();
    if (!this->up_)
      return;
    this->flush_pending_();
    if (this->out_.empty() && esp_mqtt_client_get_outbox_size(this->ctx_->client) == 0)
      return;
    App.feed_wdt();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  ESP_LOGW(TAG, "%s: nie wszystko wysłano przed rozłączeniem", this->name_.c_str());
}

void MqttLink::begin_destroy_() {
  ClientCtx *ctx = this->ctx_;
  this->ctx_ = nullptr;
  this->gen_++;  // od teraz zdarzenia tego klienta są pomijane (esp-mqtt zgłasza rozłączenie przy zatrzymaniu)
  this->stopping_ = true;
  this->destroyed_.store(false);
  if (this->up_)
    this->set_down_();
  ESP_LOGI(TAG, "%s: rozłączanie", this->name_.c_str());
  if (xTaskCreate(&MqttLink::destroy_task_, "wmbox_mqtt_stop", 3072, ctx, 1, nullptr) != pdPASS) {
    ESP_LOGW(TAG, "%s: brak pamięci na zadanie zatrzymania, zatrzymanie w pętli", this->name_.c_str());
    esp_mqtt_client_destroy(ctx->client);
    delete ctx;
    this->destroyed_.store(true);
  }
}

// Osobne zadanie: esp_mqtt_client_stop czeka bez limitu, aż zadanie esp-mqtt skończy łączenie.
void MqttLink::destroy_task_(void *arg) {
  auto *ctx = static_cast<ClientCtx *>(arg);
  esp_mqtt_client_destroy(ctx->client);
  std::atomic<bool> *done = ctx->done;
  delete ctx;
  done->store(true);
  vTaskDelete(nullptr);
}

void MqttLink::finish_destroy_() {
  this->stopping_ = false;
  this->destroyed_.store(false);
  this->out_.clear();  // kolejka żyje do zniszczenia klienta
  link_on_event(this->status_, LinkEventKind::STOPPED, LinkError::NONE, millis());
  ESP_LOGI(TAG, "%s: rozłączono (wyłączone)", this->name_.c_str());
  if (this->has_next_) {
    this->has_next_ = false;
    MqttSettings s = std::move(this->next_);
    this->next_ = MqttSettings{};
    this->create_client_(s);
  }
}

}  // namespace esphome::wmbox
