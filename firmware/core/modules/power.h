#pragma once
// Power: a remote never runs its battery flat.
// Below 5% (and below 3.60 V - two signs, so one odd reading can't do it) and not charging for a minute, the remote
// shows "battery almost empty - charge me" and goes to deep sleep: Wi-Fi and display off, almost no current. Every
// 15 minutes it wakes for a moment - BEFORE Wi-Fi starts (board on_boot, priority 950) - and reads the fuel gauge:
// charging or enough battery again -> it starts as usual; otherwise straight back to sleep. A flat battery used to
// leave it restarting over and over (Wi-Fi pulls the voltage down), which ESPHome's safe mode then locked.
// A normal start (reset, power key, a flash, USB) always starts normally - only a wake from this sleep checks first.
// Boards without a battery report battery -1 and never sleep.
#include "core.h"
#include "power_rules.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
namespace noirapp {
namespace power {

static const uint32_t CHECK_MIN = 15;                  // wake every 15 minutes to look

struct Pins { int vsw{-1}, vsw_off{1}, backlight{-1}, backlight_off{1}; };
inline Pins &pins() { static Pins p; return p; }

// Deep sleep with the screen dark: the display power and its backlight are held off while asleep
inline void sleep_now() {
  const Pins &p = pins();
  for (auto pin_off : {std::make_pair(p.backlight, p.backlight_off), std::make_pair(p.vsw, p.vsw_off)}) {
    if (pin_off.first < 0) continue;
    const gpio_num_t g = (gpio_num_t) pin_off.first;
    gpio_reset_pin(g);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_set_level(g, pin_off.second);
    gpio_hold_en(g);
  }
  gpio_deep_sleep_hold_en();
  esp_sleep_enable_timer_wakeup((uint64_t) CHECK_MIN * 60ULL * 1000000ULL);
  ESP_LOGW("noir", "Battery almost empty: deep sleep, looking again in %u min", (unsigned) CHECK_MIN);
  esp_deep_sleep_start();
}

// From the board's on_boot at priority 950: after its display power is on, before Wi-Fi. bus = the I2C bus of the
// MAX17048 (address addr). Releases the pins held during sleep; after a wake from our own sleep, reads the fuel
// gauge and sleeps again when the battery is still almost empty and not charging. Any read error: start normally.
template <typename Bus>
inline void early(Bus *bus, uint8_t addr, int vsw, int vsw_off, int backlight, int backlight_off) {
  pins() = Pins{vsw, vsw_off, backlight, backlight_off};
  gpio_deep_sleep_hold_dis();
  for (int pin : {vsw, backlight}) if (pin >= 0) gpio_hold_dis((gpio_num_t) pin);
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER || bus == nullptr) return;
  if (vsw >= 0) { gpio_set_direction((gpio_num_t) vsw, GPIO_MODE_OUTPUT); gpio_set_level((gpio_num_t) vsw, !vsw_off); }
  esp_rom_delay_us(5000);   // the I2C pull-ups hang on the display power
  auto word = [&](uint8_t reg, uint16_t &v) {
    uint8_t b[2];
    if (bus->write_readv(addr, &reg, 1, b, 2) != esphome::i2c::ERROR_OK) return false;
    v = (uint16_t) (b[0] << 8 | b[1]);
    return true;
  };
  uint16_t soc = 0, vcell = 0, crate = 0;
  if (!word(0x04, soc) || !word(0x02, vcell) || !word(0x16, crate)) return;
  const float pct = soc / 256.0f, volt = vcell * 0.000078125f, rate = (int16_t) crate * 0.208f;
  if (may_start(pct, volt, rate)) return;   // charging or enough again: start
  sleep_now();
}

// Every second from the core: battery % (-1 = unknown / no battery), voltage (< 0 = unknown), charging
struct State { uint32_t low_since{0}, sleep_at{0}; bool charging{false}; };
inline State &state() { static State s; return s; }
inline void tick(uint32_t now, int pct, float volt, bool charging) {
  State &s = state();
  if (s.sleep_at != 0) { if ((int32_t) (now - s.sleep_at) >= 0) sleep_now(); return; }
  // charging screen: the charger went in -> show it (screen on); out -> close it; while open, keep it up to date
  if (charging && !s.charging && pct >= 0 && app().built) {
    noir::charge_show(pct);
    app().wake = true;
    app().last_input = millis();
  } else if (!charging && s.charging) {
    noir::charge_hide();
  } else if (noir::charge_open()) {
    noir::charge_update(pct);
  }
  s.charging = charging;
  if (!is_low(pct, volt, charging)) { s.low_since = 0; return; }
  if (s.low_since == 0) { s.low_since = now; return; }
  if (now - s.low_since < 60000) return;
  noir::toast("Accu bijna leeg \xE2\x80\x93 laad me op", 10000);
  app().wake = true;                    // the message must be readable
  app().last_input = millis();
  s.sleep_at = now + 10000;             // 10 s to read it
}

}  // namespace power
}  // namespace noirapp
