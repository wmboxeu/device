#include "meter_engine.h"

#include <algorithm>
#include <cstdio>

#include "default_keys.h"
#include "detect.h"
#include "esphome/components/wmbus_common/meters.h"

namespace esphome::wmbox {

namespace {

std::string to_hex_upper(const std::vector<uint8_t> &data) {
  static const char *digits = "0123456789ABCDEF";
  std::string s;
  s.reserve(data.size() * 2);
  for (uint8_t b : data) {
    s.push_back(digits[b >> 4]);
    s.push_back(digits[b & 0x0F]);
  }
  return s;
}

// Producent, rodzaj i wersja z nagłówka (TPL, gdy jest, jak w pickMeterDriver).
void header_ids(const Telegram &t, int &mfct, int &media, int &version) {
  mfct = t.dll_mfct;
  media = t.dll_type;
  version = t.dll_version;
  if (t.tpl_id_found) {
    mfct = t.tpl_mfct;
    media = t.tpl_type;
    version = t.tpl_version;
  }
}

bool is_counter_quantity(Quantity q) { return q == Quantity::Energy || q == Quantity::Volume || q == Quantity::HCA; }

// "A0B1..." (32 znaki hex) -> 16 bajtów. false przy złej długości/znaku.
bool hex_to_key(const std::string &in, std::vector<uint8_t> &out) {
  if (in.size() != 32)
    return false;
  out.clear();
  out.reserve(16);
  for (size_t i = 0; i < 32; i += 2) {
    auto nib = [](char c) -> int {
      if (c >= '0' && c <= '9')
        return c - '0';
      if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
      if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
      return -1;
    };
    int h = nib(in[i]), l = nib(in[i + 1]);
    if (h < 0 || l < 0)
      return false;
    out.push_back(static_cast<uint8_t>((h << 4) | l));
  }
  return true;
}

}  // namespace

const char *status_name(MeterStatus s) {
  switch (s) {
    case MeterStatus::WAITING:
      return "waiting";
    case MeterStatus::OK:
      return "ok";
    case MeterStatus::UNKNOWN_DRIVER:
      return "unknown_driver";
    case MeterStatus::DECRYPT_ERROR:
      return "decrypt_error";
    case MeterStatus::NO_DRIVER:
      return "no_driver";
    case MeterStatus::NO_MEMORY:
      return "no_memory";
  }
  return "waiting";
}

MeterEngine::MeterEngine(size_t max_meters, size_t max_nearby) : max_meters_(max_meters), max_nearby_(max_nearby) {}
MeterEngine::~MeterEngine() = default;

std::string MeterEngine::validate_(MeterConfig &cfg, const std::string *self_id) const {
  std::string id, key;
  if (!normalize_id(cfg.id, id))
    return "ID licznika musi mieć 8 znaków szesnastkowych (np. 12345678).";
  if (!normalize_key(cfg.key, key))
    return "Klucz AES musi mieć 32 znaki szesnastkowe albo zostać pusty.";
  if (cfg.driver.empty())
    cfg.driver = "auto";
  if (cfg.driver != "auto" && !driver_exists(cfg.driver))
    return "Nieznany sterownik: " + cfg.driver + ".";
  for (const auto &s : this->slots_) {
    if (s.state.cfg.id == id && (self_id == nullptr || *self_id != id))
      return "Licznik o tym ID jest już dodany.";
  }
  cfg.id = id;
  cfg.key = key;
  cfg.name = clip_utf8(cfg.name, MAX_NAME_BYTES);
  return "";
}

MeterEngine::Slot *MeterEngine::find_(const std::string &id) {
  std::string norm;
  if (!normalize_id(id, norm))
    return nullptr;
  for (auto &s : this->slots_) {
    if (s.state.cfg.id == norm)
      return &s;
  }
  return nullptr;
}

void MeterEngine::create_meter_(Slot &slot) {
  slot.meter = nullptr;
  const MeterConfig &cfg = slot.state.cfg;
  const std::string driver = cfg.driver != "auto" ? cfg.driver : cfg.detected;
  if (driver.empty())
    return;  // auto bez wyniku wykrywania: obiekt powstanie przy pierwszej ramce
  if (this->memory_low_()) {
    slot.state.status = MeterStatus::NO_MEMORY;  // handle_frame spróbuje ponownie przy następnej ramce
    return;
  }
  MeterInfo mi;
  if (mi.parse(driver + "-" + cfg.id, driver, cfg.id + ",", cfg.key))
    slot.meter = createMeter(&mi);
  if (slot.meter == nullptr)
    slot.state.status = MeterStatus::NO_DRIVER;
  else if (slot.state.status == MeterStatus::NO_MEMORY)
    slot.state.status = MeterStatus::WAITING;
}

void MeterEngine::set_configured_(const std::string &id, bool configured) {
  for (auto &n : this->nearby_) {
    if (n.id == id)
      n.configured = configured;
  }
}

void MeterEngine::load(const std::vector<MeterConfig> &cfgs) {
  this->slots_.clear();
  for (MeterConfig cfg : cfgs) {
    if (this->slots_.size() >= this->max_meters_)
      break;
    if (!this->validate_(cfg, nullptr).empty())
      continue;
    Slot slot;
    slot.state.cfg = cfg;
    this->create_meter_(slot);
    this->slots_.push_back(std::move(slot));
  }
}

std::string MeterEngine::add(MeterConfig cfg) {
  cfg.detected.clear();
  std::string err = this->validate_(cfg, nullptr);
  if (!err.empty())
    return err;
  if (this->slots_.size() >= this->max_meters_)
    return "Osiągnięto limit liczników (" + std::to_string(this->max_meters_) + ").";
  if (this->memory_low_())
    return "Za mało pamięci na kolejny licznik.";
  Slot slot;
  slot.state.cfg = cfg;
  this->create_meter_(slot);
  this->slots_.push_back(std::move(slot));
  this->set_configured_(cfg.id, true);
  this->dirty_ = true;
  return "";
}

std::string MeterEngine::update(const std::string &id, MeterConfig cfg) {
  Slot *slot = this->find_(id);
  if (slot == nullptr)
    return "Nie ma takiego licznika.";
  const MeterConfig old = slot->state.cfg;
  if (cfg.key.empty())
    cfg.key = old.key;
  std::string err = this->validate_(cfg, &old.id);
  if (!err.empty())
    return err;

  const bool id_changed = cfg.id != old.id;
  const bool driver_changed = cfg.driver != old.driver;
  const bool reset = id_changed || driver_changed || cfg.key != old.key;
  cfg.detected = (id_changed || driver_changed) ? "" : old.detected;

  if (reset) {
    // ten sam licznik (nowy klucz lub sterownik): stan filtra zostaje; nowe ID = inny licznik, filtr od nowa
    const Reading tracked = slot->state.tracked;
    const ReadingFilter filter = slot->state.filter;
    slot->state = MeterState{};
    slot->state.cfg = cfg;
    if (!id_changed) {
      slot->state.tracked = tracked;
      slot->state.filter = filter;
    }
    this->create_meter_(*slot);
    if (id_changed) {
      this->set_configured_(old.id, false);
      this->set_configured_(cfg.id, true);
    }
  } else {
    slot->state.cfg.name = cfg.name;
  }
  this->dirty_ = true;
  return "";
}

std::string MeterEngine::remove(const std::string &id) {
  Slot *slot = this->find_(id);
  if (slot == nullptr)
    return "Nie ma takiego licznika.";
  const std::string removed = slot->state.cfg.id;
  this->slots_.erase(this->slots_.begin() + (slot - this->slots_.data()));
  this->set_configured_(removed, false);
  this->dirty_ = true;
  return "";
}

std::vector<MeterConfig> MeterEngine::configs() const {
  std::vector<MeterConfig> out;
  out.reserve(this->slots_.size());
  for (const auto &s : this->slots_)
    out.push_back(s.state.cfg);
  return out;
}

const MeterState *MeterEngine::find(const std::string &id) const {
  Slot *slot = const_cast<MeterEngine *>(this)->find_(id);
  return slot != nullptr ? &slot->state : nullptr;
}

bool MeterEngine::seed_filter(const std::string &id, const std::string &unit, const Reading &ref) {
  Slot *slot = this->find_(id);
  if (slot == nullptr)
    return false;
  filter_seed(slot->state.filter, unit, ref);
  return true;
}

bool MeterEngine::take_dirty() {
  const bool d = this->dirty_;
  this->dirty_ = false;
  return d;
}

const MeterState *MeterEngine::handle_frame(std::vector<uint8_t> &frame, int rssi, uint32_t now_s) {
  this->frames_total_++;
  this->last_rssi_ = rssi;

  // false: bez tekstowych opisów bajtów (explanations), których wmbox nie używa; adresy, nagłówek i
  // pola szyfrowania wypełniają się tak samo, a każda ramka zajmuje mniej sterty
  Telegram hdr(false);
  std::vector<uchar> copy(frame.begin(), frame.end());
  if (frame.size() < 10 || !hdr.parseHeader(copy) || hdr.addresses.empty())
    return nullptr;
  const std::string id = hdr.addresses.back().id;
  int mfct, media, version;
  header_ids(hdr, mfct, media, version);

  // „Wykryte w pobliżu”
  Slot *slot = this->find_(id);
  auto it = std::find_if(this->nearby_.begin(), this->nearby_.end(), [&](const NearbyEntry &n) { return n.id == id; });
  if (it == this->nearby_.end()) {
    if (this->max_nearby_ > 0 && this->nearby_.size() >= this->max_nearby_) {
      auto oldest = std::min_element(this->nearby_.begin(), this->nearby_.end(),
                                     [](const NearbyEntry &a, const NearbyEntry &b) { return a.last_seen_s < b.last_seen_s; });
      this->nearby_.erase(oldest);
    }
    NearbyEntry n;
    n.id = id;
    this->nearby_.push_back(n);
    it = this->nearby_.end() - 1;
  }
  it->mfct = manufacturerFlag(mfct);
  it->media = mediaTypeJSON(media, mfct);
  it->version = version;
  it->rssi = rssi;
  it->last_seen_s = now_s;
  it->count++;
  if (it->suggested.empty())
    it->suggested = detect_driver(hdr);
  it->encrypted = hdr.tpl_sec_mode != TPLSecurityMode::NoSecurity || hdr.ell_sec_mode != ELLSecurityMode::NoSecurity;
  it->configured = slot != nullptr;

  if (slot == nullptr)
    return nullptr;

  MeterState &st = slot->state;
  st.rssi = rssi;
  st.last_seen_s = now_s;
  st.telegrams++;

  if (slot->meter == nullptr && st.status == MeterStatus::NO_MEMORY) {
    this->create_meter_(*slot);  // ponowna próba: pamięć mogła się zwolnić
    if (slot->meter == nullptr)
      return &st;
  }
  if (slot->meter == nullptr) {
    if (st.cfg.driver != "auto" || !st.cfg.detected.empty())
      return &st;  // NO_DRIVER: sterownik nie dał się utworzyć
    const std::string d = detect_driver(hdr);
    if (d.empty()) {
      char buf[24];
      std::snprintf(buf, sizeof(buf), " / v0x%02x", version);
      st.status = MeterStatus::UNKNOWN_DRIVER;
      st.hint = manufacturerFlag(mfct) + " / " + mediaTypeJSON(media, mfct) + buf;
      st.analyze_hex = to_hex_upper(frame);
      return &st;
    }
    st.cfg.detected = d;
    st.hint.clear();
    st.analyze_hex.clear();
    this->dirty_ = true;
    this->create_meter_(*slot);
    if (slot->meter == nullptr)
      return &st;
  }

  AboutTelegram about("wmbox", rssi, FrameType::WMBUS);
  std::vector<Address> addresses;
  bool id_match = false;
  Telegram out(false);  // handleTelegram parsuje wtedy też bez opisów (patrz meters.h)
  bool ok = slot->meter->handleTelegram(about, frame, false, &addresses, &id_match, &out);  // ramka przez kopię

  // Zaszyfrowany licznik bez podanego klucza: spróbuj kluczy domyślnych. Po trafieniu klucz zostaje
  // zapisany jak zwykły klucz licznika (decyduje to tylko o tym, co odszyfrujemy — lista kandydatów nie wychodzi nigdzie).
  if (out.decryption_failed && this->auto_default_keys_ && st.cfg.key.empty())
    this->try_default_keys_(*slot, about, frame, addresses, id_match, out, ok);

  if (out.decryption_failed) {
    st.status = MeterStatus::DECRYPT_ERROR;
    st.fields_json.clear();
    st.main_name.clear();
    st.main_unit.clear();
    st.main_value = NAN;
    return &st;
  }
  if (!ok)
    return &st;

  st.status = MeterStatus::OK;
  st.driver_in_use = slot->meter->driverName().str();
  int omfct, omedia, over;
  header_ids(out, omfct, omedia, over);
  st.media = mediaTypeJSON(omedia, omfct);

  std::string json;
  slot->meter->printMeter(&out, nullptr, nullptr, '\t', &json, nullptr, nullptr, nullptr, false);
  st.fields_json = json;

  // wartość główna: pierwsze pole licznikowe "total*" bez taryfy; inaczej pierwsze skończone pole licznikowe
  FieldInfo *best = nullptr, *fallback = nullptr;
  double best_v = NAN, fallback_v = NAN;
  for (FieldInfo &fi : slot->meter->fieldInfos()) {
    if (!is_counter_quantity(fi.xuantity()))
      continue;
    const double v = slot->meter->getNumericValue(&fi, fi.displayUnit());
    if (!std::isfinite(v))
      continue;
    const std::string name = fi.vname();
    if (fallback == nullptr) {
      fallback = &fi;
      fallback_v = v;
    }
    if (name.rfind("total", 0) == 0 && name.find("tariff") == std::string::npos) {
      best = &fi;
      best_v = v;
      break;
    }
  }
  if (best == nullptr) {
    best = fallback;
    best_v = fallback_v;
  }
  if (best != nullptr) {
    st.main_unit = unitToStringLowerCase(best->displayUnit());
    st.main_name = best->vname() + "_" + st.main_unit;
    // strefy: <pole główne>_tariff_1/_2 w tej samej jednostce (getNumericValue(vname) obejmuje też pola
    // z szablonu {tariff_counter}, zapisywane pod rozwiniętą nazwą)
    const Reading raw{best_v, slot->meter->getNumericValue(best->vname() + "_tariff_1", best->displayUnit()),
                      slot->meter->getNumericValue(best->vname() + "_tariff_2", best->displayUnit())};
    st.tracked = filter_apply(st.filter, st.main_unit, raw);
    st.main_value = st.tracked[0];
  } else {
    st.main_name.clear();
    st.main_unit.clear();
    st.main_value = NAN;
  }
  return &st;
}

bool MeterEngine::try_default_keys_(Slot &slot, AboutTelegram &about, std::vector<uint8_t> &frame,
                                    std::vector<Address> &addresses, bool &id_match, Telegram &out, bool &ok) {
  MeterKeys *mk = slot.meter->meterKeys();

  std::vector<std::vector<uint8_t>> cands;
  for (const auto &hexk : this->extra_key_candidates_) {  // najpierw kandydaci z testów
    std::vector<uint8_t> b;
    if (hex_to_key(hexk, b))
      cands.push_back(std::move(b));
  }
  for (auto &c : default_key_candidates(slot.state.cfg.id))
    cands.push_back(std::move(c));

  for (auto &cand : cands) {
    mk->confidentiality_key = cand;
    Telegram retry(false);
    const bool rok = slot.meter->handleTelegram(about, frame, false, &addresses, &id_match, &retry);
    if (rok && !retry.decryption_failed) {
      out = std::move(retry);
      ok = rok;
      slot.state.cfg.key = to_hex_upper(cand);
      slot.state.key_auto = true;
      this->dirty_ = true;
      return true;
    }
  }
  mk->confidentiality_key.clear();  // nic nie zadziałało: licznik zostaje bez klucza
  return false;
}

}  // namespace esphome::wmbox
