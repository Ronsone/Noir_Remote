// NOIR simulator - the remote's screens (firmware/core/noir-ui.h, the same code as the firmware) in a window on your PC
// (LVGL 9.5 + SDL2). Home Assistant, the TV and infrared are simulated: what the remote would send is printed.
//
// Mouse = finger. Keys: arrows = D-pad, Enter = OK, Backspace/Esc = Back, H = Home, space = play/pause,
// + / - / M = volume/mute, P = screenshot (noir-<n>.bmp), Q = quit.
// --demo walks every screen, saves a screenshot of each and quits. --en = English screens.
// --size WxH = another screen (e.g. 800x480, 1280x800): the layout follows the size (columns, scale).
// --grid = a Home with weather, calendar and value tiles too (sample data). --clock HH:MM = fixed time (screenshots).

#include "lvgl.h"
#include "ArduinoJson.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

extern "C" {
extern const lv_font_t inter12, inter14, inter16, inter20, inter48, mdi20;
}
#include "noir-ui.h"
#include "noir_assets.h"
#include "logos.h"

using namespace noir;

// ---------------------------------------------------------------- sample home (as from NOIR Builder)
static const char *HOME_JSON = R"([
 {"t":"action","label":"TV","icon":"noir:tv","x":0,"y":0,"w":3,"h":2,"fn":"tv"},
 {"t":"action","label":"Audio","icon":"noir:audio","x":3,"y":0,"w":3,"h":2,"fn":"audio"},
 {"t":"action","label":"Verlichting","icon":"noir:licht","x":0,"y":2,"w":3,"h":2,"fn":"lights"},
 {"t":"action","label":"Scènes","icon":"noir:scenes","x":3,"y":2,"w":3,"h":2,"fn":"scenes"},
 {"t":"action","label":"Airco","icon":"mdi:air-conditioner","x":0,"y":4,"w":3,"h":2,"fn":"airco"},
 {"t":"action","label":"Alles uit","icon":"mdi:power","x":3,"y":4,"w":3,"h":2,"fn":"alloff"}
])";
static const char *HOME_JSON_EN = R"([
 {"t":"action","label":"TV","icon":"noir:tv","x":0,"y":0,"w":3,"h":2,"fn":"tv"},
 {"t":"action","label":"Audio","icon":"noir:audio","x":3,"y":0,"w":3,"h":2,"fn":"audio"},
 {"t":"action","label":"Lights","icon":"noir:licht","x":0,"y":2,"w":3,"h":2,"fn":"lights"},
 {"t":"action","label":"Scenes","icon":"noir:scenes","x":3,"y":2,"w":3,"h":2,"fn":"scenes"},
 {"t":"action","label":"Airco","icon":"mdi:air-conditioner","x":0,"y":4,"w":3,"h":2,"fn":"airco"},
 {"t":"action","label":"All off","icon":"mdi:power","x":3,"y":4,"w":3,"h":2,"fn":"alloff"}
])";
// --grid: the same tiles plus weather, calendar and values in their sizes (S, W, L)
static const char *GRID_JSON = R"([
 {"t":"weather","entity":"weather.thuis","size":"W"},
 {"t":"calendar","entity":"calendar.gezin","size":"L"},
 {"t":"action","label":"TV","icon":"noir:tv","fn":"tv","size":"S"},
 {"t":"action","label":"Audio","icon":"noir:audio","fn":"audio","size":"S"},
 {"t":"action","label":"Verlichting","icon":"noir:licht","fn":"lights","size":"S"},
 {"t":"action","label":"Scènes","icon":"noir:scenes","fn":"scenes","size":"S"},
 {"t":"action","label":"Airco","icon":"mdi:air-conditioner","fn":"airco","size":"W"},
 {"t":"value","label":"BTC","entity":"sensor.btc_eur","size":"S"},
 {"t":"value","label":"ETH","entity":"sensor.eth_eur","size":"S"},
 {"t":"value","label":"AEX","entity":"sensor.aex","size":"W"},
 {"t":"action","label":"Alles uit","icon":"mdi:power","fn":"alloff","size":"S"}
])";
static const char *GRID_JSON_EN = R"([
 {"t":"weather","entity":"weather.thuis","size":"W"},
 {"t":"calendar","entity":"calendar.gezin","size":"L"},
 {"t":"action","label":"TV","icon":"noir:tv","fn":"tv","size":"S"},
 {"t":"action","label":"Audio","icon":"noir:audio","fn":"audio","size":"S"},
 {"t":"action","label":"Lights","icon":"noir:licht","fn":"lights","size":"S"},
 {"t":"action","label":"Scenes","icon":"noir:scenes","fn":"scenes","size":"S"},
 {"t":"action","label":"Airco","icon":"mdi:air-conditioner","fn":"airco","size":"W"},
 {"t":"value","label":"BTC","entity":"sensor.btc_eur","size":"S"},
 {"t":"value","label":"ETH","entity":"sensor.eth_eur","size":"S"},
 {"t":"value","label":"AEX","entity":"sensor.aex","size":"W"},
 {"t":"action","label":"All off","icon":"mdi:power","fn":"alloff","size":"S"}
])";
static const char *SCENES_JSON = R"([
 {"t":"action","label":"Film","icon":"mdi:movie-open"},
 {"t":"action","label":"Diner","icon":"mdi:silverware-fork-knife"},
 {"t":"action","label":"Avond","icon":"mdi:weather-night"}
])";
static const char *SCENES_JSON_EN = R"([
 {"t":"action","label":"Movie","icon":"mdi:movie-open"},
 {"t":"action","label":"Dinner","icon":"mdi:silverware-fork-knife"},
 {"t":"action","label":"Evening","icon":"mdi:weather-night"}
])";
static const char *LAMPS = "Woonkamer=light.woonkamer|Eettafel=light.eettafel|Keuken=light.keuken|Gang=switch.gang";
static const char *LAMPS_EN = "Living room=light.woonkamer|Dining table=light.eettafel|Kitchen=light.keuken|Hall=switch.gang";

static JsonDocument g_home, g_scenes;
static bool g_demo = false, g_grid = false, g_spat = false;
static int g_w = 240, g_h = 320, g_hh = -1, g_mm = 0;

// ---------------------------------------------------------------- Home Assistant
// In the browser (phone, HA panel /noir) actions go to the real Home Assistant through JavaScript (noir-phone.js);
// on the PC they are printed.
#ifdef __EMSCRIPTEN__
EM_JS(void, js_ha, (const char *svc, const char *json), {
  if (Module.noirHa) Module.noirHa(UTF8ToString(svc), JSON.parse(UTF8ToString(json)));
});
static bool g_web = true;
#else
static void js_ha(const char *, const char *) {}
static bool g_web = false;
#endif
static void ha_send(const std::string &svc, const Data &d) {
  JsonDocument j;
  for (auto &kv : d) j[kv.first] = kv.second;
  std::string out;
  serializeJson(j, out);
  js_ha(svc.c_str(), out.c_str());
}
static void ha_print(const std::string &svc, const Data &d) {
  if (g_web) { ha_send(svc, d); return; }
  std::printf("[HA] %s", svc.c_str());
  for (auto &kv : d) std::printf("  %s=%s", kv.first.c_str(), kv.second.c_str());
  std::printf("\n");
}
static void ha_stub(const std::string &svc, Data d) {
  ha_print(svc, d);
  if (svc == "media_player.turn_off" && d["entity_id"] == tv::entity_ref()) tv_status("off", "");
}

static void sample_audio() {
  audio::Data &x = audio::d();
  x.speaker_e = "media_player.woonkamer"; x.muziek = x.speaker_e; x.sub_e = "number.woonkamer_sw_gain";
  x.speaker_state = "on"; x.src = 2; x.volume = 38; x.sub = 2; x.sub_known = true;
  x.sp_state = "playing"; x.title = "Midnight Drive"; x.artist = "Nova Lane";
}
// sample weather, calendar and values (in the firmware a module fills info:: from Home Assistant - phase 4)
static void sample_info() {
  const bool en = english();
  info::Weather w;
  w.known = true; w.place = "Utrecht"; w.cond = "partlycloudy"; w.temp = 12; w.lo = 9; w.hi = 14;
  w.hours = {{"15:00", 13}, {"16:00", 12}, {"17:00", 11}, {"18:00", 10}};
  w.days = en ? std::vector<info::Day>{{"Fri", 14, 8}, {"Sat", 11, 6}, {"Sun", 9, 4}, {"Mon", 12, 7}, {"Tue", 13, 8}}
              : std::vector<info::Day>{{"vr", 14, 8}, {"za", 11, 6}, {"zo", 9, 4}, {"ma", 12, 7}, {"di", 13, 8}};
  info::weather()["weather.thuis"] = w;
  info::calendar()["calendar.gezin"] = {
      {"Vandaag", "14:00", en ? "Dentist" : "Tandarts", en ? "City centre" : "Centrum"},
      {"Vandaag", "19:30", en ? "Football practice" : "Voetbal Jesse", en ? "Sports park" : "Sportpark"},
      {"Morgen", "09:00", en ? "Team meeting" : "Overleg werk", "Teams"},
      {"Morgen", "12:30", en ? "Lunch with Sanne" : "Lunch met Sanne", ""},
      {en ? "Sat 29 Nov" : "za 29 nov", "10:00", en ? "Market" : "Markt", ""}};
  auto val = [](const char *e, const char *name, const char *text, const char *ch, int trend, std::vector<float> h) {
    info::Value v; v.known = true; v.name = name; v.text = text; v.change = ch; v.trend = trend; v.history = h;
    info::values()[e] = v;
  };
  val("sensor.btc_eur", "BTC", "\xE2\x82\xAC" " 84.210", "+2,4%", 1, {80, 81, 79, 82, 83, 82, 85, 84, 86, 88, 87, 90});
  val("sensor.eth_eur", "ETH", "\xE2\x82\xAC" " 3.122", "+1,1%", 1, {3, 4, 3, 5, 4, 6, 5, 6});
  val("sensor.aex", "AEX", "912,3", "-0,6%", -1, {92, 91, 92, 90, 89, 90, 88, 89, 87, 88, 86, 85});
}

static void sample_airco() {
  airco::Data &d = airco::d();
  airco::Unit u;
  u.name_s = english() ? "Living room" : "Woonkamer";
  u.is_on = true; u.mode = 1; u.temp = 21; u.room = 23;
  u.fans = airco::mhi::fans();
  u.swings = airco::mhi::swings();
  u.tmin = 18; u.tmax = 30;
  d.units = {u};
  d.cur = 0;
  airco::on_change() = [](int i) {
    const airco::Unit &n = airco::d().units[i];
    std::printf("[IR] Mitsubishi Heavy: %s mode %d %d C fan %d swing %d\n", n.is_on ? "on" : "off", n.mode, n.temp, n.fan, n.swing);
  };
}

// Bigger screen: the same fonts at u x their size, rendered from the firmware's TTF files (the firmware gets them
// from its board file instead)
static std::vector<char> read_file(const char *name) {
  std::string p = std::string(NOIR_FONT_DIR) + "/" + name;
  std::vector<char> d;
  FILE *f = std::fopen(p.c_str(), "rb");
  if (f == nullptr) { std::printf("[sim] missing %s\n", p.c_str()); return d; }
  std::fseek(f, 0, SEEK_END); d.resize(std::ftell(f)); std::fseek(f, 0, SEEK_SET);
  if (std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
  std::fclose(f);
  return d;
}
static Fonts scaled_fonts() {
  static std::vector<char> inter = read_file("Inter-Regular.ttf"), mdi = read_file("mdi-subset.ttf");
  auto ttf = [](std::vector<char> &d, int size) { return lv_tiny_ttf_create_data(d.data(), d.size(), sc(size)); };
  return Fonts{ttf(inter, 12), ttf(inter, 14), ttf(inter, 16), ttf(mdi, 20), ttf(inter, 20), ttf(inter, 48)};
}

// ---------------------------------------------------------------- the phone: configuration and states from Home Assistant
static JsonDocument g_cfg;
// the device's payload from NOIR Remote (as the remote fetches it) + {"info": {"i:weather.x": {...}}}
extern "C" void noir_web_config(const char *json) {
  if (deserializeJson(g_cfg, json)) return;
  g_home.clear(); g_home.set(g_cfg["home"]);
  g_scenes.clear(); g_scenes.set(g_cfg["scenes"]);
  english() = std::string(g_cfg["lang"] | "nl") != "nl";
  texts().clear();
  for (JsonPairConst kv : g_cfg["texts"].as<JsonObjectConst>()) texts()[kv.key().c_str()] = kv.value().as<std::string>();
  if (!lamps_from_items(g_cfg["lights"].as<JsonArrayConst>())) lamps().clear();
  tv::entity_ref() = g_cfg["tv"]["entity"] | "";
  tv_mouse() = g_cfg["tv"]["mouse"] | false;
  tv_apps().clear();
  for (JsonObjectConst a : g_cfg["tv"]["apps"].as<JsonArrayConst>()) tv_apps().push_back({a["name"] | "", a["source"] | "", a["logo"] | ""});
  for (JsonPairConst kv : g_cfg["info"].as<JsonObjectConst>()) {   // same objects as the remote's module Info gets
    const std::string e = std::string(kv.key().c_str()).substr(2), d = e.substr(0, e.find('.'));
    JsonObjectConst o = kv.value();
    if (d == "weather") {
      info::Weather w; w.known = true; w.cond = o["c"] | ""; w.place = o["p"] | ""; w.temp = o["t"] | 0; w.lo = o["lo"] | 0; w.hi = o["hi"] | 0;
      for (JsonArrayConst h : o["h"].as<JsonArrayConst>()) w.hours.push_back({h[0] | "", h[1] | 0});
      for (JsonArrayConst x : o["d"].as<JsonArrayConst>()) w.days.push_back({x[0] | "", x[1] | 0, x[2] | 0});
      info::weather()[e] = w;
    } else if (d == "calendar") {
      std::vector<info::Event> ev;
      for (JsonArrayConst x : o["ev"].as<JsonArrayConst>()) ev.push_back({x[0] | "", x[1] | "", x[2] | "", x[3] | ""});
      info::calendar()[e] = ev;
    } else {
      info::Value v; v.known = true; v.name = o["n"] | ""; v.text = o["v"] | ""; v.change = o["ch"] | ""; v.trend = o["tr"] | 0;
      for (float f : o["hs"].as<JsonArrayConst>()) v.history.push_back(f);
      info::values()[e] = v;
    }
  }
  rebuild_all();
}
// The page resized or showed the canvas again (Home Assistant opening the panel, the sidebar, a tab coming back): the
// browser may have wiped the canvas, and LVGL only redraws what changes - so draw everything again.
extern "C" void noir_web_redraw() {
  lv_obj_invalidate(lv_screen_active());
  lv_obj_invalidate(lv_layer_top());
}
// {"light.x": ["on", 128], "media_player.tv": ["on", -1, "HDMI 1"]} - lamps and the TV
extern "C" void noir_web_states(const char *json) {
  JsonDocument d;
  if (deserializeJson(d, json)) return;
  for (Lamp &l : lamps()) {
    JsonArrayConst v = d[l.entity_ref];
    if (!v.isNull()) { l.state = v[0] | ""; l.bri = v[1] | -1; }
  }
  lamps_text();
  JsonArrayConst t = d[tv::entity_ref()];
  if (!t.isNull()) tv_status(t[0] | "", t[2] | "");
}

// Sample calendar screen (in the firmware module Calendar asks Home Assistant): today = Wednesday 2 December 2026
static void demo_cal() {
  calv::Data &d = calv::d();
  d.wd = {"ma", "di", "wo", "do", "vr", "za", "zo"};
  d.days.clear();
  auto events = [](int m, int dom) {   // m: 11 Nov, 12 Dec, 13 Jan
    std::vector<std::pair<std::string, std::string>> e;
    if (m == 12 && dom == 2) e = {{"08:30", "Tandarts"}, {"12:00", "Lunch met Sanne"}, {"22:00", "Voetbal kijken"}};
    if (m == 12 && dom == 3) e = {{"19:30", "Padel"}};
    if (m == 12 && dom == 4) e = {{"09:00", "Werk - kwartaaloverleg"}, {"18:00", "Etentje bij Sam"}};
    if (m == 12 && dom == 5) e = {{"\xC2\xB7", "Sinterklaas"}, {"14:00", "Pakjesavond oma"}};
    if (m == 12 && dom == 9) e = {{"19:30", "Padel"}};
    if (m == 12 && dom == 12) e = {{"\xC2\xB7", "Weekend weg"}};
    if (m == 12 && dom == 13) e = {{"\xC2\xB7", "Weekend weg"}};
    if (m == 12 && dom == 17) e = {{"10:00", "Kapper"}, {"15:00", "Oudergesprek"}, {"20:00", "Bandrepetitie"}, {"+", "2"}};
    if (m == 12 && dom == 24) e = {{"\xC2\xB7", "Kerstavond"}};
    if (m == 12 && (dom == 25 || dom == 26)) e = {{"\xC2\xB7", dom == 25 ? "Eerste kerstdag" : "Tweede kerstdag"}};
    if (m == 12 && dom == 31) e = {{"\xC2\xB7", "Oudejaarsavond"}};
    if (m == 13 && dom == 1) e = {{"\xC2\xB7", "Nieuwjaarsdag"}};
    return e;
  };
  const int offset = d.offset;
  if (d.month) {
    d.title = offset == 0 ? "december 2026" : offset < 0 ? "november 2026" : "januari 2027";
    for (int i = 0; i < 42; i++) {   // from Monday 30 November
      calv::Day x;
      const int m = i == 0 ? 11 : i <= 31 ? 12 : 13;
      x.dom = i == 0 ? 30 : i <= 31 ? i : i - 31;
      x.in = m == 12 || offset != 0;
      x.today = offset == 0 && m == 12 && x.dom == 2;
      if (offset == 0) x.ev = events(m, x.dom);
      d.days.push_back(x);
    }
  } else {
    d.title = "30 nov \xE2\x80\x93 6 dec";
    for (int i = 0; i < 7; i++) {
      calv::Day x;
      x.dom = i == 0 ? 30 : i;
      x.today = offset == 0 && i == 2;
      if (offset == 0) x.ev = events(i == 0 ? 11 : 12, x.dom);
      d.days.push_back(x);
    }
  }
  d.known = true;
  calv::show();
}

// Sample music screen (in the firmware module Music asks Home Assistant / Music Assistant)
static void demo_music() {
  mus::Data &d = mus::d();
  d.players = {{"media_player.woonkamer", "Woonkamer", "playing"}, {"media_player.keuken", "Keuken", "idle"},
               {"media_player.slaapkamer", "Slaapkamer", "paused"}, {"media_player.kef", "KEF LSX", "off"}};
  if (d.sel.empty()) d.sel = "media_player.woonkamer";
  d.title = "Midnight City"; d.artist = "M83"; d.state = "playing"; d.pos = 83; d.dur = 243; d.at_ms = lv_tick_get();
  d.vol = 35; d.shuffle = true; d.repeat = "all"; d.art = "c0ffee000001";
  const char *pl[][2] = {{"Discover Weekly", "Spotify"}, {"Chill Evening", ""}, {"Daily Mix 1", "M83, Air, Phoenix"},
                         {"Dinner Jazz", ""}, {"Top 2000", "NPO Radio 2"}, {"Focus", ""}, {"Roadtrip", ""}, {"90s Hits", ""}};
  const char *rd[][2] = {{"NPO Radio 2", ""}, {"Radio 538", ""}, {"Qmusic", ""}, {"Sky Radio", ""}, {"BNR Nieuwsradio", ""}, {"Radio 10", ""}};
  d.lib.clear();
  if (!d.open_uri.empty()) {   // an opened playlist: its songs (in the firmware: music.py _tracks)
    const char *sg[][2] = {{"Midnight City", "M83"}, {"Kids", "MGMT"}, {"Lisztomania", "Phoenix"}, {"Sexy Boy", "Air"},
                           {"Young Folks", "Peter Bjorn and John"}, {"Electric Feel", "MGMT"}, {"1901", "Phoenix"}, {"Wait", "M83"}};
    for (int i = 0; i < 8; i++) d.lib.push_back({sg[i][0], sg[i][1], "", "track://s" + std::to_string(i), "track"});
  } else if (d.tab == 3) {   // the search: the demo types "m83"
    if (d.query.empty()) d.query = "m83";
    const char *tr[][2] = {{"Midnight City", "M83"}, {"Wait", "M83"}, {"Outro", "M83"}, {"Hurry Up, We're Dreaming", "M83"}, {"M83", ""}};
    for (int i = 0; i < 5; i++) d.lib.push_back({tr[i][0], tr[i][1], "c0ffee3000" + std::to_string(10 + i), "track://" + std::to_string(i), i == 4 ? "artist" : "track"});
  } else if (d.tab == 1) for (int i = 0; i < 6; i++) d.lib.push_back({rd[i][0], rd[i][1], "c0ffee1000" + std::to_string(10 + i), "radio://" + std::to_string(i), "radio"});
  else for (int i = 0; i < 8; i++) d.lib.push_back({pl[i][0], pl[i][1], "c0ffee2000" + std::to_string(10 + i), "playlist://" + std::to_string(i), "playlist"});
  d.known = d.lib_known = true;
  mus::show();
  // the pictures "arrive" (in the firmware module Pictures fetches them from Home Assistant)
  auto &w = pics::wants();
  for (const pics::Want &x : w) {
    const uint32_t seed = std::hash<std::string>()(x.id);
    auto *buf = (uint16_t *) malloc((size_t) x.w * x.h * 2);
    for (int yy = 0; yy < x.h; yy++)
      for (int xx = 0; xx < x.w; xx++) {
        const int r = ((seed & 0xFF) * (x.w - xx) / x.w + 40 * yy / x.h) & 0xFF, g = (((seed >> 8) & 0x7F) + 60 * yy / x.h) & 0xFF,
                  b = (((seed >> 16) & 0xFF) * (xx + yy) / (x.w + x.h)) & 0xFF;
        buf[yy * x.w + xx] = (uint16_t) (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
      }
    auto *dsc = (lv_image_dsc_t *) calloc(1, sizeof(lv_image_dsc_t));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC; dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = x.w; dsc->header.h = x.h; dsc->header.stride = x.w * 2;
    dsc->data = (const uint8_t *) buf; dsc->data_size = (uint32_t) x.w * x.h * 2;
    pics::have()[pics::key(x.id, x.w, x.h)] = dsc;
  }
  w.clear();
  mus::art_ready();
}

// ---------------------------------------------------------------- actions (as noirapp::action in the firmware)
static void run_tile(int i) {
  JsonArrayConst items = g_home.as<JsonArrayConst>();
  if (i < 0 || i >= (int) items.size()) return;
  const std::string fn = items[i]["fn"] | "";
  extern void action(int a);
  if (std::string(items[i]["t"] | "") == "thermostat") {   // the thermostat screen for this climate entity
    cv::cur() = items[i]["entity"] | ""; cv::title() = items[i]["label"] | ""; show_screen(S_CV); cv::show(); return;
  }
  if (std::string(items[i]["t"] | "") == "media") { mus::d().sel = items[i]["entity"] | ""; action(MUSIC); return; }   // Now playing: the music screen
  if (fn == "tv") action(TV);
  else if (fn == "audio") action(AUDIO);
  else if (fn == "lights") action(LIGHTS);
  else if (fn == "scenes") action(SCENES);
  else if (fn == "airco") action(AIRCO);
  else if (fn == "alloff") action(SCENE_ALL_OFF);
  else if (fn == "mouse") action(MOUSE);
  else if (fn == "vacuum") action(VACUUM);
  else if (fn == "music") action(MUSIC);
  else if (!fn.empty()) std::printf("[remote] tile %d: %s\n", i, fn.c_str());
  else {   // an entity tile (as module Home): scene/script run, light/switch toggle; info tiles only show
    const std::string e = items[i]["entity"] | "", t = items[i]["t"] | "";
    if (t == "calendar" && !e.empty()) { show_screen(S_CAL); calv::fetch() = []() { demo_cal(); }; calv::open(e); return; }
    if (e.empty() || t == "weather" || t == "calendar" || t == "value") return;
    if (e.rfind("scene.", 0) == 0) ha_print("scene.turn_on", {{"entity_id", e}});
    else if (e.rfind("script.", 0) == 0) ha_print("script.turn_on", {{"entity_id", e}});
    else if (e.rfind("light.", 0) == 0) ha_print("light.toggle", {{"entity_id", e}});
    else ha_print("homeassistant.toggle", {{"entity_id", e}});
  }
}

void action(int a) {
  if (a >= SCENE && a < SCENE + 40) {
    JsonArrayConst it = g_scenes.as<JsonArrayConst>();
    if (a - SCENE < (int) it.size()) {
      const std::string e = it[a - SCENE]["entity"] | "";
      if (!e.empty()) ha_print(e.rfind("script.", 0) == 0 ? "script.turn_on" : "scene.turn_on", {{"entity_id", e}});
      toast(it[a - SCENE]["label"] | "Scene");
    }
    return;
  }
  if (calv::action(a)) return;
  if (a == CV_MIN || a == CV_PLUS) { cv::step(a == CV_PLUS ? 1 : -1); return; }
  if (a == CV_PRICES) { cv::smart().prices = !cv::smart().prices; cv::show(); return; }
  if (a == MUSIC) { show_screen(S_MUSIC); mus::fetch() = []() { demo_music(); }; mus::open(); return; }
  if (a >= MUS_PLAY && a < MUS_ITEM + mus::MUS_MAX) { mus::action(a); return; }
  if (a == BACK && mus::action(a)) return;   // the remote's music list page: back to Now playing
  if (a >= ITEM && a < ITEM + 400) { run_tile(a - ITEM); return; }   // (the higher actions below: TV, IPTV)
  if (a >= AUDIO_SOURCE && a < AUDIO_SOURCE + audio::MAX_SOURCES) { audio::source_select(a - AUDIO_SOURCE); return; }
  if (a >= AIRCO_MODE && a < AIRCO_MODE + airco::MODES) { airco::mode(a - AIRCO_MODE); return; }
  if (a >= LAMP && a < LAMP + 12) { lamp_toggle(a - LAMP, lv_tick_get()); return; }
  if (a >= TV_APP && a < TV_APP + (int) tv_apps().size()) {
    const TvApp &app = tv_apps()[a - TV_APP];
    if (!tv_aan()) tv_status("on", "");
    ha_print("media_player.select_source", {{"entity_id", tv::entity_ref()}, {"source", app.source}});
    tv_status("on", app.source);
    toast(app.name.c_str());
    tv_now() = a - TV_APP;   // one level deeper: the TV driving this source
    tvnow_fill();
    show_screen(S_TVNOW);
    return;
  }
  if (a >= TV_EXTRA && a < TV_EXTRA + 4) { toast("Extra"); return; }
  if (a == IPTV_LISTS || (a >= IPTV_CH && a < IPTV_CH + iptv::MAX && iptv::d().view != iptv::MINE)) {   // TiviBro's lists (sample)
    iptv::Data &x = iptv::d();
    if (a == IPTV_LISTS) iptv::view(x.view == iptv::MINE ? iptv::LISTS : iptv::MINE);
    else if (x.view == iptv::LISTS) iptv::open_list(a - IPTV_CH, 0);
    else if (a - IPTV_CH == (int) x.page.size() && iptv::more()) iptv::open_list(x.open, x.off + (int) x.page.size());
    else if (a - IPTV_CH < (int) x.page.size()) {
      iptv::select(a - IPTV_CH); toast(x.page[a - IPTV_CH].c_str());
      ha_print("noir_remote.tivibro_play", {{"rev", "7"}, {"list", std::to_string(x.open)}, {"index", std::to_string(x.off + a - IPTV_CH)}});
      return;
    }
    if (x.view == iptv::LISTS) { x.lists = {"Favorieten", "NETHERLANDS | General", "NETHERLANDS | News & Documentaries", "NETHERLANDS | Sport", "BELGIUM | General", "Films", "Kids", "Muziek"}; x.lists_known = true; x.rev = 7; }
    if (x.view == iptv::LIST && !x.page_known) {   // what Home Assistant answers for "l:<list>.<from>"
      static const char *sport[] = {"Ziggo Sport", "Ziggo Sport 2", "Ziggo Sport 3", "Ziggo Sport 4", "ESPN", "ESPN 2", "ESPN 3", "ESPN 4", "Eurosport 1", "Eurosport 2", "Viaplay 1", "Viaplay 2", "Sky Sports F1", "Sky Sports Main", "DAZN 1", "Canal+ Sport"};
      x.total = x.open == 3 ? 64 : 12;
      for (int i = x.off; i < std::min(x.total, x.off + iptv::PAGE); i++)
        x.page.push_back(std::to_string(100 + i) + "  " + (x.open == 3 ? std::string(sport[i % 16]) + (i >= 16 ? " " + std::to_string(i / 16 + 1) : "") : x.lists[x.open] + " " + std::to_string(i + 1)));
      x.page_known = true;
    }
    tvnow_fill();
    return;
  }
  if (a >= IPTV_CH && a < IPTV_CH + (int) iptv::d().ch.size()) {   // the channel list: only the stream id goes out
    const iptv::Ch &c = iptv::d().ch[a - IPTV_CH];
    iptv::set_last(c.sid);
    iptv::select(a - IPTV_CH);
    toast(c.name.c_str());
    ha_print("noir_remote.iptv_zap", {{"stream_id", std::to_string(c.sid)}});
    return;
  }
  switch (a) {
    case TV: {   // straight to driving the TV (firmware module Tv): its source when NOIR knows it, else the TV itself
      int p = -1;
      for (size_t i = 0; i < tv_apps().size(); i++) if (tv_aan() && tv_apps()[i].source == st().tv_src) p = (int) i;
      tv_now() = p;
      tvnow_fill();
      show_screen(S_TVNOW);
      break;
    }
    case TV_POWER:
      if (tv_aan()) { ha_print("media_player.turn_off", {{"entity_id", tv::entity_ref()}}); tv_status("off", ""); toast("TV uit"); }
      else { tv_status("on", "Live TV"); toast("TV aan"); }
      break;
    case AUDIO: if (g_web) { toast("Audio: op de remote"); break; } show_screen(S_AUDIO); break;
    case AUDIO_POWER: audio::toggle_power(); break;
    case AUDIO_NOW: if (!audio::d().muziek.empty()) mus::d().sel = audio::d().muziek; action(MUSIC); break;   // tap "now playing": the music screen
    case LIGHTS: show_screen(S_LIGHTS); break;
    case SCENES: show_screen(S_SCENES); break;
    case SCENE_ALL_OFF:
      for (auto &l : lamps()) l.state = "off";
      lamps_text();
      ha_print("light.turn_off", {{"entity_id", "all lamps"}});
      toast("Alles uit");
      break;
    case AIRCO: if (g_web) { toast("Airco: op de remote"); break; } show_screen(S_AIRCO); break;
    case MOUSE: if (tv_mouse()) show_screen(S_MOUSE); else toast("De muis werkt met een LG webOS-tv"); break;
    case KEYS: if (tv_mouse()) show_screen(S_KEYS); else toast("De muis werkt met een LG webOS-tv"); break;
    case VACUUM: show_screen(S_VACUUM); break;
    case VAC_START: vac::d().state = vac::busy() ? "paused" : "cleaning"; vac::show(); ha_print(vac::busy() ? "vacuum.start" : "vacuum.pause", {}); break;
    case VAC_DOCK: vac::d().state = "returning"; vac::show(); ha_print("vacuum.return_to_base", {}); break;
    case VAC_LOCATE: toast("Zoek"); break;
    case KEY_TYPE: keys::type(); break;
    case KEY_DEL: keys::del(); break;
    case KEY_SPACE: keys::space(); break;
    case KEY_ENTER: keys::enter(); break;
    case AIRCO_POWER: airco::toggle_power(); break;
    case AIRCO_MIN: airco::temp_stap(-1); break;
    case AIRCO_PLUS: airco::temp_stap(1); break;
    case AIRCO_FAN: airco::fan_next(); break;
    case AIRCO_SWING: airco::swing_next(); break;
    case AIRCO_UNIT: airco::unit_next(); break;
    case KEYTEST: keytest::reset(); show_screen(S_TEST); break;
    case TEST_RESET: keytest::reset(); break;
    case SETTINGS: show_screen(S_SETTINGS); break;
    case SET_FULL: case SET_ECO: eco_mode() = a == SET_ECO; rebuild_all(); break;
    case SET_WIFI: toast("Reconnecting Wi-Fi\xE2\x80\xA6"); break;
    case DIM_DONE: dimmer_close(); break;
    case BACK:
      if (choice().over != nullptr) choice_close();
      else if (dimmer().over != nullptr) dimmer_close();
      else if (calv::ui().over != nullptr) calv::close();
      else if (st().cur_screen == S_TVNOW) show_screen(S_TV);   // "Bronnen": back to the sources
      else if (st().cur_screen == S_TV) show_screen(S_HOME);
      else if (st().cur_screen != S_HOME) show_screen(S_HOME);
      break;
    case HOME: show_screen(S_HOME); break;
    default: std::printf("[remote] action %d\n", a); break;
  }
}

// ---------------------------------------------------------------- hardware keys (Rev6 key codes)
static void key(int k) {
  for (bool down : {true, false}) {
    if (speaker_e::key_in(k, down)) continue;   // volume / mute -> speaker
    if (!down) continue;
    if (st().cur_screen == S_TEST) { keytest::key_in(k, true); keytest::key_in(k, false); continue; }
    const bool list = st().cur_screen == S_TVNOW && tv_now() >= 0 && tv_now() < (int) tv_apps().size() && iptv::shows(tv_apps()[tv_now()].source);
    if (list && (k == 14 || k == 35 || k == 15 || k == 32)) iptv::select(iptv::d().sel + (k == 14 ? -1 : k == 35 ? 1 : k == 15 ? -5 : 5));
    else if (list && k == 34) action(IPTV_CH + iptv::d().sel);
    else if (list && k == 13 && iptv::d().view != iptv::MINE) {   // Back: a list -> the lists -> your channels
      const bool from_list = iptv::d().view == iptv::LIST;
      iptv::view(iptv::MINE);
      if (from_list) action(IPTV_LISTS); else tvnow_fill();
    }
    else if (k == 13) action(BACK);
    else if (k == 41 || k == 3) action(HOME);
    else if (st().cur_screen == S_AIRCO && (k == 14 || k == 35)) airco::temp_stap(k == 14 ? 1 : -1);
    else if (st().cur_screen == S_CV && (k == 14 || k == 35)) cv::step(k == 14 ? 1 : -1);
    else if ((k == 42 || k == 22) && !iptv::d().ch.empty()) {   // CH+ / CH-: the next / previous channel of your list
      const int n = (int) iptv::d().ch.size(), i = iptv::index_of(iptv::d().last);
      action(IPTV_CH + (i < 0 ? 0 : (i + (k == 42 ? 1 : -1) + n) % n));
    }
    else if (k == 2) ha_print("media_player.media_play_pause", {{"entity_id", audio::d().muziek}});
    else std::printf("[remote] key %d (D-pad: see the firmware's module Nav)\n", k);
  }
}

static int g_shot = 0;
static void screenshot(const char *name = nullptr) {
  lv_draw_buf_t *b = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_ARGB8888);
  if (b == nullptr) { std::printf("[sim] screenshot failed (memory)\n"); return; }
  // the top layer too (pop-ups, toasts, the charging screen), blended over the screen
  if (lv_obj_get_child_count(lv_layer_top()) > 0) {
    lv_draw_buf_t *t = lv_snapshot_take(lv_layer_top(), LV_COLOR_FORMAT_ARGB8888);
    if (t != nullptr && t->header.w == b->header.w && t->header.h == b->header.h) {
      for (uint32_t y = 0; y < b->header.h; y++) {
        uint8_t *d = b->data + y * b->header.stride, *o = t->data + y * t->header.stride;
        for (uint32_t x = 0; x < b->header.w * 4; x += 4) {
          const int a = o[x + 3];
          for (int c = 0; c < 3; c++) d[x + c] = (uint8_t) ((o[x + c] * a + d[x + c] * (255 - a)) / 255);
        }
      }
    }
    if (t != nullptr) lv_draw_buf_destroy(t);
  }
  char fn[64];
  if (name) std::snprintf(fn, sizeof(fn), "%s", name);
  else std::snprintf(fn, sizeof(fn), "noir-%d.bmp", ++g_shot);
  FILE *f = std::fopen(fn, "wb");
  if (f != nullptr) {
    const int w = b->header.w, h = b->header.h, stride = b->header.stride, size = 54 + w * h * 4;
    unsigned char hd[54] = {'B', 'M'};
    auto le = [&](int o, int v) { for (int i = 0; i < 4; i++) hd[o + i] = (v >> (8 * i)) & 255; };
    le(2, size); le(10, 54); le(14, 40); le(18, w); le(22, -h); hd[26] = 1; hd[28] = 32; le(34, w * h * 4);
    std::fwrite(hd, 1, 54, f);
    for (int y = 0; y < h; y++) std::fwrite(b->data + y * stride, 1, w * 4, f);
    std::fclose(f);
    std::printf("[sim] screenshot %s\n", fn);
  }
  lv_draw_buf_destroy(b);
}

static void key_cb(lv_event_t *e) {
  switch (lv_event_get_key(e)) {
    case LV_KEY_UP: key(14); break;
    case LV_KEY_DOWN: key(35); break;
    case LV_KEY_LEFT: key(15); break;
    case LV_KEY_RIGHT: key(32); break;
    case LV_KEY_ENTER: case '\r': key(34); break;
    case LV_KEY_BACKSPACE: case LV_KEY_ESC: key(13); break;
    case 'h': case 'H': key(41); break;
    case ' ': key(2); break;
    case '+': case '=': key(33); break;
    case '-': key(43); break;
    case 'm': case 'M': key(44); break;
    case ']': key(42); break;   // CH+
    case '[': key(22); break;   // CH-
    case 'p': case 'P': screenshot(); break;
    case 'q': case 'Q': std::exit(0);
    default: break;
  }
}

static void clock_cb(lv_timer_t *) {
  std::time_t t = std::time(nullptr);
  std::tm *l = std::localtime(&t);
  if (g_hh >= 0) status(g_hh, g_mm, 78, false, true, -60);
  else status(l->tm_hour, l->tm_min, 78, false, true, -60);
  repeat_tick(lv_tick_get());
}

// --demo: every screen once, a screenshot of each
static void demo_cb(lv_timer_t *tm) {
  static int step = 0;
  struct S { int action; const char *file; };
  static const S steps[] = {{HOME, "demo-01-home.bmp"}, {TV, "demo-02-tv.bmp"}, {LIGHTS, "demo-03-lights.bmp"},
                            {SCENES, "demo-04-scenes.bmp"}, {AUDIO, "demo-05-audio.bmp"}, {-1, "demo-05b-audio-bottom.bmp"},
                            {AIRCO, "demo-06-airco.bmp"}, {SETTINGS, "demo-07-settings.bmp"}, {KEYTEST, "demo-08-buttontest.bmp"},
                            {MOUSE, "demo-09-mouse.bmp"}, {-2, "demo-10-charging.bmp"}, {-3, "demo-11-keyboard.bmp"}, {-4, "demo-12-vacuum.bmp"}, {-5, "demo-13-own-look.bmp"}, {-6, "demo-14-skin-obsidian.bmp"}, {-7, "demo-15-skin-custom-again.bmp"}, {-8, "demo-16-tv-driving.bmp"}, {-9, "demo-17-wall-tiles.bmp"}, {-10, "demo-18-calendar-week.bmp"}, {-11, "demo-19-calendar-month.bmp"}, {-12, "demo-20-calendar-day.bmp"}, {-13, "demo-21-lamp-dimmer.bmp"}, {MUSIC, "demo-22-music.bmp"}, {MUS_LIST, "demo-22b-music-list.bmp"}, {MUS_ITEM + 0, "demo-22c-music-songs.bmp"}, {MUS_CLOSE, "demo-22d-music-back.bmp"}, {MUS_TAB + 1, "demo-23-music-radio.bmp"}, {MUS_TAB + 3, "demo-24-music-search.bmp"}, {-14, "demo-25-music-keyboard.bmp"}, {-15, "demo-26-music-found.bmp"}, {-16, "demo-27-thermostat-tile.bmp"}, {-17, "demo-28-thermostat-heat.bmp"}, {CV_PLUS, "demo-29-thermostat-plus.bmp"}, {CV_PRICES, "demo-29b-thermostat-prices.bmp"}, {CV_PRICES, "demo-29c-thermostat-prices-closed.bmp"}, {-18, "demo-30-thermostat-cool.bmp"}, {-19, "demo-31-wall-thermostat-a.bmp"}, {-20, "demo-32-wall-thermostat-b.bmp"}, {-21, "demo-33-tv-button-drives.bmp"}, {-22, "demo-34-iptv-list.bmp"}, {-23, "demo-35-iptv-down.bmp"}, {-24, "demo-36-tivibro-lists.bmp"}, {-25, "demo-37-tivibro-sport.bmp"}};
  const int n = sizeof(steps) / sizeof(steps[0]);
  if (step > 0) screenshot(steps[step - 1].file);
  if (step >= n) { lv_timer_delete(tm); std::exit(0); }
  if (steps[step].action == -1) lv_obj_scroll_to_y(st().audio_body, 200, LV_ANIM_OFF);
  else if (steps[step].action == -2) charge_show(62);
    else if (steps[step].action == -5) {   // your own look: two tiles with a picture, a gold accent
      g_home[0]["img"] = "demo00000001";
      g_home[1]["img"] = "demo00000002";
      pics::accent() = 0x1D6AB61;
      theme_load(CUSTOM);
      show_screen(S_HOME);
      rebuild_all();
    }
    else if (steps[step].action == -9) {   // wall panel tiles: prices left, clock with weather in the middle, Now playing
      static JsonDocument wall;
      deserializeJson(wall, R"([{"t":"ticker","label":"Koersen","size":"L","ents":["sensor.btc","sensor.eth","sensor.aex","sensor.sp500"]},
        {"t":"clock","size":"L","entity":"weather.home"},{"t":"media","label":"Spotify","size":"L","entity":"media_player.spotify"},
        {"t":"calendar","label":"Agenda","size":"X","entity":"calendar.home"},{"t":"lamps","label":"Verlichting","size":"L"},
        {"t":"action","label":"TV","icon":"noir:tv","fn":"tv","size":"S"},{"t":"action","label":"Alles uit","icon":"mdi:power","fn":"alloff","size":"S"}])");
      info::calendar()["calendar.home"] = {{"Vandaag", "22:00", "Voetbal kijken", ""}, {"Morgen", "08:30", "Tandarts", ""},
                                           {"vr 4 dec", "18:00", "Etentje bij Sam", ""}, {"za 5 dec", "", "Sinterklaas", ""},
                                           {"ma 7 dec", "09:00", "Werk - kwartaaloverleg", ""},
                                           {"di 8 dec", "19:30", "Padel", ""}, {"wo 9 dec", "12:00", "Lunch met Sanne", ""}};
      lamps().clear();
      for (auto x : {std::make_pair("Woonkamer", 178), std::make_pair("Eettafel", 102), std::make_pair("Keuken", -2), std::make_pair("Hal", -2)}) {
        Lamp l; l.name_s = x.first; l.entity_ref = std::string("light.") + x.first; l.dim = true;
        l.state = x.second == -2 ? "off" : "on"; l.bri = x.second; lamps().push_back(l);
      }
      const char *n[] = {"BTC", "ETH", "AEX", "S&P 500"}, *v[] = {"\xE2\x82\xAC 91.240", "\xE2\x82\xAC 3.312", "931,4", "6.402"}, *c[] = {"+2,1%", "+1,4%", "-0,3%", "+0,6%"};
      const char *e[] = {"sensor.btc", "sensor.eth", "sensor.aex", "sensor.sp500"};
      for (int i = 0; i < 4; i++) { info::Value x; x.known = true; x.name = n[i]; x.text = v[i]; x.change = c[i]; x.trend = c[i][0] == '-' ? -1 : 1; for (int j = 0; j < 24; j++) x.history.push_back(100 + x.trend * j * 0.6f + ((j * 7 + i * 3) % 5) - 2); info::values()[e[i]] = x; }
      info::Weather w; w.known = true; w.cond = "cloudy"; w.temp = 6; w.lo = 3; w.hi = 8; info::weather()["weather.home"] = w;
      info::Media m; m.known = true; m.state = "playing"; m.title = "Midnight City"; m.artist = "M83"; m.art = "c0ffee000001"; info::media()["media_player.spotify"] = m;
      date_set(4, 2, 12);
      g_home.set(wall.as<JsonArrayConst>());
      skin_choose(0);
      show_screen(S_HOME);
    }
    else if (steps[step].action == -16) {   // the thermostat tile on Home (heating), next to the clock
      static JsonDocument h;
      deserializeJson(h, R"([{"t":"clock","size":"L","entity":"weather.home"},{"t":"thermostat","label":"Woonkamer","size":"L","entity":"climate.woonkamer"},
        {"t":"media","label":"Spotify","size":"L","entity":"media_player.spotify"},{"t":"action","label":"TV","icon":"noir:tv","fn":"tv","size":"S"},
        {"t":"action","label":"Alles uit","icon":"mdi:power","fn":"alloff","size":"S"}])");
      cv::Unit &n = cv::units()["climate.woonkamer"];
      n.known = true; n.state = "heat"; n.action = "heating"; n.target = 20.0f; n.current = 19.6f; n.step = 0.5f; n.tmin = 5; n.tmax = 30;
      cv::Smart &sm = cv::smart();   // smart heating: the airco heats, it is cheaper than gas
      sm.on = true; sm.mode = "smart"; sm.code = "ac"; sm.target = 20.0f; sm.ac_on = true; sm.cv_on = false; sm.start = "15:00"; sm.ent = "climate.woonkamer";
      sm.power = 0.24f; sm.gas = 1.55f; sm.heat_ac = 0.071f; sm.heat_gas = 0.176f; sm.cop = 3.38f; sm.outside = 4.5f; sm.saved = 12.37f;
      cv::sender() = [](const std::string &e, float v) { char b[16]; std::snprintf(b, sizeof b, "%.1f", v); ha_print("climate.set_temperature", {{"entity_id", e}, {"temperature", b}}); };
      mus::d().open_uri.clear();
      g_home.set(h.as<JsonArrayConst>());
      show_screen(S_HOME);
      rebuild_all();
    }
    else if (steps[step].action == -17) action(ITEM + 1);   // tap it: the thermostat screen, the flame
    else if (steps[step].action == -18) {   // summer: the airco cools - snow
      cv::Unit &n = cv::units()["climate.woonkamer"];
      n.state = "cool"; n.action = "cooling"; n.target = 22.0f; n.current = 25.3f; n.changed = 0;
      cv::smart().mode = "cool"; cv::smart().code = "cool"; cv::smart().target = 22.0f;
      cv::show();
    }
    else if (steps[step].action == -19 || steps[step].action == -20) {   // the wall with a thermostat: lamps half, TV / All off a quarter
      static JsonDocument h;
      const bool a = steps[step].action == -19;
      std::string j = R"([{"t":"ticker","label":"Koersen","size":"L","ents":["sensor.btc","sensor.eth","sensor.aex","sensor.sp500"]},
        {"t":"clock","size":"L","entity":"weather.home"},{"t":"media","label":"Spotify","size":"L","entity":"media_player.spotify"},
        {"t":"calendar","label":"Agenda","size":"X","entity":"calendar.home"},{"t":"lamps","label":"Verlichting","size":"W"},)";
      const std::string th = R"({"t":"thermostat","label":"Woonkamer","size":"W","entity":"climate.woonkamer"})";
      const std::string q = R"({"t":"action","label":"TV","icon":"noir:tv","fn":"tv","size":"Q"},{"t":"action","label":"Alles uit","icon":"mdi:power","fn":"alloff","size":"Q"})";
      j += a ? q + "," + th + "]" : th + "," + q + "]";
      deserializeJson(h, j);
      cv::Unit &n = cv::units()["climate.woonkamer"];
      n.known = true; n.state = "heat"; n.action = "heating"; n.target = 20.5f; n.current = 19.6f; n.changed = 0;
      g_home.set(h.as<JsonArrayConst>());
      show_screen(S_HOME);
      rebuild_all();
    }
    else if (steps[step].action == -10) action(ITEM + 3);          // tap the calendar tile: this week
    else if (steps[step].action == -11) action(CAL_MONTH);         // the month
    else if (steps[step].action == -12) action(CAL_DAY + 17);      // tap 17 December
    else if (steps[step].action == -15) {   // the wall: Zoeken (the keyboard closes from its own key, then the results)
      if (mus::find::kb().box != nullptr) { lv_obj_t *m = lv_obj_get_child(mus::find::kb().box, 1); lv_buttonmatrix_set_selected_button(m, 41); lv_obj_send_event(m, LV_EVENT_VALUE_CHANGED, nullptr); }
      else { keys::kb().text = "m83"; keys::enter(); }   // the remote: "m83" on the letter wheel, Enter
    }
    else if (steps[step].action == -14) {   // the search keyboard (wall: full, remote: letter wheel); the wall types "m83 "
      mus::d().query.clear();
      mus::action(MUS_FIND);
      if (mus::find::kb().box != nullptr) {
        lv_obj_t *m = lv_obj_get_child(mus::find::kb().box, 1);
        for (uint32_t id : {36u, 7u, 2u, 40u, 0u, 29u, 40u}) { lv_buttonmatrix_set_selected_button(m, id); lv_obj_send_event(m, LV_EVENT_VALUE_CHANGED, nullptr); }   // m 8 3 space 1 Wis space
      }
    }   // the search keyboard (wall: full, remote: letter wheel)
    else if (steps[step].action == -13) { calv::close(); show_screen(S_HOME); dimmer_open(0); }   // hold a lamp on Home
    else if (steps[step].action == -8) {   // pick PS5 on the TV screen: the TV, driving it (with two buttons of its own)
      skin_choose(0);
      if (!tv_apps().empty()) tv_apps()[0].extra = {{"PS5 aan/uit", "switch.ps5"}, {"Rust", "script.ps5_rest"}};
      action(TV_APP + 0);
    }
    else if (steps[step].action == -21) { skin_choose(0); tv_status("off", ""); show_screen(S_HOME); action(TV); }   // TV key: the TV screen at once
    else if (steps[step].action == -22) { tv_status("on", "TiviBro"); action(TV); }   // TV on TiviBro: the channel list
    else if (steps[step].action == -23) { key(35); key(35); key(35); key(35); key(35); key(35); }   // D-pad down 6x
    else if (steps[step].action == -24) action(IPTV_LISTS);   // "Lijsten": TiviBro's lists
    else if (steps[step].action == -25) { key(35); key(35); key(35); key(34); key(35); key(35); }   // Sport open, down 2x
    else if (steps[step].action == -6) skin_choose(0);        // another skin: NOIR's icons again
    else if (steps[step].action == -7) skin_choose(CUSTOM);   // back to Custom: your pictures again
    else if (steps[step].action == -4) {   // a Dreame with its settings and rooms
      vac::Data &v = vac::d();
      v.entity = "vacuum.dreame"; v.name = "Dreame L10s"; v.state = "docked"; v.battery = 100;
      v.set[vac::MODE] = {"select.mode", "sweeping_and_mopping", {"sweeping", "mopping", "sweeping_and_mopping"}};
      v.set[vac::SUCTION] = {"select.suction", "strong", {"quiet", "standard", "strong", "turbo"}};
      v.set[vac::MOP] = {"select.water", "high", {"low", "medium", "high"}};
      v.rooms = {"Woonkamer", "Keuken", "Gang", "Slaapkamer"};
      show_screen(S_VACUUM);
      rebuild_all();
    }
    else if (steps[step].action == -3) { charge_hide(); action(KEYS); keys::step(13); keys::type(); keys::step(-9); keys::type(); keys::step(7); }   // the charging screen (in the firmware: module Power)
  else action(steps[step].action);
  if (steps[step].action == LIGHTS) action(LAMP + 0);
  if (steps[step].action == KEYTEST) { key(14); key(41); }
  step++;
}

// --spat: Spat (the voice assistant's face, core/spat.h) through one conversation, a frame every 80 ms
// (spat-000.bmp ...): listening, thinking, talking, happy, then once sad
static void spat_cb(lv_timer_t *tm) {
  static int f = 0;
  const float dt = 0.08f, T = f * dt;
  spat::s().manual = true;
  auto at = [&](float t) { return f == (int) lroundf(t / dt); };
  if (f == 0) voice_show(1, false);
  if (at(2.4f)) { spat::heard("Heb ik morgen afspraken?"); voice_show(2, false); }
  if (at(4.8f)) { spat::reply("Ja! Morgen om 10:00 de tandarts. Zal ik je om 9 uur even porren?"); voice_show(3, false); }
  if (at(9.6f)) voice_show(0, false);   // done: happy, then gone
  if (at(11.6f)) { voice_show(1, false); voice_show(4, false); }   // something went wrong
  if (at(13.0f)) voice_show(0, false);
  if (T >= 14.0f) { lv_timer_delete(tm); std::exit(0); }
  spat::step(dt);
  char fn[32];
  std::snprintf(fn, sizeof fn, "spat-%03d.bmp", f++);
  screenshot(fn);
}

int main(int argc, char **argv) {
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--demo")) g_demo = true;
    if (!strcmp(argv[i], "--en")) english() = true;   // English screens
    if (!strcmp(argv[i], "--grid")) g_grid = true;
    if (!strcmp(argv[i], "--spat")) g_spat = true;   // Spat through one conversation (frames)
    if (!strcmp(argv[i], "--size") && i + 1 < argc) std::sscanf(argv[++i], "%dx%d", &g_w, &g_h);
    if (!strcmp(argv[i], "--clock") && i + 1 < argc) std::sscanf(argv[++i], "%d:%d", &g_hh, &g_mm);
  }
  layout_init(g_w, g_h);
  has_battery() = g_w == 240 && g_h == 320;   // the remote has a battery; a bigger screen here plays a wall panel
  lv_init();
  lv_display_t *disp = lv_sdl_window_create(g_w, g_h);
  lv_sdl_window_set_zoom(disp, g_w <= 320 ? 2 : 1);
  lv_sdl_window_set_title(disp, "NOIR simulator");
  lv_sdl_mouse_create();
  lv_indev_t *kb = lv_sdl_keyboard_create();
  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_set_style_pad_all(scr, 12, 0);   // like page_home in the firmware
  lv_obj_set_style_pad_top(scr, 10, 0);

  // keys: an invisible object in a group catches them
  lv_group_t *g = lv_group_create();
  lv_obj_t *catcher = lv_obj_create(lv_layer_sys());
  lv_obj_set_size(catcher, 0, 0);
  lv_obj_add_event_cb(catcher, key_cb, LV_EVENT_KEY, nullptr);
  lv_group_add_obj(g, catcher);
  lv_indev_set_group(kb, g);

  // the outside world
  ha() = ha_stub;
  tv::entity_ref() = "media_player.lg_tv";
  speaker_e::entity_ref() = "media_player.woonkamer";
  speaker_e::notice() = [](const char *t) { toast(t); };
  st().actie = action;
  if (g_web) { deserializeJson(g_home, "[]"); deserializeJson(g_scenes, "[]"); }
  else {
    deserializeJson(g_home, g_grid ? (english() ? GRID_JSON_EN : GRID_JSON) : (english() ? HOME_JSON_EN : HOME_JSON));
    deserializeJson(g_scenes, english() ? SCENES_JSON_EN : SCENES_JSON);
  }
  st().items = []() { return g_home.as<JsonArrayConst>(); };
  st().scenes_items = []() { return g_scenes.as<JsonArrayConst>(); };
  if (!g_web) {   // the browser gets the real configuration from Home Assistant (noir_web_config)
    lamps_from_text(english() ? LAMPS_EN : LAMPS);
    for (auto &l : lamps()) { l.state = "off"; l.bri = -1; }
    sample_audio();
    sample_airco();
    sample_info();
  }

  Fonts f{&inter12, &inter14, &inter16, &mdi20, &inter20, &inter48};
  if (lay().u != 1.0f) f = scaled_fonts();
  ImageSet bl;
  bl.wall = &wall;
  bl.tv = &ic_tv; bl.audio = &ic_audio; bl.light = &ic_light; bl.scenes = &ic_scenes;
  sim_logos();
  if (!g_web) tv_mouse() = true;   // the demo TV is an LG
  if (!g_web) tv_apps() = {{"PS5", "PS5 Gameconsole", "playstation"}, {"Netflix", "Netflix", "netflix"}, {"YouTube", "YouTube", "youtube"},
               {"Xbox", "HDMI 3", "game"}, {"TiviBro", "TiviBro", "tv"}, {"Spotify", "Spotify", "spotify"}};
  if (!g_web) {   // an IPTV channel list (NOIR Builder > TV, Favourites from TiviBro): made-up logos below
    iptv::d().src = "TiviBro";
    const char *names[] = {"NPO 1", "NPO 2", "NPO 3", "RTL 4", "RTL 5", "SBS 6", "RTL 7", "Veronica", "Net5", "RTL 8",
                           "SBS 9", "RTL Z", "NPO Politiek en Nieuws", "Ziggo Sport", "Discovery", "National Geographic"};
    int sid = 873;
    for (const char *n : names) { iptv::d().ch.push_back({sid, n, std::string(n) == "RTL Z" ? "" : "logo" + std::to_string(sid)}); sid += 7; }
    iptv::d().last = 887;   // NPO 3 is on
  }
  st().toast_font = &inter14;
  build_all(scr, f, bl, g_home.as<JsonArrayConst>());
  tv_status("on", "PS5 Gameconsole");
  audio::show();
  airco::show();
  show_page(true);
  show_screen(S_HOME);

  lv_timer_create(clock_cb, 1000, nullptr);
  // pictures (NOIR Builder > Look): the firmware fetches them from Home Assistant; here every picture asked for is a
  // made-up gradient of exactly that size, so tile art and backgrounds can be seen
  lv_timer_create([](lv_timer_t *) {
    if (pics::wants().empty()) return;
    bool loud = false;
    for (const pics::Want &w : pics::wants()) {
      if (w.id.rfind("logo", 0) == 0) {   // a channel logo: a coloured square with a white ring, its own colour per channel
        const unsigned hsh = (unsigned) std::stoul(w.id.substr(4)) * 2654435761u;
        const int cr = 60 + (hsh >> 8) % 160, cg = 40 + (hsh >> 16) % 150, cb = 60 + (hsh >> 24) % 160;
        auto *px = (uint16_t *) malloc((size_t) w.w * w.h * 2);
        for (int y = 0; y < w.h; y++)
          for (int x = 0; x < w.w; x++) {
            const int dx = 2 * x - w.w + 1, dy = 2 * y - w.h + 1, r2 = dx * dx + dy * dy, R = w.w * 7 / 10;
            const bool ring = r2 < R * R && r2 > (R - 6) * (R - 6), in = r2 <= (R - 6) * (R - 6);
            const int r = ring ? 245 : in ? cr : 0, g = ring ? 245 : in ? cg : 0, b = ring ? 245 : in ? cb : 0;
            px[y * w.w + x] = (uint16_t) (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
          }
        auto *d = (lv_image_dsc_t *) calloc(1, sizeof(lv_image_dsc_t));
        d->header.magic = LV_IMAGE_HEADER_MAGIC; d->header.cf = LV_COLOR_FORMAT_RGB565;
        d->header.w = w.w; d->header.h = w.h; d->header.stride = w.w * 2;
        d->data = (const uint8_t *) px; d->data_size = (uint32_t) w.w * w.h * 2;
        pics::have()[pics::key(w.id, w.w, w.h)] = d;
        continue;
      }
      loud = true;
      auto *px = (uint16_t *) malloc((size_t) w.w * w.h * 2);
      for (int y = 0; y < w.h; y++)
        for (int x = 0; x < w.w; x++) {
          const int r = 40 + 120 * x / w.w, g = 30 + 60 * y / w.h, b = 90 + 100 * (w.w - x) / w.w;
          px[y * w.w + x] = (uint16_t) (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
        }
      auto *d = (lv_image_dsc_t *) calloc(1, sizeof(lv_image_dsc_t));
      d->header.magic = LV_IMAGE_HEADER_MAGIC; d->header.cf = LV_COLOR_FORMAT_RGB565;
      d->header.w = w.w; d->header.h = w.h; d->header.stride = w.w * 2;
      d->data = (const uint8_t *) px; d->data_size = (uint32_t) w.w * w.h * 2;
      pics::have()[pics::key(w.id, w.w, w.h)] = d;
    }
    pics::wants().clear();
    if (loud) rebuild_all();
    iptv::logos();   // the channel list draws what came
  }, 300, nullptr);
  clock_cb(nullptr);
  if (g_demo) lv_timer_create(demo_cb, 400, nullptr);
  if (g_spat) lv_timer_create(spat_cb, 1, nullptr);
  std::printf("NOIR simulator: mouse = finger, arrows/Enter/Backspace = D-pad/OK/Back, H = Home,\n"
              "space = play/pause, +/-/M = volume, P = screenshot, Q = quit.\n");
#ifdef __EMSCRIPTEN__
  emscripten_set_main_loop([]() { lv_timer_handler(); }, 0, false);   // the browser calls it every frame
#else
  for (;;) {
    const uint32_t wait = lv_timer_handler();
    lv_delay_ms(wait < 5 ? wait : 5);
  }
#endif
}
