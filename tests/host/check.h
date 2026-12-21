// Minimalny harness testów na hoście: TEST, CHECK, CHECK_EQ, CHECK_NEAR.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace check {

struct Test {
  const char *name;
  void (*fn)();
};

inline std::vector<Test> &registry() {
  static std::vector<Test> tests;
  return tests;
}
inline int &failures() {
  static int count = 0;
  return count;
}
inline const char *&current() {
  static const char *name = "";
  return name;
}

struct Registrar {
  Registrar(const char *name, void (*fn)()) { registry().push_back({name, fn}); }
};

template<typename T> std::string show(const T &v) {
  std::ostringstream out;
  out << v;
  return out.str();
}
inline std::string show(const std::string &v) { return "\"" + v + "\""; }
inline std::string show(const char *v) { return v ? "\"" + std::string(v) + "\"" : "null"; }
inline std::string show(char *v) { return show(static_cast<const char *>(v)); }
inline std::string show(uint8_t v) { return std::to_string(static_cast<int>(v)); }
inline std::string show(bool v) { return v ? "true" : "false"; }

inline void fail(const char *file, int line, const std::string &msg) {
  failures()++;
  std::fprintf(stderr, "FAIL %s (%s:%d): %s\n", current(), file, line, msg.c_str());
}

}  // namespace check

#define TEST(name) \
  static void test_##name(); \
  static check::Registrar registrar_##name(#name, test_##name); \
  static void test_##name()

#define CHECK(expr) \
  do { \
    if (!(expr)) \
      check::fail(__FILE__, __LINE__, "CHECK(" #expr ")"); \
  } while (0)

#define CHECK_EQ(a, b) \
  do { \
    auto check_a_ = (a); \
    auto check_b_ = (b); \
    if (!(check_a_ == check_b_)) \
      check::fail(__FILE__, __LINE__, \
                  "CHECK_EQ(" #a ", " #b "): " + check::show(check_a_) + " != " + check::show(check_b_)); \
  } while (0)

#define CHECK_NEAR(a, b, eps) \
  do { \
    double check_a_ = (a); \
    double check_b_ = (b); \
    if (!(std::fabs(check_a_ - check_b_) <= (eps))) \
      check::fail(__FILE__, __LINE__, \
                  "CHECK_NEAR(" #a ", " #b "): " + check::show(check_a_) + " != " + check::show(check_b_)); \
  } while (0)
