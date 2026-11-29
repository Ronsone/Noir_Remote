#pragma once
// The power guard's two decisions, without any hardware (modules/power.h uses them; tested on a PC).
namespace noirapp {
namespace power {

static const int LOW_PCT = 5, WAKE_PCT = 7;            // sleep at <= 5 %, start again above 7 % (or when charging)
static const float LOW_V = 3.60f, WAKE_V = 3.65f;      // ... and only below 3.60 V / start again above 3.65 V

// While running: is the battery almost empty? Both % and voltage must say so; unknown (< 0) is never low.
inline bool is_low(int pct, float volt, bool charging) {
  return pct >= 0 && pct <= LOW_PCT && volt > 0.0f && volt < LOW_V && !charging;
}
// Woken from its own sleep: start (true) or sleep on (false)? rate = %/hour from the fuel gauge (> 0.5 = charging).
inline bool may_start(float pct, float volt, float rate) {
  return rate > 0.5f || pct > WAKE_PCT || volt > WAKE_V;
}

}  // namespace power
}  // namespace noirapp
