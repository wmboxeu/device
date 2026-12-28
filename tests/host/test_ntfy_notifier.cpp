#include <cmath>

#include "check.h"
#include "map_store.h"
#include "ntfy_notifier.h"

using namespace esphome::wmbox;

namespace {

constexpr uint32_t SEC = 1000, MIN = 60 * SEC, HOUR = 60 * MIN;
const char *const WATER = "11111111";
const NtfyClock NO_CLOCK{};

NtfyConfigInput enabled_input() {
  NtfyConfigInput in;
  in.enabled = true;
  in.topic = "dom";
  return in;
}

NtfyRule silent_rule(uint16_t hours) {
  NtfyRule r;
  r.kind = RuleKind::SILENT;
  r.hours = hours;
  return r;
}

// powiadomienie ciszy dla licznika WATER po hours godzinach od startu
void setup(NtfyNotifier &n, uint16_t hours = 1) {
  n.restore();
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "");
  CHECK_EQ(n.save_rules({silent_rule(hours)}, {WATER}), "");
  n.set_meters({{WATER, "Woda", "m3", "water"}}, 0);
}

const NtfyResult OK{NtfyError::NONE, 200};

}  // namespace

TEST(ntfy_notifier_restore_defaults_and_saved) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  CHECK(!n.config().enabled);
  CHECK(n.rules().empty());
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "");
  CHECK_EQ(n.save_rules({silent_rule(3)}, {WATER}), "");
  NtfyTexts en;
  CHECK_EQ(apply_ntfy_texts("en", ".", {{"test", "It works."}}, en), "");
  CHECK_EQ(n.save_config(enabled_input(), &en), "");
  CHECK_EQ(store.saves_by_key["nt_cfg"], 2);
  CHECK_EQ(store.saves_by_key["nt_rules"], 1);
  CHECK_EQ(store.saves_by_key["nt_texts"], 1);

  NtfyNotifier m(store);
  m.restore();
  CHECK(m.config().enabled);
  CHECK_EQ(m.config().topic, "dom");
  CHECK_EQ(m.rules().size(), 1u);
  CHECK_EQ(m.rules()[0].uid, 1);
  CHECK_EQ(m.texts().lang, "en");

  store.data["nt_rules"] = {1, 2, 3};  // nieczytelny blob: bez reguł
  NtfyNotifier bad(store);
  bad.restore();
  CHECK(bad.rules().empty());
}

TEST(ntfy_notifier_save_errors_do_not_persist) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  NtfyConfigInput in = enabled_input();
  in.topic = "";
  CHECK_EQ(n.save_config(in, nullptr), "Podaj temat ntfy.");
  NtfyRule r = silent_rule(0);
  CHECK_EQ(n.save_rules({r}, {WATER}), "Czas bez telegramów: od 1 do 168 godzin.");
  CHECK_EQ(store.saves, 0);
  store.fail_saves = true;
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "Nie udało się zapisać ustawień.");
  CHECK(!n.config().enabled);
  CHECK_EQ(n.save_rules({silent_rule(2)}, {WATER}), "Nie udało się zapisać ustawień.");
  CHECK(n.rules().empty());
}

TEST(ntfy_notifier_sends_queue_in_order) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  NtfyRequest req;
  CHECK(!n.next(0, false, req));
  n.tick(HOUR, NO_CLOCK);
  CHECK_EQ(n.queued(), 1u);
  CHECK(n.next(HOUR, false, req));
  CHECK_EQ(req.url, "https://ntfy.sh/");
  CHECK(req.body.find("\"message\":\"Woda: brak telegramów od 1 h.\"") != std::string::npos);
  CHECK(!n.next(HOUR, false, req));  // jedno zapytanie naraz
  n.on_result(OK, HOUR + SEC);
  CHECK_EQ(n.queued(), 0u);
  CHECK_EQ(n.status().sent, 1u);
  CHECK(n.status().sent_any);
  CHECK_EQ(n.status().last_sent_ms, HOUR + SEC);
  CHECK_EQ(n.status().error, "");
}

TEST(ntfy_notifier_disabled_queues_nothing) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  NtfyConfigInput off;
  CHECK_EQ(n.save_config(off, nullptr), "");
  n.tick(HOUR, NO_CLOCK);
  CHECK_EQ(n.queued(), 0u);
  CHECK_EQ(n.send_test(HOUR), "Włącz powiadomienia i zapisz ustawienia.");
}

TEST(ntfy_notifier_enable_announces_ongoing) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  NtfyConfigInput off;
  off.topic = "dom";
  CHECK_EQ(n.save_config(off, nullptr), "");
  n.tick(HOUR, NO_CLOCK);
  CHECK_EQ(n.queued(), 0u);
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "");
  n.tick(HOUR + SEC, NO_CLOCK);
  CHECK_EQ(n.queued(), 1u);  // po włączeniu trwający stan jest ogłaszany
}

TEST(ntfy_notifier_retry_backoff) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  n.tick(HOUR, NO_CLOCK);
  NtfyRequest req;
  CHECK(n.next(HOUR, false, req));
  n.on_result(NtfyResult{NtfyError::CONNECT, 0}, HOUR);
  CHECK_EQ(n.status().error, "brak połączenia z serwerem");
  CHECK_EQ(n.queued(), 1u);
  CHECK(!n.next(HOUR + 29 * SEC, false, req));
  CHECK(n.next(HOUR + 30 * SEC, false, req));  // po 30 s
  n.on_result(NtfyResult{NtfyError::NONE, 502}, HOUR + 30 * SEC);
  CHECK_EQ(n.status().error, "błąd serwera (502)");
  CHECK(!n.next(HOUR + 30 * SEC + 2 * MIN - SEC, false, req));
  CHECK(n.next(HOUR + 30 * SEC + 2 * MIN, false, req));  // potem 2 min
  n.on_result(OK, HOUR + 3 * MIN);
  CHECK_EQ(n.status().error, "");
  CHECK_EQ(n.queued(), 0u);
}

TEST(ntfy_notifier_rejected_and_limited) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  NtfyRequest req;
  CHECK_EQ(n.send_test(0), "");
  CHECK(n.next(0, false, req));
  CHECK(req.body.find("\"title\":\"Test powiadomień\"") != std::string::npos);
  n.on_result(NtfyResult{NtfyError::NONE, 403}, SEC);
  CHECK_EQ(n.queued(), 0u);  // odrzucona: bez ponawiania
  CHECK_EQ(n.status().dropped, 1u);
  CHECK_EQ(n.status().error, "złe hasło lub brak uprawnień");
  CHECK_EQ(n.send_test(2 * SEC), "");
  CHECK(n.next(2 * SEC, false, req));
  n.on_result(NtfyResult{NtfyError::NONE, 429}, 2 * SEC);
  CHECK(!n.next(2 * SEC + 9 * MIN, false, req));
  CHECK(n.next(2 * SEC + 10 * MIN, false, req));  // limit serwera: 10 min przerwy
}

TEST(ntfy_notifier_memory_error_waits_without_attempt) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  CHECK_EQ(n.send_test(0), "");
  NtfyRequest req;
  for (int i = 0; i < 20; i++) {
    CHECK(n.next(i * MIN, false, req));
    n.on_result(NtfyResult{NtfyError::MEMORY, 0}, i * MIN);
  }
  CHECK_EQ(n.queued(), 1u);  // brak pamięci nie zużywa prób
  CHECK_EQ(n.status().error, "za mało pamięci");
}

TEST(ntfy_notifier_drops_old_messages) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  CHECK_EQ(n.send_test(0), "");
  NtfyRequest req;
  CHECK(!n.next(13 * HOUR, false, req));  // po 12 h nieaktualne
  CHECK_EQ(n.queued(), 0u);
  CHECK_EQ(n.status().dropped, 1u);
}

TEST(ntfy_notifier_queue_limit_drops_oldest) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  for (size_t i = 0; i < NTFY_QUEUE_MAX + 2; i++)
    CHECK_EQ(n.send_test(static_cast<uint32_t>(i) * SEC), "");
  CHECK_EQ(n.queued(), NTFY_QUEUE_MAX);
  CHECK_EQ(n.status().dropped, 2u);
}

TEST(ntfy_notifier_rate_limit) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  NtfyRequest req;
  uint32_t t = 0;
  for (size_t i = 0; i < NTFY_RATE_MAX; i++) {
    CHECK_EQ(n.send_test(t), "");
    CHECK(n.next(t, false, req));
    n.on_result(OK, t);
    t += MIN;
  }
  CHECK_EQ(n.send_test(t), "");
  CHECK(!n.next(t, false, req));  // 20 w ostatniej godzinie
  CHECK(n.next(HOUR, false, req));  // najstarsza wysyłka wypadła z okna
}

TEST(ntfy_notifier_quiet_hours_and_click) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  NtfyConfigInput in = enabled_input();
  in.quiet = true;
  in.quiet_from = 22 * 60;
  in.quiet_to = 7 * 60;
  CHECK_EQ(n.save_config(in, nullptr), "");
  CHECK(n.quiet_now(NtfyClock{true, 100, 3, 23 * 60}));
  CHECK(!n.quiet_now(NtfyClock{true, 100, 3, 12 * 60}));
  CHECK(!n.quiet_now(NO_CLOCK));  // bez czasu: zwykły priorytet
  n.set_click("http://192.168.1.5/");
  CHECK_EQ(n.send_test(0), "");
  NtfyRequest req;
  CHECK(n.next(0, true, req));
  CHECK(req.body.find("\"priority\":2") != std::string::npos);
  CHECK(req.body.find("\"click\":\"http://192.168.1.5/\"") != std::string::npos);
}

TEST(ntfy_notifier_persists_memory) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "");
  NtfyRule u;
  u.kind = RuleKind::UPDATE;
  CHECK_EQ(n.save_rules({u}, {}), "");
  n.on_update("2.0.0", "1.0.0");
  CHECK_EQ(n.queued(), 1u);
  CHECK_EQ(store.saves_by_key["nt_state"], 1);
  NtfyNotifier m(store);
  m.restore();
  m.on_update("2.0.0", "1.0.0");
  CHECK_EQ(m.queued(), 0u);  // ta wersja już była ogłoszona
}

TEST(ntfy_notifier_meter_rename_and_remove) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  NtfyRule u;
  u.kind = RuleKind::USAGE;
  u.meter = WATER;
  u.high = 1;
  CHECK_EQ(n.save_rules({u, silent_rule(2)}, {WATER}), "");
  n.rename_meter(WATER, "33333333");
  CHECK_EQ(n.rules()[0].meter, "33333333");
  CHECK_EQ(store.saves_by_key["nt_rules"], 2);
  n.remove_meter("33333333");
  CHECK_EQ(n.rules().size(), 1u);  // została reguła „wszystkie liczniki”
  CHECK_EQ(store.saves_by_key["nt_rules"], 3);
  n.remove_meter("33333333");
  CHECK_EQ(store.saves_by_key["nt_rules"], 3);  // bez zmian: bez zapisu
}

TEST(ntfy_notifier_boot_waits_for_send) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "");
  NtfyRule b;
  b.kind = RuleKind::BOOT;
  CHECK_EQ(n.save_rules({b}, {}), "");
  n.on_boot(BootReason::BROWNOUT);
  CHECK_EQ(n.queued(), 1u);
  NtfyRequest req;
  CHECK(n.next(5 * MIN, false, req));
  CHECK(req.body.find("spadek napięcia zasilania") != std::string::npos);
}

TEST(ntfy_notifier_discard) {
  MapStore store;
  NtfyNotifier n(store);
  setup(n);
  CHECK_EQ(n.send_test(0), "");
  n.discard();
  NtfyRequest req;
  CHECK(!n.next(0, false, req));
  const int saves = store.saves;
  n.rename_meter(WATER, "33333333");
  CHECK_EQ(store.saves, saves);  // po kasowaniu konfiguracji bez zapisów
}

TEST(ntfy_notifier_rename_keeps_fired_periods) {
  MapStore store;
  NtfyNotifier n(store);
  n.restore();
  CHECK_EQ(n.save_config(enabled_input(), nullptr), "");
  NtfyRule u;
  u.kind = RuleKind::USAGE;
  u.meter = WATER;
  u.period = UsagePeriod::DAY;
  u.high = 1;
  CHECK_EQ(n.save_rules({u}, {WATER}), "");
  n.set_meters({{WATER, "Woda", "m3", "water"}}, 0);
  NtfyTelegram t;
  t.id = WATER;
  t.main = 5;
  t.today = 2;
  const NtfyClock c{true, 100, 3, 600};
  n.on_telegram(t, c, MIN);
  CHECK_EQ(n.queued(), 1u);
  n.rename_meter(WATER, "33333333");  // wymiana licznika: reguła i jej wysłane okresy idą za nim
  n.set_meters({{"33333333", "Woda", "m3", "water"}}, 2 * MIN);
  t.id = "33333333";
  n.on_telegram(t, c, 3 * MIN);
  CHECK_EQ(n.queued(), 1u);  // ten sam dzień: bez drugiego powiadomienia
}
