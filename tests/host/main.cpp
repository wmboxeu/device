#include "check.h"

#include <cstdio>

static const char *tests_word(size_t n) {
  if (n == 1)
    return "test";
  const size_t last = n % 10, last2 = n % 100;
  if (last >= 2 && last <= 4 && !(last2 >= 12 && last2 <= 14))
    return "testy";
  return "testów";
}

int main() {
  for (const auto &t : check::registry()) {
    check::current() = t.name;
    t.fn();
  }
  const size_t n = check::registry().size();
  if (check::failures() > 0) {
    std::printf("BŁĄD: %d niezgodności w %zu %s\n", check::failures(), n, tests_word(n));
    return 1;
  }
  std::printf("OK %zu %s\n", n, tests_word(n));
  return 0;
}
