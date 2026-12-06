// Battery % from the voltage (components/max17048/battery_level.h).
//   g++ -std=c++17 -I firmware/components/max17048 firmware/tests/battery_level_test.cpp && ./a.out
#include "battery_level.h"
#include <cstdio>
using namespace esphome::max17048;
int fails = 0;
void check(bool ok, const char *what) { if (!ok) fails++; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); }
int main() {
  check(pct_from_volt(4.15f) == 100.0f, "4.15 V -> 100%");
  check(pct_from_volt(3.30f) == 0.0f, "3.30 V -> 0%");
  check(pct_from_volt(3.67f) > 20.0f && pct_from_volt(3.67f) < 30.0f, "3.67 V -> 20-30% (the gauge said 8%)");
  check(pct_from_volt(3.95f) > 80.0f && pct_from_volt(3.95f) < 90.0f, "3.95 V -> 80-90%");
  check(!agree(0.0f, 0.0f), "0 V -> dropped");
  check(!agree(2.4f, 2.4f), "2.4 V -> dropped");
  check(!agree(3.70f, 3.90f), "two reads far apart -> dropped");
  check(agree(3.70f, 3.71f), "two close reads -> used");
  Level l;
  l.add(3.95f);
  check(l.pct > 80.0f && l.pct < 90.0f, "first reading sets the % straight away");
  const float before = l.pct;
  l.add(3.40f);   // one sag (Wi-Fi burst): the median of 3.95 / 3.40 still moves, but the % only one step
  check(before - l.pct <= STEP + 0.001f, "a sudden drop moves the % at most one step");
  for (int i = 0; i < 5; i++) l.add(3.95f);
  check(l.volt == 3.95f, "median ignores the single sag");
  Level d;
  for (int i = 0; i < 200; i++) d.add(3.67f);
  check(d.pct > 20.0f && d.pct < 30.0f, "steady 3.67 V settles at 20-30%");
  std::printf("%s\n", fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
