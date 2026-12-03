#pragma once
#include "core.h"
// Module Calendar: the calendar screen behind a calendar tile on Home - a week or a month to page through.
// While the screen is open it asks Home Assistant for "c:<entity>~w|m~<offset>" in the /states request (info.py
// cal_view lays the days out) - at once after paging, then every 30 s. The screen itself: noir-ui.h namespace calv.
namespace noirapp {

struct Calendar : Module {
  std::string want;        // the key last asked for: an answer for an older page is ignored
  std::string last;        // the last answer, unchanged = no redraw
  uint32_t asked{0};
  const char *name() const override { return "calendar"; }
  static bool on_screen() { return noir::st().cur_screen == noir::S_CAL; }

  void configure(JsonObjectConst) override {
    noir::calv::fetch() = [this]() { asked = 0; last.clear(); noir::lights_http::soon(lv_tick_get(), 0); };
    poll_set("calendar", {[this]() { return on_screen() && screen_on() && !noir::calv::d().entity.empty() &&
                                            (!noir::calv::d().known || millis() - asked > 30000); },
                          [this]() { want = noir::calv::key(); asked = millis(); return "c:" + want + ","; },
                          [this](JsonDocument &doc) {
                            if (want.empty() || want != noir::calv::key()) return;
                            JsonObjectConst o = doc["c:" + want];
                            if (o.isNull()) {   // Home Assistant sent nothing for it: an older NOIR app, or the calendar failed (HA log)
                              if (on_screen()) ESP_LOGW("noir", "Calendar: no week / month for %s in the answer", want.c_str());
                              return;
                            }
                            ESP_LOGD("noir", "Calendar: %s arrived (%u days)", want.c_str(), (unsigned) o["d"].size());
                            std::string now;
                            serializeJson(o, now);
                            if (now == last && noir::calv::d().known) return;
                            last = now;
                            read(o);
                            noir::calv::show();
                          }});
  }
  static void read(JsonObjectConst o) {
    noir::calv::Data &d = noir::calv::d();
    d.title = o["t"] | "";
    d.wd.clear();
    for (JsonVariantConst w : o["wd"].as<JsonArrayConst>()) d.wd.push_back(w | "");
    d.days.clear();
    for (JsonArrayConst a : o["d"].as<JsonArrayConst>()) {
      noir::calv::Day x;
      x.dom = a[0] | 0;
      x.in = (a[1] | 1) != 0;
      x.today = (a[2] | 0) != 0;
      for (JsonArrayConst e : a[3].as<JsonArrayConst>()) x.ev.push_back({e[0] | "", e[1] | ""});
      d.days.push_back(x);
    }
    d.known = true;
  }
  bool action(int a) override {
    if (a == noir::CAL_PREV || a == noir::CAL_NEXT || a == noir::CAL_TODAY || a == noir::CAL_WEEK || a == noir::CAL_MONTH ||
        a == noir::CAL_CLOSE || (a >= noir::CAL_DAY && a < noir::CAL_DAY + 42))
      return noir::calv::action(a);
    return false;
  }
};

}  // namespace noirapp
