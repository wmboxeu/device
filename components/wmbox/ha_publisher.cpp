#include "ha_publisher.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "config.h"
#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.ha";
static const char *const SEL_KEY = "ha_sel";

namespace {

bool is_history_field(const std::string &name) { return name.rfind("history_", 0) == 0; }

const SelectedField *find_sel(const std::vector<SelectedField> &sel, const std::string &name) {
  for (const auto &s : sel)
    if (s.field == name)
      return &s;
  return nullptr;
}

int tracked_slot(const std::array<std::string, 3> &tr, const std::string &name) {
  for (size_t i = 0; i < 3; i++)
    if (!tr[i].empty() && tr[i] == name)
      return static_cast<int>(i);
  return -1;
}

}  // namespace

// --- stan liczników ---

HaPublisher::Meter *HaPublisher::find_(const std::string &id) {
  for (auto &m : this->meters_)
    if (m.id == id)
      return &m;
  return nullptr;
}

const HaPublisher::Meter *HaPublisher::find_(const std::string &id) const {
  for (const auto &m : this->meters_)
    if (m.id == id)
      return &m;
  return nullptr;
}

const CatalogEntry &HaPublisher::entry_(const Meter &m) const {
  static const CatalogEntry EMPTY{};
  const CatalogEntry *e = this->catalogs_.find(m.id);
  return e != nullptr ? *e : EMPTY;
}

const MeterSelection *HaPublisher::saved_(const std::string &id) const {
  for (const auto &s : this->selection_)
    if (s.meter_id == id)
      return &s;
  return nullptr;
}

std::string HaPublisher::main_of_(const Meter &m) const {
  const HaMeterInfo &info = this->entry_(m).info;
  if (!info.main_field.empty())
    return info.main_field;
  const MeterSelection *s = this->saved_(m.id);
  return s != nullptr ? s->main_field : "";
}

std::string HaPublisher::media_of_(const Meter &m) const {
  const HaMeterInfo &info = this->entry_(m).info;
  if (!info.media.empty())
    return info.media;
  const MeterSelection *s = this->saved_(m.id);
  return s != nullptr ? s->media : "";
}

std::vector<SelectedField> HaPublisher::effective_(const Meter &m) const {
  if (const MeterSelection *s = this->saved_(m.id))
    return s->fields;
  std::vector<SelectedField> out;
  const MeterCatalog &cat = this->entry_(m).catalog;
  for (const std::string &name : default_selection(cat, this->main_of_(m))) {
    const CatalogField *cf = catalog_find(cat, name);
    out.push_back(SelectedField{name, cf != nullptr ? cf->kind : FieldKind::NUMBER, ""});
  }
  return out;
}

std::vector<DiscoveryField> HaPublisher::build_fields_(const Meter &m, const std::vector<SelectedField> &sel,
                                                       const std::vector<std::string> &removed) const {
  std::vector<DiscoveryField> out;
  const std::string main = this->main_of_(m), media = this->media_of_(m);
  const MeterCatalog &cat = this->entry_(m).catalog;
  for (const auto &cf : cat.fields) {
    const SelectedField *s = find_sel(sel, cf.name);
    if (s == nullptr)
      continue;
    out.push_back(DiscoveryField{cf.name, field_label(cf.name), s->entity_id, field_meta(cf.name, cf.kind, media), false});
  }
  if (!main.empty()) {
    const auto tr = tracked_fields(main);
    const bool t1 = catalog_find(cat, tr[1]) != nullptr, t2 = catalog_find(cat, tr[2]) != nullptr;
    for (const auto &h : history_fields(t1, t2)) {
      const SelectedField *s = find_sel(sel, h.name);
      if (s == nullptr)
        continue;
      const FieldMeta base = field_meta(tr[h.slot], FieldKind::NUMBER, media);
      out.push_back(DiscoveryField{h.name, history_label(main, h.slot, h.period), s->entity_id,
                                   history_meta(base, h.period), false});
    }
  }
  for (const auto &name : removed)
    out.push_back(DiscoveryField{name, "", "", FieldMeta{}, true});
  return out;
}

std::string HaPublisher::config_payload_(const Meter &m, const std::vector<DiscoveryField> &fields) const {
  HaMeterInfo info = this->entry_(m).info;
  info.id = m.id;
  info.media = this->media_of_(m);
  info.main_field = this->main_of_(m);
  return meter_config_json(this->identity_, info, fields);
}

std::string HaPublisher::meter_config_topic_(const std::string &id) const {
  return config_topic(this->prefix_, meter_object_id(this->identity_.dev, id));
}

void HaPublisher::seed_known_(const std::string &id) {
  const MeterSelection *s = this->saved_(id);
  if (s == nullptr)
    return;
  this->catalogs_.seed_info(id, s->media, s->main_field);
  for (const auto &f : s->fields)
    this->catalogs_.seed_field(id, f.field, f.kind);  // history_* pomija
}

// --- wysyłka ---

void HaPublisher::maybe_send_config_(Meter &m, bool force) {
  if (!this->connected_ || this->discarded_)
    return;
  const auto fields = this->build_fields_(m, this->effective_(m), {});
  if (fields.empty())
    return;
  std::string payload = this->config_payload_(m, fields);
  const size_t h = std::hash<std::string>{}(this->prefix_ + payload);
  if (!force && m.config_sent && h == m.config_hash)
    return;
  this->sink_.publish(MqttMessage{this->meter_config_topic_(m.id), std::move(payload), true, true});
  m.config_hash = h;
  m.config_sent = true;
}

void HaPublisher::publish_value_(const Meter &m, const CatalogField &f) {
  if (!f.has_value)
    return;
  std::string p = f.kind == FieldKind::NUMBER ? format_mqtt_number(f.num) : clip_utf8(f.text, TEXT_VALUE_MAX);
  if (p.empty())
    return;  // NaN albo pusty tekst: pusta treść skasowałaby wartość retained
  this->sink_.publish(MqttMessage{value_topic(this->identity_.dev, m.id, f.name), std::move(p), true, false});
}

void HaPublisher::send_removal_(const MqttMessage &msg) {
  if (this->connected_) {
    this->sink_.publish(msg);
    return;
  }
  if (this->pending_.size() >= MAX_PENDING_REMOVALS) {
    ESP_LOGW(TAG, "Za dużo odłożonych usunięć - pomijam najstarsze (%s)", this->pending_.front().topic.c_str());
    this->pending_.erase(this->pending_.begin());
  }
  this->pending_.push_back(msg);
}

void HaPublisher::removal_messages_(const std::string &id, const std::vector<SelectedField> &sel) {
  this->send_removal_(MqttMessage{this->meter_config_topic_(id), "", true, true});
  for (const auto &f : sel)
    this->send_removal_(MqttMessage{value_topic(this->identity_.dev, id, f.field), "", true, true});
}

bool HaPublisher::save_selection_blob_(const HaSelection &s) {
  if (this->store_.save(SEL_KEY, encode_ha_selection(s)))
    return true;
  ESP_LOGE(TAG, "Nie zapisano wyboru pól HA");
  return false;
}

// --- zdarzenia ---

void HaPublisher::restore() {
  this->selection_.clear();
  std::vector<uint8_t> blob;
  if (!this->store_.load(SEL_KEY, blob))
    return;
  if (!decode_ha_selection(blob.data(), blob.size(), this->selection_)) {
    ESP_LOGW(TAG, "Wybór pól HA nieczytelny (%u B) - domyślny", static_cast<unsigned>(blob.size()));
    this->selection_.clear();
  }
}

void HaPublisher::set_meters(const std::vector<HaMeterInfo> &meters) {
  std::vector<Meter> next;
  std::vector<std::string> ids;
  next.reserve(meters.size());
  for (const auto &info : meters) {
    ids.push_back(info.id);
    const bool new_entry = this->catalogs_.find(info.id) == nullptr;
    this->catalogs_.upsert(info);  // puste media/main_field nie kasują znanych
    Meter *old = this->find_(info.id);
    Meter m;
    if (old != nullptr) {
      m = *old;
      old->id.clear();  // przeniesiony
    } else {
      m.id = info.id;
    }
    if (old == nullptr || new_entry)
      this->seed_known_(info.id);
    next.push_back(m);
  }
  this->catalogs_.keep_only(ids);
  this->meters_ = std::move(next);
  for (auto &m : this->meters_)
    this->maybe_send_config_(m, false);
}

void HaPublisher::on_connected() {
  this->connected_ = true;
  if (this->discarded_)
    return;
  this->sink_.publish(MqttMessage{status_topic(this->identity_.dev), "online", true, true});
  for (const auto &msg : this->pending_)
    this->sink_.publish(msg);
  this->pending_.clear();
  this->sink_.publish(
      MqttMessage{config_topic(this->prefix_, this->identity_.dev), hub_config_json(this->identity_), true, true});
  for (auto &m : this->meters_)
    this->maybe_send_config_(m, true);
  if (this->frames_known_) {
    this->sink_.publish(MqttMessage{frames_topic(this->identity_.dev), std::to_string(this->frames_), true, false});
    this->frames_sent_ = this->frames_;
    this->frames_sent_valid_ = true;
  }
  for (const auto &m : this->meters_) {
    const auto sel = this->effective_(m);
    for (const auto &cf : this->entry_(m).catalog.fields)
      if (find_sel(sel, cf.name) != nullptr)
        this->publish_value_(m, cf);
  }
}

void HaPublisher::on_disconnected() {
  this->connected_ = false;
  this->frames_sent_valid_ = false;
  for (auto &m : this->meters_)
    m.config_sent = false;
}

void HaPublisher::on_ha_status(const std::string &payload) {
  if (payload != "online" || !this->connected_ || this->discarded_)
    return;
  this->sink_.publish(
      MqttMessage{config_topic(this->prefix_, this->identity_.dev), hub_config_json(this->identity_), true, true});
  for (auto &m : this->meters_)
    this->maybe_send_config_(m, true);
}

void HaPublisher::on_telegram(const HaMeterInfo &info, const std::string &fields_json, const Reading &tracked,
                              const std::array<bool, 3> &accepted) {
  if (this->discarded_)
    return;
  Meter *m = this->find_(info.id);
  const bool new_meter = m == nullptr, new_entry = this->catalogs_.find(info.id) == nullptr;
  if (new_meter) {
    this->meters_.push_back(Meter{info.id});
    m = &this->meters_.back();
  }
  const size_t skipped = new_entry ? 0 : this->catalogs_.find(info.id)->catalog.skipped;
  if (new_meter || new_entry) {
    this->catalogs_.upsert(info);
    this->seed_known_(info.id);  // przed scaleniem: pole główne z zapisanego wyboru wyznacza pola śledzone
  }
  std::vector<JsonScalar> scalars;
  if (!this->catalogs_.merge(info, fields_json, tracked, accepted, scalars))
    return;
  const MeterCatalog &cat = this->entry_(*m).catalog;
  const auto tr = tracked_fields(this->main_of_(*m));
  if (skipped == 0 && cat.skipped > 0)
    ESP_LOGW(TAG, "Licznik %s: ponad %u pól, nadmiarowe pominięte", info.id.c_str(),
             static_cast<unsigned>(MAX_CATALOG_FIELDS));
  if (!this->connected_)
    return;
  this->maybe_send_config_(*m, false);

  bool cons = false, prod = false;
  for (const auto &s : scalars) {
    cons = cons || (s.kind == FieldKind::NUMBER && s.key == "current_power_consumption_kw");
    prod = prod || (s.kind == FieldKind::NUMBER && s.key == "current_power_production_kw");
  }
  const auto sel = this->effective_(*m);
  for (const auto &cf : cat.fields) {
    if (find_sel(sel, cf.name) == nullptr)
      continue;
    if (cf.name == NET_POWER_FIELD) {
      if (!(cons && prod))
        continue;
    } else {
      bool present = false;
      for (const auto &s : scalars)
        present = present || (s.key == cf.name && s.kind == cf.kind);
      if (!present)
        continue;
    }
    const int slot = tracked_slot(tr, cf.name);
    if (slot >= 0 && !accepted[slot])
      continue;  // odrzucony przez filtr: bez wysyłki
    this->publish_value_(*m, cf);
  }
}

void HaPublisher::on_history(const std::string &id, const HaHistoryValues &h) {
  if (!this->connected_ || this->discarded_)
    return;
  const Meter *m = this->find_(id);
  if (m == nullptr)
    return;
  const std::string main = this->main_of_(*m);
  if (main.empty())
    return;
  const auto tr = tracked_fields(main);
  const MeterCatalog &cat = this->entry_(*m).catalog;
  const bool t1 = catalog_find(cat, tr[1]) != nullptr, t2 = catalog_find(cat, tr[2]) != nullptr;
  const auto sel = this->effective_(*m);
  for (const auto &hf : history_fields(t1, t2)) {
    if (find_sel(sel, hf.name) == nullptr)
      continue;
    const std::string p = format_mqtt_number(h[static_cast<size_t>(hf.period)][hf.slot]);
    if (p.empty())
      continue;
    this->sink_.publish(MqttMessage{value_topic(this->identity_.dev, id, hf.name), p, true, false});
  }
}

void HaPublisher::on_frames(uint32_t frames) {
  this->frames_ = frames;
  this->frames_known_ = true;
  if (!this->connected_ || this->discarded_)
    return;
  if (this->frames_sent_valid_ && this->frames_sent_ == frames)
    return;
  this->sink_.publish(MqttMessage{frames_topic(this->identity_.dev), std::to_string(frames), true, false});
  this->frames_sent_ = frames;
  this->frames_sent_valid_ = true;
}

// --- zmiany z panelu ---

std::string HaPublisher::save_selection(const std::string &id, const std::vector<FieldChoice> &choices) {
  if (this->discarded_)
    return "";
  Meter *m = this->find_(id);
  if (m == nullptr)
    return NO_SUCH_METER;
  const std::string main = this->main_of_(*m), media = this->media_of_(*m);
  const MeterCatalog &cat = this->entry_(*m).catalog;
  std::vector<HistoryField> hist;
  if (!main.empty()) {
    const auto tr = tracked_fields(main);
    hist = history_fields(catalog_find(cat, tr[1]) != nullptr, catalog_find(cat, tr[2]) != nullptr);
  }
  std::vector<SelectedField> nf;
  for (const auto &c : choices) {
    FieldKind kind = FieldKind::NUMBER;
    if (const CatalogField *cf = catalog_find(cat, c.field)) {
      kind = cf->kind;
    } else {
      bool known = false;
      for (const auto &h : hist)
        known = known || h.name == c.field;
      if (!known)
        return "Nieznane pole: " + clip_utf8(c.field, 64) + ".";
    }
    if (!valid_entity_id(c.entity_id))
      return "Zły identyfikator encji: " + clip_utf8(c.entity_id, 80) + ". Wpisz np. sensor.prad_energia.";
    bool dup = false;
    for (auto &f : nf) {
      if (f.field == c.field) {
        dup = true;
        if (f.entity_id.empty())
          f.entity_id = c.entity_id;
      }
    }
    if (!dup)
      nf.push_back(SelectedField{c.field, kind, c.entity_id});
  }

  const std::vector<SelectedField> old = this->effective_(*m);
  std::vector<std::string> removed;
  for (const auto &f : old)
    if (find_sel(nf, f.field) == nullptr)
      removed.push_back(f.field);

  MeterSelection entry{id, media, main, nf};
  HaSelection next = this->selection_;
  bool replaced = false;
  for (auto &s : next) {
    if (s.meter_id == id) {
      s = entry;
      replaced = true;
    }
  }
  if (!replaced)
    next.push_back(entry);

  std::string stub;
  if (!nf.empty()) {
    // konfiguracja z odznaczeniami jest najdłuższą wiadomością tego zapisu
    stub = this->config_payload_(*m, this->build_fields_(*m, nf, removed));
    if (stub.size() > MAX_CONFIG_BYTES)
      return TOO_MANY_FIELDS;
  }
  const auto blob = encode_ha_selection(next);
  if (blob.size() > HA_SEL_MAX_BYTES)
    return TOO_MANY_FIELDS;
  if (!this->store_.save(SEL_KEY, blob))
    return "Nie udało się zapisać ustawień.";
  this->selection_ = std::move(next);

  if (nf.empty()) {
    this->removal_messages_(id, old);
    m->config_sent = false;
    return "";
  }
  if (!removed.empty()) {
    this->send_removal_(MqttMessage{this->meter_config_topic_(id), stub, true, true});
    this->maybe_send_config_(*m, true);
    for (const auto &name : removed)
      this->send_removal_(MqttMessage{value_topic(this->identity_.dev, id, name), "", true, true});
  } else {
    this->maybe_send_config_(*m, false);
  }
  if (this->connected_) {
    for (const auto &f : nf) {
      if (find_sel(old, f.field) != nullptr)
        continue;
      if (const CatalogField *cf = catalog_find(cat, f.field))
        this->publish_value_(*m, *cf);
    }
  }
  return "";
}

void HaPublisher::remove_meter(const std::string &id) {
  if (this->discarded_)
    return;
  const Meter *m = this->find_(id);
  const MeterSelection *s = this->saved_(id);
  std::vector<SelectedField> sel = m != nullptr ? this->effective_(*m) : s != nullptr ? s->fields : std::vector<SelectedField>{};
  this->removal_messages_(id, sel);
  const size_t before = this->selection_.size();
  this->selection_.erase(std::remove_if(this->selection_.begin(), this->selection_.end(),
                                        [&id](const MeterSelection &e) { return e.meter_id == id; }),
                         this->selection_.end());
  if (this->selection_.size() != before)
    this->save_selection_blob_(this->selection_);
  this->meters_.erase(std::remove_if(this->meters_.begin(), this->meters_.end(),
                                     [&id](const Meter &e) { return e.id == id; }),
                      this->meters_.end());
  this->catalogs_.remove(id);
}

void HaPublisher::rename_meter(const std::string &old_id, const std::string &new_id) {
  if (this->discarded_ || old_id == new_id)
    return;
  Meter *m = this->find_(old_id);
  if (m == nullptr)
    return;
  HaMeterInfo info = this->entry_(*m).info;
  info.id = new_id;
  this->removal_messages_(old_id, this->effective_(*m));

  MeterSelection entry;
  bool had_entry = false;
  if (const MeterSelection *s = this->saved_(old_id)) {
    entry = *s;
    had_entry = true;
  }
  auto drop = [this](const std::string &id) {
    this->selection_.erase(std::remove_if(this->selection_.begin(), this->selection_.end(),
                                          [&id](const MeterSelection &e) { return e.meter_id == id; }),
                           this->selection_.end());
  };
  drop(old_id);
  if (had_entry) {
    drop(new_id);
    entry.meter_id = new_id;
    this->selection_.push_back(entry);
    this->save_selection_blob_(this->selection_);
  }

  // licznik o nowym ID mógł już być na liście (set_meters przed rename): zostaje jeden, na miejscu starego
  this->meters_.erase(std::remove_if(this->meters_.begin(), this->meters_.end(),
                                     [&new_id](const Meter &e) { return e.id == new_id; }),
                      this->meters_.end());
  m = this->find_(old_id);
  *m = Meter{new_id};
  this->catalogs_.reset(old_id, new_id);  // dane licznika zostają, katalog od nowa
  if (this->catalogs_.find(new_id) == nullptr)
    this->catalogs_.upsert(info);
  this->seed_known_(new_id);
  this->maybe_send_config_(*m, true);
}

void HaPublisher::clean_prefix(const std::string &old_prefix) {
  if (!this->connected_ || this->discarded_)
    return;
  this->sink_.publish(MqttMessage{config_topic(old_prefix, this->identity_.dev), "", true, true});
  for (const auto &m : this->meters_)
    this->sink_.publish(
        MqttMessage{config_topic(old_prefix, meter_object_id(this->identity_.dev, m.id)), "", true, true});
}

void HaPublisher::go_offline() {
  if (!this->connected_ || this->discarded_)
    return;
  this->sink_.publish(MqttMessage{status_topic(this->identity_.dev), "offline", true, true});
}

void HaPublisher::remove_all() {
  if (this->discarded_)
    return;
  this->send_removal_(MqttMessage{config_topic(this->prefix_, this->identity_.dev), "", true, true});
  this->send_removal_(MqttMessage{frames_topic(this->identity_.dev), "", true, true});
  for (auto &m : this->meters_) {
    this->removal_messages_(m.id, this->effective_(m));
    m.config_sent = false;
  }
  this->send_removal_(MqttMessage{status_topic(this->identity_.dev), "", true, true});
  this->frames_sent_valid_ = false;
}

void HaPublisher::discard() {
  this->discarded_ = true;
  this->pending_.clear();
}

// --- widok dla panelu ---

bool HaPublisher::wants_history(const std::string &id) const {
  const Meter *m = this->find_(id);
  if (m == nullptr)
    return false;
  for (const auto &f : this->effective_(*m))
    if (is_history_field(f.field))
      return true;
  return false;
}

std::vector<FieldView> HaPublisher::fields(const std::string &id, const HaHistoryValues *h) const {
  std::vector<FieldView> out;
  const Meter *m = this->find_(id);
  if (m == nullptr)
    return out;
  const MeterCatalog &cat = this->entry_(*m).catalog;
  if (cat.fields.empty())
    return out;
  const std::string main = this->main_of_(*m), media = this->media_of_(*m);
  const auto sel = this->effective_(*m);
  for (const auto &cf : cat.fields) {
    const SelectedField *s = find_sel(sel, cf.name);
    out.push_back(FieldView{cf.name, field_label(cf.name), cf.kind, field_meta(cf.name, cf.kind, media).unit, cf.num,
                            cf.text, cf.has_value, s != nullptr, s != nullptr ? s->entity_id : "", false});
  }
  if (main.empty())
    return out;
  const auto tr = tracked_fields(main);
  const bool t1 = catalog_find(cat, tr[1]) != nullptr, t2 = catalog_find(cat, tr[2]) != nullptr;
  for (const auto &hf : history_fields(t1, t2)) {
    const SelectedField *s = find_sel(sel, hf.name);
    const double v = h != nullptr ? (*h)[static_cast<size_t>(hf.period)][hf.slot] : NAN;
    out.push_back(FieldView{hf.name, history_label(main, hf.slot, hf.period), FieldKind::NUMBER,
                            field_meta(tr[hf.slot], FieldKind::NUMBER, media).unit, v, "", std::isfinite(v),
                            s != nullptr, s != nullptr ? s->entity_id : "", true});
  }
  return out;
}

}  // namespace esphome::wmbox
