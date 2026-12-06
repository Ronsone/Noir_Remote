#pragma once
// Battery % from the cell voltage - without any hardware (max17048.cpp uses it; tested on a PC:
//   g++ -std=c++17 -I firmware/components/max17048 firmware/tests/battery_level_test.cpp && ./a.out).
// Why: on the Rev6 the MAX17048's own estimate proved unreliable (history Dec 2026: it said 8 % at 3.65-3.70 V,
// restarted 100+ times a day and every restart re-estimated badly), while its voltage reading followed the cell
// smoothly. So the % comes from the voltage: odd readings dropped, a median over the last readings, and a % that
// moves at most a little per reading - it can't jump from 8 to 90 % and back any more.
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace esphome {
namespace max17048 {

static const float V_MIN = 3.0f, V_MAX = 4.35f;   // outside this a reading is wrong (a cell this low would be off)
static const float V_AGREE = 0.03f;               // two reads in a row must agree this close
static const float STEP = 1.0f;                   // the % moves at most this much per reading (10 s)

inline bool plausible(float v) { return v >= V_MIN && v <= V_MAX; }
inline bool agree(float a, float b) { return plausible(a) && plausible(b) && std::abs(a - b) <= V_AGREE; }

// Li-ion / LiPo while the remote runs (screen and Wi-Fi on pull it ~0.05 V below rest).
inline float pct_from_volt(float v) {
  static const float T[][2] = {{3.35f, 0}, {3.50f, 5},  {3.60f, 10}, {3.65f, 20}, {3.69f, 30}, {3.73f, 40},
                               {3.77f, 50}, {3.81f, 60}, {3.86f, 70}, {3.92f, 80}, {4.00f, 90}, {4.10f, 100}};
  const size_t n = sizeof(T) / sizeof(T[0]);
  if (v <= T[0][0]) return 0.0f;
  if (v >= T[n - 1][0]) return 100.0f;
  for (size_t i = 1; i < n; i++)
    if (v < T[i][0]) return T[i - 1][1] + (v - T[i - 1][0]) / (T[i][0] - T[i - 1][0]) * (T[i][1] - T[i - 1][1]);
  return 100.0f;
}

// Follows the accepted voltage readings: median of the last 5, % limited to STEP per reading.
struct Level {
  float win[5]{};
  size_t n{0}, at{0};
  float volt{-1.0f}, pct{-1.0f};
  void add(float v) {
    win[at] = v;
    at = (at + 1) % 5;
    if (n < 5) n++;
    float s[5];
    std::copy(win, win + n, s);
    std::sort(s, s + n);
    volt = s[n / 2];
    const float want = pct_from_volt(volt);
    pct = pct < 0 ? want : pct + std::max(-STEP, std::min(STEP, want - pct));
  }
};

}  // namespace max17048
}  // namespace esphome
