// The flat-battery guard's decisions (core/modules/power_rules.h).
//   g++ -std=c++17 -I firmware/core/modules firmware/tests/power_rules_test.cpp && ./a.out
#include "power_rules.h"
#include <cstdio>
using namespace noirapp::power;
int fails = 0;
void check(bool got, bool want, const char *what) { if (got != want) { fails++; std::printf("FAIL %s\n", what); } else std::printf("ok   %s\n", what); }
int main() {
  check(is_low(4, 3.50f, false), true, "4% 3.50V not charging -> low");
  check(is_low(4, 3.50f, true), false, "charging -> never low");
  check(is_low(4, 3.70f, false), false, "4% but 3.70V (odd %) -> not low");
  check(is_low(0, -1.0f, false), false, "voltage unknown -> not low");
  check(is_low(-1, 3.4f, false), false, "% unknown -> not low");
  check(is_low(20, 3.50f, false), false, "20% -> not low");
  check(may_start(4, 3.50f, 0.0f), false, "woke at 4% 3.50V not charging -> sleep on");
  check(may_start(4, 3.50f, 2.3f), true, "charging -> start");
  check(may_start(8, 3.62f, 0.0f), true, "8% -> start");
  check(may_start(5, 3.70f, 0.0f), true, "3.70V -> start");
  check(may_start(6, 3.62f, 0.4f), false, "tiny rate (noise) -> sleep on");
  std::printf("%s\n", fails ? "FAILED" : "all passed");
  return fails;
}
