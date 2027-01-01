#pragma once
#include "core.h"
// Module Mouse: the touchpad screen for the TV's cursor (noir-ui.h mouse_build) and the keyboard screen (keys_build);
// NOIR Remote passes both to the TV. Only when the TV can show a cursor (config tv.mouse, LG webOS for now).
//  - Opens from a Home tile (fn "mouse"), the mouse button on the TV screen, or key 45:
//    once = the mouse, twice quickly = switch between mouse and keyboard.
//    Held on the sources screen or the IPTV list: switch who the D-pad drives (see hold()).
//  - Mouse screen: the D-pad moves in small steps, OK clicks.
//  - Keyboard screen: up/down turn the letter wheel (hold = faster and faster), OK types, left = delete, right = space.
namespace noirapp {

struct Mouse : Module {
  bool down45{false};               // key 45 is held (on the IPTV list: held = switch the D-pad, see key())
  uint32_t k45_at{0};               // key 45 once: open the mouse at this time (unless pressed again)
  int held{0};                      // up/down held on the keyboard
  uint32_t held_since{0}, held_next{0};
  static int &back_to() { static int b = -1; return b; }   // the screen the mouse / keyboard was opened from (Back)

  const char *name() const override { return "mouse"; }
  static bool on_mouse() { return noir::st().cur_screen == noir::S_MOUSE; }
  static bool on_keys() { return noir::st().cur_screen == noir::S_KEYS; }
  // key 45 held: who the D-pad drives - on the sources screen the TV or the remote, on the IPTV list the list or TiviBro
  static bool hold_here() { return noir::iptv::here() || noir::st().cur_screen == noir::S_TV; }
  static void hold() {
    if (noir::st().cur_screen != noir::S_TV) { noir::iptv::drive_tv(!noir::iptv::d().tv); return; }
    noir::tv_drive() = !noir::tv_drive();
    noir::toast(noir::tv_drive() ? noir::tr("Bedient tv") : noir::tr("Bedient remote"), 1500);
  }
  static bool dpad(int k) { return k == 14 || k == 35 || k == 15 || k == 32 || k == 34; }

  void configure(JsonObjectConst cfg) override {
    const bool m = cfg["tv"]["mouse"] | false;
    if (m != noir::tv_mouse()) { noir::tv_mouse() = m; if (app().built) noir::rebuild_all(); }   // the TV screen's button
  }
  static bool open(int screen) {
    if (!noir::tv_mouse()) { noir::toast(noir::tr("De muis werkt met een LG webOS-tv")); return true; }
    const int cur = noir::st().cur_screen;
    if (cur != noir::S_MOUSE && cur != noir::S_KEYS) back_to() = cur;   // switching mouse <-> keyboard keeps it
    noir::show_screen(screen);
    return true;
  }
  bool action(int a) override {
    switch (a) {
      case noir::BACK:   // back where you opened it from (the sources, the IPTV list, ...), not Home
        if (!(on_mouse() || (on_keys() && noir::keys::target() == nullptr))) return false;
        noir::show_screen(back_to() >= 0 && back_to() != noir::S_MOUSE && back_to() != noir::S_KEYS ? back_to() : noir::S_HOME);
        return true;
      case noir::MOUSE: return open(noir::S_MOUSE);
      case noir::KEYS: noir::keys::target() = nullptr; return open(noir::S_KEYS);   // for the TV (not the music search)
      case noir::KEY_TYPE: noir::keys::type(); return true;
      case noir::KEY_DEL: noir::keys::del(); return true;
      case noir::KEY_SPACE: noir::keys::space(); return true;
      case noir::KEY_ENTER: noir::keys::enter(); return true;
      default: return false;
    }
  }
  bool key(int k, bool pressed) override {
    if (k == 45) {
      if (!pressed) {   // released: held past the wait on the sources / the IPTV list = switch who the D-pad drives
        down45 = false;
        if (k45_at != 0 && (int32_t) (millis() - k45_at) >= 0 && hold_here()) { k45_at = 0; hold(); }
        return true;
      }
      down45 = true;
      if (k45_at != 0) { k45_at = 0; noir::keys::target() = nullptr; open(on_keys() ? noir::S_MOUSE : noir::S_KEYS); }   // twice: switch
      else k45_at = millis() + 500;                                                     // once: wait for a second press
      return true;
    }
    if (on_keys()) {
      if (!dpad(k)) return false;
      if (!pressed) { if (k == held) held = 0; return true; }
      switch (k) {
        case 14: noir::keys::step(-1); break;
        case 35: noir::keys::step(1); break;
        case 15: noir::keys::del(); return true;
        case 32: noir::keys::space(); return true;
        case 34: noir::keys::type(); return true;
      }
      held = k; held_since = millis(); held_next = held_since + 400;
      return true;
    }
    if (!on_mouse() || !pressed) return on_mouse() && dpad(k);
    switch (k) {
      case 14: noir::mouse::nudge(0, -24); return true;
      case 35: noir::mouse::nudge(0, 24); return true;
      case 15: noir::mouse::nudge(-24, 0); return true;
      case 32: noir::mouse::nudge(24, 0); return true;
      case 34: noir::mouse::click(); return true;
      default: return false;
    }
  }
  void tick(uint32_t now) override {
    if (k45_at != 0 && (int32_t) (now - k45_at) >= 0 && !(down45 && hold_here())) { k45_at = 0; if (!on_mouse()) open(noir::S_MOUSE); }
    if (held == 0) return;
    if (!on_keys()) { held = 0; return; }
    if ((int32_t) (now - held_next) < 0) return;
    const uint32_t t = now - held_since;   // held longer = faster (ticks are 100 ms): 1 letter / 200 ms, / 100 ms, 2 / 100 ms
    noir::keys::step((held == 14 ? -1 : 1) * (t > 2500 ? 2 : 1));
    held_next = now + (t > 1200 ? 0 : 150);
  }
};

}  // namespace noirapp
