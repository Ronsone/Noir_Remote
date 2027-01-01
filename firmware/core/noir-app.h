#pragma once
// NOIR Remote - app layer: connects the NOIR screens (noir-ui.h) to the hardware and Home Assistant.
//
// Configuration comes from the NOIR Builder (integration noir_remote):
//   GET http://<ha>/api/noir_remote/config?k=<key>  ->  {version, mode, home:[...], lights:[...], scenes:[...], tv:{...}}
// The last configuration is kept in NVS, so the remote works without Home Assistant after a restart.
//
// Features are modules (modules/*.h). To add one: write modules/<name>.h with a struct derived from Module,
// include it below and add it to the list in start(). Order matters: the first module that handles an action
// or key wins.

#include "modules/core.h"
#include "modules/home.h"
#include "modules/lights.h"
#include "modules/scenes.h"
#include "modules/tv.h"
#include "modules/audio.h"
#include "modules/airco.h"
#include "modules/info.h"
#include "modules/power.h"
#include "modules/link.h"
#include "modules/motion.h"
#include "modules/mouse.h"
#include "modules/vacuum.h"
#include "modules/calendar.h"
#include "modules/music.h"
#include "modules/thermostat.h"
#include "modules/pictures.h"
#include "modules/nav.h"

namespace noirapp {

// Who this device is (from its device + board file): Home Assistant gives each device its own home screen and the
// NOIR Builder hides what it can't do (no IR, no keys, no battery). Call before start().
inline void device(const char *name, const char *board, int w, int h, bool touch, bool keys, bool ir, bool battery) {
  std::string c;
  for (auto p : {std::make_pair(touch, "touch"), std::make_pair(keys, "keys"), std::make_pair(ir, "ir"), std::make_pair(battery, "battery")})
    if (p.first) c += (c.empty() ? "" : ",") + std::string(p.second);
  app().who = std::string("&d=") + name + "&b=" + board + "&w=" + std::to_string(w) + "&h=" + std::to_string(h) + "&c=" + c;
  noir::layout_init(w, h);   // columns and scale follow the screen
  app().battery = battery;
  noir::has_battery() = battery;
}
inline void start(const std::string &host, const std::string &key) {   // host + key: kept in flash (noir_setup)
  static Airco airco;
  static Info info;
  static Mouse mouse;
  static Vacuum vacuum;
  static Calendar calendar;
  static Music music;
  static Thermostat thermostat;
  static Pictures pictures;
  static Nav nav;
  static Audio audio;
  static Tv tv;
  static Lights lights;
  static Scenes scenes;
  static Home home;
  modules() = {&airco, &audio, &mouse, &vacuum, &calendar, &music, &thermostat, &tv, &lights, &scenes, &home, &info, &pictures, &nav};   // screen modules first (their keys on their screen), audio before tv

  App &a = app();
  a.host = host;
  a.key = key;
  a.last_input = millis();
  noir::ha() = [](const std::string &svc, noir::Data d) { ha(svc, d); };
  noir::st().actie = [](int x) { action(x); };
  noir::st().items = []() { return list_of("home"); };
  noir::st().scenes_items = []() { return list_of("scenes"); };
  noir::speaker_e::notice() = [](const char *t) { noir::toast(t); };
  noir::lights_http::url_basis() = []() -> std::string {
    if (app().host.empty() || app().key.empty()) return "";
    return "http://" + app().host + "/api/noir_remote/states?k=" + app().key;
  };
  // skin: kept in flash (Settings > Skin)
  {
    nvs_handle_t h;
    int32_t skin = 0;
    if (nvs_open("noir", NVS_READONLY, &h) == ESP_OK) { nvs_get_i32(h, "skin", &skin); nvs_close(h); }
    noir::theme_load(skin);
    noir::save_skin() = [](int nr) {
      nvs_handle_t w;
      if (nvs_open("noir", NVS_READWRITE, &w) != ESP_OK) return;
      nvs_set_i32(w, "skin", nr);
      nvs_commit(w);
      nvs_close(w);
    };
  }
  nvs_load();   // last known screens, so the remote works right away
  if (a.host.empty()) ESP_LOGI("noir", "Not set up yet - waiting for NOIR Remote in Home Assistant (action noir_setup)");
}
// From NOIR Remote (action noir_setup): where Home Assistant is + the shared key. Fetch the screens right away.
inline void setup(const std::string &host, const std::string &key) {
  App &a = app();
  const bool changed = host != a.host || key != a.key;
  a.host = host;
  a.key = key;
  ESP_LOGI("noir", "Set up by Home Assistant (%s)", host.c_str());
  if (changed && a.built) fetch_config();
}

struct Images { esphome::image::Image *wall, *tv, *audio, *light, *scenes; };
// Logos for the TV source tiles (registered by logos.yaml, before build)
inline void logo(const char *key, esphome::image::Image *img) { noir::logos()[key] = img->get_lv_image_dsc(); }
// After an idle sleep (a reboot): back on the screen you were on instead of Home. Screens that need more than the
// configuration (a room, a device, settings, the test screens) start on Home.
inline void resume_view() {
  const power::View v = power::resume();
  power::resume() = power::View{};
  noir::tv_drive() = v.drive;
  switch (v.screen) {
    case noir::S_TV: case noir::S_LIGHTS: case noir::S_SCENES:
      noir::show_screen(v.screen);
      break;
    case noir::S_TVNOW:
      if (v.tv >= -1 && v.tv < (int) noir::tv_apps().size()) {
        Tv::drive(v.tv);
        if (v.iptv_tv) { noir::iptv::d().tv = true; noir::iptv::dim_(); }   // the D-pad drove TiviBro: still does (no toast)
      }
      break;
    case noir::S_MOUSE: case noir::S_KEYS:   // from the sources (Back goes there): the mouse / keyboard
      Mouse::back_to() = noir::S_TV;
      noir::show_screen(v.screen);
      break;
    case noir::S_MUSIC:
      action(noir::MUSIC);
      break;
    default:
      break;
  }
}
inline void build(lv_obj_t *home, const noir::Fonts &f, const Images &b) {
  noir::ImageSet bl;
  bl.wall = b.wall->get_lv_image_dsc();
  bl.tv = b.tv->get_lv_image_dsc(); bl.audio = b.audio->get_lv_image_dsc();
  bl.light = b.light->get_lv_image_dsc(); bl.scenes = b.scenes->get_lv_image_dsc();
  noir::st().toast_font = f.f14;
  noir::build_all(home, f, bl, list_of("home"));
  app().built = true;
  noir::tv_status("", "");
  noir::show_page(true);
  noir::show_screen(noir::S_HOME);
  resume_view();
  noir::airco::show();
  fetch_config();
}

inline void touched() { app().last_input = millis(); app().wake = true; app().dark = false; }
// A finger on the touchscreen (the boards' on_touch): on a dark screen it only wakes it - LVGL ignores this touch until
// the finger lifts, so the tile under it does not open (like the first key press on a dark remote)
inline void touch_down() {
  const bool was_dark = !screen_on();
  touched();
  if (!was_dark) return;
  for (lv_indev_t *i = lv_indev_get_next(nullptr); i != nullptr; i = lv_indev_get_next(i))
    if (lv_indev_get_type(i) == LV_INDEV_TYPE_POINTER) lv_indev_wait_release(i);
}
// Switch Screen / action noir_screen / All off: a device without a battery switches its screen off until touched
inline void screen_set(bool on) {
  if (on) { touched(); return; }
  if (!app().battery) app().dark = true;
}

// ---- key filter: the Rev6 matrix sometimes reports a key you did not press ----------------------------------
// Seen in the logs: Home (41) "pressed" for seconds on its own, and a neighbour key coming along with a real press.
//  - Back held 0.5 s or longer is "hold Back" (key 213: on the TV screen back to the sources; elsewhere plain Back).
//  - Home, Back, Menu change the screen: they act on release, only after a normal short press (80-800 ms; a real press takes about 200 ms) during
//    which no other key went down. A key that hangs or flickers does nothing.
//  - Other keys act right away (arrows and volume repeat while held), but a second key that goes down within 80 ms of
//    the first is taken as a ghost of the first and ignored - with its release.
//  - The same key again within 120 ms of its release is contact bounce: ignored (Home 41 and key 45: 50 ms - they know a double press).
struct KeyFilter {
  uint32_t down_ms[128]{};
  uint32_t up_ms[128]{};   // last release (bounce: the same key again within 120 ms)
  bool passed[128]{};      // press was passed on, so pass its release too
  bool spoiled[128]{};     // a slow key during which another key went down
  int last_key{0};
  uint32_t last_ms{0};
};
inline KeyFilter &kf() { static KeyFilter f; return f; }
inline bool slow_key(int k) { return k == 41 || k == 13 || k == 3; }

inline bool key_to_modules_(int k, bool pressed) {
  for (Module *m : modules()) if (m->key(k, pressed)) return true;
  return false;
}

inline void key(int k, bool pressed, bool held_long) {
  (void) held_long;
  App &a = app();
  const bool was_dark = !screen_on();
  a.last_input = millis();
  a.wake = true;
  // the charging screen: it stays while charging (in the dock); "Vol" after charging closes with any key
  if (noir::charge_open()) { if (pressed && !noir::charge_lock()) noir::charge_hide(); return; }
  // Button test (Settings): every key shows its name and number unfiltered, so ghosts are visible; Terug leaves it
  if (noir::st().cur_screen == noir::S_TEST && k != 102) { noir::keytest::key_in(k, pressed); return; }
  if (k < 1 || k > 127) { key_to_modules_(k, pressed); return; }   // power key (GPI) etc.
  KeyFilter &f = kf();
  const uint32_t now = millis();
  if (pressed) {
    for (int i = 1; i < 128; i++) if (i != k && slow_key(i) && f.down_ms[i] != 0) f.spoiled[i] = true;   // another key during a slow key
    const uint32_t bounce = (k == 41 || k == 45) ? 50 : 120;   // 41 and 45 know a double press: let a quick second press through
    if (f.up_ms[k] != 0 && now - f.up_ms[k] < bounce) {   // nobody presses that fast: contact bounce
      ESP_LOGD("noir", "Key %d ignored: bounce", k);
      f.passed[k] = false;
      f.down_ms[k] = 0;
      return;
    }
    f.down_ms[k] = now;
    f.passed[k] = false;
    f.spoiled[k] = false;
    if (f.last_key != 0 && f.last_key != k && now - f.last_ms < 80) {
      ESP_LOGD("noir", "Key %d ignored: within 80 ms of key %d", k, f.last_key);
      return;
    }
    f.last_key = k;
    f.last_ms = now;
    // first press only wakes the display (power and volume work dark) - not while the remote drives the TV: you look at
    // the TV then, and the screen going dark after 20 / 60 s ate every first press after a pause (moving twice in TiviBro)
    const bool tv_drive = noir::st().cur_screen == noir::S_TVNOW || (noir::st().cur_screen == noir::S_TV && noir::tv_drive());
    if (was_dark && k != 102 && k != 33 && k != 43 && k != 44 && !tv_drive) return;
    if (slow_key(k)) return;                                 // acts on release
    f.passed[k] = true;
    key_to_modules_(k, true);
    return;
  }
  // released
  f.up_ms[k] = now;
  const uint32_t held = f.down_ms[k] != 0 ? now - f.down_ms[k] : 0;
  f.down_ms[k] = 0;
  if (k == 13 && f.last_key == k && held >= 500 && !f.spoiled[k] && !was_dark) {   // hold Back: key 213 (TV: the sources)
    if (!key_to_modules_(213, true)) { key_to_modules_(13, true); key_to_modules_(13, false); }   // nobody wants it: Back
    return;
  }
  if (slow_key(k) && f.last_key == k) {
    if (held >= (k == 41 ? 30u : 80u) && held <= 800 && !f.spoiled[k] && !was_dark) { key_to_modules_(k, true); key_to_modules_(k, false); }
    else ESP_LOGD("noir", "Key %d ignored: held %u ms%s", k, (unsigned) held, f.spoiled[k] ? ", other key during it" : "");
    return;
  }
  if (f.passed[k]) { f.passed[k] = false; key_to_modules_(k, false); }
}

// Every 100 ms
inline void tick(uint32_t now, int hh, int mm, int pct, bool ha_ok, int rssi) {
  download_check_();
  for (Module *m : modules()) m->tick(now);
  static uint32_t last = 0, cfg_time = 0;
  static bool api_before = false;
  if (ha_ok && !api_before) fetch_config();   // (re)connected to HA: fetch the screens
  api_before = ha_ok;
  if (now - cfg_time > 15UL * 60 * 1000) { cfg_time = now; fetch_config(); }
  if (now - last < 1000) return;
  last = now;
  {   // the IP address for Settings
    std::string ip;
    if (esphome::wifi::global_wifi_component != nullptr && esphome::wifi::global_wifi_component->is_connected())
      for (auto &a : esphome::wifi::global_wifi_component->get_ip_addresses())
        if (a.is_ip4() && a.is_set()) { char b[esphome::network::IP_ADDRESS_BUFFER_SIZE]; ip = a.str_to(b); break; }
    noir::ip_show(ip);
  }
  noir::status(hh, mm, pct, false, ha_ok, rssi);
}

}  // namespace noirapp
