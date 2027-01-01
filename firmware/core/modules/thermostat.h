#pragma once
#include "core.h"
// Module Thermostat: the CV / thermostat - a Home tile "thermostat" with a climate entity (NOIR Builder: Thermostat)
// shows its set and room temperature and opens the thermostat screen (noir-ui.h namespace cv): - and + change the
// set temperature. The state rides along in the /states poll while Home or that screen is on (the climate row:
// [state, -, -, unit, target, current, fan, swing, min, max, modes, fans, swings, hvac_action, step]).
// Keys on the screen: up / down = + / -.
namespace noirapp {

struct Thermostat : Module {
  std::vector<std::string> ents;
  std::map<std::string, std::string> seen;   // entity -> last row (to see changes)
  bool was_open{false};
  const char *name() const override { return "thermostat"; }
  static bool on_screen() { return noir::st().cur_screen == noir::S_CV; }

  void configure(JsonObjectConst) override {
    ents.clear();
    for (JsonObjectConst it : list_of("home")) {
      const std::string t = it["t"] | "", e = it["entity"] | "";
      if (t == "thermostat" && !e.empty() && std::find(ents.begin(), ents.end(), e) == ents.end()) ents.push_back(e);
    }
    if (std::find(ents.begin(), ents.end(), noir::cv::cur()) == ents.end()) noir::cv::cur() = ents.empty() ? "" : ents[0];
    noir::cv::sender() = [](const std::string &e, float v) {
      char b[16];
      snprintf(b, sizeof b, "%.1f", v);
      ESP_LOGI("noir", "Thermostat %s -> %s", e.c_str(), b);
      // a thermostat that is off (SAT after setup: "Uit - Comfort 20") only heats once its mode is heat: changing the
      // temperature on the remote / wall panel switches it on
      if (noir::cv::smart_here()) {   // smart heating: the temperature is its target for today, it picks airco or heating
        noir::cv::smart().target = v;
        if (v > 8) noir::cv::smart().away = false;   // Thuis / Eco / - +: you are home
        ha("noir_remote.smart", {{"target", b}});
        noir::lights_http::soon(lv_tick_get(), 1500);
        return;
      }
      const std::string st = noir::cv::units()[e].state;
      if (st == "off") ha("climate.set_temperature", {{"entity_id", e}, {"temperature", b}, {"hvac_mode", "heat"}});
      else ha("climate.set_temperature", {{"entity_id", e}, {"temperature", b}});
      noir::lights_http::soon(lv_tick_get(), 1500);   // its new state soon
    };
    poll_set("thermostat", {[this]() { return !ents.empty() && (on_screen() || noir::st().cur_screen == noir::S_HOME) && screen_on(); },
                            [this]() { std::string s = "k:,"; for (const std::string &e : ents) s += e + ","; return s; },
                            [this](JsonDocument &doc) { read(doc); }});
  }

  // smart heating ("k:"): [mode, code, target, cv works, airco works, window start, heating entity]
  bool open_prices{false};   // the wall's price panel (kept over the polls)
  bool read_smart(JsonDocument &doc) {
    noir::cv::Smart &m = noir::cv::smart();
    JsonArrayConst k = doc["k:"];
    std::string raw;
    if (!k.isNull()) serializeJson(k, raw);
    if (raw == seen["k:"]) return false;
    seen["k:"] = raw;
    m = noir::cv::Smart();
    if (k.isNull() || k.size() < 7) return true;
    m.away = k[7] | false;
    m.until = k[8] | "";
    JsonArrayConst p = k[9];
    float *v[7] = {&m.power, &m.gas, &m.heat_ac, &m.heat_gas, &m.cop, &m.outside, &m.saved};
    for (int i = 0; i < 7; i++) *v[i] = (!p.isNull() && i < (int) p.size() && p[i].is<float>()) ? p[i].as<float>() : NAN;
    m.prices = open_prices;
    m.on = true;
    m.mode = k[0] | "smart";
    m.code = k[1] | "";
    m.target = k[2] | -1000.0f;
    m.cv_on = k[3] | false;
    m.ac_on = k[4] | false;
    m.start = k[5] | "";
    m.ent = k[6] | "";
    return true;
  }

  // the heating of smart heating shows the smart target and who works, not its own 7 degrees while the airco heats
  static void apply_smart(noir::cv::Unit &n) {
    const noir::cv::Smart &m = noir::cv::smart();
    if (m.target > -999) n.target = m.target;
    const bool works = m.cv_on || m.ac_on;
    n.state = m.mode == "cool" ? "cool" : "heat";
    n.action = works ? (m.code == "cool" || (m.mode == "cool" && m.ac_on) ? "cooling" : "heating") : "idle";
  }

  void read(JsonDocument &doc) {
    std::vector<std::string> which;
    const bool smart_new = read_smart(doc);
    for (const std::string &e : ents) {
      JsonArrayConst v = doc[e];
      if (v.isNull()) continue;
      noir::cv::Unit &n = noir::cv::units()[e];
      if (n.changed != 0 && lv_tick_get() - n.changed < 4000) continue;   // you are just changing it: don't jump back
      std::string raw;
      serializeJson(v, raw);
      const bool smart_e = noir::cv::smart().on && noir::cv::smart().ent == e;
      if (seen[e] == raw && n.known && !(smart_e && smart_new)) continue;
      seen[e] = raw;
      n.state = v[0] | "";
      n.known = !n.state.empty() && n.state != "unavailable" && n.state != "unknown";
      n.target = v[4] | -1000.0f;
      n.current = v[5] | -1000.0f;
      n.tmin = v[8] | 5.0f;
      n.tmax = v[9] | 30.0f;
      n.action = v[13] | "";          // an older NOIR Remote app sends no hvac_action: the screen judges by itself
      n.step = v[14] | 0.5f;
      if (n.step <= 0) n.step = 0.5f;
      if (smart_e && n.known) apply_smart(n);
      which.push_back(e);
    }
    if (which.empty() || !app().built) return;
    if (!noir::info_refresh(which)) noir::home_rebuild(list_of("home"));
    noir::cv::show();
  }

  bool action(int a) override {
    if (a == noir::CV_MIN || a == noir::CV_PLUS) { noir::cv::step(a == noir::CV_PLUS ? 1 : -1); return true; }
    if (a == noir::CV_SMART || a == noir::CV_HEAT || a == noir::CV_COOL || a == noir::CV_AWAY) {   // the climate screen: the mode
      const char *mode = a == noir::CV_SMART ? "smart" : a == noir::CV_HEAT ? "heat" : a == noir::CV_COOL ? "cool" : "away";
      if (a == noir::CV_AWAY) noir::cv::smart().away = !noir::cv::smart().away;
      else { noir::cv::smart().mode = mode; noir::cv::smart().away = false; }
      ha("noir_remote.smart", {{"mode", mode}});
      noir::cv::show();
      noir::lights_http::soon(lv_tick_get(), 2500);
      return true;
    }
    if (a == noir::CV_PRICES) {   // the prices behind the choice on / off
      open_prices = !open_prices;
      noir::cv::smart().prices = open_prices;
      noir::cv::show();
      return true;
    }
    if (a == noir::CV_AIRCO) { noirapp::action(noir::AIRCO); return true; }   // the airco's own screen (fan, swing)
    if (a == noir::CV_HOME || a == noir::CV_ECO || a == noir::CV_OFF) {   // Thuis / Eco / Uit
      noir::cv::preset(a == noir::CV_HOME ? 20.0f : a == noir::CV_ECO ? 18.0f : 7.0f);
      return true;
    }
    return false;
  }

  void all_off() override {   // "Alles uit": the heating to 7 degrees (frost guard), every thermostat on Home
    for (const std::string &e : ents) {
      ESP_LOGI("noir", "Alles uit: %s -> 7", e.c_str());
      ha("climate.set_temperature", {{"entity_id", e}, {"temperature", "7.0"}});
    }
  }

  bool key(int k, bool pressed) override {   // up / down on the thermostat screen
    if (!on_screen() || (k != 14 && k != 35)) return false;
    if (pressed) noir::cv::step(k == 14 ? 1 : -1);
    return true;
  }

  void tick(uint32_t) override {   // the flame / snow only run while the screen is open
    const bool open = noir::cv::on_screen();
    if (open == was_open) return;
    was_open = open;
    noir::cv::show();
    if (open) noir::lights_http::soon(lv_tick_get(), 0);
  }
};

}  // namespace noirapp
