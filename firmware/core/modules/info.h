#pragma once
#include "core.h"
// Module Info: the information tiles on Home get their data from Home Assistant.
//   weather / calendar / value   one entity (NOIR Builder > Home)
//   clock                        the time and date; weather of an optional weather entity
//   ticker                       several values in one tile ("ents": [...], up to 6) - prices, crypto, sensors
//   media                        Now playing of a media player, with previous / play-pause / next
// While Home is on screen the entities ride along in the states poll: "i:<entity>" for the ready-made info objects
// (NOIR Remote, info.py), a media player as a plain entity (its state row). Only the tiles whose data changed are
// redrawn (noir::info_refresh) - Home itself is not rebuilt.
namespace noirapp {

struct Info : Module {
  std::vector<std::string> ents, players;
  std::map<std::string, std::string> seen;   // entity -> last answer (to see changes)
  const char *name() const override { return "info"; }

  void configure(JsonObjectConst) override {
    ents.clear();
    players.clear();
    auto add = [](std::vector<std::string> &v, const std::string &e) {
      if (!e.empty() && std::find(v.begin(), v.end(), e) == v.end()) v.push_back(e);
    };
    for (JsonObjectConst it : list_of("home")) {
      const std::string t = it["t"] | "", e = it["entity"] | "";
      if (t == "weather" || t == "calendar" || t == "value" || t == "clock") add(ents, e);
      else if (t == "ticker") for (JsonVariantConst x : it["ents"].as<JsonArrayConst>()) add(ents, x | "");
      else if (t == "media") add(players, e);
    }
    for (const std::string &e : players) ESP_LOGI("noir", "Now playing tile: %s", e.c_str());
    poll_set("info", {[this]() { return (!ents.empty() || !players.empty()) && noir::st().cur_screen == noir::S_HOME && screen_on(); },
                      [this]() {
                        std::string s;
                        for (const std::string &e : ents) s += "i:" + e + ",";
                        for (const std::string &e : players) s += e + ",";
                        return s;
                      },
                      [this](JsonDocument &doc) { read(doc); }});
  }

  void read(JsonDocument &doc) {
    bool changed = false;
    std::vector<std::string> which;   // the entities with a new answer: only their tiles are redrawn
    for (const std::string &e : ents) {
      JsonObjectConst o = doc["i:" + e];
      if (o.isNull()) continue;
      std::string raw;
      serializeJson(o, raw);
      if (seen[e] == raw) continue;
      seen[e] = raw;
      changed = true;
      which.push_back(e);
      const std::string d = e.substr(0, e.find('.'));
      if (d == "weather") weather(e, o);
      else if (d == "calendar") calendar(e, o);
      else value(e, o);
    }
    for (const std::string &e : players) {   // [state, -, -, -, title, artist, ...]
      JsonArrayConst a = doc[e];
      if (a.isNull()) {   // Home Assistant has no such player (renamed? removed?) - say so once
        if (seen[e] != "?") { seen[e] = "?"; ESP_LOGW("noir", "Now playing: no state for %s", e.c_str()); }
        continue;
      }
      noir::info::Media m;
      m.known = true;
      m.state = a[0] | "";
      m.title = a[4] | "";
      m.artist = a[5] | "";
      m.art = a[14] | "";
      const std::string raw = m.state + "|" + m.title + "|" + m.artist + "|" + m.art;
      if (seen[e] == raw) continue;
      seen[e] = raw;
      noir::info::media()[e] = m;
      ESP_LOGI("noir", "Now playing %s: %s - %s", e.c_str(), m.state.c_str(), m.title.c_str());
      changed = true;
      which.push_back(e);
    }
    if (!changed || !app().built) return;
    if (!noir::info_refresh(which)) noir::home_rebuild(list_of("home"));   // a tile was gone: build Home again
    noir::airco::show();
  }

  bool action(int a) override {   // the buttons of a Now playing tile
    if (a < noir::MEDIA_BTN || a >= noir::MEDIA_BTN + 3 * 40) return false;
    const int i = (a - noir::MEDIA_BTN) / 3, k = (a - noir::MEDIA_BTN) % 3;
    JsonArrayConst h = list_of("home");
    if (i >= (int) h.size()) return true;
    const std::string e = h[i]["entity"] | "";
    if (e.empty()) return true;
    static const char *const svc[] = {"media_player.media_previous_track", "media_player.media_play_pause", "media_player.media_next_track"};
    ha(svc[k], {{"entity_id", e}});
    noir::lights_http::soon(lv_tick_get(), 700);   // the new title / state soon
    return true;
  }

  static void weather(const std::string &e, JsonObjectConst o) {
    noir::info::Weather w;
    w.known = true;
    w.cond = o["c"] | "";
    w.place = o["p"] | "";
    w.temp = o["t"] | 0; w.lo = o["lo"] | 0; w.hi = o["hi"] | 0;
    for (JsonArrayConst h : o["h"].as<JsonArrayConst>()) w.hours.push_back({h[0] | "", h[1] | 0});
    for (JsonArrayConst x : o["d"].as<JsonArrayConst>()) w.days.push_back({x[0] | "", x[1] | 0, x[2] | 0});
    noir::info::weather()[e] = w;
  }
  static void calendar(const std::string &e, JsonObjectConst o) {
    std::vector<noir::info::Event> ev;
    for (JsonArrayConst x : o["ev"].as<JsonArrayConst>()) ev.push_back({x[0] | "", x[1] | "", x[2] | "", x[3] | ""});
    noir::info::calendar()[e] = ev;
  }
  static void value(const std::string &e, JsonObjectConst o) {
    noir::info::Value v;
    v.known = true;
    v.name = o["n"] | ""; v.text = o["v"] | ""; v.change = o["ch"] | ""; v.trend = o["tr"] | 0;
    for (float f : o["hs"].as<JsonArrayConst>()) v.history.push_back(f);
    noir::info::values()[e] = v;
  }
};

}  // namespace noirapp
