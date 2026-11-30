#pragma once
#include "core.h"
// Module Vacuum: any robot vacuum in Home Assistant (the standard vacuum actions - every brand).
// Configuration (NOIR Builder > Vacuum):
//   vacuum.entity  vacuum.* entity
//   vacuum.name    shown on the screen (the vacuum's name in Home Assistant)
//   vacuum.mode / vacuum.suction / vacuum.mop   select entities of the vacuum (cleaning mode, suction, mop water) -
//                  optional; suction without one = the vacuum's own fan speed. Start cleans everything with them.
//   vacuum.rooms   [{"name":"Kitchen","seg":3}, {"name":"Hall","entity":"script.hall"}]  (up to 8)
//                  seg = the vacuum's room number (NOIR Remote picks the brand's own action: Dreame, Xiaomi,
//                  Roborock); entity = a script, scene or button for any other brand
// States while the screen is open (/states): vacuum [state, -, -, -, battery %, fan speed, "fan|speeds"],
// select [option, -, -, -, "option|list"].
namespace noirapp {

struct Vacuum : Module {
  std::string sig;
  std::vector<int> seg;                 // per room: its number, or -1
  std::vector<std::string> run;         // per room: a script / scene / button, or ""
  const char *name() const override { return "vacuum"; }
  static bool on_screen() { return noir::st().cur_screen == noir::S_VACUUM; }
  static const std::string &entity() { return noir::vac::d().entity; }

  void configure(JsonObjectConst cfg) override {
    JsonObjectConst v = cfg["vacuum"];
    noir::vac::Data &x = noir::vac::d();
    x.entity = v["entity"] | "";
    std::vector<std::string> rooms;
    seg.clear(); run.clear();
    const char *keys[] = {"mode", "suction", "mop"};
    std::string s = x.entity + "|" + std::string(v["name"] | "") + ";";
    for (int i = 0; i < noir::vac::SETTINGS; i++) {
      const std::string e = v[keys[i]] | "";
      if (e != x.set[i].entity) x.set[i] = noir::vac::Setting{e, "", {}};
      s += e + ";";
    }
    for (JsonObjectConst r : v["rooms"].as<JsonArrayConst>()) {
      if ((int) rooms.size() >= noir::vac::MAX_ROOMS) break;
      rooms.push_back(r["name"] | "");
      seg.push_back(r["seg"] | -1);
      run.push_back(r["entity"] | "");
      s += rooms.back() + "|" + std::to_string(seg.back()) + "|" + run.back() + ";";
    }
    if (s != sig) {
      sig = s;
      x.rooms = rooms;
      x.name = v["name"] | "Stofzuiger";
      if (x.name.empty()) x.name = "Stofzuiger";
      if (app().built) noir::rebuild_all();
    }
    poll_set("vacuum", {[]() { return on_screen() && screen_on() && !entity().empty(); },
                        []() {
                          std::string e = entity() + ",";
                          for (auto &st : noir::vac::d().set) if (!st.entity.empty()) e += st.entity + ",";
                          return e;
                        },
                        [](JsonDocument &doc) {
                          noir::vac::Data &d = noir::vac::d();
                          JsonArrayConst a = doc[entity()];
                          if (!a.isNull()) {
                            d.state = a[0] | "";
                            d.battery = a[4] | -1;
                            if (d.set[noir::vac::SUCTION].entity.empty()) {   // suction = the vacuum's fan speed
                              d.set[noir::vac::SUCTION].value = a[5] | "";
                              d.set[noir::vac::SUCTION].options = split(a[6] | "");
                            }
                          }
                          for (auto &st : d.set) {
                            if (st.entity.empty()) continue;
                            JsonArrayConst o = doc[st.entity];
                            if (o.isNull()) continue;
                            st.value = o[0] | "";
                            st.options = split(o[4] | "");
                          }
                          noir::vac::show();
                        }});
  }
  static std::vector<std::string> split(const std::string &list) {
    std::vector<std::string> out;
    for (size_t p = 0; p < list.size();) {
      size_t q = list.find('|', p);
      if (q == std::string::npos) q = list.size();
      if (q > p) out.push_back(list.substr(p, q - p));
      p = q + 1;
    }
    return out;
  }
  void call(const char *svc, noir::Data extra = {}) {
    extra["entity_id"] = entity();
    ha(svc, extra);
    noir::lights_http::soon(lv_tick_get(), 800);   // the new state soon
  }
  bool action(int a) override {
    noir::vac::Data &d = noir::vac::d();
    if (a == noir::VACUUM) {
      if (entity().empty()) { noir::toast("Choose your vacuum in NOIR Builder > Vacuum"); return true; }
      noir::show_screen(noir::S_VACUUM);
      return true;
    }
    if (entity().empty()) return false;
    switch (a) {
      case noir::VAC_START:
        if (noir::vac::busy()) { call("vacuum.pause"); d.state = "paused"; }
        else { call("vacuum.start"); d.state = "cleaning"; }
        noir::vac::show();
        return true;
      case noir::VAC_DOCK: call("vacuum.return_to_base"); d.state = "returning"; noir::vac::show(); return true;
      case noir::VAC_LOCATE: call("vacuum.locate"); noir::toast(noir::tr("Zoek")); return true;
      default: break;
    }
    if (a >= noir::VAC_SET && a < noir::VAC_SET + noir::vac::SETTINGS) {   // next option
      noir::vac::Setting &st = d.set[a - noir::VAC_SET];
      if (st.options.empty()) return true;
      size_t i = 0;
      while (i < st.options.size() && st.options[i] != st.value) i++;
      st.value = st.options[(i + 1) % st.options.size()];
      if (st.entity.empty()) call("vacuum.set_fan_speed", {{"fan_speed", st.value}});
      else { ha("select.select_option", {{"entity_id", st.entity}, {"option", st.value}}); noir::lights_http::soon(lv_tick_get(), 800); }
      noir::vac::show();
      return true;
    }
    if (a >= noir::VAC_ROOM && a < noir::VAC_ROOM + (int) seg.size()) {
      const int i = a - noir::VAC_ROOM;
      const std::string &e = run[i];
      if (!e.empty()) {
        const std::string dom = e.substr(0, e.find('.'));
        ha(dom == "button" ? "button.press" : dom == "scene" ? "scene.turn_on" : "script.turn_on", {{"entity_id", e}});
      } else if (seg[i] >= 0) {
        ha("noir_remote.vacuum_room", {{"entity_id", entity()}, {"segment", std::to_string(seg[i])}});
      }
      noir::toast(d.rooms[i].c_str());
      d.state = "cleaning";
      noir::vac::show();
      return true;
    }
    return false;
  }
};

}  // namespace noirapp
