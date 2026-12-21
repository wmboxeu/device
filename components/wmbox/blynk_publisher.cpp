#include "blynk_publisher.h"

#include <algorithm>
#include <cmath>

#include "config.h"
#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.blynk";
static const char *const SEL_KEY = "bl_sel";

namespace {

bool is_history_field(const std::string &name) { return name.rfind("history_", 0) == 0; }

const BlynkField *find_field(const std::vector<BlynkField> &v, const std::string &name) {
  for (const auto &f : v)
    if (f.field == name)
      return &f;
  return nullptr;
}

bool reached(uint32_t now, uint32_t deadline) { return static_cast<int32_t>(now - deadline) >= 0; }

}  // namespace

const char *blynk_error_text(const BlynkStatus &s) {
  switch (s.problem) {
    case BlynkProblem::MEMORY:
      return "za mało pamięci";
    case BlynkProblem::BAD_REDIRECT:
      return "nieobsługiwane przekierowanie";
    case BlynkProblem::NONE:
      break;
  }
  switch (s.link.error) {
    case LinkError::AUTH:
      return "nieprawidłowy token";
    case LinkError::REJECTED:
      return "Blynk odrzucił połączenie";
    case LinkError::UNKNOWN_HOST:
      return "nieznany adres serwera";
    case LinkError::REFUSED:
      return "odmowa połączenia";
    case LinkError::NO_ANSWER:
      return "brak odpowiedzi serwera";
    case LinkError::TLS:
      return "błąd połączenia szyfrowanego";
    case LinkError::NONE:
      break;
  }
  return "";
}

// --- pomocnicze ---

const BlynkMeterSel *BlynkPublisher::saved_(const std::string &id) const {
  for (const auto &s : this->selection_)
    if (s.meter_id == id)
      return &s;
  return nullptr;
}

std::string BlynkPublisher::main_of_(const std::string &id) const {
  const CatalogEntry *e = this->catalogs_.find(id);
  if (e != nullptr && !e->info.main_field.empty())
    return e->info.main_field;
  const BlynkMeterSel *s = this->saved_(id);
  return s != nullptr ? s->main_field : "";
}

std::string BlynkPublisher::media_of_(const std::string &id) const {
  const CatalogEntry *e = this->catalogs_.find(id);
  if (e != nullptr && !e->info.media.empty())
    return e->info.media;
  const BlynkMeterSel *s = this->saved_(id);
  return s != nullptr ? s->media : "";
}

std::vector<HistoryField> BlynkPublisher::history_of_(const std::string &id) const {
  const std::string main = this->main_of_(id);
  if (main.empty())
    return {};
  const auto tr = tracked_fields(main);
  const CatalogEntry *e = this->catalogs_.find(id);
  const bool t1 = e != nullptr && catalog_find(e->catalog, tr[1]) != nullptr;
  const bool t2 = e != nullptr && catalog_find(e->catalog, tr[2]) != nullptr;
  return history_fields(t1, t2);
}

std::string BlynkPublisher::label_of_(const std::string &id, const std::string &field) const {
  if (!is_history_field(field))
    return field_label(field);
  for (const auto &h : this->history_of_(id))
    if (h.name == field)
      return history_label(this->main_of_(id), h.slot, h.period);
  return field;
}

std::string BlynkPublisher::meter_name_(const std::string &id) const {
  const CatalogEntry *e = this->catalogs_.find(id);
  return e != nullptr && !e->info.name.empty() ? e->info.name : id;
}

void BlynkPublisher::seed_(const std::string &id) {
  const BlynkMeterSel *s = this->saved_(id);
  if (s == nullptr)
    return;
  for (const auto &f : s->fields)
    this->catalogs_.seed_field(id, f.field, f.kind);  // history_* pomija
  this->catalogs_.seed_info(id, s->media, s->main_field);
}

std::vector<BlynkValue> BlynkPublisher::values_() const {
  std::vector<BlynkValue> out;
  for (const auto &id : this->order_) {
    const BlynkMeterSel *s = this->saved_(id);
    if (s == nullptr || s->fields.empty())
      continue;
    if (const CatalogEntry *e = this->catalogs_.find(id)) {
      for (const auto &cf : e->catalog.fields) {
        const BlynkField *f = find_field(s->fields, cf.name);
        if (f == nullptr)
          continue;
        out.push_back(BlynkValue{f->stream, cf.kind, cf.has_value ? cf.num : NAN, cf.has_value ? cf.text : ""});
      }
    }
    const auto it = this->history_.find(id);
    for (const auto &hf : this->history_of_(id)) {
      const BlynkField *f = find_field(s->fields, hf.name);
      if (f == nullptr)
        continue;
      const double v = it != this->history_.end() ? it->second[static_cast<size_t>(hf.period)][hf.slot] : NAN;
      out.push_back(BlynkValue{f->stream, FieldKind::NUMBER, v, ""});
    }
  }
  return out;
}

void BlynkPublisher::send_all_(uint32_t now_ms) {
  this->last_cycle_ms_ = now_ms;
  const auto parts = batch_parts(this->values_());
  for (const auto &p : parts) {
    this->sink_.publish(MqttMessage{"batch_ds", p, false, false});
    this->status_.sent++;
  }
  if (!parts.empty()) {
    this->status_.sent_any = true;
    this->status_.last_send_ms = now_ms;
  }
}

void BlynkPublisher::defer_(uint32_t now_ms, uint32_t delay_ms) {
  const uint32_t target = now_ms + delay_ms;
  // dłuższa przerwa ma pierwszeństwo (np. odmowa tokenu, a zaraz po niej rozłączenie)
  if (!(this->pending_stop_ && this->waiting_) || static_cast<int32_t>(target - this->next_try_ms_) > 0)
    this->next_try_ms_ = target;
  this->waiting_ = true;
  this->pending_stop_ = true;
}

void BlynkPublisher::session_end_(uint32_t now_ms) {
  if (!this->connected_)
    return;
  this->connected_ = false;
  auto &v = this->short_sessions_;
  v.erase(std::remove_if(v.begin(), v.end(), [now_ms](uint32_t t) { return now_ms - t > BL_CONFLICT_WINDOW_MS; }),
          v.end());
  if (now_ms - this->connected_at_ms_ > BL_SHORT_SESSION_MS)
    return;
  v.push_back(now_ms);
  if (v.size() >= 3)
    this->status_.token_conflict = true;
}

bool BlynkPublisher::save_blob_(const BlynkSelection &s) {
  if (this->store_.save(SEL_KEY, encode_blynk_selection(s)))
    return true;
  ESP_LOGE(TAG, "Nie zapisano wyboru pól Blynka");
  return false;
}

// --- konfiguracja i liczniki ---

void BlynkPublisher::set_identity(const std::string &version, const std::string &build) {
  this->version_ = version;
  this->build_ = build;
}

void BlynkPublisher::set_config(const BlynkConfig &c) {
  const BlynkTransition t = blynk_transition(this->cfg_, c);
  if (c.server != this->cfg_.server) {
    this->redirect_host_.clear();
    this->redirect_port_ = 0;
  }
  if (c.token != this->cfg_.token || c.server != this->cfg_.server) {
    this->status_.token_conflict = false;
    this->short_sessions_.clear();
    this->status_.diag.clear();
  }
  if (this->running_) {
    if (t.stop_old) {
      this->pending_stop_ = true;
      this->retry_now_ = t.start_new;
    }
  } else {
    this->retry_now_ = true;  // zapis ustawień: kolejna próba od razu
  }
  this->cfg_ = c;
}

void BlynkPublisher::restore() {
  this->selection_.clear();
  std::vector<uint8_t> blob;
  if (!this->store_.load(SEL_KEY, blob))
    return;
  if (!decode_blynk_selection(blob.data(), blob.size(), this->selection_)) {
    ESP_LOGW(TAG, "Wybór pól Blynka nieczytelny (%u B) - pusty", static_cast<unsigned>(blob.size()));
    this->selection_.clear();
  }
}

void BlynkPublisher::set_meters(const std::vector<HaMeterInfo> &meters) {
  this->order_.clear();
  for (const auto &info : meters) {
    this->order_.push_back(info.id);
    this->catalogs_.upsert(info);  // puste media/main_field nie kasują znanych
    this->seed_(info.id);
  }
  this->catalogs_.keep_only(this->order_);
}

// --- połączenie ---

BlynkAction BlynkPublisher::tick(uint32_t now_ms, bool wifi, size_t free_heap, size_t largest_block) {
  const bool wanted = !this->discarded_ && this->cfg_.enabled && !this->cfg_.token.empty();
  if (this->running_) {
    if (this->pending_stop_ || !wanted) {
      this->running_ = false;
      this->connected_ = false;
      this->pending_stop_ = false;
      if (!wanted) {
        link_on_event(this->status_.link, LinkEventKind::STOPPED, LinkError::NONE, now_ms);
        this->status_.problem = BlynkProblem::NONE;
      }
      return BlynkAction::STOP;
    }
    if (this->connected_) {
      if (now_ms - this->last_cycle_ms_ >= static_cast<uint32_t>(this->cfg_.interval_s) * 1000u)
        this->send_all_(now_ms);
      if (this->status_.token_conflict && now_ms - this->connected_at_ms_ >= BL_CONFLICT_WINDOW_MS) {
        this->status_.token_conflict = false;
        this->short_sessions_.clear();
      }
    }
    return BlynkAction::NONE;
  }
  if (!wanted) {
    if (this->status_.link.state != LinkState::OFF || this->status_.problem != BlynkProblem::NONE) {
      link_on_event(this->status_.link, LinkEventKind::STOPPED, LinkError::NONE, now_ms);
      this->status_.problem = BlynkProblem::NONE;
    }
    return BlynkAction::NONE;
  }
  if (!wifi)
    return BlynkAction::NONE;
  if (!this->retry_now_ && this->waiting_ && !reached(now_ms, this->next_try_ms_))
    return BlynkAction::NONE;
  if (free_heap < BL_HEAP_GUARD + BL_TLS_RESERVE || largest_block < BL_TLS_MIN_BLOCK) {
    if (this->status_.problem != BlynkProblem::MEMORY)
      ESP_LOGW(TAG, "Blynk: za mało pamięci na połączenie (wolne %u B, blok %u B)", static_cast<unsigned>(free_heap),
               static_cast<unsigned>(largest_block));
    this->status_.problem = BlynkProblem::MEMORY;
    link_on_event(this->status_.link, LinkEventKind::FAILED, LinkError::NONE, now_ms);
    this->retry_now_ = false;
    this->waiting_ = true;
    this->next_try_ms_ = now_ms + BL_MEMORY_RETRY_MS;
    return BlynkAction::NONE;
  }
  this->retry_now_ = false;
  this->waiting_ = false;
  this->status_.problem = BlynkProblem::NONE;
  link_on_event(this->status_.link, LinkEventKind::STARTED, LinkError::NONE, now_ms);
  this->running_ = true;
  return BlynkAction::START;
}

void BlynkPublisher::on_connected(uint32_t now_ms) {
  if (!this->running_ || this->discarded_)
    return;
  link_on_event(this->status_.link, LinkEventKind::CONNECTED, LinkError::NONE, now_ms);
  this->connected_ = true;
  this->connected_at_ms_ = now_ms;
  this->status_.problem = BlynkProblem::NONE;
  this->sink_.publish(MqttMessage{"info/mcu", info_mcu_json(this->version_, this->build_, BL_RX_BUFFER), false, false});
  this->send_all_(now_ms);
}

void BlynkPublisher::on_disconnected(uint32_t now_ms) {
  if (!this->running_)
    return;
  this->session_end_(now_ms);
  link_on_event(this->status_.link, LinkEventKind::DISCONNECTED, LinkError::NONE, now_ms);
  this->defer_(now_ms, BL_RETRY_MS);
}

void BlynkPublisher::on_failed(LinkError err, uint32_t now_ms) {
  if (!this->running_)
    return;
  this->session_end_(now_ms);
  link_on_event(this->status_.link, LinkEventKind::FAILED, err, now_ms);
  this->defer_(now_ms, err == LinkError::AUTH ? BL_AUTH_RETRY_MS : BL_RETRY_MS);
}

void BlynkPublisher::on_message(const std::string &topic, const std::string &payload, uint32_t now_ms) {
  if (!this->running_ || this->discarded_)
    return;
  if (topic == "downlink/redirect") {
    std::string h;
    uint16_t p = 0;
    if (!parse_blynk_redirect(payload, h, p)) {
      ESP_LOGW(TAG, "Blynk: nieobsługiwane przekierowanie (%s)", clip_utf8(payload, 64).c_str());
      this->status_.problem = BlynkProblem::BAD_REDIRECT;
      link_on_event(this->status_.link, LinkEventKind::FAILED, LinkError::NONE, now_ms);
      this->defer_(now_ms, BL_AUTH_RETRY_MS);
      return;
    }
    if (h == this->host() && p == this->port())
      return;  // już tam: bez pętli
    ESP_LOGI(TAG, "Blynk: przekierowanie na %s:%u", h.c_str(), static_cast<unsigned>(p));
    this->redirect_host_ = h;
    this->redirect_port_ = p;
    this->pending_stop_ = true;
    this->retry_now_ = true;
    return;
  }
  if (topic == "downlink/diag") {
    this->status_.diag = clip_utf8(payload, BL_DIAG_MAX);
    ESP_LOGW(TAG, "Blynk: %s", this->status_.diag.c_str());
    return;
  }
  if (topic == "downlink/reboot") {
    ESP_LOGW(TAG, "Blynk: polecenie restartu pominięte (restart tylko z panelu)");
    return;
  }
  // downlink/ping: potwierdza esp-mqtt (PUBACK dla QoS 1); downlink/ds/… i OTA: sterowanie z aplikacji nie jest celem
}

void BlynkPublisher::on_history(const std::string &id, const HaHistoryValues &h) { this->history_[id] = h; }

// --- zmiany z panelu ---

std::string BlynkPublisher::save_selection(const std::string &id, const std::vector<StreamChoice> &choices,
                                           uint32_t now_ms) {
  if (this->discarded_)
    return "";
  if (std::find(this->order_.begin(), this->order_.end(), id) == this->order_.end())
    return NO_SUCH_METER;
  const CatalogEntry *e = this->catalogs_.find(id);
  const auto hist = this->history_of_(id);
  std::vector<BlynkField> nf;
  for (const auto &c : choices) {
    if (find_field(nf, c.field) != nullptr)
      continue;
    FieldKind kind = FieldKind::NUMBER;
    if (const CatalogField *cf = e != nullptr ? catalog_find(e->catalog, c.field) : nullptr) {
      kind = cf->kind;
    } else {
      bool known = false;
      for (const auto &h : hist)
        known = known || h.name == c.field;
      if (!known)
        return "Nieznane pole: " + clip_utf8(c.field, 64) + ".";
    }
    const std::string stream = trim_stream(c.stream);
    const std::string err = stream_error(stream);
    if (!err.empty())
      return err;
    const std::string key = stream_key(stream);
    auto taken = [&](const std::string &meter, const std::string &field) {
      return "Nazwa „" + stream + "” jest już użyta: " + this->meter_name_(meter) + " · " +
             this->label_of_(meter, field) + ".";
    };
    for (const auto &f : nf)
      if (stream_key(f.stream) == key)
        return taken(id, f.field);
    for (const auto &m : this->selection_) {
      if (m.meter_id == id)
        continue;
      for (const auto &f : m.fields)
        if (stream_key(f.stream) == key)
          return taken(m.meter_id, f.field);
    }
    nf.push_back(BlynkField{c.field, kind, stream});
  }

  size_t total = nf.size();
  for (const auto &m : this->selection_)
    if (m.meter_id != id)
      total += m.fields.size();
  if (total > BL_MAX_FIELDS)
    return BL_TOO_MANY;

  BlynkSelection next;
  bool placed = false;
  for (const auto &m : this->selection_) {
    if (m.meter_id != id) {
      next.push_back(m);
    } else if (!nf.empty()) {
      next.push_back(BlynkMeterSel{id, this->media_of_(id), this->main_of_(id), nf});
      placed = true;
    }
  }
  if (!placed && !nf.empty())
    next.push_back(BlynkMeterSel{id, this->media_of_(id), this->main_of_(id), nf});
  const auto blob = encode_blynk_selection(next);
  if (blob.size() > BL_SEL_MAX_BYTES)
    return BL_TOO_MANY;
  if (!this->store_.save(SEL_KEY, blob))
    return "Nie udało się zapisać ustawień.";
  this->selection_ = std::move(next);
  if (this->running_ && this->connected_)
    this->send_all_(now_ms);  // od razu, żeby użytkownik widział wynik
  return "";
}

void BlynkPublisher::remove_meter(const std::string &id) {
  if (this->discarded_)
    return;
  const size_t before = this->selection_.size();
  this->selection_.erase(std::remove_if(this->selection_.begin(), this->selection_.end(),
                                        [&id](const BlynkMeterSel &m) { return m.meter_id == id; }),
                         this->selection_.end());
  if (this->selection_.size() != before)
    this->save_blob_(this->selection_);
  this->history_.erase(id);
  this->order_.erase(std::remove(this->order_.begin(), this->order_.end(), id), this->order_.end());
}

void BlynkPublisher::rename_meter(const std::string &old_id, const std::string &new_id) {
  if (this->discarded_ || old_id == new_id)
    return;
  BlynkMeterSel entry;
  bool had = false;
  if (const BlynkMeterSel *s = this->saved_(old_id)) {
    entry = *s;
    had = true;
  }
  this->selection_.erase(std::remove_if(this->selection_.begin(), this->selection_.end(),
                                        [&](const BlynkMeterSel &m) { return m.meter_id == old_id || m.meter_id == new_id; }),
                         this->selection_.end());
  if (had) {
    entry.meter_id = new_id;
    this->selection_.push_back(entry);
    this->save_blob_(this->selection_);
  }
  // kolejność: nowe ID na miejscu starego, bez powtórzeń
  for (auto &o : this->order_)
    if (o == old_id)
      o = new_id;
  std::vector<std::string> uniq;
  for (const auto &o : this->order_)
    if (std::find(uniq.begin(), uniq.end(), o) == uniq.end())
      uniq.push_back(o);
  this->order_ = std::move(uniq);
  const auto h = this->history_.find(old_id);
  if (h != this->history_.end()) {
    this->history_[new_id] = h->second;
    this->history_.erase(old_id);
  }
  // katalog zmienia HA (reset przy zmianie ID); tu tylko dosiew pól wyboru pod nowym ID
  if (this->catalogs_.find(new_id) == nullptr) {
    HaMeterInfo info;
    if (const CatalogEntry *oe = this->catalogs_.find(old_id))
      info = oe->info;
    info.id = new_id;
    this->catalogs_.upsert(info);
  }
  this->seed_(new_id);
}

void BlynkPublisher::discard() { this->discarded_ = true; }

// --- widok dla panelu ---

bool BlynkPublisher::wants_history(const std::string &id) const {
  const BlynkMeterSel *s = this->saved_(id);
  if (s == nullptr)
    return false;
  for (const auto &f : s->fields)
    if (is_history_field(f.field))
      return true;
  return false;
}

std::vector<BlynkFieldView> BlynkPublisher::fields(const std::string &id, const HaHistoryValues *h) const {
  std::vector<BlynkFieldView> out;
  const CatalogEntry *e = this->catalogs_.find(id);
  if (e == nullptr || e->catalog.fields.empty())
    return out;
  const BlynkMeterSel *s = this->saved_(id);
  auto stream_of = [s](const std::string &name) {
    const BlynkField *f = s != nullptr ? find_field(s->fields, name) : nullptr;
    return f != nullptr ? f->stream : std::string();
  };
  const std::string media = this->media_of_(id), main = this->main_of_(id);
  for (const auto &cf : e->catalog.fields)
    out.push_back(BlynkFieldView{cf.name, field_label(cf.name), cf.kind, field_meta(cf.name, cf.kind, media).unit,
                                 cf.num, cf.text, cf.has_value, stream_of(cf.name), false});
  if (main.empty())
    return out;
  const auto tr = tracked_fields(main);
  for (const auto &hf : this->history_of_(id)) {
    const double v = h != nullptr ? (*h)[static_cast<size_t>(hf.period)][hf.slot] : NAN;
    out.push_back(BlynkFieldView{hf.name, history_label(main, hf.slot, hf.period), FieldKind::NUMBER,
                                 field_meta(tr[hf.slot], FieldKind::NUMBER, media).unit, v, "", std::isfinite(v),
                                 stream_of(hf.name), true});
  }
  return out;
}

size_t BlynkPublisher::parts() const {
  bool any = false;
  for (const auto &id : this->order_) {
    const BlynkMeterSel *s = this->saved_(id);
    any = any || (s != nullptr && !s->fields.empty());
  }
  if (!any)
    return 0;
  return std::max<size_t>(1, batch_parts(this->values_()).size());
}

const std::string &BlynkPublisher::host() const {
  return this->redirect_host_.empty() ? this->cfg_.server : this->redirect_host_;
}

uint16_t BlynkPublisher::port() const { return this->redirect_host_.empty() ? BL_PORT : this->redirect_port_; }

}  // namespace esphome::wmbox
