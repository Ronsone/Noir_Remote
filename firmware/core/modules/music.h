#pragma once
#include "core.h"
// Module Music: the music screen - Music Assistant's rooms, what plays there and your library (noir-ui.h namespace
// mus). Open it with a Home tile "Music screen" (fn "music"). While it is open it asks Home Assistant for
// "m:<room>~<tab>~<library 1|0>" in the /states request every 2 s (music.py); the library only when needed.
namespace noirapp {

struct Music : Module {
  std::string want;
  bool want_l{false};               // that request asked for the library (the search text comes after the flag)
  uint32_t lib_at{0};
  const char *name() const override { return "music"; }
  static bool on_screen() { return noir::st().cur_screen == noir::S_MUSIC; }

  void configure(JsonObjectConst) override {
    noir::mus::fetch() = []() { noir::lights_http::soon(lv_tick_get(), 0); };
    noir::pics::quiet_arrived() = []() { noir::mus::art_ready(); };
    poll_set("music", {[]() { return on_screen() && screen_on(); },
                       [this]() {
                         if (millis() - lib_at > 300000) noir::mus::want_lib() = true;   // the library again after 5 minutes
                         want = noir::mus::key();
                         want_l = noir::mus::want_lib();
                         return "m:" + want + ",";
                       },
                       [this](JsonDocument &doc) {
                         if (want.empty()) return;
                         JsonObjectConst o = doc["m:" + want];
                         if (o.isNull()) {
                           if (on_screen()) ESP_LOGW("noir", "Music: no answer for %s (NOIR app too old?)", want.c_str());
                           return;
                         }
                         const bool got = want_l && !o["lib"].isNull();   // no "lib" yet: the search still runs - ask again
                         read(o, got);
                         if (got) { noir::mus::want_lib() = false; lib_at = millis(); }
                         noir::mus::show();
                       }});
  }
  static void read(JsonObjectConst o, bool with_lib) {
    noir::mus::Data &d = noir::mus::d();
    d.players.clear();
    for (JsonArrayConst p : o["pl"].as<JsonArrayConst>()) d.players.push_back({p[0] | "", p[1] | "", p[2] | ""});
    d.none = d.players.empty();
    if (d.sel.empty() || std::none_of(d.players.begin(), d.players.end(), [&](const noir::mus::Player &p) { return p.entity == d.sel; }))
      d.sel = o["sel"] | "";
    if (std::string(o["sel"] | "") == d.sel) {   // what plays in the room shown
      JsonObjectConst np = o["np"];
      d.title = np["t"] | "";
      d.artist = np["a"] | "";
      d.state = np["st"] | "";
      d.pos = np["pos"] | -1.0f;
      d.dur = np["dur"] | -1.0f;
      d.at_ms = lv_tick_get();
      d.vol = np["vol"] | -1;
      d.shuffle = (np["sh"] | 0) != 0;
      d.repeat = np["rp"] | "off";
      d.art = np["art"] | "";
    }
    if (with_lib) {
      d.lib.clear();
      for (JsonArrayConst it : o["lib"].as<JsonArrayConst>()) d.lib.push_back({it[0] | "", it[1] | "", it[2] | "", it[3] | "", it[4] | ""});
      d.lib_known = true;
    }
    d.known = true;
  }
  bool action(int a) override {
    if (a == noir::MUSIC) { noir::show_screen(noir::S_MUSIC); noir::mus::open(); return true; }
    if (a >= noir::MUS_PLAY && a < noir::MUS_ITEM + noir::mus::MUS_MAX) return noir::mus::action(a);
    if (a == noir::BACK && on_screen()) return noir::mus::action(a);   // the remote's list page: back to Now playing
    return false;
  }
};

}  // namespace noirapp
