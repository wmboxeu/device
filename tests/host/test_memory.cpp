// Strażnik pamięci: licznik wmbusmeters zajmuje do ~25 kB (host) – brak pamięci nie może zawiesić urządzenia.
#include "check.h"
#include "frames.h"
#include "meter_engine.h"
#include "views.h"

using namespace esphome::wmbox;

static size_t g_free = 0;
static size_t probe() { return g_free; }
static const size_t RESERVE = 48 * 1024;

TEST(memory_low_add_refused) {
  MeterEngine e(16, 32);
  g_free = 10000;
  e.set_memory_guard(probe, RESERVE);
  CHECK_EQ(e.add({"20202020", "", "", "apator162", ""}), "Za mało pamięci na kolejny licznik.");
  CHECK_EQ(e.meter_count(), static_cast<size_t>(0));
  CHECK(!e.take_dirty());
}

TEST(memory_enough_add_and_decode) {
  MeterEngine e(16, 32);
  g_free = 200000;
  e.set_memory_guard(probe, RESERVE);
  CHECK_EQ(e.add({"20202020", "", "", "apator162", ""}), "");
  auto f = hex(APATOR162_FRAME);
  auto *m = e.handle_frame(f, -70, 100);
  CHECK(m != nullptr);
  if (m != nullptr)
    CHECK_EQ(std::string(status_name(m->status)), "ok");
}

TEST(memory_low_at_load_marks_no_memory_then_recovers) {
  MeterEngine e(16, 32);
  g_free = 10000;
  e.set_memory_guard(probe, RESERVE);
  e.load({{"20202020", "", "", "apator162", ""}});
  CHECK_EQ(e.meter_count(), static_cast<size_t>(1));
  CHECK_EQ(std::string(status_name(e.meter(0).status)), "no_memory");

  auto f = hex(APATOR162_FRAME);
  auto *m = e.handle_frame(f, -70, 100);  // nadal za mało: bez awarii, bez obiektu
  CHECK(m != nullptr);
  if (m != nullptr)
    CHECK_EQ(std::string(status_name(m->status)), "no_memory");

  g_free = 200000;  // pamięć się zwolniła: następna ramka tworzy licznik
  auto f2 = hex(APATOR162_FRAME);
  m = e.handle_frame(f2, -70, 110);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "ok");
  CHECK_NEAR(m->main_value, 3.843, 1e-6);
}

TEST(memory_low_on_auto_detection_marks_no_memory) {
  MeterEngine e(16, 32);
  g_free = 200000;
  e.set_memory_guard(probe, RESERVE);
  CHECK_EQ(e.add({"20202020", "", "", "auto", ""}), "");
  g_free = 10000;
  auto f = hex(APATOR162_FRAME);
  auto *m = e.handle_frame(f, -70, 100);
  CHECK(m != nullptr);
  if (m == nullptr)
    return;
  CHECK_EQ(std::string(status_name(m->status)), "no_memory");
  CHECK_EQ(m->cfg.detected, "apator162");  // zapamiętany, ponowna próba bez wykrywania
}

TEST(no_memory_status_texts) {
  MeterState m;
  m.cfg.id = "20202020";
  m.status = MeterStatus::NO_MEMORY;
  CHECK_EQ(std::string(status_name(m.status)), "no_memory");
  CHECK_EQ(oled_card(m, 0).status, "brak RAM");
}
