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
      const std::string st = noir::cv::units()[e].state;
      if (st == "off") ha("climate.set_temperature", {{"entity_id", e}, {"temperature", b}, {"hvac_mode", "heat"}});
      else ha("climate.set_temperature", {{"entity_id", e}, {"temperature", b}});
      noir::lights_http::soon(lv_tick_get(), 1500);   // its new state soon
    };
    poll_set("thermostat", {[this]() { return !ents.empty() && (on_screen() || noir::st().cur_screen == noir::S_HOME) && screen_on(); },
                            [this]() { std::string s; for (const std::string &e : ents) s += e + ","; return s; },
                            [this](JsonDocument &doc) { read(doc); }});
  }

  void read(JsonDocument &doc) {
    std::vector<std::string> which;
    for (const std::string &e : ents) {
      JsonArrayConst v = doc[e];
      if (v.isNull()) continue;
      noir::cv::Unit &n = noir::cv::units()[e];
      if (n.changed != 0 && lv_tick_get() - n.changed < 4000) continue;   // you are just changing it: don't jump back
      std::string raw;
      serializeJson(v, raw);
      if (seen[e] == raw && n.known) continue;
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
      which.push_back(e);
    }
    if (which.empty() || !app().built) return;
    if (!noir::info_refresh(which)) noir::home_rebuild(list_of("home"));
    noir::cv::show();
  }

  bool action(int a) override {
    if (a == noir::CV_MIN || a == noir::CV_PLUS) { noir::cv::step(a == noir::CV_PLUS ? 1 : -1); return true; }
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
