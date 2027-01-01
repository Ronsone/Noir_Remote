#pragma once
// Power: a remote never runs its battery flat.
// Below 5% (and below 3.60 V - two signs, so one odd reading can't do it) and not charging for a minute, the remote
// shows "battery almost empty - charge me" and goes to deep sleep: Wi-Fi and display off, almost no current. Every
// 15 minutes it wakes for a moment - BEFORE Wi-Fi starts (board on_boot, priority 950) - and reads the fuel gauge:
// charging or enough battery again -> it starts as usual; otherwise straight back to sleep. A flat battery used to
// leave it restarting over and over (Wi-Fi pulls the voltage down), which ESPHome's safe mode then locked.
// The power key wakes it from this sleep too, and so does the charger (board with a charge pin: put in the dock). A normal start (reset, power key, a flash, USB) always starts normally -
// only a timer wake from this sleep checks first.
// Boards without a battery report battery -1 and never sleep.
#include "core.h"
#include "power_rules.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "driver/rtc_io.h"
#include "esp_rtc_time.h"
#include "soc/soc_caps.h"
// The deep-sleep pin hold and the key wake below are ESP32-S3 (Rev6) things; a board without a battery (wall panel,
// ESP32-P4) never sleeps, so on chips without them they are left out.
#if SOC_PM_SUPPORT_EXT0_WAKEUP
#define NOIR_SLEEP_PINS 1
#else
#define NOIR_SLEEP_PINS 0
#endif
namespace noirapp {
namespace power {

static const uint32_t CHECK_MIN = 15;                  // wake every 15 minutes to look

struct Pins { int vsw{-1}, vsw_off{1}, backlight{-1}, backlight_off{1}, wake{-1}, charge{-1}, motion{-1}; };   // charge: low = charging; motion: the accelerometer's INT1, low = moved
// The power key wakes it too (wake = the keypad's interrupt line, low = a key). If that line turns out to pull low by
// itself while the display power is off (a wake within 2 s of falling asleep), the key wake is left off from then on
// and the 15-minute timer does it alone.
RTC_DATA_ATTR static uint8_t key_wake_off = 0;
RTC_DATA_ATTR static uint64_t slept_at_us = 0;
RTC_DATA_ATTR static uint8_t idle_ch = 0;   // != 0: the last sleep was an idle sleep, on this ESP-NOW channel
RTC_DATA_ATTR static int8_t idle_view[3] = {-1, -1, 1};   // where you were before the idle sleep: screen, TV source, D-pad on the TV (bit 0: sources, bit 1: IPTV list)
inline Pins &pins() { static Pins p; return p; }
// After a key woke it from an idle sleep: start with Wi-Fi off on this channel (modules/link.h); 0 = normal start
inline uint8_t &quiet_ch() { static uint8_t c = 0; return c; }
// After an idle sleep: the screen to come back on (-1 = Home), the TV source it drove and who the D-pad drove there
struct View { int screen{-1}, tv{-1}; bool drive{true}, iptv_tv{false}; };   // iptv_tv: the IPTV list: the D-pad drove TiviBro
inline View &resume() { static View v; return v; }
inline void remember(int screen, int tv, bool drive, bool iptv_tv) {
  idle_view[0] = (int8_t) screen; idle_view[1] = (int8_t) tv; idle_view[2] = (drive ? 1 : 0) | (iptv_tv ? 2 : 0);
}
// The board's panel off command (display controller in sleep), used before an idle sleep
inline std::function<void()> &panel_sleep() { static std::function<void()> f; return f; }
// before an idle sleep: clear the accelerometer's latched "moved" (its INT1 line goes high again), so the next pick-up wakes it
inline std::function<void()> &motion_arm() { static std::function<void()> f; return f; }

// Idle sleep (Eco, on the dock, nobody touched it for a while): deep sleep with the display power kept ON, so the
// keypad stays powered and its interrupt line wakes the remote at the first key. The panel sleeps, the backlight is
// held off. The charger wakes it too. No timer: it sleeps until a key or the dock. Returns false (and stays awake)
// when the key line is low already - waking would be at once.
inline bool sleep_idle(uint8_t channel) {
#if NOIR_SLEEP_PINS
  const Pins &p = pins();
  if (p.wake < 0 || !rtc_gpio_is_valid_gpio((gpio_num_t) p.wake)) return false;
  const gpio_num_t w = (gpio_num_t) p.wake;
  if (gpio_get_level(w) == 0) return false;   // a key event not read yet
  if (panel_sleep()) panel_sleep()();
  for (auto pin_lvl : {std::make_pair(p.backlight, p.backlight_off), std::make_pair(p.vsw, p.vsw_off ? 0 : 1)}) {
    if (pin_lvl.first < 0) continue;
    const gpio_num_t g = (gpio_num_t) pin_lvl.first;
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_set_level(g, pin_lvl.second);
    gpio_hold_en(g);
  }
  gpio_deep_sleep_hold_en();
  rtc_gpio_init(w);
  rtc_gpio_set_direction(w, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pulldown_dis(w);
  rtc_gpio_pullup_en(w);
  esp_sleep_enable_ext0_wakeup(w, 0);
  // ext1 (any of these low): the charger's line (docking) and the accelerometer's INT1 (picked up)
  uint64_t ext1 = 0;
  if (p.charge >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t) p.charge)) {
    const gpio_num_t c = (gpio_num_t) p.charge;
    rtc_gpio_init(c);
    rtc_gpio_set_direction(c, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(c);
    rtc_gpio_pullup_en(c);
    esp_rom_delay_us(2000);
    if (rtc_gpio_get_level(c) == 1) ext1 |= 1ULL << p.charge;
  }
  if (p.motion >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t) p.motion)) {
    if (motion_arm()) motion_arm()();   // INT1 high again until the next movement
    const gpio_num_t m = (gpio_num_t) p.motion;
    rtc_gpio_init(m);
    rtc_gpio_set_direction(m, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(m);
    rtc_gpio_pullup_en(m);
    esp_rom_delay_us(2000);
    if (rtc_gpio_get_level(m) == 1) ext1 |= 1ULL << p.motion;   // low = still moving: no pick-up wake this time
  }
  if (ext1 != 0) esp_sleep_enable_ext1_wakeup(ext1, ESP_EXT1_WAKEUP_ANY_LOW);
  idle_ch = channel ? channel : 1;
  slept_at_us = esp_rtc_get_time_us();
  ESP_LOGI("noir", "Idle: deep sleep until a key or the dock (channel %u)", (unsigned) channel);
  esp_deep_sleep_start();
#endif
  return false;
}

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
#if NOIR_SLEEP_PINS
  gpio_deep_sleep_hold_en();
  if (p.wake >= 0 && !key_wake_off && rtc_gpio_is_valid_gpio((gpio_num_t) p.wake)) {
    const gpio_num_t w = (gpio_num_t) p.wake;
    rtc_gpio_init(w);
    rtc_gpio_set_direction(w, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(w);
    rtc_gpio_pullup_en(w);
    esp_rom_delay_us(2000);
    if (rtc_gpio_get_level(w) == 1) esp_sleep_enable_ext0_wakeup(w, 0);   // already low: no key wake (would wake at once)
  }
  if (p.charge >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t) p.charge)) {   // the charger goes in: wake and start
    const gpio_num_t c = (gpio_num_t) p.charge;
    rtc_gpio_init(c);
    rtc_gpio_set_direction(c, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(c);
    rtc_gpio_pullup_en(c);
    esp_rom_delay_us(2000);
    if (rtc_gpio_get_level(c) == 1) esp_sleep_enable_ext1_wakeup(1ULL << p.charge, ESP_EXT1_WAKEUP_ANY_LOW);
  }
#endif
  slept_at_us = esp_rtc_get_time_us();
  esp_sleep_enable_timer_wakeup((uint64_t) CHECK_MIN * 60ULL * 1000000ULL);
  ESP_LOGW("noir", "Battery almost empty: deep sleep, looking again in %u min", (unsigned) CHECK_MIN);
  esp_deep_sleep_start();
}

// From the board's on_boot at priority 950: after its display power is on, before Wi-Fi. bus = the I2C bus of the
// MAX17048 (address addr). Releases the pins held during sleep; after a wake from our own sleep, reads the fuel
// gauge and sleeps again when the battery is still almost empty and not charging. Any read error: start normally.
template <typename Bus>
inline void early(Bus *bus, uint8_t addr, int vsw, int vsw_off, int backlight, int backlight_off, int wake = -1,
                  int charge = -1, int motion = -1) {
  pins() = Pins{vsw, vsw_off, backlight, backlight_off, wake, charge, motion};
#if NOIR_SLEEP_PINS
  gpio_deep_sleep_hold_dis();
  for (int pin : {vsw, backlight}) if (pin >= 0) gpio_hold_dis((gpio_num_t) pin);
  if (wake >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t) wake)) rtc_gpio_deinit((gpio_num_t) wake);   // back to the keypad
  if (charge >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t) charge)) rtc_gpio_deinit((gpio_num_t) charge);
  if (motion >= 0 && rtc_gpio_is_valid_gpio((gpio_num_t) motion)) rtc_gpio_deinit((gpio_num_t) motion);
#endif
  const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  if (idle_ch != 0) {   // from an idle sleep: a key or a pick-up -> start quietly on the dock; the charger -> with Wi-Fi
    const bool picked_up = cause == ESP_SLEEP_WAKEUP_EXT1 && motion >= 0 &&
                           (esp_sleep_get_ext1_wakeup_status() & (1ULL << motion)) != 0;
    if (cause == ESP_SLEEP_WAKEUP_EXT0 || picked_up) quiet_ch() = idle_ch;
    resume() = View{idle_view[0], idle_view[1], (idle_view[2] & 1) != 0, (idle_view[2] & 2) != 0};   // back where you were, not on Home
    idle_ch = 0;
    return;
  }
  if (cause == ESP_SLEEP_WAKEUP_EXT1) return;   // the charger went in: start (the charging screen shows)
  if (cause == ESP_SLEEP_WAKEUP_EXT0) {
    if (esp_rtc_get_time_us() - slept_at_us < 2000000ULL) {   // not a hand: the line pulls low on its own
      key_wake_off = 1;
      ESP_LOGW("noir", "Power key wake fired at once - left off, the timer wakes it");
      sleep_now();
    }
    return;   // the power key: start normally (still empty -> the message, then sleep again)
  }
  if (cause != ESP_SLEEP_WAKEUP_TIMER || bus == nullptr) return;
  if (charge >= 0) {   // charging (the charger's own line): start
    gpio_set_direction((gpio_num_t) charge, GPIO_MODE_INPUT);
    gpio_set_pull_mode((gpio_num_t) charge, GPIO_PULLUP_ONLY);
    esp_rom_delay_us(500);
    if (gpio_get_level((gpio_num_t) charge) == 0) return;
  }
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
  // charging screen: in the dock (CHRG low) it is always there and the screen stays on; out of the dock it goes.
  // CHRG lets go with a full battery (the charger is done, it may still sit in the dock): "Vol" stays until a key.
  noir::charge_lock() = charging;
  if (charging && pct >= 0 && app().built) {
    if (!noir::charge_open()) {
      noir::charge_show(std::min(pct, 97));
      app().wake = true;
      app().last_input = millis();
    } else noir::charge_update(std::min(pct, 97));   // "Vol" only once the charger itself says so
    // the screen stays on while charging (dimmed after a while - core.h off_s)
  } else if (!charging && s.charging && noir::charge_open()) {
    if (pct >= 98) noir::charge_update(100);   // full: stays until a key or a tap
    else noir::charge_hide();                  // out of the dock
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
