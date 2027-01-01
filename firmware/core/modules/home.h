#pragma once
#include "core.h"
// Module Home: the tiles on the home screen, plus navigation and the remote's own settings screen.
namespace noirapp {

struct Home : Module {
  const char *name() const override { return "home"; }
  // fn of a tile -> screen action
  static int fn_action(const std::string &fn) {
    if (fn == "tv") return noir::TV;
    if (fn == "lights") return noir::LIGHTS;
    if (fn == "scenes") return noir::SCENES;
    if (fn == "settings") return noir::SETTINGS;
    if (fn == "alloff") return noir::SCENE_ALL_OFF;
    if (fn == "tv_power") return noir::TV_POWER;
    if (fn == "audio") return noir::AUDIO;
    if (fn == "airco") return noir::AIRCO;
    if (fn == "mouse") return noir::MOUSE;
    if (fn == "vacuum") return noir::VACUUM;
    if (fn == "music") return noir::MUSIC;
    return -1;
  }
  static void run_item(JsonObjectConst it) {
    const std::string fn = it["fn"] | "";
    const std::string e = it["entity"] | "";
    const std::string t = it["t"] | "";
    if (t == "calendar" && !e.empty()) {   // the calendar screen: week / month (module Calendar)
      noir::show_screen(noir::S_CAL);
      noir::calv::open(e);
      return;
    }
    if (t == "thermostat" && !e.empty()) {   // the thermostat screen for this climate entity (module Thermostat)
      noir::cv::cur() = e;
      noir::cv::title() = it["label"] | "";
      noir::show_screen(noir::S_CV);
      noir::cv::show();
      return;
    }
    if (t == "media") {   // Now playing: tap = the music screen, on that player (module Music)
      if (!e.empty()) noir::mus::d().sel = e;
      noirapp::action(noir::MUSIC);
      return;
    }
    if (noir::info_tile(t)) return;   // info tiles only show (module Info)
    if (!fn.empty()) {
      const int a = fn_action(fn);
      if (a >= 0) noirapp::action(a); else noir::toast("Coming in a later version");
      return;
    }
    if (e.empty()) return;
    if (e.rfind("scene.", 0) == 0) ha("scene.turn_on", {{"entity_id", e}});
    else if (e.rfind("script.", 0) == 0) ha("script.turn_on", {{"entity_id", e}});
    else if (e.rfind("light.", 0) == 0) ha("light.toggle", {{"entity_id", e}});
    else ha("homeassistant.toggle", {{"entity_id", e}});
  }
  std::string sig;   // the tiles (and lamps) of the last build: the configuration comes again every 15 minutes - unchanged, no rebuild
  void configure(JsonObjectConst) override {
    std::string now;
    serializeJson(list_of("home"), now);
    serializeJson(list_of("lights"), now);   // a lamps tile shows the lights: another list = build Home again
    if (now == sig) return;
    sig = now;
    if (app().built) { noir::home_rebuild(list_of("home")); noir::airco::show(); }   // airco tile: fill it right away
  }
  bool action(int a) override {
    if (a >= noir::ITEM && a < noir::ITEM + 100) {   // home tiles only (other modules use codes above 1000 too)
      JsonArrayConst h = list_of("home");
      const int i = a - noir::ITEM;
      if (i < (int) h.size()) run_item(h[i]);
      return true;
    }
    switch (a) {
      case noir::HOME: noir::show_screen(noir::S_HOME); return true;
      case noir::BACK:   // Back closes an open pop-up first (skin list, lamp dimmer, a calendar day)
        if (noir::choice().over != nullptr) { noir::choice_close(); return true; }
        if (noir::dimmer().over != nullptr) { noir::dimmer_close(); return true; }
        if (noir::calv::ui().over != nullptr) { noir::calv::close(); return true; }
        if (noir::st().cur_screen != noir::S_HOME) noir::show_screen(noir::S_HOME);
        return true;
      case noir::SETTINGS: noir::show_screen(noir::S_SETTINGS); return true;
      case noir::SET_FULL: case noir::SET_ECO: {   // mode chosen on the remote: apply now, tell the NOIR Builder
        const bool eco = a == noir::SET_ECO;
        set_mode(eco);
        ha("noir_remote.set_mode", {{"mode", eco ? "eco" : "full"}});
        noir::rebuild_all();
        noir::toast(eco ? "Eco" : "Full");
        return true;
      }
      case noir::SET_IR_REMOTE: case noir::SET_IR_DOCK: {   // TV infrared chosen on the remote: now, and in the NOIR Builder
        const bool by_dock = a == noir::SET_IR_DOCK;
        dock().via = by_dock ? "dock" : "remote";
        noir::ir_via() = by_dock ? 1 : 0;
        ha("noir_remote.set_ir_via", {{"via", dock().via}});
        noir::rebuild_all();
        noir::toast(by_dock ? "TV-infrarood: Dock" : "TV-infrarood: Remote");
        return true;
      }
      case noir::SET_WIFI:
        noir::toast("Reconnecting Wi-Fi\xE2\x80\xA6", 2500);
        esphome::wifi::global_wifi_component->retry_connect();
        return true;
      case noir::KEYTEST: noir::keytest::reset(); noir::show_screen(noir::S_TEST); return true;
      case noir::TEST_RESET: noir::keytest::reset(); return true;
      default: return false;
    }
  }
  bool key(int k, bool pressed) override {
    if (!pressed) return false;
    switch (k) {
      case 13: noirapp::action(noir::BACK); return true;   // back: like the screen's Terug (mouse / keyboard: where you came from)
      case 41: action(noir::HOME); return true;        // Home key: NOIR Home (on the TV screen module TV takes it first)
      case 3: action(noir::SETTINGS); return true;  // menu: settings
      default: return false;
    }
  }
};

}  // namespace noirapp
