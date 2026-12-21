#include "history.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace esphome::wmbox {

namespace {

constexpr size_t MAX_UNIT_BYTES = 15;

void put_u32(std::vector<uint8_t> &out, uint32_t v) {
  for (int i = 0; i < 4; i++)
    out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void put_f32(std::vector<uint8_t> &out, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  put_u32(out, v);
}

struct Reader {
  const uint8_t *p;
  size_t left;
  bool ok{true};
  uint32_t u32() {
    if (left < 4) {
      ok = false;
      return 0;
    }
    uint32_t v = 0;
    for (int i = 0; i < 4; i++)
      v |= static_cast<uint32_t>(p[i]) << (8 * i);
    p += 4;
    left -= 4;
    return v;
  }
  float f32() {
    const uint32_t v = u32();
    float f;
    std::memcpy(&f, &v, 4);
    return f;
  }
};

// Usuwa najstarsze wpisy ponad pojemność; ostatni usunięty zostaje bazą.
void trim_front(Series &s, size_t cap) {
  if (s.states.size() <= cap)
    return;
  const size_t drop = s.states.size() - cap;
  s.base = s.states[drop - 1];
  s.states.erase(s.states.begin(), s.states.begin() + static_cast<std::ptrdiff_t>(drop));
  s.first += static_cast<int32_t>(drop);
}

bool finite(float v) { return std::isfinite(v); }

}  // namespace

Triple to_triple(const Reading &r) {
  return {static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2])};
}

// Howard Hinnant, „chrono-compatible low-level date algorithms”
int32_t day_number(int year, int month, int day) {
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const int yoe = year - era * 400;
  const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

void civil_from_days(int32_t dn, int &year, int &month, int &day) {
  const int32_t z = dn + 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int32_t doe = z - era * 146097;
  const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int32_t mp = (5 * doy + 2) / 153;
  day = doy - (153 * mp + 2) / 5 + 1;
  month = mp < 10 ? mp + 3 : mp - 9;
  year = yoe + era * 400 + (month <= 2);
}

int32_t month_of_day(int32_t dn) {
  int y, m, d;
  civil_from_days(dn, y, m, d);
  return month_number(y, m);
}

std::string period_label(int32_t period, bool months) {
  char buf[40];  // zapas na każdą wartość int (bez ostrzeżeń -Wformat-truncation)
  if (months) {
    const int32_t y = period >= 0 ? period / 12 : (period - 11) / 12;
    std::snprintf(buf, sizeof(buf), "%04d-%02d", static_cast<int>(y), static_cast<int>(period - y * 12 + 1));
  } else {
    int y, m, d;
    civil_from_days(period, y, m, d);
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
  }
  return buf;
}

bool parse_yyyymmdd(int32_t v, int32_t &dn) {
  const int y = v / 10000, m = v / 100 % 100, d = v % 100;
  if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1)
    return false;
  const int32_t n = day_number(y, m, d);
  int yy, mm, dd;
  civil_from_days(n, yy, mm, dd);
  if (yy != y || mm != m || dd != d)
    return false;  // np. 30 lutego
  dn = n;
  return true;
}

bool parse_yyyymm(int32_t v, int32_t &mn) {
  const int y = v / 100, m = v % 100;
  if (y < 2000 || y > 2100 || m < 1 || m > 12)
    return false;
  mn = month_number(y, m);
  return true;
}

void series_put(Series &s, int32_t period, const Triple &v, size_t cap) {
  if (cap == 0)
    return;
  if (s.states.empty()) {
    s.first = period;
    s.states.push_back(v);
    return;
  }
  if (period < s.first)
    return;
  if (period < s.end()) {
    s.states[period - s.first] = v;
    return;
  }
  if (static_cast<int64_t>(period) - static_cast<int64_t>(cap) >= s.end()) {
    // skok dalej niż pojemność: nic ze starej serii by nie zostało
    s.states.clear();
    s.base = nan_triple();
    s.first = period;
    s.states.push_back(v);
    return;
  }
  while (s.end() < period)
    s.states.push_back(nan_triple());
  s.states.push_back(v);
  trim_front(s, cap);
}

std::vector<uint8_t> encode_series(const Series &s) {
  std::vector<uint8_t> out;
  const std::string unit = s.unit.substr(0, MAX_UNIT_BYTES);
  out.reserve(2 + unit.size() + 22 + s.states.size() * 12);
  out.push_back(HISTORY_FORMAT_VERSION);
  out.push_back(static_cast<uint8_t>(unit.size()));
  out.insert(out.end(), unit.begin(), unit.end());
  put_u32(out, static_cast<uint32_t>(s.first));
  for (float f : s.base)
    put_f32(out, f);
  put_u32(out, static_cast<uint32_t>(s.cut));
  const uint16_t count = static_cast<uint16_t>(s.states.size());
  out.push_back(static_cast<uint8_t>(count));
  out.push_back(static_cast<uint8_t>(count >> 8));
  for (const Triple &t : s.states) {
    for (float f : t)
      put_f32(out, f);
  }
  return out;
}

bool decode_series(const uint8_t *data, size_t len, size_t cap, Series &out) {
  if (data == nullptr || len < 2 || data[0] != HISTORY_FORMAT_VERSION)
    return false;
  const size_t unit_len = data[1];
  if (unit_len > MAX_UNIT_BYTES || len < 2 + unit_len + 22)
    return false;
  Series s;
  s.unit.assign(reinterpret_cast<const char *>(data + 2), unit_len);
  Reader r{data + 2 + unit_len, len - 2 - unit_len};
  s.first = static_cast<int32_t>(r.u32());
  for (float &f : s.base)
    f = r.f32();
  s.cut = static_cast<int32_t>(r.u32());
  if (!r.ok || r.left < 2)
    return false;
  const size_t count = r.p[0] | (r.p[1] << 8);
  r.p += 2;
  r.left -= 2;
  if (count > cap || r.left != count * 12)
    return false;
  s.states.resize(count);
  for (Triple &t : s.states) {
    for (float &f : t)
      f = r.f32();
  }
  if (!r.ok)
    return false;
  out = std::move(s);
  return true;
}

Series merge_older(const Series &older, const Series &fresh, size_t cap) {
  if (fresh.empty()) {
    Series r = older;
    if (!fresh.unit.empty())
      r.unit = fresh.unit;
    if (fresh.cut != NO_CUT)
      r.cut = fresh.cut;
    trim_front(r, cap);
    return r;
  }
  // zostają tylko okresy, które zmieszczą się w pojemności razem ze świeżą serią
  const int32_t start = std::max<int64_t>(older.first, static_cast<int64_t>(fresh.end()) - static_cast<int64_t>(cap));
  if (older.empty() || start >= fresh.first)
    return fresh;
  Series r;
  r.unit = fresh.unit.empty() ? older.unit : fresh.unit;
  r.cut = fresh.cut;
  r.first = start;
  if (start == older.first)
    r.base = older.base;
  else if (start - 1 < older.end())
    r.base = older.states[start - 1 - older.first];
  for (int32_t p = start; p < fresh.first; p++)
    r.states.push_back(p < older.end() ? older.states[p - older.first] : nan_triple());
  r.states.insert(r.states.end(), fresh.states.begin(), fresh.states.end());
  trim_front(r, cap);
  return r;
}

std::vector<UsageRow> usage_rows(const Series &s) {
  std::vector<UsageRow> rows;
  rows.reserve(s.states.size());
  Reading ref = no_reading();
  std::array<int32_t, 3> ref_period{};
  if (static_cast<int64_t>(s.first) - 1 >= s.cut) {
    for (size_t i = 0; i < 3; i++) {
      if (finite(s.base[i])) {
        ref[i] = s.base[i];
        ref_period[i] = s.first - 1;
      }
    }
  }
  for (size_t j = 0; j < s.states.size(); j++) {
    const int32_t d = s.first + static_cast<int32_t>(j);
    if (d == s.cut)
      ref = no_reading();  // stany sprzed cięcia należą do poprzedniego licznika
    UsageRow row{d, s.states[j], no_reading(), -1};
    for (size_t i = 0; i < 3; i++) {
      const float st = s.states[j][i];
      if (!finite(st))
        continue;
      if (!std::isnan(ref[i])) {
        const double diff = static_cast<double>(st) - ref[i];
        if (diff >= 0) {
          row.use[i] = diff;
          if (i == 0 && ref_period[0] < d - 1)
            row.since = ref_period[0] + 1;
        }
      }
      ref[i] = st;
      ref_period[i] = d;
    }
    rows.push_back(row);
  }
  return rows;
}

OpenUsage open_usage(const Series &s, int32_t period, const Triple &last, const Triple &first_reading) {
  OpenUsage out{no_reading(), -1};
  for (size_t i = 0; i < 3; i++) {
    if (!finite(last[i]))
      continue;
    double ref = NAN;
    int32_t ref_period = period;
    for (size_t j = s.states.size(); j-- > 0;) {
      const int32_t p = s.first + static_cast<int32_t>(j);
      if (p >= period)
        continue;
      if (p < s.cut)
        break;
      if (finite(s.states[j][i])) {
        ref = s.states[j][i];
        ref_period = p;
        break;
      }
    }
    if (std::isnan(ref) && !s.empty() && finite(s.base[i]) && static_cast<int64_t>(s.first) - 1 >= s.cut &&
        s.first - 1 < period) {
      ref = s.base[i];
      ref_period = s.first - 1;
    }
    if (std::isnan(ref) && finite(first_reading[i]) && s.cut < period) {
      ref = first_reading[i];
      ref_period = period;  // odczyt z tego samego okresu
    }
    if (std::isnan(ref))
      continue;
    const double diff = static_cast<double>(last[i]) - ref;
    if (diff < 0)
      continue;
    out.use[i] = diff;
    if (i == 0 && ref_period < period - 1)
      out.since = ref_period + 1;
  }
  return out;
}

OpenRef open_ref(const Series &s, int32_t period) {
  OpenRef r;
  r.first_ok = s.cut < period;
  for (size_t i = 0; i < 3; i++) {
    for (size_t j = s.states.size(); j-- > 0;) {
      const int32_t p = s.first + static_cast<int32_t>(j);
      if (p >= period)
        continue;
      if (p < s.cut)
        break;
      if (finite(s.states[j][i])) {
        r.ref[i] = s.states[j][i];
        break;
      }
    }
    if (!finite(r.ref[i]) && !s.empty() && finite(s.base[i]) && static_cast<int64_t>(s.first) - 1 >= s.cut &&
        s.first - 1 < period)
      r.ref[i] = s.base[i];
  }
  return r;
}

Reading open_use(const OpenRef &r, const Triple &last, const Triple &first_reading) {
  Reading use = no_reading();
  for (size_t i = 0; i < 3; i++) {
    if (!finite(last[i]))
      continue;
    double ref = finite(r.ref[i]) ? static_cast<double>(r.ref[i]) : NAN;
    if (std::isnan(ref) && r.first_ok && finite(first_reading[i]))
      ref = first_reading[i];
    if (std::isnan(ref))
      continue;
    const double diff = static_cast<double>(last[i]) - ref;
    if (diff >= 0)
      use[i] = diff;
  }
  return use;
}

}  // namespace esphome::wmbox
