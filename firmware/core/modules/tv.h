#pragma once
#include "core.h"
// Module TV - knows no brands. Everything comes from the NOIR Builder:
//   tv.entity   media_player of the TV (state, choosing a source)
//   tv.speaker  media_player for on/off together with the TV and the volume keys (optional)
//   tv.ir       {"p":"nec","a":4,"on":196,"off":197,"power":8,"keys":{"14":64,...}}  (keycode -> command)
//               empty = no infrared, everything via Home Assistant
//   tv.apps     [{"name":"PS5","source":"PS5 Gameconsole","logo":"playstation","img":"<picture id>"}, ...]  (up to 8;
//               img = your own picture from the NOIR Builder, drawn instead of the logo)
//   tv.iptv     {"src": "TiviBro", "ch": [[873, "NPO 1", "<logo id>"], ...]} - that source shows your channel list
//               (noir-ui.h namespace iptv); a channel = noir_remote.iptv_zap with only its stream id
namespace noirapp {

struct Tv : Module {
  Ir ir;
  int on{-1}, off{-1}, power{-1};
  std::map<int, int> keys;          // Rev6 keycode -> IR command
  std::string speaker, apps_sig;
  std::string speaker_source;   // some speakers (KEF LSX II) only wake up by choosing a source
  int held{0};
  uint32_t held_next{0};
  uint32_t ok_at{0};     // OK down on the TV: held until this time = a long OK (TiviBro: options); released before = OK
  uint32_t home_at{0};   // Home key on the TV screen: a second press before this time = NOIR Home
  std::string iptv_sig;
  int tb_n{-1};           // TiviBro plays Home Assistant reported ("t:"): a new one = a play finished
  bool tb_wait{false};    // a play of a TiviBro list is under way
  int zap_n{-1};          // the zap count Home Assistant reported last ("z:"): a new one = a zap finished
  bool zap_wait{false};   // we asked for a zap: say it when it failed

  const char *name() const override { return "tv"; }

  static bool arrow(int k) { return k == 14 || k == 35 || k == 15 || k == 32; }
  static bool repeats(int k) { return arrow(k) || k == 33 || k == 43; }   // hold = repeat (arrows, volume)
  static bool nav(int k) { return arrow(k) || k == 34 || k == 31 || k == 13 || k == 3; }   // remote navigation elsewhere
  static bool on_screen() { return noir::st().cur_screen == noir::S_TVNOW; }   // driving a source: the D-pad goes to the TV
  static bool on_list() { return noir::st().cur_screen == noir::S_TV && !noir::tv_drive(); }   // the sources, "Bedient remote": module Nav picks one
  static bool driving() { return on_screen() || (noir::st().cur_screen == noir::S_TV && noir::tv_drive()); }   // the D-pad goes to the TV
  static const std::string &entity() { return noir::tv::entity_ref(); }
  static bool on_iptv() {   // the TV screen drives a source that has a channel list
    const auto &apps = noir::tv_apps();
    const int i = noir::tv_now();
    return on_screen() && i >= 0 && i < (int) apps.size() && noir::iptv::shows(apps[i].source);
  }
  static bool list_keys() { return on_iptv() && !noir::iptv::d().tv; }   // the D-pad drives the list (not TiviBro: hold 45)
  static bool iptv_playing() { return noir::tv_aan() && noir::iptv::shows(noir::st().tv_src); }   // the TV is on that source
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
    // Off through Home Assistant when the TV has an entity: that works whatever the remote thinks the TV does (after
    // a wake from sleep it does not know yet, and the power toggle was then never sent - "Alles uit" left the TV on)
    if (off >= 0) ir.send(off);
    else if (!entity().empty()) ha("media_player.turn_off", {{"entity_id", entity()}});
    else if (power >= 0 && noir::tv_aan()) ir.send(power);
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
    // IPTV channel list (iptv.py): rebuild only when it changed
    JsonObjectConst ip = tv["iptv"];
    std::string isig = std::string(ip["src"] | "");
    std::vector<noir::iptv::Ch> chans;
    for (JsonArrayConst c : ip["ch"].as<JsonArrayConst>()) {
      if ((int) chans.size() >= noir::iptv::MAX) break;
      chans.push_back({c[0] | 0, c[1] | "", c[2] | ""});
      isig += "|" + std::to_string(chans.back().sid) + chans.back().name + chans.back().logo;
    }
    if (isig != iptv_sig) {
      iptv_sig = isig;
      noir::iptv::d().ch = chans;
      noir::iptv::d().src = chans.empty() ? "" : std::string(ip["src"] | "");
      noir::iptv::d().sel = -1;
      apps_sig.clear();   // the TV screens show the list: build them again
    }
    sig += "#" + iptv_sig;
    if (sig != apps_sig) {
      apps_sig = sig;
      noir::tv_apps() = apps;
      if (app().built) noir::rebuild_all();
    }
    // TV state in the same poll as the lamps (while the display is on)
    poll_set("tv", {[]() { return !entity().empty() && screen_on(); },
                    [this]() { return entity().empty() ? std::string() : entity() + "," + (noir::iptv::d().ch.empty() ? "" : "z:,") + lists_ask(); },
                    [this](JsonDocument &doc) {
                      JsonArrayConst v = doc[entity()];
                      if (!v.isNull()) noir::tv_status(v[0] | "", v[10] | "");
                      JsonObjectConst z = doc["z:"];
                      if (!z.isNull()) zap_result(z);
                      lists_read(doc);
                    }});
  }
  // ---- TiviBro's lists (button "Lijsten"): asked from Home Assistant while that view is open (tivibro.py)
  std::string page_key() const { const auto &x = noir::iptv::d(); return "l:" + std::to_string(x.open) + "." + std::to_string(x.off); }
  std::string lists_ask() {
    const auto &x = noir::iptv::d();
    std::string e;
    if (on_iptv() && x.view == noir::iptv::LISTS && !x.lists_known) e += "l:,";
    if (on_iptv() && x.view == noir::iptv::LIST && !x.page_known) e += page_key() + ",";
    if (tb_wait) e += "t:,";
    return e;
  }
  void lists_read(JsonDocument &doc) {
    auto &x = noir::iptv::d();
    bool redraw = false;
    JsonObjectConst l = doc["l:"];
    if (!l.isNull() && x.view == noir::iptv::LISTS && !x.lists_known) {
      x.lists.clear();
      for (JsonVariantConst n : l["l"].as<JsonArrayConst>()) if (x.lists.size() < 200) x.lists.push_back(n | "");
      x.rev = l["v"] | 0;
      x.lists_known = true;
      redraw = true;
    }
    if (x.view == noir::iptv::LIST && !x.page_known) {
      JsonObjectConst pg = doc[page_key()];
      if (!pg.isNull()) {
        x.page.clear();
        x.sub.clear();
        for (JsonArrayConst c : pg["c"].as<JsonArrayConst>()) {
          const std::string num = c[1] | "", nm = c[0] | "";
          const int sub = c[2] | 0;   // a folder: the list it opens
          if (x.page.size() >= (size_t) noir::iptv::PAGE) break;
          x.page.push_back((num.empty() ? nm : num + "  " + nm) + (sub > 0 ? "  \xE2\x80\xBA" : ""));
          x.sub.push_back(sub);
        }
        x.total = pg["n"] | 0;
        x.off = pg["o"] | x.off;
        if ((pg["v"] | 0) != x.rev) x.rev = pg["v"] | 0;
        x.page_known = true;
        redraw = true;
      }
    }
    JsonObjectConst t = doc["t:"];
    if (!t.isNull()) {
      const int n = t["n"] | 0;
      if (tb_n < 0) tb_n = n;
      else if (n != tb_n) {
        tb_n = n;
        tb_wait = false;
        if ((t["ok"] | 1) == 0) {
          const std::string m = t["msg"] | "";
          noir::toast(m == "TV not reachable" ? "TV niet bereikbaar" : m == "List changed" ? "Lijst veranderd" : "Zappen lukte niet", 2500);
          if (m == "List changed") { noir::iptv::view(noir::iptv::LISTS); redraw = true; }
        }
      }
    }
    if (redraw && on_iptv()) noir::tvnow_fill();
  }
  void lists_view(int v) {   // show another view of the IPTV screen and ask Home Assistant at once
    noir::iptv::view(v);
    noir::tvnow_fill();
    noir::lights_http::soon(millis(), 50);
  }
  void list_row(int i) {   // a row of the lists / a list
    auto &x = noir::iptv::d();
    if (x.view == noir::iptv::LISTS) {
      if (i < 0 || i >= (int) x.lists.size()) return;
      noir::iptv::open_list(i, 0);
      noir::tvnow_fill();
      noir::lights_http::soon(millis(), 50);
      return;
    }
    if (i == (int) x.page.size() && noir::iptv::more()) {   // "Meer…": the next channels
      noir::iptv::open_list(x.open, x.off + (int) x.page.size());
      noir::tvnow_fill();
      noir::lights_http::soon(millis(), 50);
      return;
    }
    if (i < 0 || i >= (int) x.page.size()) return;
    if (i < (int) x.sub.size() && x.sub[i] > 0) {   // a show / a season: one level deeper
      x.up.push_back({x.open, x.off, i});
      noir::iptv::open_list(x.sub[i], 0);
      noir::tvnow_fill();
      noir::lights_http::soon(millis(), 50);
      return;
    }
    noir::iptv::select(i);
    noir::toast(x.page[i].c_str());
    if (!noir::tv_aan()) power_on();   // TV off: switch it on; Home Assistant waits until TiviBro answers
    ha("noir_remote.tivibro_play", {{"rev", std::to_string(x.rev)}, {"list", std::to_string(x.open)}, {"index", std::to_string(x.off + i)}});
    tb_wait = true;
    if (tb_n < 0) tb_n = 0;
  }
  bool list_back() {   // Back on the IPTV screen: a list -> the lists -> your channels; false = to the sources
    auto &x = noir::iptv::d();
    const int v = x.view;
    if (v == noir::iptv::MINE) return false;
    if (v == noir::iptv::LIST && !x.up.empty()) {   // in a show / a season: up one level, on the row you came from
      const auto u = x.up.back();
      x.up.pop_back();
      noir::iptv::open_list(u.open, u.off);
      x.sel = u.sel;
      noir::tvnow_fill();
      noir::lights_http::soon(millis(), 50);
      return true;
    }
    lists_view(v == noir::iptv::LIST ? noir::iptv::LISTS : noir::iptv::MINE);
    return true;
  }
  // ---- IPTV: one channel of your list. Only the stream id goes to Home Assistant; it checks it and switches the TV.
  void zap(int i) {
    auto &ch = noir::iptv::d().ch;
    if (i < 0 || i >= (int) ch.size()) return;
    noir::iptv::d().sel = i;
    noir::iptv::set_last(ch[i].sid);
    noir::iptv::select(i);
    noir::toast(ch[i].name.c_str());
    if (!noir::tv_aan()) power_on();   // TV off: switch it on; Home Assistant waits until it is there (iptv.py)
    ha("noir_remote.iptv_zap", {{"stream_id", std::to_string(ch[i].sid)}});
    zap_wait = true;
  }
  void zap_step(int dir) {   // CH+ / CH-: the next or previous channel of YOUR list (wraps around)
    const int n = (int) noir::iptv::d().ch.size();
    if (n == 0) return;
    int i = noir::iptv::index_of(noir::iptv::d().last);
    if (i < 0) i = std::max(0, noir::iptv::d().sel);
    else i = (i + dir + n) % n;
    zap(i);
  }
  void zap_result(JsonObjectConst z) {
    const int n = z["n"] | 0;
    if (zap_n < 0) { zap_n = n; if ((z["last"] | 0) != 0) noir::iptv::set_last(z["last"] | 0); return; }   // first answer
    if (n == zap_n) return;
    zap_n = n;
    if ((z["last"] | 0) != 0) noir::iptv::set_last(z["last"] | 0);   // a zap finished: what is on now
    if ((z["ok"] | 1) == 0 && zap_wait) {
      const std::string m = z["msg"] | "";
      noir::toast(m == "TV not reachable" ? "TV niet bereikbaar" : m == "Unknown channel" ? "Zender onbekend" : "Zappen lukte niet", 2500);
    }
    zap_wait = false;
  }
  // go one level deeper: the TV driving source i
  static void drive(int i) {
    noir::iptv::d().tv = false;   // a list always starts with the D-pad on your favourites ...
    noir::iptv::view(noir::iptv::MINE);   // ... on your own channels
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
    if (a >= noir::IPTV_CH && a < noir::IPTV_CH + noir::iptv::MAX) {
      if (noir::iptv::d().view == noir::iptv::MINE) zap(a - noir::IPTV_CH); else list_row(a - noir::IPTV_CH);
      return true;
    }
    if (a == noir::IPTV_LISTS) { lists_view(noir::iptv::d().view == noir::iptv::MINE ? noir::iptv::LISTS : noir::iptv::MINE); return true; }
    if (a == noir::TV) {   // the TV on, the sources on screen - and the D-pad drives the TV at once (hold 45: the remote)
      if (!noir::tv_aan()) power_on();
      noir::tv_drive() = true;
      noir::show_screen(noir::S_TV);
      return true;
    }
    if (a == noir::BACK && on_screen()) {   // "Terug": a list -> the lists -> your channels (IPTV), then the sources
      if (!(on_iptv() && list_back())) noir::show_screen(noir::S_TV);
      return true;
    }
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
    if (list_keys() && (arrow(k) || k == 34 || k == 13)) {   // the channel list: up/down move, left/right a page, OK zaps
      if (!pressed) { held = 0; return true; }
      if (k == 34) action(noir::IPTV_CH + noir::iptv::d().sel);   // OK: zap / open the list / "Meer"
      else if (k == 13) { if (!list_back()) noir::show_screen(noir::S_TV); }   // Back: one step back, then the sources
      else { iptv_move(k); held = k; held_next = millis() + 450; }
      return true;
    }
    if (k == 34 && driving() && code(34) >= 0) {   // OK on the TV: short = OK (on release), held 0.4 s = a long OK
      if (pressed) ok_at = millis() + 400;
      else if (ok_at != 0) { ok_at = 0; ir.send(code(34)); }
      return true;
    }
    if (!pressed) { held = 0; return false; }
    if ((k == 42 || k == 22) && !noir::iptv::d().tv && (on_iptv() || iptv_playing())) { zap_step(k == 42 ? 1 : -1); return true; }   // CH+ / CH-: your list
    if (k == 102) { action(noir::TV_POWER); return true; }   // power key
    if (k == 41) {   // Home key on the TV screen: the TV's Home at once; again within 0.5 s = NOIR Home (elsewhere: module Home)
      if (!driving()) return false;
      const uint32_t t = millis();
      if (home_at != 0 && (int32_t) (t - home_at) < 0) { home_at = 0; noirapp::action(noir::HOME); return true; }
      home_at = t + 500;
      tv_home();
      return true;
    }
    const int c = code(k);
    if (c < 0) return false;
    if (!driving() && nav(k)) return false;   // outside the TV screens (or "Bedient remote") these navigate the remote
    ir.send(c);                                  // the rest (media, channel, colour, volume) reaches the TV everywhere
    if (repeats(k)) { held = k; held_next = millis() + 450; }
    return true;
  }
  void tv_home() {   // infrared when the profile has it, otherwise the LG integration
    const int c = code(41);
    ESP_LOGI("noir", "TV Home (%s)", c >= 0 ? "infrared" : "Home Assistant");
    if (c >= 0) ir.send(c);
    else if (!entity().empty()) ha("webostv.button", {{"entity_id", entity()}, {"button", "HOME"}});
  }
  static void iptv_move(int k) {
    const int c = noir::iptv::d().cols;   // your channels: a grid (up/down a row, left/right one); the lists: rows
    const int step = c > 1 ? (k == 14 ? -c : k == 35 ? c : k == 15 ? -1 : 1) : (k == 14 ? -1 : k == 35 ? 1 : k == 15 ? -5 : 5);
    noir::iptv::select(noir::iptv::d().sel + step);
  }
  void tick(uint32_t now) override {
    noir::speaker_e::repeat_tick(now);
    if (ok_at != 0 && (int32_t) (now - ok_at) >= 0) { ok_at = 0; ir.hold(code(34)); }   // OK still down: the long press
    if (held != 0 && list_keys()) {   // hold up/down in the channel list: keep moving
      if (arrow(held) && (int32_t) (now - held_next) >= 0) { iptv_move(held); held_next = now + 120; }
      return;
    }
    if (held != 0 && (on_screen() || !nav(held)) && (int32_t) (now - held_next) >= 0) {   // hold = repeat
      ir.send(code(held));
      held_next = now + 160;
    }
  }
  void all_off() override { power_off(); }
};

}  // namespace noirapp
