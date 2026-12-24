#pragma once
#include "core.h"
// Module TV - knows no brands. Everything comes from the NOIR Builder:
//   tv.entity   media_player of the TV (state, choosing a source)
//   tv.speaker  media_player for on/off together with the TV and the volume keys (optional)
//   tv.ir       {"p":"nec","a":4,"on":196,"off":197,"power":8,"keys":{"14":64,...}}  (keycode -> command)
//               empty = no infrared, everything via Home Assistant
//   tv.apps     [{"name":"PS5","source":"PS5 Gameconsole","logo":"playstation","img":"<picture id>"}, ...]  (up to 8;
//               img = your own picture from the NOIR Builder, drawn instead of the logo)
namespace noirapp {

struct Tv : Module {
  Ir ir;
  int on{-1}, off{-1}, power{-1};
  std::map<int, int> keys;          // Rev6 keycode -> IR command
  std::string speaker, apps_sig;
  std::string speaker_source;   // some speakers (KEF LSX II) only wake up by choosing a source
  int held{0};
  uint32_t held_next{0};
  uint32_t home_at{0};   // Home key once on the TV screen: send the TV's Home at this time (unless pressed again)

  const char *name() const override { return "tv"; }

  static bool arrow(int k) { return k == 14 || k == 35 || k == 15 || k == 32; }
  static bool repeats(int k) { return arrow(k) || k == 33 || k == 43; }   // hold = repeat (arrows, volume)
  static bool nav(int k) { return arrow(k) || k == 34 || k == 31 || k == 13 || k == 3; }   // remote navigation elsewhere
  static bool on_screen() { return noir::st().cur_screen == noir::S_TVNOW; }   // driving a source: the D-pad goes to the TV
  static bool on_list() { return noir::st().cur_screen == noir::S_TV; }        // the sources: the D-pad picks one (module Nav)
  static const std::string &entity() { return noir::tv::entity_ref(); }
  int code(int k) const { auto it = keys.find(k); return it == keys.end() ? -1 : it->second; }

  void power_on() {
    if (on >= 0) ir.send(on);
    else if (power >= 0 && !noir::tv_aan()) ir.send(power);
    else if (!entity().empty()) ha("media_player.turn_on", {{"entity_id", entity()}});
    if (!speaker.empty()) {
      if (!speaker_source.empty()) ha("media_player.select_source", {{"entity_id", speaker}, {"source", speaker_source}});
      else ha("media_player.turn_on", {{"entity_id", speaker}});
    }
  }
  void power_off() {
    if (off >= 0) ir.send(off);
    else if (power >= 0 && noir::tv_aan()) ir.send(power);
    else if (!entity().empty()) ha("media_player.turn_off", {{"entity_id", entity()}});
    if (!speaker.empty()) ha("media_player.turn_off", {{"entity_id", speaker}});
  }
  static void select(const std::string &source) {
    if (!entity().empty() && !source.empty()) ha("media_player.select_source", {{"entity_id", entity()}, {"source", source}});
  }
  void app_tile(int i) {
    const auto &apps = noir::tv_apps();
    if (i < 0 || i >= (int) apps.size()) return;
    static std::string pending;
    pending = apps[i].source;
    noir::toast(apps[i].name.c_str());
    if (noir::tv_aan()) { select(pending); return; }
    power_on();   // TV off: switch on, choose the source once the TV is up (~9 s)
    lv_timer_t *t = lv_timer_create([](lv_timer_t *) { select(pending); }, 9000, nullptr);
    lv_timer_set_repeat_count(t, 1);
  }

  void configure(JsonObjectConst cfg) override {
    JsonObjectConst tv = cfg["tv"];
    noir::tv::entity_ref() = tv["entity"] | "";
    speaker = tv["speaker"] | (tv["kef"] | "");          // "kef" = name before 0.2
    speaker_source = tv["speaker_source"] | "";
    if (noir::audio::d().speaker_e.empty()) noir::speaker_e::entity_ref() = speaker;   // volume keys -> the speaker (Audio's speaker wins)
    dock_configure(tv["dock"]);   // TV infrared through the NOIR Dock too (core.h)
    JsonObjectConst r = tv["ir"];
    ir = Ir{r["p"] | "", r["a"] | -1};
    on = r["on"] | -1; off = r["off"] | -1; power = r["power"] | -1;
    keys.clear();
    for (JsonPairConst kv : r["keys"].as<JsonObjectConst>()) keys[atoi(kv.key().c_str())] = kv.value() | -1;
    // Sources: rebuild the screens only when they changed
    std::vector<noir::TvApp> apps;
    std::string sig;
    for (JsonObjectConst a : tv["apps"].as<JsonArrayConst>()) {
      if (apps.size() >= 8) break;
      apps.push_back({a["name"] | "", a["source"] | "", a["logo"] | "", a["img"] | "", {}});
      sig += apps.back().name + "|" + apps.back().source + "|" + apps.back().logo + "|" + apps.back().img;
      for (JsonObjectConst x : a["extra"].as<JsonArrayConst>()) {   // the source's own buttons (e.g. PS5 on/off)
        if (apps.back().extra.size() >= 4) break;
        apps.back().extra.push_back({x["label"] | "", x["entity"] | ""});
        sig += "|" + apps.back().extra.back().label + "=" + apps.back().extra.back().entity;
      }
      sig += ";";
    }
    if (sig != apps_sig) {
      apps_sig = sig;
      noir::tv_apps() = apps;
      if (app().built) noir::rebuild_all();
    }
    // TV state in the same poll as the lamps (while the display is on)
    poll_set("tv", {[]() { return !entity().empty() && screen_on(); },
                    []() { return entity().empty() ? std::string() : entity() + ","; },
                    [](JsonDocument &doc) {
                      JsonArrayConst v = doc[entity()];
                      if (!v.isNull()) noir::tv_status(v[0] | "", v[10] | "");
                    }});
  }
  // go one level deeper: the TV driving source i
  static void drive(int i) {
    noir::tv_now() = i;
    noir::tvnow_fill();
    noir::show_screen(noir::S_TVNOW);
  }
  static int playing() {   // the configured source the TV is on now, or -1
    const auto &apps = noir::tv_apps();
    for (size_t i = 0; i < apps.size(); i++) if (!noir::st().tv_src.empty() && apps[i].source == noir::st().tv_src) return (int) i;
    return -1;
  }
  static void extra(int j) {   // one of the source's own buttons: press / toggle / run its entity
    const int i = noir::tv_now();
    const auto &apps = noir::tv_apps();
    if (i < 0 || i >= (int) apps.size() || j < 0 || j >= (int) apps[i].extra.size()) return;
    const std::string &e = apps[i].extra[j].entity;
    const std::string dom = e.substr(0, e.find('.'));
    const char *svc = dom == "button" ? "button.press" : dom == "input_button" ? "input_button.press" : dom == "scene" ? "scene.turn_on"
                    : dom == "script" ? "script.turn_on" : dom == "automation" ? "automation.trigger" : "homeassistant.toggle";
    ha(svc, {{"entity_id", e}});
    noir::toast(apps[i].extra[j].label.c_str());
  }
  bool action(int a) override {
    if (a >= noir::TV_APP && a < noir::TV_APP + 8) { app_tile(a - noir::TV_APP); drive(a - noir::TV_APP); return true; }
    if (a >= noir::TV_EXTRA && a < noir::TV_EXTRA + 4) { extra(a - noir::TV_EXTRA); return true; }
    if (a == noir::TV) {   // TV on a known source: straight to driving it; otherwise the sources
      const int p = noir::tv_aan() ? playing() : -1;
      if (p >= 0) drive(p);
      else noir::show_screen(noir::S_TV);
      if (!noir::tv_aan()) power_on();
      return true;
    }
    if (a == noir::BACK && on_screen()) { noir::show_screen(noir::S_TV); return true; }   // "Bronnen": back to the sources
    if (a == noir::TV_POWER) {
      if (noir::tv_aan()) { power_off(); noir::toast("TV uit"); } else { power_on(); noir::toast("TV aan"); }
      return true;
    }
    return false;
  }
  bool key(int k, bool pressed) override {
    if (noir::speaker_e::key_in(k, pressed)) return true;   // volume / mute -> speaker (with repeat)
    if (k == 213) { if (!on_screen()) return false; noir::show_screen(noir::S_TV); return true; }   // hold Back: the sources
    if (on_list() && (arrow(k) || k == 34)) return false;   // the sources: module Nav moves the ring, OK picks one
    if (!pressed) { held = 0; return false; }
    if (k == 102) { action(noir::TV_POWER); return true; }   // power key
    if (k == 41) {   // Home key on the TV screen: once = the TV's Home, twice quickly = NOIR Home (elsewhere: module Home)
      if (!on_screen()) return false;
      if (home_at != 0) { home_at = 0; noirapp::action(noir::HOME); }
      else home_at = millis() + 500;   // wait a moment: a second press makes it NOIR Home
      return true;
    }
    const int c = code(k);
    if (c < 0) return false;
    if (!on_screen() && nav(k)) return false;   // outside the TV screen these navigate the remote
    ir.send(c);                                  // the rest (media, channel, colour, volume) reaches the TV everywhere
    if (repeats(k)) { held = k; held_next = millis() + 450; }
    return true;
  }
  void tv_home() {   // infrared when the profile has it, otherwise the LG integration
    const int c = code(41);
    if (c >= 0) ir.send(c);
    else if (!entity().empty()) ha("webostv.button", {{"entity_id", entity()}, {"button", "HOME"}});
  }
  void tick(uint32_t now) override {
    if (home_at != 0 && (int32_t) (now - home_at) >= 0) { home_at = 0; if (on_screen()) tv_home(); }
    noir::speaker_e::repeat_tick(now);
    if (held != 0 && (on_screen() || !nav(held)) && (int32_t) (now - held_next) >= 0) {   // hold = repeat
      ir.send(code(held));
      held_next = now + 160;
    }
  }
  void all_off() override { power_off(); }
};

}  // namespace noirapp
