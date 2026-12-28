#include "ntfy_notifier.h"

#include <algorithm>

#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.ntfy";
static const char *const SAVE_FAIL = "Nie udało się zapisać ustawień.";

namespace {

// przerwa przed kolejną próbą po n-tym błędzie (n od 1)
uint32_t retry_delay(uint8_t attempts) {
  static const uint32_t DELAYS[] = {30000UL, 120000UL, 600000UL, 1800000UL};
  const size_t n = sizeof(DELAYS) / sizeof(DELAYS[0]);
  return DELAYS[attempts == 0 ? 0 : std::min<size_t>(attempts, n) - 1];
}

}  // namespace

void NtfyNotifier::restore() {
  std::vector<uint8_t> blob;
  if (this->store_.load("nt_cfg", blob) && !decode_ntfy_config(blob.data(), blob.size(), this->cfg_)) {
    ESP_LOGW(TAG, "Ustawienia ntfy nieczytelne - domyślne");
    this->cfg_ = NtfyConfig{};
  }
  blob.clear();
  NtfyTexts texts;
  if (this->store_.load("nt_texts", blob) && !decode_ntfy_texts(blob.data(), blob.size(), texts)) {
    ESP_LOGW(TAG, "Teksty powiadomień nieczytelne - polskie");
    texts = NtfyTexts{};
  }
  this->alerts_.set_texts(texts);
  blob.clear();
  std::vector<NtfyRule> rules;
  if (this->store_.load("nt_rules", blob) && !decode_ntfy_rules(blob.data(), blob.size(), rules)) {
    ESP_LOGW(TAG, "Reguły powiadomień nieczytelne (%u B) - bez reguł", static_cast<unsigned>(blob.size()));
    rules.clear();
  }
  this->alerts_.set_rules(rules);  // przed pamięcią: set_rules czyści okresy reguł, których nie zna
  blob.clear();
  NtfyMemory mem;
  if (this->store_.load("nt_state", blob) && !decode_ntfy_memory(blob.data(), blob.size(), mem))
    mem = NtfyMemory{};
  this->alerts_.set_memory(mem);
}

std::string NtfyNotifier::save_config(const NtfyConfigInput &in, const NtfyTexts *texts) {
  NtfyConfig neu;
  std::string err = apply_ntfy_config_input(this->cfg_, in, neu);
  if (!err.empty())
    return err;
  if (texts != nullptr && !this->store_.save("nt_texts", encode_ntfy_texts(*texts)))
    return SAVE_FAIL;
  if (!this->store_.save("nt_cfg", encode_ntfy_config(neu)))
    return SAVE_FAIL;
  if (texts != nullptr)
    this->alerts_.set_texts(*texts);
  const bool was = this->cfg_.enabled;
  this->cfg_ = neu;
  if (!neu.enabled) {
    this->queue_.clear();
    this->status_.error.clear();
  } else if (!was) {
    this->alerts_.reset_states();  // trwające stany (np. cisza licznika) zostaną ogłoszone
  }
  if (neu.enabled) {
    ESP_LOGI(TAG, "ntfy: włączone, %s, temat %s", neu.server.c_str(), neu.topic.c_str());
  } else {
    ESP_LOGI(TAG, "ntfy: wyłączone");
  }
  return "";
}

bool NtfyNotifier::save_rules_blob_(const std::vector<NtfyRule> &rules) {
  if (this->discarded_)
    return false;
  if (!this->store_.save("nt_rules", encode_ntfy_rules(rules))) {
    ESP_LOGE(TAG, "Nie zapisano reguł powiadomień");
    return false;
  }
  return true;
}

std::string NtfyNotifier::save_rules(std::vector<NtfyRule> rules, const std::vector<std::string> &meter_ids) {
  std::string err = validate_ntfy_rules(rules, meter_ids);
  if (!err.empty())
    return err;
  if (!this->save_rules_blob_(rules))
    return SAVE_FAIL;
  this->alerts_.set_rules(rules);
  this->persist_memory_();
  ESP_LOGI(TAG, "Reguły powiadomień: %u", static_cast<unsigned>(rules.size()));
  return "";
}

std::string NtfyNotifier::send_test(uint32_t now_ms) {
  if (!this->cfg_.enabled)
    return "Włącz powiadomienia i zapisz ustawienia.";
  std::vector<NtfyMessage> msgs = {this->alerts_.test_message()};
  this->push_(msgs, now_ms);
  return "";
}

void NtfyNotifier::set_meters(const std::vector<NtfyMeterInfo> &meters, uint32_t now_ms) {
  this->alerts_.set_meters(meters, now_ms);
}

void NtfyNotifier::rename_meter(const std::string &old_id, const std::string &new_id) {
  if (this->discarded_)
    return;
  std::vector<NtfyRule> rules = this->alerts_.rules();
  this->alerts_.rename_meter(old_id, new_id);
  if (ntfy_rules_rename_meter(rules, old_id, new_id) && this->save_rules_blob_(rules))
    this->alerts_.set_rules(rules);
  this->persist_memory_();
}

void NtfyNotifier::remove_meter(const std::string &id) {
  if (this->discarded_)
    return;
  std::vector<NtfyRule> rules = this->alerts_.rules();
  if (ntfy_rules_remove_meter(rules, id) && this->save_rules_blob_(rules))
    this->alerts_.set_rules(rules);
  this->persist_memory_();
}

void NtfyNotifier::discard() {
  this->discarded_ = true;
  this->queue_.clear();
}

void NtfyNotifier::persist_memory_() {
  if (!this->alerts_.take_memory_dirty() || this->discarded_)
    return;
  if (!this->store_.save("nt_state", encode_ntfy_memory(this->alerts_.memory())))
    ESP_LOGW(TAG, "Nie zapisano stanu powiadomień");
}

void NtfyNotifier::push_(std::vector<NtfyMessage> &msgs, uint32_t now_ms) {
  this->persist_memory_();
  if (!this->cfg_.enabled || this->discarded_)
    return;
  for (auto &m : msgs) {
    if (this->queue_.size() >= NTFY_QUEUE_MAX) {
      // najstarsza czekająca (nie ta w drodze) ustępuje nowszej
      const size_t at = this->in_flight_ ? 1 : 0;
      if (at >= this->queue_.size())
        break;
      this->queue_.erase(this->queue_.begin() + static_cast<std::ptrdiff_t>(at));
      this->status_.dropped++;
    }
    Pending p;
    p.msg = std::move(m);
    p.created_ms = now_ms;
    p.next_ms = now_ms;
    this->queue_.push_back(std::move(p));
  }
}

void NtfyNotifier::on_telegram(const NtfyTelegram &t, const NtfyClock &c, uint32_t now_ms) {
  std::vector<NtfyMessage> out;
  this->alerts_.on_telegram(t, c, now_ms, out);
  this->push_(out, now_ms);
}

void NtfyNotifier::tick(uint32_t now_ms, const NtfyClock &c) {
  (void) c;
  std::vector<NtfyMessage> out;
  this->alerts_.tick(now_ms, out);
  this->push_(out, now_ms);
}

void NtfyNotifier::summary(const NtfyClock &c, const std::vector<NtfySummaryRow> &rows, uint32_t now_ms) {
  std::vector<NtfyMessage> out;
  this->alerts_.summary(c, rows, out);
  this->push_(out, now_ms);
}

void NtfyNotifier::on_update(const std::string &latest, const std::string &current, uint32_t now_ms) {
  if (!this->cfg_.enabled)
    return;  // wersja ogłaszana dopiero przy włączonych powiadomieniach
  std::vector<NtfyMessage> out;
  this->alerts_.on_update(latest, current, out);
  this->push_(out, now_ms);
}

void NtfyNotifier::on_boot(BootReason reason, uint32_t now_ms) {
  std::vector<NtfyMessage> out;
  this->alerts_.on_boot(reason, out);
  this->push_(out, now_ms);
}

bool NtfyNotifier::next(uint32_t now_ms, bool quiet, NtfyRequest &out) {
  if (this->in_flight_ || !this->cfg_.enabled || this->discarded_)
    return false;
  while (!this->queue_.empty() && now_ms - this->queue_.front().created_ms > NTFY_MAX_AGE_MS) {
    this->queue_.pop_front();  // nieaktualne (np. długo bez sieci)
    this->status_.dropped++;
  }
  if (this->queue_.empty())
    return false;
  const Pending &p = this->queue_.front();
  if (static_cast<int32_t>(now_ms - p.next_ms) < 0)
    return false;
  while (!this->sends_.empty() && now_ms - this->sends_.front() >= NTFY_HOUR_MS)
    this->sends_.pop_front();
  if (this->sends_.size() >= NTFY_RATE_MAX)
    return false;
  out = ntfy_request(this->cfg_, p.msg, quiet, this->click_);
  this->in_flight_ = true;
  return true;
}

void NtfyNotifier::on_result(const NtfyResult &r, uint32_t now_ms) {
  if (!this->in_flight_)
    return;
  this->in_flight_ = false;
  if (this->queue_.empty())
    return;  // kolejka wyczyszczona w trakcie (wyłączenie)
  Pending &p = this->queue_.front();
  const NtfyOutcome o = ntfy_outcome(r);
  if (o == NtfyOutcome::SENT) {
    this->queue_.pop_front();
    this->sends_.push_back(now_ms);
    this->status_.sent++;
    this->status_.sent_any = true;
    this->status_.last_sent_ms = now_ms;
    this->status_.error.clear();
    return;
  }
  this->status_.error = ntfy_error_text(r);
  this->status_.error_ms = now_ms;
  switch (o) {
    case NtfyOutcome::REJECTED:
      ESP_LOGW(TAG, "ntfy odrzucił wiadomość (HTTP %d)", r.status);
      this->queue_.pop_front();
      this->status_.dropped++;
      break;
    case NtfyOutcome::LIMITED:
      p.next_ms = now_ms + NTFY_LIMITED_MS;
      break;
    case NtfyOutcome::NO_MEMORY:
      p.next_ms = now_ms + NTFY_MEMORY_RETRY_MS;
      break;
    case NtfyOutcome::RETRY:
    case NtfyOutcome::SENT:
      p.attempts = static_cast<uint8_t>(std::min<int>(p.attempts + 1, 255));
      p.next_ms = now_ms + retry_delay(p.attempts);
      break;
  }
}

}  // namespace esphome::wmbox
