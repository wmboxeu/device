// Atrapa esphome/core/log.h dla testów na hoście.
// Biblioteka wmbusmeters (wmbus_common/util.h) loguje przez esph_log_*.
// Komunikaty są wypisywane tylko przy zmiennej środowiskowej WMBOX_TEST_LOG=1.
#pragma once

#include <cstdio>
#include <cstdlib>

namespace wmbox_test_log {
inline bool enabled() {
  static const bool on = std::getenv("WMBOX_TEST_LOG") != nullptr;
  return on;
}
}  // namespace wmbox_test_log

#define WMBOX_TEST_LOG_(level, tag, ...) \
  do { \
    if (wmbox_test_log::enabled()) { \
      std::fprintf(stderr, "[%s][%s] ", level, tag); \
      std::fprintf(stderr, __VA_ARGS__); \
      std::fputc('\n', stderr); \
    } \
  } while (0)

#define ESP_LOGE(tag, ...) WMBOX_TEST_LOG_("E", tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) WMBOX_TEST_LOG_("W", tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) WMBOX_TEST_LOG_("I", tag, __VA_ARGS__)
#define ESP_LOGD(tag, ...) WMBOX_TEST_LOG_("D", tag, __VA_ARGS__)
#define ESP_LOGV(tag, ...) ((void) 0)
#define ESP_LOGVV(tag, ...) ((void) 0)
#define ESP_LOGCONFIG(tag, ...) ((void) 0)

#define esph_log_e(tag, ...) ESP_LOGE(tag, __VA_ARGS__)
#define esph_log_w(tag, ...) ESP_LOGW(tag, __VA_ARGS__)
#define esph_log_i(tag, ...) ESP_LOGI(tag, __VA_ARGS__)
#define esph_log_d(tag, ...) ((void) 0)
#define esph_log_v(tag, ...) ((void) 0)
