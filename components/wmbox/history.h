// Historia licznika: daty jako numery dni/miesięcy, seria stanów na koniec okresu, liczenie zużycia
// i zapis binarny serii. Czysty C++ (testowany na hoście).
//
// Seria trzyma stan licznika na koniec kolejnych okresów (bez dziur; NaN = brak odczytu). Zużycie liczy się
// z różnicy stanów, więc restart, dzień bez telegramu albo utrata ostatniej godziny przesuwa zużycie
// na następny okres, ale suma się zgadza.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "reading_filter.h"

namespace esphome::wmbox {

using Triple = std::array<float, 3>;  // [0] główna, [1] T1, [2] T2; NaN = brak

inline constexpr size_t DAYS_CAP = 366;
inline constexpr size_t MONTHS_CAP = 60;
inline constexpr int32_t NO_CUT = std::numeric_limits<int32_t>::min();
inline constexpr uint8_t HISTORY_FORMAT_VERSION = 1;

inline Triple nan_triple() {
  const float n = std::numeric_limits<float>::quiet_NaN();
  return {n, n, n};
}
Triple to_triple(const Reading &r);

// Numer dnia: dni od 1970-01-01 (kalendarz gregoriański). Numer miesiąca: rok * 12 + miesiąc - 1.
int32_t day_number(int year, int month, int day);
void civil_from_days(int32_t dn, int &year, int &month, int &day);
inline int32_t month_number(int year, int month) { return year * 12 + month - 1; }
int32_t month_of_day(int32_t dn);
std::string period_label(int32_t period, bool months);  // "2026-12-15" / "2026-11"
bool parse_yyyymmdd(int32_t v, int32_t &dn);            // false: niepoprawna data
bool parse_yyyymm(int32_t v, int32_t &mn);

struct Series {
  std::string unit;              // displayUnit pola głównego ("kwh", "m3"...); "" = pusta
  int32_t first{0};              // okres states[0]
  Triple base = nan_triple();    // stan na koniec okresu first-1 (NaN = nieznany)
  int32_t cut{NO_CUT};           // okresy < cut należą do poprzedniego licznika; zużycie okresu cut nieznane
  std::vector<Triple> states;    // kolejne okresy, najstarszy pierwszy
  bool empty() const { return this->states.empty(); }
  int32_t end() const { return this->first + static_cast<int32_t>(this->states.size()); }
};

// Zapis stanu okresu: nadpisuje istniejący, dopisuje z dopełnieniem NaN, starsze niż first pomija.
// Po przepełnieniu wypycha najstarsze (ostatni wypchnięty zostaje bazą).
void series_put(Series &s, int32_t period, const Triple &v, size_t cap);
std::vector<uint8_t> encode_series(const Series &s);
bool decode_series(const uint8_t *data, size_t len, size_t cap, Series &out);
// Starsza seria wypełnia tylko okresy sprzed pierwszego wpisu świeżej.
Series merge_older(const Series &older, const Series &fresh, size_t cap);

struct UsageRow {
  int32_t period;
  Triple state;
  Reading use;    // NaN = nieznane (brak odniesienia, brak stanu albo spadek)
  int32_t since;  // pierwszy okres objęty zużyciem, gdy więcej niż jeden; -1 gdy tylko ten okres
};
std::vector<UsageRow> usage_rows(const Series &s);

struct OpenUsage {
  Reading use;
  int32_t since;
};
// Zużycie otwartego okresu: last minus ostatni stan przed nim (albo pierwszy odczyt tego okresu).
OpenUsage open_usage(const Series &s, int32_t period, const Triple &last, const Triple &first_reading);

// Odniesienie otwartego okresu, liczone raz z serii (NVS), używane potem przy każdym odczycie bez NVS.
struct OpenRef {
  Triple ref = nan_triple();  // ostatni stan przed okresem albo baza serii; NaN = brak
  bool first_ok{true};        // s.cut < period: pierwszy odczyt okresu może być odniesieniem
};
OpenRef open_ref(const Series &s, int32_t period);
// == open_usage(s, period, last, first_reading).use dla r = open_ref(s, period)
Reading open_use(const OpenRef &r, const Triple &last, const Triple &first_reading);

}  // namespace esphome::wmbox
