#include "history_keeper.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "esphome/core/log.h"

namespace esphome::wmbox {

static const char *const TAG = "wmbox.hist";
static const char *const OPEN_KEY = "hopen";
static const char *const META_KEY = "hmeta";
static const char *const SAVE_ERROR = "Nie udało się zapisać historii.";

namespace {

void put_u16(std::vector<uint8_t> &out, uint16_t v) {
  out.push_back(static_cast<uint8_t>(v));
  out.push_back(static_cast<uint8_t>(v >> 8));
}
void put_u32(std::vector<uint8_t> &out, uint32_t v) {
  for (int i = 0; i < 4; i++)
    out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void put_str(std::vector<uint8_t> &out, const std::string &s) {
  const size_t n = std::min<size_t>(s.size(), 255);
  out.push_back(static_cast<uint8_t>(n));
  out.insert(out.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
}
void put_triple(std::vector<uint8_t> &out, const Triple &t) {
  for (float f : t) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    put_u32(out, v);
  }
}

struct Reader {
  const uint8_t *p;
  size_t left;
  bool ok{true};
  bool need(size_t n) {
    if (left < n)
      ok = false;
    return ok;
  }
  uint8_t u8() {
    if (!need(1))
      return 0;
    left--;
    return *p++;
  }
  uint16_t u16() {
    if (!need(2))
      return 0;
    const uint16_t v = static_cast<uint16_t>(p[0] | (p[1] << 8));
    p += 2;
    left -= 2;
    return v;
  }
  uint32_t u32() {
    if (!need(4))
      return 0;
    uint32_t v = 0;
    for (int i = 0; i < 4; i++)
      v |= static_cast<uint32_t>(p[i]) << (8 * i);
    p += 4;
    left -= 4;
    return v;
  }
  std::string str() {
    const size_t n = u8();
    if (!need(n))
      return "";
    std::string s(reinterpret_cast<const char *>(p), n);
    p += n;
    left -= n;
    return s;
  }
  Triple triple() {
    Triple t;
    for (float &f : t) {
      const uint32_t v = u32();
      std::memcpy(&f, &v, 4);
    }
    return t;
  }
};

bool any_finite(const Triple &t) { return std::isfinite(t[0]) || std::isfinite(t[1]) || std::isfinite(t[2]); }

}  // namespace

std::string days_key(const std::string &id) { return "hd" + id; }
std::string months_key(const std::string &id) { return "hm" + id; }

OpenMeter *HistoryKeeper::find_(const std::string &id) {
  for (auto &m : this->open_) {
    if (m.id == id)
      return &m;
  }
  return nullptr;
}

const OpenMeter *HistoryKeeper::open_meter(const std::string &id) const {
  for (const auto &m : this->open_) {
    if (m.id == id)
      return &m;
  }
  return nullptr;
}

std::vector<uint8_t> HistoryKeeper::encode_open_() const {
  std::vector<uint8_t> out;
  out.push_back(HISTORY_FORMAT_VERSION);
  put_u32(out, static_cast<uint32_t>(this->open_day_));
  put_u32(out, static_cast<uint32_t>(this->open_month_));
  out.push_back(static_cast<uint8_t>(std::min<size_t>(this->open_.size(), 255)));
  for (size_t i = 0; i < this->open_.size() && i < 255; i++) {
    const OpenMeter &m = this->open_[i];
    put_str(out, m.id);
    put_str(out, m.unit);
    put_triple(out, m.last);
    put_triple(out, m.first_day);
    put_triple(out, m.first_month);
    out.push_back(static_cast<uint8_t>((m.seen_day ? 1 : 0) | (m.seen_month ? 2 : 0)));
  }
  return out;
}

bool HistoryKeeper::decode_open_(const std::vector<uint8_t> &blob) {
  Reader r{blob.data(), blob.size()};
  if (r.u8() != HISTORY_FORMAT_VERSION || !r.ok)
    return false;
  const int32_t day = static_cast<int32_t>(r.u32());
  const int32_t month = static_cast<int32_t>(r.u32());
  const size_t count = r.u8();
  std::vector<OpenMeter> meters;
  for (size_t i = 0; i < count && r.ok; i++) {
    OpenMeter m;
    m.id = r.str();
    m.unit = r.str();
    m.last = r.triple();
    m.first_day = r.triple();
    m.first_month = r.triple();
    const uint8_t flags = r.u8();
    m.seen_day = flags & 1;
    m.seen_month = flags & 2;
    meters.push_back(std::move(m));
  }
  if (!r.ok || r.left != 0)
    return false;
  this->open_day_ = day;
  this->open_month_ = month;
  this->open_ = std::move(meters);
  return true;
}

void HistoryKeeper::restore() {
  std::vector<uint8_t> blob;
  if (this->store_.load(OPEN_KEY, blob) && !this->decode_open_(blob)) {
    ESP_LOGW(TAG, "Rekord otwartego dnia nieczytelny (%u B) - pomijam", static_cast<unsigned>(blob.size()));
    this->open_.clear();
    this->open_day_ = -1;
    this->open_month_ = -1;
  }
  blob.clear();
  if (this->store_.load(META_KEY, blob)) {
    Reader r{blob.data(), blob.size()};
    HistoryMeta m;
    const bool version_ok = r.u8() == HISTORY_FORMAT_VERSION;
    m.last_closed = static_cast<int32_t>(r.u32());
    for (auto &d : m.legacy_done)
      d = r.u8();
    for (auto &d : m.legacy_days)
      d = r.u16();
    for (auto &d : m.legacy_months)
      d = r.u16();
    if (version_ok && r.ok && r.left == 0)
      this->meta_ = m;
    else
      ESP_LOGW(TAG, "Metadane historii nieczytelne (%u B) - pomijam", static_cast<unsigned>(blob.size()));
  }
  this->open_dirty_ = false;
}

bool HistoryKeeper::save_meta() {
  if (this->discarded_)
    return false;
  std::vector<uint8_t> out;
  out.push_back(HISTORY_FORMAT_VERSION);
  put_u32(out, static_cast<uint32_t>(this->meta_.last_closed));
  for (auto d : this->meta_.legacy_done)
    out.push_back(d);
  for (auto d : this->meta_.legacy_days)
    put_u16(out, d);
  for (auto d : this->meta_.legacy_months)
    put_u16(out, d);
  return this->store_.save(META_KEY, out);
}

bool HistoryKeeper::save_open_() {
  if (this->store_.save(OPEN_KEY, this->encode_open_())) {
    this->open_dirty_ = false;
    return true;
  }
  return false;
}

void HistoryKeeper::flush_open() {
  if (this->discarded_ || !this->open_dirty_)
    return;
  if (!this->save_open_()) {
    ESP_LOGE(TAG, "Nie zapisano rekordu otwartego dnia");
    this->error_ = SAVE_ERROR;
  }
}

void HistoryKeeper::discard() {
  this->discarded_ = true;
  this->open_.clear();
}

bool HistoryKeeper::load_series(const std::string &id, bool months, Series &out) {
  out = Series{};
  std::vector<uint8_t> blob;
  if (!this->store_.load(months ? months_key(id) : days_key(id), blob))
    return false;
  if (!decode_series(blob.data(), blob.size(), months ? MONTHS_CAP : DAYS_CAP, out)) {
    ESP_LOGW(TAG, "Historia %s licznika %s nieczytelna (%u B) - od nowa", months ? "miesieczna" : "dzienna", id.c_str(),
             static_cast<unsigned>(blob.size()));
    out = Series{};
    return false;
  }
  return true;
}

bool HistoryKeeper::close_(OpenMeter &m, bool months, int32_t period, int32_t next_period) {
  const bool seen = months ? m.seen_month : m.seen_day;
  Series s;
  this->load_series(m.id, months, s);
  if (!s.empty() && s.unit != m.unit) {
    ESP_LOGW(TAG, "Licznik %s: zmiana jednostki %s -> %s, historia od nowa", m.id.c_str(), s.unit.c_str(),
             m.unit.c_str());
    s = Series{};
  }
  if (s.empty()) {
    if (!seen)
      return true;  // nic do zapisania
    s = Series{};
    s.unit = m.unit;
    s.base = months ? m.first_month : m.first_day;  // pierwszy okres jest częściowy: od pierwszego odczytu
  }
  const size_t cap = months ? MONTHS_CAP : DAYS_CAP;
  series_put(s, period, seen ? m.last : nan_triple(), cap);
  if (next_period - 1 > period)
    series_put(s, next_period - 1, nan_triple(), cap);  // okresy, gdy urządzenie było wyłączone
  if (!this->store_.save(months ? months_key(m.id) : days_key(m.id), encode_series(s))) {
    ESP_LOGE(TAG, "Nie zapisano historii licznika %s", m.id.c_str());
    return false;
  }
  return true;
}

void HistoryKeeper::tick(int32_t today) {
  if (this->discarded_)
    return;
  if (!this->time_known_) {
    this->time_known_ = true;
    if (this->open_day_ < 0) {
      this->open_day_ = today;
      this->open_month_ = month_of_day(today);
      this->open_dirty_ = true;
      return;
    }
  }
  if (today == this->open_day_)
    return;
  if (today < this->open_day_) {
    ESP_LOGW(TAG, "Zegar cofnal sie (%d -> %d) - dzien otwarty od nowa", static_cast<int>(this->open_day_),
             static_cast<int>(today));
    this->open_day_ = today;
    this->open_month_ = month_of_day(today);
    this->open_dirty_ = true;
    return;
  }

  const int32_t new_month = month_of_day(today);
  const bool month_changed = new_month != this->open_month_;
  bool ok = true;
  for (auto &m : this->open_) {
    if (m.unit.empty())
      continue;
    ok = this->close_(m, false, this->open_day_, today) && ok;
    if (month_changed)
      ok = this->close_(m, true, this->open_month_, new_month) && ok;
    m.first_day = nan_triple();
    m.seen_day = false;
    if (month_changed) {
      m.first_month = nan_triple();
      m.seen_month = false;
    }
  }
  ESP_LOGI(TAG, "Zamknieto dzien %s", period_label(this->open_day_, false).c_str());
  this->meta_.last_closed = today - 1;
  this->open_day_ = today;
  this->open_month_ = new_month;
  ok = this->save_meta() && ok;
  ok = this->save_open_() && ok;
  this->error_ = ok ? "" : SAVE_ERROR;
}

void HistoryKeeper::on_reading(const std::string &id, const std::string &unit, const Reading &state) {
  if (this->discarded_ || !this->time_known_)
    return;
  const Triple t = to_triple(state);
  if (!any_finite(t))
    return;
  OpenMeter *m = this->find_(id);
  if (m == nullptr) {
    this->open_.push_back(OpenMeter{});
    m = &this->open_.back();
    m->id = id;
    m->unit = unit;
  }
  if (m->unit != unit) {
    *m = OpenMeter{};
    m->id = id;
    m->unit = unit;
  }
  for (size_t i = 0; i < 3; i++) {
    if (!std::isfinite(t[i]))
      continue;
    m->last[i] = t[i];
    if (std::isnan(m->first_day[i]))
      m->first_day[i] = t[i];
    if (std::isnan(m->first_month[i]))
      m->first_month[i] = t[i];
  }
  m->seen_day = true;
  m->seen_month = true;
  this->open_dirty_ = true;
}

void HistoryKeeper::remove_meter(const std::string &id) {
  if (this->discarded_)
    return;
  this->store_.erase(days_key(id));
  this->store_.erase(months_key(id));
  this->open_.erase(std::remove_if(this->open_.begin(), this->open_.end(), [&](const OpenMeter &m) { return m.id == id; }),
                    this->open_.end());
  this->open_dirty_ = true;
}

void HistoryKeeper::rename_meter(const std::string &old_id, const std::string &new_id) {
  if (this->discarded_ || old_id == new_id)
    return;
  bool ok = true;
  for (bool months : {false, true}) {
    const std::string new_key = months ? months_key(new_id) : days_key(new_id);
    Series s;
    if (this->load_series(old_id, months, s) && !s.empty()) {
      // wymiana licznika: stany sprzed tego okresu należą do starego, zużycie okresu zmiany nieznane
      const int32_t open = months ? this->open_month_ : this->open_day_;
      s.cut = open >= 0 ? open : s.end();
      ok = this->store_.save(new_key, encode_series(s)) && ok;
    } else {
      this->store_.erase(new_key);  // bez dziedziczenia cudzej historii
    }
    this->store_.erase(months ? months_key(old_id) : days_key(old_id));
  }
  this->open_.erase(
      std::remove_if(this->open_.begin(), this->open_.end(), [&](const OpenMeter &m) { return m.id == new_id; }),
      this->open_.end());
  if (OpenMeter *m = this->find_(old_id)) {
    const std::string unit = m->unit;
    *m = OpenMeter{};
    m->id = new_id;
    m->unit = unit;
  }
  this->open_dirty_ = true;
  if (!ok)
    this->error_ = SAVE_ERROR;
}

bool HistoryKeeper::import_series(const std::string &id, const Series &older_days, const Series &older_months,
                                  uint16_t &days_added, uint16_t &months_added) {
  days_added = 0;
  months_added = 0;
  if (this->discarded_)
    return false;
  const OpenMeter *m = this->find_(id);
  bool ok = true;
  for (bool months : {false, true}) {
    const Series &older = months ? older_months : older_days;
    if (older.empty())
      continue;
    Series fresh;
    this->load_series(id, months, fresh);
    const std::string unit = !fresh.empty() ? fresh.unit : (m != nullptr ? m->unit : "");
    if (!unit.empty() && unit != older.unit) {
      ESP_LOGW(TAG, "Stara historia w %s, licznik %s w %s - pomijam", older.unit.c_str(), id.c_str(), unit.c_str());
      return false;
    }
    const Series merged = merge_older(older, fresh, months ? MONTHS_CAP : DAYS_CAP);
    const int32_t stop = fresh.empty() ? merged.end() : fresh.first;
    uint16_t count = 0;
    for (int32_t p = std::max(merged.first, older.first); p < stop && p < older.end(); p++) {
      if (std::isfinite(older.states[p - older.first][0]))
        count++;
    }
    if (!this->store_.save(months ? months_key(id) : days_key(id), encode_series(merged))) {
      ok = false;
      continue;
    }
    (months ? months_added : days_added) = count;
  }
  if (!ok)
    this->error_ = SAVE_ERROR;
  return ok;
}

bool HistoryKeeper::last_state(const std::string &id, std::string &unit, Reading &state) {
  if (const OpenMeter *m = this->find_(id); m != nullptr && !m->unit.empty() && any_finite(m->last)) {
    unit = m->unit;
    state = {m->last[0], m->last[1], m->last[2]};
    return true;
  }
  Series s;
  if (!this->load_series(id, false, s) || s.empty())
    return false;
  Reading r = no_reading();
  for (size_t i = 0; i < 3; i++) {
    for (size_t j = s.states.size(); j-- > 0;) {
      if (std::isfinite(s.states[j][i])) {
        r[i] = s.states[j][i];
        break;
      }
    }
  }
  if (std::isnan(r[0]) && std::isnan(r[1]) && std::isnan(r[2]))
    return false;
  unit = s.unit;
  state = r;
  return true;
}

}  // namespace esphome::wmbox
