#pragma once
// NOIR - the screens of the remote (LVGL 9). Shared by the firmware and the simulator (simulator/).
// One layer per screen over page_home; the status bar moves to the visible one. The firmware modules (modules/*.h)
// fill the data and handle the actions; this file only builds and shows.
#include <functional>
#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <cmath>
#include <cstring>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#include "mdi_icons.h"   // mdi:name -> glyph (next to this header)
#include "spat.h"        // Spat, the face of the voice assistant (wall panel)

namespace noir {

// Colours of the simulator (skin NOIR / Obsidian)
static const uint32_t BG = 0x07080A, SURF = 0x1A1C20, SURF2 = 0x101114, SURF_DIM = 0x101216, TEXT = 0xF2F3F5,
                      TEXT2 = 0xE4E7EC, MUTED = 0x969AA3, STAT = 0xB6BAC3, BORDER = 0x383C43, BORDER_P = 0xAEB4BF,
                      PRESSED_BG = 0x363A43, PRESSED_BG2 = 0x252931, LINE = 0xC9D0DC, BATT = 0xA4AAB5, BATT_F = 0xD3D8E0,
                      DOT = 0xD7DCE5;

// Tile actions (same meaning as action() in the simulator: 101-104 tiles, 113 settings, 1 Back,
// 100 Thuis)
// ---- NOIR-instellingen (2026-11-22, simulator build(13) "UI-instellingen") --------------------------------------
// Skin = four base colours + corner radius; every fixed colour above is converted when drawing, like c() in the
// simulator (k()). Skin 0 Obsidian gives exactly the simulator's colours.
struct Theme {
  int skin{0};        // 0 Obsidian, 1 Graphite, 2 Pure Black, 3 Nautisch
  int radius{16};     // corner radius of buttons and tiles (8-20 px)
  uint32_t bg{BG}, surf{SURF}, text{TEXT}, accent{0xBFC2C9};
};
inline Theme &theme() { static Theme t; return t; }
static const int SKINS = 4;      // the built-in skins
static const int CUSTOM = 4;     // skin 5: your own look from the NOIR Builder (Obsidian + your accent and background)
static const char *SKIN_NAMES[SKINS + 1] = {"NOIR / Obsidian", "SIGNATURE / Graphite", "PURE / Black", "Nautisch / Navy", "Eigen / Custom"};
// bg, surf, text, accent - radius
static const uint32_t SKIN_COLOR[5][4] = {{0x07080A, 0x1A1C20, 0xF2F3F5, 0xBFC2C9}, {0x0C0E12, 0x20242B, 0xF2F3F5, 0xD4D9E2},
                                          {0x000000, 0x111214, 0xF5F5F5, 0xCCCCCC}, {0x071322, 0x14283A, 0xF5EEDC, 0xD6AB61}, {0x07080A, 0x1A1C20, 0xF2F3F5, 0xBFC2C9}};
static const int SKIN_RADIUS[5] = {16, 14, 12, 16, 16};

inline uint32_t mix(uint32_t a, uint32_t b, int pct) {
  uint32_t v = 0;
  for (int s = 0; s < 24; s += 8) v |= ((((a >> s) & 255) * (100 - pct) + ((b >> s) & 255) * pct) / 100) << s;
  return v;
}
// Fixed simulator colour -> the skin's colour (simulator: c())
inline uint32_t tint(uint32_t x) {
  const Theme &t = theme();
  switch (x) {
    case 0x07080A: case 0x08090B: return t.bg;
    case 0x101216: return mix(t.bg, t.surf, 35);
    case 0x1A1C20: case 0x14161A: case 0x22252A: return t.surf;
    case 0x101114: return mix(t.surf, t.bg, 55);
    case 0xF2F3F5: case 0xE4E7EC: case 0xEFF1F5: return t.text;
    case 0x969AA3: case 0xB6BAC3: return mix(t.text, t.bg, 37);
    case 0xBFC2C9: case 0xAEB4BF: case 0xD3D8E0: return t.accent;
    case 0x383C43: case 0x36393F: return mix(t.surf, t.text, 14);
    default: return x;
  }
}
inline lv_color_t k(uint32_t c) { return lv_color_hex(tint(c)); }
// ---- Layout: the screen size decides the scale and the number of columns -------------------------------------------
// The screens are designed in "dp" for the 240 x 320 remote. sc() turns dp into pixels: on the remote 1 dp = 1 px,
// on bigger screens everything grows (u up to 2) and grid screens (Home, TV, Lights, Scenes) get more columns.
// Other screens (Audio, Airco, Settings, button test) stay one 216 dp wide column in the middle.
static const int COL_GAP = 8, ROW_GAP = 6, TILE_MIN = 96;   // dp
struct Layout {
  int w{240}, h{320};     // screen in px
  float u{1.0f};          // px per dp
  int wd{240}, hd{320};   // screen in dp
  int full{216};          // width of a grid screen's body in dp
  int cols{2};            // tile columns on Home
  bool big{false};        // room for the large clock on Home
};
inline Layout &lay() { static Layout l; return l; }
inline void layout_init(int w, int h) {
  Layout &l = lay();
  l.w = w; l.h = h;
  const int s = std::min(w, h);
  l.u = std::max(1.0f, std::min(2.0f, 1.0f + (s - 240) / 700.0f));
  l.wd = (int) lroundf(w / l.u);
  l.hd = (int) lroundf(h / l.u);
  l.full = l.wd - 24;
  l.cols = std::max(2, std::min(6, (l.full + COL_GAP) / (TILE_MIN + COL_GAP)));
  l.big = l.wd >= 400 && l.hd >= 380;
}
inline int sc(int v) {   // dp -> px (special LVGL values such as LV_SIZE_CONTENT stay as they are)
  const float u = lay().u;
  if (u == 1.0f || v >= LV_RADIUS_CIRCLE || v <= -LV_RADIUS_CIRCLE) return v;
  return (int) lroundf(v * u);
}
inline int dp(int px) { return (int) lroundf(px / lay().u); }
inline int panel_x() { return (lay().wd - 240) / 2; }   // dp: left edge of the 240 dp design column
// Scaled / stretched images: on the ESP32-P4 wall panel (LVGL 9.6) they come out as stripes - seen on the CrowPanel: the
// scaled tile icons and the stretched wallpaper were noise, text and plain shapes fine. There images are drawn at their
// own size (your own pictures already come at the exact size) and the wallpaper is left out.
#if defined(CONFIG_IDF_TARGET_ESP32P4)
inline bool img_transform_ok() { return false; }
#else
inline bool img_transform_ok() { return true; }
#endif
inline void img_scale(lv_obj_t *im) { if (lay().u != 1.0f && img_transform_ok()) lv_image_set_scale(im, (uint32_t) lroundf(256 * lay().u)); }
// cell of a tile grid: column width for n columns over width w (dp)
inline int cell_w(int w, int n) { return (w - (n - 1) * COL_GAP) / n; }

// simulator box(): radii from 10 px follow the skin
inline int rnd(int r) { return r >= LV_RADIUS_CIRCLE ? r : sc(r >= 10 ? theme().radius : r); }

enum Action : int { BACK = 1, HOME = 100, TV = 101, AUDIO = 102, LIGHTS = 103, SCENES = 104, AIRCO = 105, MOUSE = 106, SETTINGS = 113,
                   KEYS = 109, KEY_TYPE = 110, KEY_DEL = 111, KEY_SPACE = 112, KEY_ENTER = 114,
                   TV_EXTRA = 5000 /* 5000-5003: extra buttons of the source on screen */,
                   MEDIA_BTN = 5200 /* 5200 + tile*3 + 0 previous, 1 play/pause, 2 next (Now playing tiles) */,
                   VACUUM = 115, VAC_START = 116, VAC_DOCK = 117, VAC_LOCATE = 118, VAC_SET = 4720 /* 4720-4722: mode, suction, mop */,
                   VAC_ROOM = 4700 /* 4700+i: room i of the vacuum */,
                   SET_WIFI = 131, SET_FULL = 132, SET_ECO = 133, SET_IR_REMOTE = 134, SET_IR_DOCK = 135, DIM_DONE = 128,
                   AIRCO_POWER = 140, AIRCO_MIN = 141, AIRCO_PLUS = 142, AIRCO_FAN = 143, AIRCO_SWING = 144, AIRCO_UNIT = 147, KEYTEST = 160, TEST_RESET = 161, SCENE_ALL_OFF = 170,
                   AUDIO_NOW = 107 /* tap "now playing": the music screen */, AUDIO_POWER = 189,
                   CAL_PREV = 190, CAL_NEXT = 191, CAL_TODAY = 192, CAL_WEEK = 193, CAL_MONTH = 194, CAL_CLOSE = 195,
                   CAL_DAY = 4800 /* 4800+i: day i of the calendar screen (up to 42) */,
                   CV_MIN = 196, CV_PLUS = 197 /* the thermostat screen: - and + */, CV_HOME = 198, CV_ECO = 199, CV_OFF = 213 /* presets 20 / 18 / 7 degrees */,
                   CV_AIRCO = 214 /* the climate screen: the airco's own screen */, CV_SMART = 215, CV_HEAT = 216, CV_COOL = 217, CV_AWAY = 218 /* the climate screen: Slim / Verwarmen / Koelen / Weg */, CV_PRICES = 219 /* the climate screen: the prices on / off */,
                   MUSIC = 4900, MUS_PLAY = 4901, MUS_PREV = 4902, MUS_NEXT = 4903, MUS_SHUFFLE = 4904, MUS_REPEAT = 4905, MUS_VOL = 4906, MUS_FIND = 4907, MUS_LIST = 4908,
                   MUS_PLAYER = 4910 /* 4910+i: room i */, MUS_TAB = 4920 /* 4920-4923 */, MUS_CLOSE = 4924 /* an opened playlist: back */, MUS_ALL = 4925 /* play all */, MUS_SHUF = 4926 /* shuffle and play */, MUS_ITEM = 4930 /* 4930+i: library tile i (up to MUS_MAX = 60, below TV_EXTRA) */,
                   AUDIO_SOURCE = 4600 /* 4600+i: source i of the speaker */,
                   SCENE = 3000 /* 3000+i: scene i (NOIR Builder) */,
                   AIRCO_MODE = 150 /* 150-154 */,
                   LAMP = 400 /* 400+i: lamp i op NOIR Verlichting */,
                   TV_POWER = 120, TV_APP = 200 /* 200-207: source tiles */,
                   IPTV_CH = 6000 /* 6000+i: row i of the IPTV screen: a channel, a list, "Meer" (up to iptv::MAX = 300) */,
                   IPTV_LISTS = 6399 /* the IPTV screen's button "Lijsten" */,
                   ITEM = 1000 /* 1000+i: tegel i van de configuratorpagina "noir" */ };

struct Fonts { const lv_font_t *f12{nullptr}, *f14{nullptr}, *f16{nullptr}, *ico{nullptr}, *f20{nullptr}, *large{nullptr}, *huge{nullptr}, *wx{nullptr}; };   // huge: 96 px digits (clock tile), wx: 40 px weather icons

// TV sources (NOIR Builder): name on the tile, source for HA, logo key (logos.yaml). Up to 8.
struct TvExtra { std::string label, entity; };   // a button of its own for this source (e.g. PS5 on/off)
struct TvApp { std::string name, source, logo, img; std::vector<TvExtra> extra; };   // img: your own picture (NOIR Builder), else the logo
inline int &tv_now() { static int i = -1; return i; }   // the source the TV screen drives (-1 = none)
inline int &ir_via() { static int v = -1; return v; }   // TV infrared: 0 the remote, 1 the dock, -1 no choice (no dock / no own infrared)
inline bool &tv_drive() { static bool b = true; return b; }   // the sources screen: the D-pad drives the TV (hold 45: the remote)
inline std::vector<TvApp> &tv_apps() { static std::vector<TvApp> a; return a; }
inline std::map<std::string, const void *> &logos() { static std::map<std::string, const void *> m; return m; }
inline const void *logo_src(const std::string &k) { auto it = logos().find(k); return it == logos().end() ? nullptr : it->second; }
// A logo to draw scaled: LVGL's scaling of the firmware's RGB565A8 logos came out as stripes on the remote (photo
// 2026-12-07, the big logo on the TV source screen; the simulator's ARGB8888 logos were fine). So a scaled logo is
// converted once to ARGB8888 (B G R A in memory) in PSRAM; drawn at its own size the original is used.
inline const void *logo_scalable(const std::string &k) {
#ifndef ESP_PLATFORM
  return logo_src(k);   // the simulator's logos are ARGB8888 already
#else
  static std::map<std::string, lv_image_dsc_t *> done;
  auto hit = done.find(k);
  if (hit != done.end()) return hit->second;
  const auto *s = (const lv_image_dsc_t *) logo_src(k);
  if (s == nullptr || s->header.cf != LV_COLOR_FORMAT_RGB565A8) return s;   // anything else scales fine as it is
  const uint32_t w = s->header.w, h = s->header.h, st = s->header.stride ? s->header.stride : w * 2;
  auto *px = (uint8_t *) heap_caps_malloc(w * h * 4, MALLOC_CAP_SPIRAM);
  auto *d = (lv_image_dsc_t *) heap_caps_calloc(1, sizeof(lv_image_dsc_t), MALLOC_CAP_SPIRAM);
  if (px == nullptr || d == nullptr) { heap_caps_free(px); heap_caps_free(d); return s; }
  const uint8_t *alpha = s->data + st * h;   // the alpha plane follows the colour plane, w bytes per row
  for (uint32_t y = 0; y < h; y++)
    for (uint32_t x = 0; x < w; x++) {
      uint16_t c;
      memcpy(&c, s->data + y * st + x * 2, 2);
      uint8_t *o = px + (y * w + x) * 4;
      const uint8_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
      o[0] = (uint8_t) ((b << 3) | (b >> 2));
      o[1] = (uint8_t) ((g << 2) | (g >> 4));
      o[2] = (uint8_t) ((r << 3) | (r >> 2));
      o[3] = alpha[y * w + x];
    }
  d->header.magic = LV_IMAGE_HEADER_MAGIC;
  d->header.cf = LV_COLOR_FORMAT_ARGB8888;
  d->header.w = w;
  d->header.h = h;
  d->header.stride = w * 4;
  d->data = px;
  d->data_size = w * h * 4;
  done[k] = d;
  return d;
#endif
}
struct ImageSet {
  const void *wall{nullptr}, *tv{nullptr}, *audio{nullptr}, *light{nullptr}, *scenes{nullptr};
};

enum Screen : int { S_HOME = 0, S_TV = 1, S_LIGHTS = 2, S_SETTINGS = 3, S_AIRCO = 4, S_TEST = 5, S_SCENES = 6, S_AUDIO = 7, S_MOUSE = 8, S_KEYS = 9, S_VACUUM = 10, S_TVNOW = 11, S_CAL = 12, S_MUSIC = 13, S_CV = 14, S_COUNT = 15 };

struct UiState {
  lv_obj_t *layer_obj{nullptr};                  // NOIR Thuis
  lv_obj_t *tv{nullptr};                    // NOIR TV (2026-11-21)
  lv_obj_t *topbar{nullptr};                   // status bar, hangs on the visible layer
  lv_obj_t *clock{nullptr}, *batt_txt{nullptr}, *batt_fill{nullptr}, *ha_dot{nullptr};
  lv_obj_t *wifi[4]{};                      // Wi-Fi bars in the status bar
  lv_obj_t *tv_status{nullptr};
  lv_obj_t *home_body{nullptr};            // the Home tiles (rebuilt on a new configuration)
  Fonts fonts;                              // for rebuilding
  ImageSet images;
  int cur_screen{S_HOME};                       // last shown screen
  std::string tv_state;                     // "on", "off", "unavailable" ... (from HA)
  std::string tv_src;                       // the source the TV reports
  std::string ip;                           // the device's IP address (Settings)
  lv_obj_t *ip_lbl{nullptr};
  bool visible{false};
  std::function<void(int)> actie;   // filled in by the firmware (noirapp::action)
  const lv_font_t *toast_font{nullptr};
  // Lights, settings and the other screens - rebuilt after a skin change
  lv_obj_t *light{nullptr}, *settings{nullptr}, *lights_body{nullptr}, *airco{nullptr}, *test{nullptr}, *scenes{nullptr}, *scenes_body{nullptr};
  std::function<JsonArrayConst()> scenes_items;   // configuratorpagina "noir_scenes"
  lv_obj_t *audio{nullptr}, *audio_body{nullptr};
  lv_obj_t *mouse{nullptr};                 // touchpad for the TV's cursor
  lv_obj_t *keys{nullptr};                  // keyboard for the TV (letter wheel)
  lv_obj_t *tvnow{nullptr}, *tvnow_body{nullptr}, *tvnow_status{nullptr};   // the TV, driving one source
  lv_obj_t *vacuum{nullptr};                // robot vacuum
  lv_obj_t *cal{nullptr};                   // the calendar screen (week / month)
  lv_obj_t *music{nullptr};                 // the music screen (Music Assistant)
  lv_obj_t *cv{nullptr};                    // the thermostat screen
  lv_obj_t *home{nullptr};
  lv_obj_t *big_clock{nullptr};             // large clock on Home (big screens) or in a clock tile
  lv_obj_t *clock_date{nullptr};            // the date in a clock tile
  std::string date;                         // "woensdag 2 december"
  char time_txt[16]{"--:--"};                // the time as the status bar shows it: a new clock starts with it, not "--:--"
  std::function<JsonArrayConst()> items;    // the Home tiles (NOIR Builder), for rebuilding
};
inline UiState &st() { static UiState s; return s; }
// Is obj still on screen (not deleted)? Only compares pointers while walking the widget tree from the roots - never
// reads obj itself. LVGL's lv_obj_is_valid() is lv_obj_is_in_widget_tree() in this version: it reads obj->parent, so
// asking it about a deleted object reads freed memory (the wall panel's crash after "Screens updated", 0x10).
inline bool alive_in_(lv_obj_t *p, const lv_obj_t *obj) {
  if (p == obj) return true;
  const uint32_t n = lv_obj_get_child_count(p);
  for (uint32_t i = 0; i < n; i++) if (alive_in_(lv_obj_get_child(p, i), obj)) return true;
  return false;
}
inline bool alive(const lv_obj_t *obj) {
  if (obj == nullptr) return false;
  for (lv_display_t *d = lv_display_get_next(nullptr); d != nullptr; d = lv_display_get_next(d)) {
    lv_obj_t *roots[] = {lv_display_get_screen_active(d), lv_display_get_layer_top(d), lv_display_get_layer_sys(d),
                         lv_display_get_layer_bottom(d), st().home != nullptr ? lv_obj_get_screen(st().home) : nullptr};
    for (lv_obj_t *r : roots) if (r != nullptr && alive_in_(r, obj)) return true;
  }
  return false;
}


// Language (NOIR Remote): the screens are written in Dutch; tr() gives the English text when another language is chosen.
// Text that is not in the table (names from the configuration) stays as it is.
inline bool &english() { static bool e = false; return e; }
inline bool &eco_mode() { static bool e = false; return e; }   // shown on the settings screen
// Other languages (de, fr, es, ...): a language pack from NOIR Remote (cfg.texts, text -> translation); what is missing
// there falls back to English.
inline std::map<std::string, std::string> &texts() { static std::map<std::string, std::string> t; return t; }
inline const char *tr(const char *nl) {
  if (!english() || nl == nullptr) return nl;
  if (!texts().empty()) { auto it = texts().find(nl); if (it != texts().end()) return it->second.c_str(); }
  static const char *const T[][2] = {
    {"Terug", "Back"}, {"Thuis", "Home"}, {"Verlichting", "Lights"}, {"Sc\xC3\xA8nes", "Scenes"}, {"Alles uit", "All off"},
    {"Instellingen", "Settings"}, {"TV-infrarood", "TV infrared"}, {"TV-infrarood: Dock", "TV infrared: Dock"}, {"TV-infrarood: Remote", "TV infrared: Remote"}, {"Skin", "Skin"}, {"Modus", "Mode"}, {"Wi-Fi herstellen", "Restore Wi-Fi"},
    {"Kies je bronnen in de NOIR Builder", "Choose your sources in NOIR Builder"}, {"TV aan", "TV on"}, {"TV uit", "TV off"},
    {"Gedempt", "Muted"}, {"Geluid aan", "Sound on"},
    {"Uit", "Off"}, {"Aan", "On"}, {"Niet bereikbaar", "Unreachable"}, {"Gereed", "Done"},
    {"Lang drukken = dimmen", "Hold = dim"}, {"Knoppentest", "Button test"},
    {"Nog geen lampen. Configurator \xE2\x86\x92 NOIR \xE2\x86\x92 Verlichting.", "No lights yet. Add them in the NOIR Builder."},
    {"Eigen sc\xC3\xA8nes: configurator \xE2\x86\x92 NOIR \xE2\x86\x92 Sc\xC3\xA8nes.", "Add scenes in the NOIR Builder."},
    {"Apparaten en apps", "Devices and apps"}, {"Wordt geladen\xE2\x80\xA6", "Loading\xE2\x80\xA6"},
    {"TV aan", "TV on"}, {"TV uit", "TV off"}, {"Volle helderheid", "Full brightness"},
    {"TV niet bereikbaar", "TV not reachable"}, {"Laden\xE2\x80\xA6", "Loading\xE2\x80\xA6"}, {"Leeg", "Empty"}, {"Meer\xE2\x80\xA6", "More\xE2\x80\xA6"}, {"Geen lijsten - koppel TiviBro in NOIR Builder", "No lists - pair TiviBro in NOIR Builder"}, {"Lijst veranderd", "List changed"}, {"Bedient tv", "Drives the TV"}, {"Ingesteld", "Set"}, {"ingesteld", "set"}, {"Wie werkt", "Who works"}, {"Temperatuur", "Temperature"}, {"Regeling", "Control"}, {"Slim", "Smart"}, {"Airco verwarmt", "Airco heats"}, {"Airco + CV", "Airco + heating"}, {"CV verwarmt", "Heating on"}, {"Voorverwarmen", "Preheating"}, {"Airco koelt", "Airco cools"}, {"Gratis stroom: airco", "Free power: airco"}, {"Geen kamertemperatuur", "No room temperature"}, {"Uit tot", "Off until"}, {"Warm genoeg", "Warm enough"}, {"\xE2\x82\xAC Prijzen", "\xE2\x82\xAC Prices"}, {"Prijzen nu", "Prices now"}, {"Stroom (kWh)", "Power (kWh)"}, {"Gas (m3)", "Gas (m3)"}, {"COP airco", "COP airco"}, {"Bespaard dit jaar", "Saved this year"}, {"Warmte airco", "Heat airco"}, {"Warmte CV", "Heat boiler"}, {"Buiten", "Outside"}, {"Goedkoopst: airco", "Cheapest: airco"}, {"Goedkoopst: CV", "Cheapest: heating"}, {"Prijs onbekend: CV", "Price unknown: heating"}, {"Weg", "Away"}, {"Weg tot", "Away until"}, {"CV", "Heating"}, {"Thuis 20\xC2\xB0", "Home 20\xC2\xB0"}, {"Eco 18\xC2\xB0", "Eco 18\xC2\xB0"}, {"Uit 7\xC2\xB0", "Off 7\xC2\xB0"}, {"Bedient remote", "Drives the remote"}, {"Zender onbekend", "Unknown channel"}, {"Zappen lukte niet", "Could not switch channel"},
    {"Ingang", "Input"}, {"Niveau", "Level"}, {"Niets aan het afspelen", "Nothing playing"}, {"MUZIEK", "MUSIC"},
    {"Volumetoetsen op de remote regelen deze speaker.", "The volume keys control this speaker."},
    {"uit", "off"}, {"aan", "on"}, {"niet bereikbaar", "unreachable"},
    {"Automatisch", "Auto"}, {"Koelen", "Cooling"}, {"Ontvochtigen", "Drying"}, {"Ventileren", "Fan"}, {"Verwarmen", "Heating"},
    {"kamer", "room"},
    {"Zonnig", "Sunny"}, {"Helder", "Clear"}, {"Half bewolkt", "Partly cloudy"}, {"Bewolkt", "Cloudy"}, {"Regen", "Rain"},
    {"Stortregen", "Pouring"}, {"Sneeuw", "Snow"}, {"Mist", "Fog"}, {"Onweer", "Thunder"}, {"Wind", "Windy"},
    {"Accu bijna leeg \xE2\x80\x93 laad me op", "Battery almost empty \xE2\x80\x93 charge me"},
    {"Opladen", "Charging"}, {"Vol", "Full"},
    {"Muis", "Mouse"}, {"Slepen = bewegen \xC2\xB7 tikken = klikken", "Drag = move \xC2\xB7 tap = click"},
    {"De muis werkt met een LG webOS-tv", "The mouse works with an LG webOS TV"},
    {"Stofzuiger", "Vacuum"}, {"Pauze", "Pause"}, {"Naar dock", "Dock"}, {"Zoek", "Locate"}, {"Kamers", "Rooms"},
    {"Schoonmaken", "Cleaning"}, {"Gepauzeerd", "Paused"}, {"Terug naar dock", "Returning"}, {"In het dock", "Docked"},
    {"Klaar", "Idle"}, {"Fout", "Error"}, {"Zuigkracht", "Suction"}, {"Modus", "Mode"}, {"Dweilen", "Mopping"},
    {"Zuigen", "Vacuum"}, {"Zuigen + dweilen", "Vacuum + mop"}, {"Eerst zuigen", "Vacuum, then mop"}, {"Stil", "Quiet"},
    {"Standaard", "Standard"}, {"Sterk", "Strong"}, {"Zacht", "Gentle"}, {"Laag", "Low"}, {"Middel", "Medium"},
    {"Hoog", "High"}, {"Licht vochtig", "Slightly damp"}, {"Vochtig", "Damp"}, {"Nat", "Wet"},
    {"Bronnen", "Sources"}, {"Aan/uit", "On/off"},
    {"Pijltjes en OK gaan naar de TV \xC2\xB7 lang Terug = bronnen", "Arrows and OK go to the TV \xC2\xB7 hold Back = sources"},
    {"geen wifi", "no Wi-Fi"},
    {"zondag", "Sunday"}, {"maandag", "Monday"}, {"dinsdag", "Tuesday"}, {"woensdag", "Wednesday"}, {"donderdag", "Thursday"},
    {"vrijdag", "Friday"}, {"zaterdag", "Saturday"}, {"januari", "January"}, {"februari", "February"}, {"maart", "March"},
    {"april", "April"}, {"mei", "May"}, {"juni", "June"}, {"juli", "July"}, {"augustus", "August"}, {"september", "September"},
    {"oktober", "October"}, {"november", "November"}, {"december", "December"}, {"Nu speelt", "Now playing"},
    {"uit", "off"}, {"aan", "on"},
    {"Toetsenbord", "Keyboard"}, {"Wis", "Delete"}, {"Spatie", "Space"}, {"Typ", "Type"},
    {"Op/neer = letter \xC2\xB7 OK = typen", "Up/down = letter \xC2\xB7 OK = type"},
    {"Weer", "Weather"}, {"Agenda", "Calendar"}, {"Vandaag", "Today"}, {"Morgen", "Tomorrow"}, {"Geen afspraken", "No events"}, {"Hele dag", "All day"}, {"Afspeellijsten", "Playlists"}, {"Lijsten", "Playlists"}, {"Zoeken", "Search"}, {"Tik om te zoeken", "Tap to search"}, {"Niets gevonden", "Nothing found"}, {"Radio", "Radio"}, {"Albums", "Albums"}, {"Niets aan het afspelen", "Nothing playing"}, {"Niets gevonden in Music Assistant", "Nothing found in Music Assistant"}, {"Geen Music Assistant gevonden in Home Assistant", "No Music Assistant found in Home Assistant"}, {"Sluiten", "Close"}, {"Speel alles", "Play all"}, {"Thermostaat", "Thermostat"}, {"Verwarmt", "Heating"}, {"Koelt", "Cooling"}, {"Op temperatuur", "At temperature"}, {"Nu", "Now"}, {"nu", "now"}, {"Shuffle", "Shuffle"}, {"Week", "Week"}, {"Maand", "Month"},
  };
  for (const auto &r : T) if (strcmp(r[0], nl) == 0) return r[1];
  return nl;
}

inline lv_obj_t *label(lv_obj_t *p, const char *t, int x, int y, int w, const lv_font_t *f, uint32_t tint) {
  lv_obj_t *l = lv_label_create(p);
  lv_label_set_text(l, tr(t));
  lv_obj_set_pos(l, sc(x), sc(y));
  lv_obj_set_width(l, sc(w));
  if (f != nullptr) lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, k(tint), 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
  return l;
}

inline lv_obj_t *detail(lv_obj_t *p, int x, int y, int w, int h, uint32_t tint, int opa, int radius) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, sc(x), sc(y));
  lv_obj_set_size(o, sc(w), sc(h));
  lv_obj_set_style_bg_color(o, k(tint), 0);
  lv_obj_set_style_bg_opa(o, (lv_opa_t) opa, 0);
  lv_obj_set_style_radius(o, rnd(radius), 0);
  lv_obj_remove_flag(o, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return o;
}

inline void click_(lv_event_t *e) {
  const int a = (int) (intptr_t) lv_event_get_user_data(e);
  if (st().actie) st().actie(a);
}

// Button like button() in the simulator (graphite face, gradient, fine top edge, its own pressed state)
inline lv_obj_t *btn(lv_obj_t *p, int x, int y, int w, int h, int actie, lv_event_code_t code = LV_EVENT_CLICKED) {
  lv_obj_t *b = lv_button_create(p);
  lv_obj_set_pos(b, sc(x), sc(y));
  lv_obj_set_size(b, sc(w), sc(h));
  lv_obj_set_style_bg_color(b, k(SURF), 0);
  lv_obj_set_style_bg_opa(b, 232, 0);
  lv_obj_set_style_radius(b, rnd(h >= 60 ? 16 : h <= 34 ? 11 : 13), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_border_color(b, k(BORDER), 0);
  lv_obj_set_style_border_opa(b, 115, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_outline_width(b, 0, LV_STATE_FOCUSED);
  lv_obj_set_style_bg_grad_color(b, k(SURF2), 0);
  lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_color(b, k(PRESSED_BG), LV_STATE_PRESSED);
  lv_obj_set_style_bg_grad_color(b, k(PRESSED_BG2), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(b, k(BORDER_P), LV_STATE_PRESSED);
  lv_obj_set_style_border_opa(b, 210, LV_STATE_PRESSED);
  lv_obj_set_style_border_color(b, k(BORDER), LV_STATE_FOCUSED);   // no blue theme focus border
  lv_obj_add_event_cb(b, click_, code, (void *) (intptr_t) actie);
  if (h >= 40) detail(b, 13, 0, w - 26, 1, LINE, 42, 0);
  return b;
}

// Tegel op NOIR Thuis: icoon linksboven (afbeelding of MDI-teken), naam linksonder. h = hoogte, w = breedte.
inline lv_obj_t *tile(lv_obj_t *body, const char *t, int x, int y, int actie, const void *icon_src, const Fonts &f,
                       int w = 104, int h = 66, const char *mdi = nullptr) {
  lv_obj_t *b = btn(body, x, y, w, h, actie);
  const int iy = h >= 60 ? 10 : 8;
  if (icon_src != nullptr) {
    lv_obj_t *im = lv_image_create(b);
    lv_image_set_src(im, icon_src);
    img_scale(im);
    lv_obj_set_pos(im, sc(13), sc(iy));
    lv_obj_set_style_image_opa(im, 210, 0);
    lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
  } else if (mdi != nullptr && f.ico != nullptr) {
    lv_obj_t *i = lv_label_create(b);
    lv_label_set_text(i, mdi);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
    lv_obj_set_style_text_opa(i, 210, 0);
    lv_obj_set_pos(i, sc(12), sc(iy - 1));
    lv_obj_remove_flag(i, LV_OBJ_FLAG_CLICKABLE);
  }
  label(b, t, 12, h - 25, w - 24, f.f14, TEXT2);
  return b;
}
static const char *ICO_SNOW = "\U000F0717";   // mdi:snowflake (airco)

// Back / Home at the bottom: a darker face without gradient (simulator: p == scr && a == 1 || a == 100)
inline lv_obj_t *bottom_button(lv_obj_t *p, const char *ico, const char *t, int x, int actie, const Fonts &f) {
  lv_obj_t *b = btn(p, panel_x() + x, lay().hd - 50, 104, 42, actie);
  lv_obj_set_style_bg_opa(b, 180, 0);
  lv_obj_set_style_bg_color(b, k(SURF_DIM), 0);
  lv_obj_set_style_bg_grad_dir(b, LV_GRAD_DIR_NONE, 0);
  lv_obj_set_style_radius(b, rnd(14), 0);
  lv_obj_set_style_border_opa(b, 65, 0);
  lv_obj_t *row_obj = lv_obj_create(b);
  lv_obj_remove_style_all(row_obj);
  lv_obj_set_size(row_obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row_obj, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row_obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row_obj, sc(7), 0);
  lv_obj_remove_flag(row_obj, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_center(row_obj);
  if (f.ico != nullptr && ico != nullptr) {
    lv_obj_t *i = lv_label_create(row_obj);
    lv_label_set_text(i, ico);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
  }
  lv_obj_t *l = lv_label_create(row_obj);
  lv_label_set_text(l, tr(t));
  if (f.f12 != nullptr) lv_obj_set_style_text_font(l, f.f12, 0);
  lv_obj_set_style_text_color(l, k(TEXT2), 0);
  return b;
}

// MDI-codes in fonts/mdi-subset.ttf (font mdi_menu bevat ze)
static const char *ICO_COG = "\U000F0493";
static const char *ICO_BACK = "\U000F004D";
static const char *ICO_HOME = "\U000F02DC";

// Empty NOIR layer over page_home (the whole screen, background + wallpaper)
// ---- Your own look (NOIR Builder > Look): pictures for tiles and the background, an accent colour -----------------
// Pictures come from Home Assistant at exactly the size they are drawn (module Pictures, modules/pictures.h, fetches
// what get() asked for and rebuilds the screens when it arrived). Until a picture is there, the tile shows its icon.
namespace pics {
struct Want { std::string id; int w, h; bool quiet{false}; };   // quiet: music art - no screen rebuild, kept few (LRU)
inline std::map<std::string, lv_image_dsc_t *> &have() { static std::map<std::string, lv_image_dsc_t *> m; return m; }
inline std::vector<Want> &wants() { static std::vector<Want> v; return v; }
inline std::string key(const std::string &id, int w, int h) { return id + "@" + std::to_string(w) + "x" + std::to_string(h); }
inline std::string &bg() { static std::string b; return b; }   // background picture id ("" = NOIR's wallpaper)
inline bool &has_art() { static bool a = false; return a; }    // a tile or TV source has your own picture
inline uint32_t &accent() { static uint32_t a = 0; return a; }  // 0x1rrggbb, 0 = the skin's accent
inline bool own_look() { return accent() != 0 || !bg().empty() || has_art(); }   // the Builder set a look: skin "Eigen / Custom" is offered
inline bool on() { return theme().skin == CUSTOM; }
inline int &failed_n() { static int n = 0; return n; }   // pictures that did not load (for the diagnostics)
// Diagnostics (Home Assistant: "NOIR look"): which skin, whether there is a look, pictures held / wanted / failed
inline std::string status() {
  return "skin " + std::to_string(theme().skin) + (on() ? " (custom)" : "") + " | look " + (own_look() ? "yes" : "no") +
         " | pictures " + std::to_string(have().size()) + " | wanted " + std::to_string(wants().size()) +
         " | failed " + std::to_string(failed_n());
}   // your pictures only with skin Custom; other skins: NOIR's icons and logos
inline std::vector<std::string> &recent() { static std::vector<std::string> v; return v; }   // quiet pictures, oldest first
inline std::function<void()> &quiet_arrived() { static std::function<void()> f; return f; }   // a quiet picture is there
inline const void *get(const std::string &id, int w, int h, bool quiet = false) {
  if (id.empty() || w < 8 || h < 8) return nullptr;
  const std::string k_ = key(id, w, h);
  auto it = have().find(k_);
  if (it != have().end()) {
    if (quiet) {   // used again: newest
      auto &r = recent();
      auto ri = std::find(r.begin(), r.end(), k_);
      if (ri != r.end()) { r.erase(ri); r.push_back(k_); }
    }
    return it->second;
  }
  for (const Want &x : wants()) if (x.id == id && x.w == w && x.h == h) return nullptr;
  wants().push_back({id, w, h, quiet});
  return nullptr;
}
}  // namespace pics

inline lv_obj_t *layer_make(lv_obj_t *home, const ImageSet &bl) {
  lv_obj_t *layer_obj = lv_obj_create(home);
  lv_obj_remove_style_all(layer_obj);
  lv_obj_add_flag(layer_obj, LV_OBJ_FLAG_IGNORE_LAYOUT);   // page_home has padding (st_screen): the layer covers everything
  lv_obj_add_flag(layer_obj, LV_OBJ_FLAG_FLOATING);
  // Child positions count from page_home's inner edge (padding): move back to the screen corner
  lv_obj_set_pos(layer_obj, -lv_obj_get_style_pad_left(home, LV_PART_MAIN), -lv_obj_get_style_pad_top(home, LV_PART_MAIN));
  lv_obj_set_size(layer_obj, lay().w, lay().h);
  lv_obj_set_style_bg_color(layer_obj, k(BG), 0);
  lv_obj_set_style_bg_opa(layer_obj, LV_OPA_COVER, 0);
  lv_obj_remove_flag(layer_obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(layer_obj, LV_OBJ_FLAG_CLICKABLE);   // a tap on the background stays on this layer
  const void *own = pics::on() ? pics::get(pics::bg(), lay().w, lay().h) : nullptr;   // skin Custom: your background
  if (own != nullptr) {
    lv_obj_t *bg = lv_image_create(layer_obj);
    lv_image_set_src(bg, own);
    lv_obj_set_pos(bg, 0, 0);
    lv_obj_set_style_image_opa(bg, 190, 0);   // a little darker: text stays readable
    lv_obj_remove_flag(bg, LV_OBJ_FLAG_CLICKABLE);
  } else if (bl.wall != nullptr && ((lay().w == 240 && lay().h == 320) || img_transform_ok())) {   // wallpaper
    lv_obj_t *bg = lv_image_create(layer_obj);
    lv_image_set_src(bg, bl.wall);
    lv_obj_set_pos(bg, 0, 0);
    if (lay().w != 240 || lay().h != 320) {   // bigger screen: stretch the wallpaper over it
      lv_obj_set_size(bg, lay().w, lay().h);
      lv_image_set_inner_align(bg, LV_IMAGE_ALIGN_STRETCH);
    }
    lv_obj_set_style_image_opa(bg, 210, 0);
    lv_obj_remove_flag(bg, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_obj_add_flag(layer_obj, LV_OBJ_FLAG_HIDDEN);
  return layer_obj;
}

// Status bar (clock left, HA dot, battery % and symbol right) - made once, hangs on the visible layer
inline bool &has_battery() { static bool b = true; return b; }   // from the device file (noirapp::device): no battery = no icon
inline void topbar_make(lv_obj_t *parent_obj, const Fonts &f) {
  UiState &s = st();
  lv_obj_t *topbar = s.topbar = lv_obj_create(parent_obj);
  lv_obj_remove_style_all(topbar);
  lv_obj_set_pos(topbar, 0, 0);
  lv_obj_set_size(topbar, lay().w, sc(26));
  lv_obj_remove_flag(topbar, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  const int r = lay().wd - 240;   // the right-hand items keep their distance to the right edge
  s.clock = label(topbar, "--:--", 12, 7, 60, f.f12, STAT);
  s.batt_txt = label(topbar, "", r + 151, 7, 31, f.f12, STAT);
  lv_obj_set_style_text_align(s.batt_txt, LV_TEXT_ALIGN_RIGHT, 0);
  s.ha_dot = detail(topbar, r + 143, 11, 3, 3, DOT, 45, LV_RADIUS_CIRCLE);
  for (int i = 0; i < 4; i++) s.wifi[i] = detail(topbar, r + 122 + i * 4, 16 - i * 2, 2, 4 + i * 2, STAT, 45, 0);   // 4 streepjes, onder gelijk
  lv_obj_t *bat = detail(topbar, r + 192, 9, 25, 11, 0x08090B, 100, 3);
  lv_obj_set_style_border_width(bat, 1, 0);
  lv_obj_set_style_border_color(bat, k(BATT), 0);
  s.batt_fill = detail(bat, 3, 3, 15, 5, BATT_F, 220, 1);
  lv_obj_t *tip = detail(topbar, r + 218, 12, 2, 5, BATT, 180, 1);
  if (!has_battery()) for (lv_obj_t *o : {s.batt_txt, bat, tip}) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);   // a wall panel: no battery
  if (lay().big) lv_obj_add_flag(s.clock, LV_OBJ_FLAG_HIDDEN);   // big screens have the clock (tile / header) on Home
}

// wide = a grid screen over the whole width (lay().full dp); otherwise the 216 dp column in the middle
inline lv_obj_t *body_make(lv_obj_t *layer_obj, bool scroll, bool wide = false) {
  lv_obj_t *body = lv_obj_create(layer_obj);
  lv_obj_remove_style_all(body);
  lv_obj_set_pos(body, sc(wide ? 12 : panel_x() + 12), sc(30));
  lv_obj_set_size(body, sc(wide ? lay().full : 216), sc(lay().hd - 90));
  lv_obj_set_style_pad_bottom(body, sc(6), 0);
  if (scroll) {
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLL_ELASTIC);
  } else {
    lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
  }
  return body;
}

// ---- Home tiles from NOIR Builder -------------------------------------------------------------------------------------
// Each tile is an item: label, icon ("mdi:name" or "noir:tv|audio|licht|scenes"), what it opens (fn / entity) and its
// size (S, W, L - or the older x/y/w/h on a 6-column raster). The firmware (modules/home.h) runs a tap.
static const int TILES_Y = 52;   // dp: the tiles start under the title

inline std::string utf8_(uint32_t cp) {
  std::string o;
  if (cp < 0x80) o += (char) cp;
  else if (cp < 0x800) { o += (char) (0xC0 | (cp >> 6)); o += (char) (0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) { o += (char) (0xE0 | (cp >> 12)); o += (char) (0x80 | ((cp >> 6) & 0x3F)); o += (char) (0x80 | (cp & 0x3F)); }
  else { o += (char) (0xF0 | (cp >> 18)); o += (char) (0x80 | ((cp >> 12) & 0x3F)); o += (char) (0x80 | ((cp >> 6) & 0x3F)); o += (char) (0x80 | (cp & 0x3F)); }
  return o;
}
// "mdi:air-conditioner" -> UTF-8 of the glyph in mdi_menu, "" = unknown
inline std::string mdi_teken(const char *icon) {
  if (icon == nullptr || strncmp(icon, "mdi:", 4) != 0) return "";
  for (const auto &e : MDI_ICONS)
    if (strcmp(e.name, icon + 4) == 0) return utf8_(e.cp);
  return "";
}
inline const void *noir_beeld(const char *icon, const ImageSet &bl) {
  if (icon == nullptr || strncmp(icon, "noir:", 5) != 0) return nullptr;
  const char *n = icon + 5;
  if (!strcmp(n, "tv")) return bl.tv;
  if (!strcmp(n, "audio")) return bl.audio;
  if (!strcmp(n, "licht")) return bl.light;
  if (!strcmp(n, "scenes")) return bl.scenes;
  return nullptr;
}

// Airco tile on Home: mini dial with the temperature + the mode (design B). Filled by airco::show().
struct AircoTile { lv_obj_t *arc_obj{nullptr}, *temp{nullptr}, *mode_lbl{nullptr}; };
inline AircoTile &airco_tile() { static AircoTile t; return t; }
inline void airco_tile_make(lv_obj_t *b, int w, int h, const Fonts &f) {   // w, h in dp
  AircoTile &t = airco_tile();
  lv_obj_t *name0 = lv_obj_get_child(b, -1);   // the name label tile() made last
  lv_obj_t *icon0 = lv_obj_get_child(b, -2);   // the icon before it (child 0 is the thin top line)
  t.arc_obj = lv_arc_create(b);
  lv_obj_set_size(t.arc_obj, sc(36), sc(36));
  lv_obj_set_pos(t.arc_obj, sc(w - 44), sc(6));
  lv_arc_set_bg_angles(t.arc_obj, 135, 45);
  lv_arc_set_range(t.arc_obj, 0, 100);
  lv_obj_remove_style(t.arc_obj, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(t.arc_obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(t.arc_obj, sc(3), LV_PART_MAIN);
  lv_obj_set_style_arc_color(t.arc_obj, k(BORDER), LV_PART_MAIN);
  lv_obj_set_style_arc_width(t.arc_obj, sc(3), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(t.arc_obj, k(0x9FD8F0), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(t.arc_obj, true, LV_PART_INDICATOR);
  t.temp = label(b, "", w - 44, 15, 36, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
  lv_obj_set_style_text_align(t.temp, LV_TEXT_ALIGN_CENTER, 0);
  // name a bit higher (tile() put it at the bottom), the mode underneath: icon / name / mode
  if (icon0 != nullptr && icon0 != name0) lv_obj_set_y(icon0, sc(4));   // three lines in 56 dp: icon 4-24, name 22-39, mode 40-55
  if (name0 != nullptr && lv_obj_check_type(name0, &lv_label_class)) lv_obj_set_y(name0, sc(h - 34));
  t.mode_lbl = label(b, "", 12, h - 17, w - 56, f.f12, MUTED);
  lv_label_set_long_mode(t.mode_lbl, LV_LABEL_LONG_MODE_CLIP);
}

// ---- Info tiles on Home: weather, calendar, a value (stock, crypto, any sensor) -----------------------------------
// The screens only show info::*; a module fills it (phase 4). Key = the entity of the tile.
namespace info {
struct Hour { std::string time; int temp{0}; };
struct Day { std::string name; int hi{0}, lo{0}; };
struct Weather { std::string place, cond; int temp{0}, lo{0}, hi{0}; bool known{false}; std::vector<Hour> hours; std::vector<Day> days; };
struct Event { std::string day, time, title, where; };   // day: "Vandaag", "Morgen", "vr 28 nov" ...
struct Value { std::string name, text, change; int trend{0}; std::vector<float> history; bool known{false}; };
inline std::map<std::string, Weather> &weather() { static std::map<std::string, Weather> m; return m; }
inline std::map<std::string, std::vector<Event>> &calendar() { static std::map<std::string, std::vector<Event>> m; return m; }
inline std::map<std::string, Value> &values() { static std::map<std::string, Value> m; return m; }
struct Media { std::string state, title, artist, art; bool known{false}; };   // a media player (Now playing tile); art: cover picture id
inline std::map<std::string, Media> &media() { static std::map<std::string, Media> m; return m; }
static const uint32_t UP = 0x34D27B, DOWN = 0xFF4D4F;   // clear green / red (prices up / down)
// HA weather condition -> mdi glyph + Dutch text (tr() gives the other languages)
inline const char *cond_icon(const std::string &c) {
  if (c == "sunny") return "\U000F0599";
  if (c == "clear-night") return "\U000F0594";
  if (c == "partlycloudy") return "\U000F0595";
  if (c == "cloudy") return "\U000F0590";
  if (c == "rainy") return "\U000F0597";
  if (c == "pouring") return "\U000F0596";
  if (c == "snowy" || c == "snowy-rainy") return "\U000F0598";
  if (c == "fog") return "\U000F0591";
  if (c == "lightning" || c == "lightning-rainy") return "\U000F0593";
  if (c == "windy" || c == "windy-variant") return "\U000F059D";
  return "\U000F0590";
}
// A colour per condition, like a weather app: sun amber, rain blue, clouds and night light grey
inline uint32_t cond_color(const std::string &c) {
  if (c == "sunny" || c == "lightning" || c == "lightning-rainy") return 0xF2C14E;
  if (c == "partlycloudy") return 0xE8D9A8;
  if (c == "rainy" || c == "pouring") return 0x8DB8E8;
  if (c == "snowy" || c == "snowy-rainy") return 0xF2F3F5;
  return 0xBFC2C9;
}
inline const char *cond_text(const std::string &c) {
  if (c == "sunny") return "Zonnig";
  if (c == "clear-night") return "Helder";
  if (c == "partlycloudy") return "Half bewolkt";
  if (c == "cloudy") return "Bewolkt";
  if (c == "rainy") return "Regen";
  if (c == "pouring") return "Stortregen";
  if (c == "snowy" || c == "snowy-rainy") return "Sneeuw";
  if (c == "fog") return "Mist";
  if (c == "lightning" || c == "lightning-rainy") return "Onweer";
  if (c == "windy" || c == "windy-variant") return "Wind";
  return "\xE2\x80\x94";
}
}  // namespace info

inline lv_obj_t *glyph_label(lv_obj_t *p, const char *g, int x, int y, const Fonts &f, uint32_t c = TEXT2) {
  lv_obj_t *i = lv_label_create(p);
  lv_label_set_text(i, g);
  if (f.ico != nullptr) lv_obj_set_style_text_font(i, f.ico, 0);
  lv_obj_set_style_text_color(i, k(c), 0);
  lv_obj_set_pos(i, sc(x), sc(y));
  lv_obj_remove_flag(i, LV_OBJ_FLAG_CLICKABLE);
  return i;
}
// A small heading in a tile: "KOERSEN" - capitals, a little letter spacing, muted
inline lv_obj_t *caption(lv_obj_t *p, const char *t, int x, int y, int w, const Fonts &f) {
  std::string u = tr(t);
  for (char &c : u) if (c >= 'a' && c <= 'z') c = (char) (c - 32);
  lv_obj_t *l = label(p, "", x, y, w, f.f12, MUTED);
  lv_label_set_text(l, u.c_str());
  lv_obj_set_style_text_letter_space(l, sc(1), 0);
  return l;
}
inline lv_obj_t *glyph_label_c(lv_obj_t *p, const char *g, uint32_t c, int x, int y, const Fonts &f, uint32_t = 0) { return glyph_label(p, g, x, y, f, c); }
inline std::string deg_(int t) { return std::to_string(t) + "\xC2\xB0"; }

// Weather: S = icon + temperature, W = + condition and the next hours, L = + the next days
inline void weather_tile(lv_obj_t *b, const std::string &e, int w, int h, const Fonts &f) {
  auto it = info::weather().find(e);
  const info::Weather *x = it == info::weather().end() ? nullptr : &it->second;
  const bool ok = x != nullptr && x->known;
  const std::string temp = ok ? deg_(x->temp) : "\xE2\x80\x94";
  const char *ico = info::cond_icon(ok ? x->cond : "");
  if (h >= 150 && w >= 150) {   // L (needs the height for the days)
    std::string head = std::string(tr("Weer"));
    if (ok && !x->place.empty()) head += " \xC2\xB7 " + x->place;
    label(b, head.c_str(), 14, 12, w - 28, f.f12, MUTED);
    glyph_label_c(b, ico, ok ? info::cond_color(x->cond) : TEXT2, 14, 44, f, TEXT);
    const lv_font_t *big = f.large != nullptr ? f.large : f.f20;
    label(b, temp.c_str(), 42, 30, w - 56, big, TEXT);
    std::string sub = ok ? std::string(tr(info::cond_text(x->cond))) + "  \xC2\xB7  " + deg_(x->lo) + " / " + deg_(x->hi) : "";
    label(b, sub.c_str(), 14, 30 + dp(lv_font_get_line_height(big)) + 2, w - 28, f.f14, TEXT2);
    if (ok && !x->days.empty()) {
      const int n = std::min<int>(x->days.size(), w >= 280 ? 5 : 4), cw = (w - 28) / n;
      for (int i = 0; i < n; i++) {
        const info::Day &d = x->days[i];
        lv_obj_t *l1 = label(b, d.name.c_str(), 14 + i * cw, h - 52, cw, f.f12, MUTED);
        lv_obj_t *l2 = label(b, deg_(d.hi).c_str(), 14 + i * cw, h - 36, cw, f.f14, TEXT);
        lv_obj_t *l3 = label(b, deg_(d.lo).c_str(), 14 + i * cw, h - 19, cw, f.f12, MUTED);
        for (lv_obj_t *l : {l1, l2, l3}) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
      }
    }
    return;
  }
  if (w >= 150) {   // W
    glyph_label_c(b, ico, ok ? info::cond_color(x->cond) : TEXT2, 12, h / 2 - 11, f, TEXT);
    lv_obj_t *t = label(b, temp.c_str(), 40, 0, 60, f.f20, TEXT);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, sc(40), 0);
    const int tx = 40 + std::max(36, dp(lv_obj_get_width(t) > 0 ? lv_obj_get_width(t) : 0)) + 8;
    const int hours = ok ? std::min<int>(x->hours.size(), (w - 200) / 44) : 0;
    const int tw = w - tx - 10 - std::max(0, hours) * 44;
    label(b, ok ? tr(info::cond_text(x->cond)) : "", tx, h / 2 - 17, tw, f.f14, TEXT2);
    std::string sub = ok ? x->place + (x->place.empty() ? "" : " \xC2\xB7 ") + deg_(x->lo) + " / " + deg_(x->hi) : "";
    label(b, sub.c_str(), tx, h / 2 + 2, tw, f.f12, MUTED);
    for (int i = 0; i < hours; i++) {
      const int hx = w - 10 - (hours - i) * 44;
      lv_obj_t *l1 = label(b, x->hours[i].time.c_str(), hx, h / 2 - 17, 44, f.f12, MUTED);
      lv_obj_t *l2 = label(b, deg_(x->hours[i].temp).c_str(), hx, h / 2 + 1, 44, f.f14, TEXT);
      lv_obj_set_style_text_align(l1, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_style_text_align(l2, LV_TEXT_ALIGN_CENTER, 0);
    }
    return;
  }
  glyph_label_c(b, ico, ok ? info::cond_color(x->cond) : TEXT2, 12, 9, f, TEXT2);   // S
  std::string t = temp + (ok ? "  " + std::string(tr(info::cond_text(x->cond))) : "");
  label(b, t.c_str(), 12, h - 25, w - 24, f.f14, TEXT2);
}

// A title of up to two lines (wrapped, "..." after that); gives the height it takes in dp
inline int title2_(lv_obj_t *p, const std::string &t, int x, int y, int w, const lv_font_t *f, uint32_t c) {
  lv_obj_t *l = label(p, t.c_str(), x, y, w, f, c);
  if (f == nullptr) return 18;
  lv_point_t sz;
  lv_text_get_size(&sz, t.c_str(), f, 0, 0, sc(w), LV_TEXT_FLAG_NONE);
  const int lh = lv_font_get_line_height(f), n = sz.y > lh + lh / 2 ? 2 : 1;
  lv_obj_set_height(l, lh * n);
  return dp(lh * n);
}
// Calendar: the next events, grouped per day. S/W = the next one, L = a card per day. A tap opens the calendar screen.
inline void calendar_tile(lv_obj_t *b, const std::string &e, int w, int h, const Fonts &f) {
  auto it = info::calendar().find(e);
  static const std::vector<info::Event> none;
  const std::vector<info::Event> &ev = it == info::calendar().end() ? none : it->second;
  if (h >= 100) {   // L: day cards side by side - the day on top, all-day events as a bar, then "10:00  Tandarts"
    caption(b, "Agenda", 16, 12, w - 32, f);
    if (ev.empty()) { label(b, tr("Geen afspraken"), 16, 38, w - 32, f.f14, MUTED); return; }
    std::vector<std::pair<size_t, size_t>> days;   // [first, end) per day, in order
    for (size_t i = 0; i < ev.size(); i++)
      if (days.empty() || ev[i].day != ev[days.back().first].day) days.push_back({i, i + 1}); else days.back().second = i + 1;
    const int gap = 8, n = std::min<int>(days.size(), std::max(1, (w - 32 + gap) / (90 + gap)));   // cards of at least 90 dp: 3 days on a wide tile
    const int cw = (w - 32 - (n - 1) * gap) / n, ch = h - 34 - 12;
    const lv_font_t *rf = f.f14 != nullptr ? f.f14 : f.f12;
    const int lh = rf != nullptr ? dp(lv_font_get_line_height(rf)) : 18;
    for (int c = 0; c < n; c++) {
      const bool today = ev[days[c].first].day == "Vandaag";
      lv_obj_t *card = detail(b, 16 + c * (cw + gap), 34, cw, ch, 0xFFFFFF, today ? 16 : 9, 12);
      label(card, tr(ev[days[c].first].day.c_str()), 10, 8, cw - 20, f.f12, today ? 0xBFC2C9 : MUTED);
      int y = 30;
      for (size_t i = days[c].first; i < days[c].second; i++) {
        const info::Event &x = ev[i];
        const bool all = x.time.empty() || x.time == "\xC2\xB7";
        const int rh = all ? lh + 8 : lh * 3 + 4;   // time + up to two lines
        if (y + (all ? rh : lh * 2 + 4) > ch - 6) {   // no room: "+2"
          label(card, ("+" + std::to_string(days[c].second - i)).c_str(), 10, std::min(y, ch - lh - 4), cw - 20, f.f12, MUTED);
          break;
        }
        if (all) {
          lv_obj_t *bar = detail(card, 6, y, cw - 12, lh + 4, 0xBFC2C9, 46, 6);
          lv_obj_t *t = label(bar, x.title.c_str(), 6, 2, cw - 24, rf, TEXT);
          if (rf != nullptr) lv_obj_set_height(t, lv_font_get_line_height(rf));
        } else {
          label(card, x.time.c_str(), 10, y, cw - 20, f.f12, MUTED);
          const int th = title2_(card, x.title, 10, y + lh - 2, cw - 20, rf, TEXT);
          y += lh - 2 + th + 8;
          continue;
        }
        y += rh + 4;
      }
    }
    return;
  }
  glyph_label(b, "\U000F00ED", 12, 9, f, TEXT2);
  if (ev.empty()) { label(b, tr("Geen afspraken"), 12, h - 25, w - 24, f.f14, MUTED); return; }
  const info::Event &x = ev.front();
  label(b, (std::string(tr(x.day.c_str())) + "  " + x.time).c_str(), 40, 12, w - 52, f.f12, MUTED);
  label(b, x.title.c_str(), 12, h - 25, w - 24, f.f14, TEXT2);
}

// A thin line of a value's history (the last 24 hours, info.py) in colour c at x, y (unscaled), w x h
inline lv_obj_t *spark(lv_obj_t *b, const std::vector<float> &hist, int x, int y, int w, int h, uint32_t c) {
#if LV_USE_LINE
  if (hist.size() < 2 || w < 8 || h < 4) return nullptr;
  const int n = std::min<int>(hist.size(), 64), off = hist.size() - n;
  float lo = hist[off], hi = hist[off];
  for (int i = off; i < (int) hist.size(); i++) { lo = std::min(lo, hist[i]); hi = std::max(hi, hist[i]); }
  auto *pts = new lv_point_precise_t[n];
  for (int i = 0; i < n; i++) {
    pts[i].x = sc(i * w / (n - 1));
    pts[i].y = sc(hi > lo ? (int) lroundf((hi - hist[off + i]) * (h - 2) / (hi - lo)) + 1 : h / 2);
  }
  lv_obj_t *ln = lv_line_create(b);
  lv_line_set_points(ln, pts, n);
  lv_obj_set_pos(ln, sc(x), sc(y));
  lv_obj_set_style_line_width(ln, std::max(1, sc(2) / 2 + 1), 0);
  lv_obj_set_style_line_color(ln, k(c), 0);
  lv_obj_set_style_line_rounded(ln, true, 0);
  lv_obj_remove_flag(ln, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ln, [](lv_event_t *ev) { delete[] (lv_point_precise_t *) lv_event_get_user_data(ev); }, LV_EVENT_DELETE, pts);
  return ln;
#else
  return nullptr;
#endif
}

// Value: name and change on top, the value large; W/L also draw its history as a line
inline void value_tile(lv_obj_t *b, const std::string &e, const char *name, int w, int h, const Fonts &f) {
  auto it = info::values().find(e);
  const info::Value *x = it == info::values().end() ? nullptr : &it->second;
  const bool ok = x != nullptr && x->known;
  const uint32_t c = !ok || x->trend == 0 ? MUTED : x->trend > 0 ? info::UP : info::DOWN;
  label(b, *name ? name : (ok ? x->name.c_str() : e.c_str()), 12, 9, w - 24, f.f12, MUTED);
  if (ok && !x->change.empty()) {
    lv_obj_t *ch = label(b, x->change.c_str(), 12, 9, w - 24, f.f12, c);
    lv_obj_set_style_text_align(ch, LV_TEXT_ALIGN_RIGHT, 0);
  }
  lv_obj_t *v = label(b, ok ? x->text.c_str() : "\xE2\x80\x94", 12, h >= 70 ? 30 : 26, w - 24, f.f20, TEXT);
  if (f.f20 != nullptr) lv_obj_set_height(v, lv_font_get_line_height(f.f20));   // one line: cut with ... when too long
  if (ok && w >= 150) {   // a thin line of the last values, bottom right
    const int lw = std::min(140, w / 2), lh = std::max(18, std::min(40, h - 50));
    spark(b, x->history, w - 12 - lw, h - 10 - lh, lw, lh, c);
  }
}

// Tiles that show information instead of doing something (module Info fills them)
inline bool info_tile(const std::string &t) {
  return t == "weather" || t == "calendar" || t == "value" || t == "clock" || t == "ticker" || t == "media" || t == "lamps" || t == "thermostat";
}
// The date for clock tiles, from the firmware every minute: weekday 1 = Sunday (ESPHome), month 1-12
inline void date_set(int wday, int mday, int month) {
  static const char *const D[] = {"zondag", "maandag", "dinsdag", "woensdag", "donderdag", "vrijdag", "zaterdag"};
  static const char *const M[] = {"januari", "februari", "maart", "april", "mei", "juni", "juli", "augustus", "september", "oktober",
                                  "november", "december"};
  if (wday < 1 || wday > 7 || month < 1 || month > 12) return;
  const std::string t = std::string(tr(D[wday - 1])) + " " + std::to_string(mday) + " " + tr(M[month - 1]);
  UiState &s = st();
  s.date = t;
  if (s.clock_date != nullptr && t != lv_label_get_text(s.clock_date)) lv_label_set_text(s.clock_date, t.c_str());
}
// Clock: the time big, the date, and the weather of a weather entity (optional) - the wall panel's centre piece
inline void clock_tile(lv_obj_t *b, const std::string &e, int w, int h, const Fonts &f) {
  UiState &s = st();
  const lv_font_t *big = f.huge != nullptr && sc(h) >= 150 ? f.huge : f.large != nullptr ? f.large : f.f20;
  const int lh = dp(lv_font_get_line_height(big));
  const int y0 = std::max(0, (h - lh - 56) / 2);
  s.big_clock = label(b, s.time_txt, 0, y0, w, big, TEXT);
  lv_obj_set_style_text_align(s.big_clock, LV_TEXT_ALIGN_CENTER, 0);
  s.clock_date = label(b, s.date.c_str(), 0, y0 + lh + 4, w, f.f16, TEXT);
  lv_obj_set_style_text_align(s.clock_date, LV_TEXT_ALIGN_CENTER, 0);
  if (e.empty()) return;
  auto it = info::weather().find(e);
  if (it == info::weather().end() || !it->second.known) return;
  const info::Weather &x = it->second;
  // a coloured weather icon (sun, cloud, rain - like a weather app) next to "6° · Bewolkt · 3° / 8°"
  const lv_font_t *wf = f.wx != nullptr ? f.wx : f.ico;
  const std::string t = deg_(x.temp) + "  \xC2\xB7  " + tr(info::cond_text(x.cond)) + "  \xC2\xB7  " + deg_(x.lo) + " / " + deg_(x.hi);
  lv_obj_t *row = lv_obj_create(b);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, sc(10), 0);
  lv_obj_remove_flag(row, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  if (wf != nullptr) {
    lv_obj_t *ic = lv_label_create(row);
    lv_label_set_text(ic, info::cond_icon(x.cond));
    lv_obj_set_style_text_font(ic, wf, 0);
    lv_obj_set_style_text_color(ic, k(info::cond_color(x.cond)), 0);
  }
  lv_obj_t *wl = lv_label_create(row);
  lv_label_set_text(wl, t.c_str());
  lv_obj_set_style_text_font(wl, f.f14 != nullptr ? f.f14 : f.f12, 0);
  lv_obj_set_style_text_color(wl, k(MUTED), 0);
  lv_obj_align(row, LV_ALIGN_TOP_MID, 0, sc(y0 + lh + 24));
}
// Prices / values: up to 6 sensors in one tile, each "name   value  change", on big screens over a faint trend line
inline void ticker_tile(lv_obj_t *b, JsonObjectConst it, const char *title, int w, int h, const Fonts &f) {
  int y = 12;
  caption(b, *title ? title : "Koersen", 16, y, w - 32, f);
  y += 22;
  const int n = std::max<int>(1, it["ents"].size());
  const int rh = std::max(19, std::min(40, (h - y - 6) / n));
  int row = 0;
  for (JsonVariantConst ev : it["ents"].as<JsonArrayConst>()) {
    if (y + rh > h - 4) break;
    if (row++ > 0) detail(b, 16, y, w - 32, 1, 0xFFFFFF, 18, 0);   // a thin line between the rows
    const std::string e = ev | "";
    auto vi = info::values().find(e);
    const info::Value *x = vi == info::values().end() ? nullptr : &vi->second;
    const bool ok = x != nullptr && x->known;
    const uint32_t c = !ok || x->trend == 0 ? MUTED : x->trend > 0 ? info::UP : info::DOWN;
    const lv_font_t *rf = f.f14 != nullptr ? f.f14 : f.f12;
    // big screens: the trend of the last 24 hours as a thin line under the row's text (the text moves up for it)
    const int fh = rf != nullptr ? (int) (lv_font_get_line_height(rf) / lay().u) : 18;
    const bool trend = ok && sc(w) >= 300 && x->history.size() >= 2 && rh - fh >= 12;
    const int ty = trend ? y + 3 : y + (rh - 18) / 2;
    const int nw = w * 2 / 5 - 12;   // name 40 %, value + change 60 %, each on one line ("..." when too long)
    lv_obj_t *nl = label(b, ok ? x->name.c_str() : e.c_str(), 16, ty, nw, rf, TEXT);
    const std::string v = ok ? x->text + (x->change.empty() ? "" : "  " + x->change) : "\xE2\x80\x94";
    lv_obj_t *vl = label(b, v.c_str(), 16 + nw, ty, w - 32 - nw, rf, ok ? TEXT : MUTED);
    if (trend) spark(b, x->history, 16, ty + fh + 1, w - 32, rh - (ty - y) - fh - 4, c);
    lv_obj_set_style_text_align(vl, LV_TEXT_ALIGN_RIGHT, 0);
    if (rf != nullptr) { lv_obj_set_height(nl, lv_font_get_line_height(rf)); lv_obj_set_height(vl, lv_font_get_line_height(rf)); }
    if (ok && x->trend != 0 && !x->change.empty()) lv_obj_set_style_text_color(vl, k(c), 0);
    y += rh;
  }
}
// Now playing: title and artist of a media player, previous / play-pause / next
inline void media_tile(lv_obj_t *b, const std::string &e, const char *title, int index, int w, int h, const Fonts &f) {
  auto mi = info::media().find(e);
  const info::Media *x = mi == info::media().end() ? nullptr : &mi->second;
  const bool ok = x != nullptr && x->known;
  const bool playing = ok && x->state == "playing";
  // the cover on the left (a note until it arrives), the text next to it
  const int as = h >= 120 ? std::min(60, h - 84) : 0, tx = as > 0 ? 16 + as + 14 : 16;
  if (as > 0) {   // the cover (module Pictures fetches it, media_art_ready redraws), until then a note
    lv_obj_t *art = detail(b, 16, 14, as, as, 0x2B3038, 255, 12);
    lv_obj_set_style_bg_grad_color(art, k(0x14161A), 0);
    lv_obj_set_style_bg_grad_dir(art, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_clip_corner(art, true, 0);
    const void *src = ok && !x->art.empty() ? pics::get(x->art, sc(as), sc(as), true) : nullptr;
    if (src != nullptr) {
      lv_obj_t *im = lv_image_create(art);
      lv_image_set_src(im, src);
      lv_obj_set_pos(im, 0, 0);
      lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
    } else if (f.ico != nullptr) { lv_obj_t *g = glyph_label(art, "\U000F075A", 0, 0, f, TEXT2); lv_obj_center(g); }   // mdi:music
  }
  caption(b, *title ? title : "Nu speelt", tx, 16, w - tx - 16, f);
  lv_obj_t *t = label(b, ok && !x->title.empty() ? x->title.c_str() : (ok && x->state == "off" ? "Uit" : "Niets aan het afspelen"), tx, 38, w - tx - 16, f.f16, TEXT);
  if (f.f16 != nullptr) lv_obj_set_height(t, lv_font_get_line_height(f.f16));
  if (ok && !x->artist.empty()) label(b, x->artist.c_str(), tx, 60, w - tx - 16, f.f12, MUTED);
  if (h < 100) return;
  const char *glyphs[] = {"\U000F04AE", playing ? "\U000F03E4" : "\U000F040A", "\U000F04AD"};   // mdi skip-previous, pause / play, skip-next
  const int bw = std::min(44, h / 3), gap = 8, x0 = 16, by = h - bw - 12;
  for (int i = 0; i < 3; i++) {
    lv_obj_t *bt = btn(b, x0 + i * (bw + gap), by, bw, bw, MEDIA_BTN + index * 3 + i);
    if (i == 1) lv_obj_set_style_bg_color(bt, k(0xBFC2C9), 0);
    if (f.ico != nullptr) {
      lv_obj_t *g = lv_label_create(bt);
      lv_label_set_text(g, glyphs[i]);
      lv_obj_set_style_text_font(g, f.ico, 0);
      lv_obj_set_style_text_color(g, i == 1 ? k(BG) : k(TEXT2), 0);
      lv_obj_center(g);
    }
  }
}

inline void lamps_tile(lv_obj_t *body, const char *title, int px, int py, int pw, int ph, const Fonts &f);   // below (needs Lamp)
inline void lamps_home_forget();

// Information tiles redraw only their own contents when their data changes (module Info): no rebuild of the whole
// Home screen - nothing disappears for a moment, the focus stays, less work. Filled by item_tile, emptied by home_build.
struct InfoSlot { lv_obj_t *box; std::string entity; std::function<void(lv_obj_t *)> draw; };
inline std::vector<InfoSlot> &info_slots() { static std::vector<InfoSlot> v; return v; }
inline void info_slot(lv_obj_t *box, const std::string &entity, std::function<void(lv_obj_t *)> draw) {
  draw(box);
  info_slots().push_back({box, entity, std::move(draw)});
}
// Redraw the tiles that show one of these entities (empty = all). false: a tile is gone - rebuild Home instead.
inline bool info_refresh(const std::vector<std::string> &changed = {}) {
  for (InfoSlot &x : info_slots()) {
    if (!alive(x.box)) return false;
    if (!changed.empty() && std::find(changed.begin(), changed.end(), x.entity) == changed.end()) continue;
    lv_obj_clean(x.box);
    x.draw(x.box);
  }
  return true;
}

// A cover arrived (module Pictures): redraw the Now playing tiles that wait for one
// Voice (core/voice.yaml): Spat shows what the assistant does - 1 listening, 2 thinking, 3 talking, 4 error, 0 done
inline void voice_show(int phase, bool muted) {
  (void) muted;
  const Fonts &f = st().fonts;
  spat::mood(phase, f.f20 != nullptr ? f.f20 : f.f16);
}

inline void media_art_ready() {
  std::vector<std::string> e;
  for (const auto &kv : info::media()) if (!kv.second.art.empty()) e.push_back(kv.first);
  if (!e.empty()) info_refresh(e);
}

namespace cv { inline void tile(lv_obj_t *b, const std::string &e, const char *name, int w, int h, const Fonts &f); }   // below
// One tile from an item (JSON from NOIR Builder) at its place in the grid (dp)
inline void item_tile(lv_obj_t *body, JsonObjectConst it, int index, const Fonts &f, const ImageSet &bl, int px, int py, int pw, int ph) {
  const char *label_t = it["label"] | "";
  const char *icon = it["icon"] | "";
  const std::string t = it["t"] | "";
  if (t == "text") {   // text only (heading / explanation)
    lv_obj_t *l = label(body, label_t, px, py + 4, pw, ph >= 46 ? f.f16 : f.f12, ph >= 46 ? TEXT : MUTED);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return;
  }
  if (t == "lamps") { lamps_tile(body, label_t, px, py, pw, ph, f); return; }
  const std::string e = it["entity"] | "", title = label_t;
  if (t == "clock") {   // stands free: no button, no frame
    lv_obj_t *b = detail(body, px, py, pw, ph, BG, 0, 0);
    info_slot(b, e, [e, pw, ph, f](lv_obj_t *o) { clock_tile(o, e, pw, ph, f); });
    return;
  }
  if (info_tile(t)) {
    lv_obj_t *b = btn(body, px, py, pw, ph, ITEM + index);
    if (t == "ticker") {   // several entities: one slot per entity, each redraws the whole tile
      auto copy = std::make_shared<JsonDocument>();
      copy->set(it);
      std::function<void(lv_obj_t *)> draw = [copy, title, pw, ph, f](lv_obj_t *o) { ticker_tile(o, copy->as<JsonObjectConst>(), title.c_str(), pw, ph, f); };
      draw(b);
      for (JsonVariantConst x : it["ents"].as<JsonArrayConst>()) info_slots().push_back({b, x | "", draw});
      return;
    }
    if (t == "media") info_slot(b, e, [e, title, index, pw, ph, f](lv_obj_t *o) { media_tile(o, e, title.c_str(), index, pw, ph, f); });
    else if (t == "thermostat") info_slot(b, e, [e, title, pw, ph, f](lv_obj_t *o) { cv::tile(o, e, title.c_str(), pw, ph, f); });
    else if (t == "weather") info_slot(b, e, [e, pw, ph, f](lv_obj_t *o) { weather_tile(o, e, pw, ph, f); });
    else if (t == "calendar") info_slot(b, e, [e, pw, ph, f](lv_obj_t *o) { calendar_tile(o, e, pw, ph, f); });
    else info_slot(b, e, [e, title, pw, ph, f](lv_obj_t *o) { value_tile(o, e, title.c_str(), pw, ph, f); });
    return;
  }
  // skin Custom: your tile picture, whole and as big as fits above the name (Home Assistant scales it, on black)
  const int art_h = *label_t && ph >= 46 ? ph - 24 : ph;
  const void *art = pics::on() ? pics::get(it["img"] | "", sc(pw), sc(art_h)) : nullptr;
  if (art != nullptr) {
    lv_obj_t *b = btn(body, px, py, pw, ph, ITEM + index);
    lv_obj_set_style_clip_corner(b, true, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x000000), 0);
    lv_obj_t *im = lv_image_create(b);
    lv_image_set_src(im, art);
    lv_obj_set_pos(im, 0, 0);
    lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
    if (*label_t) {   // the name on a dark strip at the bottom
      const int sh = ph >= 46 ? 24 : ph;
      lv_obj_t *strip = detail(b, 0, ph - sh, pw, sh, 0x000000, ph >= 46 ? 150 : 110, 0);
      lv_obj_t *l = label(strip, label_t, 10, (sh - 16) / 2, pw - 20, f.f12, 0xF2F3F5);
      (void) l;
    }
    return;
  }
  const void *img_src = noir_beeld(icon, bl);
  const std::string glyph = img_src == nullptr ? mdi_teken(icon) : std::string();
  if (std::string(it["size"] | "") == "Q") {   // a quarter tile: the icon, the name small under it
    lv_obj_t *b = btn(body, px, py, pw, ph, ITEM + index);
    lv_obj_set_style_radius(b, rnd(12), 0);
    const bool word = ph >= 44 && *label_t;
    lv_obj_t *i = nullptr;
    if (img_src != nullptr) { i = lv_image_create(b); lv_image_set_src(i, img_src); if (img_transform_ok()) lv_image_set_scale(i, (uint32_t) lroundf(160 * lay().u)); }
    else if (!glyph.empty() && f.ico != nullptr) { i = lv_label_create(b); lv_label_set_text(i, glyph.c_str()); lv_obj_set_style_text_font(i, f.ico, 0); lv_obj_set_style_text_color(i, k(TEXT2), 0); }
    if (i != nullptr) { lv_obj_remove_flag(i, LV_OBJ_FLAG_CLICKABLE); lv_obj_align(i, LV_ALIGN_CENTER, 0, word ? -sc(8) : 0); }
    if (word || i == nullptr) {
      lv_obj_t *l = label(b, label_t, 0, 0, pw - 8, f.f12, TEXT2);
      lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_align(l, LV_ALIGN_CENTER, 0, i != nullptr ? sc(12) : 0);
    }
    return;
  }
  if (ph >= 46) {   // large: icon top left, name bottom left (like the simulator)
    lv_obj_t *b = tile(body, label_t, px, py, ITEM + index, img_src, f, pw, ph, glyph.empty() ? nullptr : glyph.c_str());
    if (std::string(it["fn"] | "") == "airco") airco_tile_make(b, pw, ph, f);
    return;
  }
  // klein (1 rij): icoon en naam naast elkaar
  lv_obj_t *b = btn(body, px, py, pw, ph, ITEM + index);
  int lx = 10;
  if (img_src != nullptr || !glyph.empty()) {
    lv_obj_t *i;
    if (img_src != nullptr) { i = lv_image_create(b); lv_image_set_src(i, img_src); if (img_transform_ok()) lv_image_set_scale(i, (uint32_t) lroundf(180 * lay().u)); }
    else { i = lv_label_create(b); lv_label_set_text(i, glyph.c_str()); if (f.ico != nullptr) lv_obj_set_style_text_font(i, f.ico, 0);
           lv_obj_set_style_text_color(i, k(TEXT2), 0); }
    lv_obj_align(i, LV_ALIGN_LEFT_MID, sc(8), 0);
    lv_obj_remove_flag(i, LV_OBJ_FLAG_CLICKABLE);
    lx = 34;
  }
  lv_obj_t *l = label(b, label_t, lx, 0, pw - lx - 6, f.f12, TEXT2);
  lv_obj_align(l, LV_ALIGN_LEFT_MID, sc(lx), 0);
}

// Grid of tiles: items go left to right, top to bottom, in their order (like the Builder's preview); an item that
// does not fit on the rest of a row starts the next row. Sizes: S = 1 cell, W = 2 cells wide, L = 2 x 2.
// Items from before sizes existed: w 6 = W, w 3 = S (the Builder's 6-column raster).
struct Grid {
  int cols, cw, rh, top;
  std::vector<std::vector<char>> used;
  int r{0}, c{0};
  Grid(int width, int n, int y) : cols(n), cw(cell_w(width, n)), rh(std::max(56, (int) (cw * (n >= 3 ? 0.8f : 0.54f)))), top(y) {}
  bool free_(int r0, int c0, int sc_, int sr) {
    if (c0 + sc_ > cols) return false;
    for (int y = r0; y < r0 + sr; y++)
      for (int x = c0; x < c0 + sc_; x++) if (y < (int) used.size() && used[y][x]) return false;
    return true;
  }
  // place an item of sc_ x sr cells; returns its box in dp
  void place(int sc_, int sr, int &x, int &y, int &w, int &h) {
    sc_ = std::min(sc_, cols);
    while (!free_(r, c, sc_, sr)) { if (++c >= cols) { c = 0; r++; } }
    while ((int) used.size() < r + sr) used.push_back(std::vector<char>(cols, 0));
    for (int yy = r; yy < r + sr; yy++) for (int xx = c; xx < c + sc_; xx++) used[yy][xx] = 1;
    x = c * (cw + COL_GAP);
    w = sc_ * cw + (sc_ - 1) * COL_GAP;
    y = top + r * (rh + ROW_GAP);
    h = sr * rh + (sr - 1) * ROW_GAP;
    c += sc_;
    if (c >= cols) { c = 0; r++; }
    qn = 0;   // a normal tile closes an open quarter cell
  }
  // Q = a quarter: up to four in a row share one cell (2 x 2: top left, top right, bottom left, bottom right)
  int qn{0}, qx{0}, qy{0}, qw{0}, qh{0};
  void place_item(int sc_, int sr, bool quarter, int &x, int &y, int &w, int &h) {
    if (!quarter) { place(sc_, sr, x, y, w, h); return; }
    if (qn == 0 || qn >= 4) { place(1, 1, qx, qy, qw, qh); qn = 0; }
    const int hw = (qw - COL_GAP) / 2, hh = (qh - ROW_GAP) / 2;
    x = qx + (qn % 2) * (hw + COL_GAP);
    y = qy + (qn / 2) * (hh + ROW_GAP);
    w = hw;
    h = hh;
    qn++;
  }
};
inline void item_span(JsonObjectConst it, int cols, int &sc_, int &sr) {
  const std::string z = it["size"] | "";
  const std::string t = it["t"] | "";
  char s = z == "S" || z == "W" || z == "L" || z == "X" || z == "Q" ? (z[0] == 'Q' ? 'S' : z[0]) : (it["w"] | 6) >= 6 ? ((it["h"] | 2) >= 4 ? 'L' : 'W') : 'S';
  if (t == "text") { sc_ = cols; sr = 1; return; }
  sc_ = s == 'S' ? 1 : s == 'X' ? std::min(3, cols) : 2;   // X = extra large: 3 columns (a wall panel's calendar)
  sr = s == 'L' || s == 'X' ? 2 : 1;
}

// NOIR Thuis (simulator build(0))
// items = the tiles from NOIR Builder (empty = the built-in tiles)
inline void home_build(lv_obj_t *layer_obj, const Fonts &f, const ImageSet &bl, JsonArrayConst items = JsonArrayConst()) {
  UiState &s = st();
  const Layout &L = lay();
  airco_tile() = AircoTile();   // the home tiles are rebuilt: the old airco tile is gone
  lamps_home_forget();   // ... and so are the rows of a lamps tile
  info_slots().clear();  // ... and the information tiles
  lv_obj_t *body = s.home_body = body_make(layer_obj, true, true);
  const int foot = L.big ? 36 : 84;   // 30 dp status bar + the Back / Home bar (big screens: none on Home)
  lv_obj_set_height(body, sc(L.hd - foot));
  int top = TILES_Y;
  bool clock_tile_on = false;   // a clock tile takes over the big clock of the header
  for (JsonObjectConst it : items) if (std::string(it["t"] | "") == "clock") clock_tile_on = true;
  s.clock_date = nullptr;
  if (L.big && clock_tile_on) {   // big screen with a clock tile: no header at all - the tiles start at the top
    s.big_clock = nullptr;
    top = 0;
  } else if (L.big) {   // big screen without a clock tile: a large clock, no title (it takes room on a wall panel)
    const lv_font_t *big = f.large != nullptr ? f.large : f.f20;
    s.big_clock = label(body, s.time_txt, 0, 0, 200, big, TEXT);
    top = std::max(TILES_Y, dp(lv_font_get_line_height(big)) + 10);
  } else {
    s.big_clock = nullptr;
    label(body, "NOIR / SIGNATURE", 0, 5, L.full - 36, f.f16, TEXT);
    if (L.hd >= 300) label(body, "Home Control", 0, 30, L.full, f.f12, MUTED);
    else top = 40;   // low screen (e.g. 320 x 240): title only, the tiles move up
  }
  // the settings button: on a big screen up in the (empty) status bar, else top right above the tiles
  // (on the layer it outlives the body: the one of the previous build goes first, else every rebuild adds one)
  // The pointer empties itself when the button goes (also with its whole layer in rebuild_all): never a deleted one
  static lv_obj_t *gear = nullptr;
  if (gear != nullptr) lv_obj_delete(gear);   // the delete event below sets gear = nullptr
  lv_obj_t *tw = btn(L.big ? layer_obj : body, L.big ? L.wd - 44 : L.full - 32, 0, 32, L.big ? 28 : 32, SETTINGS);
  if (L.big) {
    gear = tw;
    lv_obj_add_event_cb(tw, [](lv_event_t *) { gear = nullptr; }, LV_EVENT_DELETE, nullptr);
  }
  if (f.ico != nullptr) {
    lv_obj_t *i = lv_label_create(tw);
    lv_label_set_text(i, ICO_COG);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
    lv_obj_center(i);
  }
  Grid g(L.full, L.cols, 0);
  int x, y, w, h;
  if (!items.isNull() && items.size() > 0) {   // NOIR Builder: the tiles from the configuration
    lv_obj_t *grid_obj = lv_obj_create(body);
    lv_obj_remove_style_all(grid_obj);
    lv_obj_set_pos(grid_obj, 0, sc(top));
    lv_obj_set_size(grid_obj, sc(L.full), LV_SIZE_CONTENT);
    lv_obj_remove_flag(grid_obj, (lv_obj_flag_t) (LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    if (L.big) {   // wall panel: when the tiles leave room, make the rows taller so they fill the screen
      Grid dry(L.full, L.cols, 0);
      int i = 0, rows = 0;
      for (JsonObjectConst it : items) {
        if (i++ >= 40) break;
        int cs, rs;
        item_span(it, L.cols, cs, rs);
        dry.place_item(cs, rs, std::string(it["size"] | "") == "Q", x, y, w, h);
        rows = std::max(rows, (y + h + ROW_GAP) / (dry.rh + ROW_GAP));
      }
      const int room = L.hd - foot - top - 6;
      // the rows fit the screen: taller when there is room, shorter (down to 56 dp) when there are many
      if (rows > 0) g.rh = std::max(56, std::min((int) (g.cw * 1.1f), (room - (rows - 1) * ROW_GAP) / rows));
    }
    int i = 0;
    for (JsonObjectConst it : items) {
      if (i >= 40) break;
      int cs, rs;
      item_span(it, L.cols, cs, rs);
      g.place_item(cs, rs, std::string(it["size"] | "") == "Q", x, y, w, h);
      item_tile(grid_obj, it, i, f, bl, x, y, w, h);
      i++;
    }
    return;
  }
  // nothing configured yet: TV, Audio, Lights, Scenes, Airco
  g.top = top;
  g.place(1, 1, x, y, w, h); tile(body, "TV", x, y, TV, bl.tv, f, w, h);
  g.place(1, 1, x, y, w, h); tile(body, "Audio", x, y, AUDIO, bl.audio, f, w, h);
  g.place(1, 1, x, y, w, h); tile(body, "Verlichting", x, y, LIGHTS, bl.light, f, w, h);
  g.place(1, 1, x, y, w, h); tile(body, "Sc\xC3\xA8nes", x, y, SCENES, bl.scenes, f, w, h);
  g.place(2, 1, x, y, w, h); tile(body, "Airco", x, y, AIRCO, nullptr, f, w, h, ICO_SNOW);
}

static const char *ICO_POWER = "\U000F0425";
using Data = std::map<std::string, std::string>;   // (also below) Home Assistant action data
inline std::function<void(const std::string &, Data)> &ha();

// ---- Mouse: the remote as a touchpad for the TV's cursor (LG webOS; NOIR Remote passes it on, pointer.py) ------------
// Drag = move, tap = click, the strip on the right = scroll. Movements are collected and sent 25x a second as
// noir_remote.pointer; on the remote the D-pad moves in small steps and OK clicks (module Mouse).
inline bool &tv_mouse() { static bool m = false; return m; }   // the TV can show a cursor (config tv.mouse)
namespace mouse {
struct Pad { float dx{0}, dy{0}, sc{0}; bool click{false}; lv_point_t start{}; uint32_t down{0}; int travel{0}; lv_timer_t *timer{nullptr}; };
inline Pad &pad() { static Pad p; return p; }
inline void flush_(lv_timer_t *) {
  Pad &p = pad();
  const int dx = (int) p.dx, dy = (int) p.dy, sc = (int) p.sc;
  if (!dx && !dy && !sc && !p.click) return;
  p.dx -= dx; p.dy -= dy; p.sc -= sc;
  Data d;
  if (dx) d["dx"] = std::to_string(dx);
  if (dy) d["dy"] = std::to_string(dy);
  if (sc) d["scroll"] = std::to_string(sc);
  if (p.click) d["click"] = "1";
  p.click = false;
  if (ha()) ha()("noir_remote.pointer", d);
}
inline void nudge(int dx, int dy) { pad().dx += dx; pad().dy += dy; }   // D-pad
inline void click() { pad().click = true; }
inline void pad_event_(lv_event_t *e) {
  Pad &p = pad();
  lv_indev_t *in = lv_indev_active();
  if (in == nullptr) return;
  const bool strip = lv_event_get_user_data(e) != nullptr;
  const float k = 2.4f / lay().u;   // pad pixels -> TV pixels (the TV is ~1920 wide)
  switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED: lv_indev_get_point(in, &p.start); p.down = lv_tick_get(); p.travel = 0; break;
    case LV_EVENT_PRESSING: {
      lv_point_t v;
      lv_indev_get_vect(in, &v);
      p.travel += abs(v.x) + abs(v.y);
      if (strip) p.sc -= v.y / (8.0f * lay().u);   // like a phone: drag up = the page goes up (content follows the finger)
      else { p.dx += v.x * k; p.dy += v.y * k; }
      break;
    }
    case LV_EVENT_RELEASED:
      if (!strip && p.travel < sc(8) && lv_tick_get() - p.down < 300) p.click = true;   // a tap
      break;
    default: break;
  }
}
}  // namespace mouse

inline void mouse_build(lv_obj_t *layer_obj, const Fonts &f) {
  const int W = lay().full, H = lay().hd - 90;
  lv_obj_t *body = body_make(layer_obj, false, true);
  label(body, tr("Muis"), 0, 0, W, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  label(body, "Slepen = bewegen \xC2\xB7 tikken = klikken", 0, 28, W, f.f12, MUTED);
  // the pad: one big surface, and a narrow strip on the right for scrolling
  auto surface = [&](int x, int w, bool strip) {
    lv_obj_t *o = detail(body, x, 50, w, H - 56, SURF2, 235, 16);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_border_color(o, k(BORDER), 0);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, (lv_obj_flag_t) (LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN));
    for (lv_event_code_t c : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED})
      lv_obj_add_event_cb(o, mouse::pad_event_, c, strip ? (void *) 1 : nullptr);
    return o;
  };
  surface(0, W - 44, false);
  lv_obj_t *st = surface(W - 36, 36, true);
  glyph_label(st, "\U000F0143", 7, 8, f, MUTED);                      // mdi:chevron-up / chevron-down: scroll
  glyph_label(st, "\U000F0140", 7, H - 56 - 30, f, MUTED);
  if (mouse::pad().timer == nullptr) mouse::pad().timer = lv_timer_create(mouse::flush_, 40, nullptr);
}

// ---- Keyboard: type on the TV (search boxes) with a letter wheel ------------------------------------------------
// Turn the wheel (swipe, or the D-pad up/down - hold = fast), OK or "Typ" types the letter; left = delete, right =
// space. Each letter goes straight to the TV as noir_remote.text (NOIR Remote -> the LG's on-screen keyboard).
namespace keys {
static const char *const CHARS = "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np\nq\nr\ns\nt\nu\nv\nw\nx\ny\nz\n"
                                 "0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n.\n,\n@\n-\n_\n!\n?\n/\n:\n&\n'";
static const int COUNT = 26 + 10 + 11;
struct Kb { lv_obj_t *wheel{nullptr}, *typed{nullptr}; std::string text; };
inline Kb &kb() { static Kb k; return k; }
// Set: the keyboard types for the device itself (the music search) - Enter hands over the text, nothing goes to the TV
inline std::function<void(const std::string &)> &target() { static std::function<void(const std::string &)> t; return t; }
inline void show_() {
  Kb &k = kb();
  if (k.typed == nullptr) return;
  const std::string t = k.text.size() > 18 ? "\xE2\x80\xA6" + k.text.substr(k.text.size() - 17) : k.text;
  lv_label_set_text(k.typed, (t + "_").c_str());
}
inline void send_(const Data &d) { if (!target() && ha()) ha()("noir_remote.text", d); }
inline void step(int d) {
  Kb &k = kb();
  if (k.wheel == nullptr) return;
  const int i = ((int) lv_roller_get_selected(k.wheel) + d % COUNT + COUNT) % COUNT;
  lv_roller_set_selected(k.wheel, i, std::abs(d) > 1 ? LV_ANIM_OFF : LV_ANIM_ON);
}
inline void put_(const std::string &c) { kb().text += c; show_(); send_({{"text", c}}); }
inline void type() {
  Kb &k = kb();
  if (k.wheel == nullptr) return;
  char c[8];
  lv_roller_get_selected_str(k.wheel, c, sizeof(c));
  put_(c);
}
inline void space() { put_(" "); }
inline void del() {
  Kb &k = kb();
  if (!k.text.empty()) { k.text.pop_back(); while (!k.text.empty() && (k.text.back() & 0xC0) == 0x80) k.text.pop_back(); }
  show_();
  send_({{"delete", "1"}});
}
inline void enter() {
  if (target()) { auto t = target(); target() = nullptr; const std::string s = kb().text; kb().text.clear(); show_(); t(s); return; }
  kb().text.clear(); show_(); send_({{"enter", "1"}});
}
}  // namespace keys

inline void keys_build(lv_obj_t *layer_obj, const Fonts &f) {
  const int W = lay().full, H = lay().hd - 90;
  keys::Kb &kb = keys::kb();
  lv_obj_t *body = body_make(layer_obj, false, true);
  label(body, tr("Toetsenbord"), 0, 0, W, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  label(body, tr("Op/neer = letter \xC2\xB7 OK = typen"), 0, 28, W, f.f12, MUTED);
  lv_obj_t *box = detail(body, 0, 50, W, 34, SURF2, 235, 10);
  lv_obj_set_style_border_width(box, 1, 0);
  lv_obj_set_style_border_color(box, k(BORDER), 0);
  kb.typed = label(box, "_", 10, 7, W - 20, f.f16, TEXT);
  lv_label_set_long_mode(kb.typed, LV_LABEL_LONG_MODE_CLIP);
  // the wheel: big letters, the chosen one in the middle
  const int wy = 92, wh = H - wy - 58;
  kb.wheel = lv_roller_create(body);
  lv_roller_set_options(kb.wheel, keys::CHARS, LV_ROLLER_MODE_NORMAL);
  lv_obj_set_pos(kb.wheel, sc(W / 2 - 50), sc(wy));
  lv_obj_set_size(kb.wheel, sc(100), sc(wh));
  lv_obj_set_style_bg_color(kb.wheel, k(SURF2), 0);
  lv_obj_set_style_bg_opa(kb.wheel, 235, 0);
  lv_obj_set_style_border_width(kb.wheel, 1, 0);
  lv_obj_set_style_border_color(kb.wheel, k(BORDER), 0);
  lv_obj_set_style_radius(kb.wheel, sc(16), 0);
  lv_obj_set_style_text_color(kb.wheel, k(MUTED), 0);
  lv_obj_set_style_text_align(kb.wheel, LV_TEXT_ALIGN_CENTER, 0);
  if (f.f20 != nullptr) lv_obj_set_style_text_font(kb.wheel, f.f20, 0);
  lv_obj_set_style_bg_color(kb.wheel, k(0xBFC2C9), LV_PART_SELECTED);
  lv_obj_set_style_bg_opa(kb.wheel, 40, LV_PART_SELECTED);
  lv_obj_set_style_text_color(kb.wheel, k(TEXT), LV_PART_SELECTED);
  // buttons: delete | type | space | enter
  const int by = H - 42, bw = (W - 3 * COL_GAP) / 4;
  const char *const names[] = {"Wis", "Typ", "Spatie", "Enter"};
  const int acts[] = {KEY_DEL, KEY_TYPE, KEY_SPACE, KEY_ENTER};
  for (int i = 0; i < 4; i++) {
    lv_obj_t *b = btn(body, i * (bw + COL_GAP), by, bw, 38, acts[i]);
    lv_obj_t *l = label(b, tr(names[i]), 0, 10, bw, f.f14 != nullptr ? f.f14 : f.f12, i == 1 ? TEXT : TEXT2);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  keys::show_();
}

// ---- Vacuum: any robot vacuum in Home Assistant -----------------------------------------------------------------
// Status and battery, start/pause, back to the dock, locate, suction; rooms from the NOIR Builder (each a room number
// of the vacuum or a script). Module Vacuum (modules/vacuum.h) fills vac::d() from /states and sends the actions.
namespace vac {
static const int MAX_ROOMS = 8;
// A setting of the vacuum: a select entity in Home Assistant (cleaning mode, suction, mop water), or - suction without
// one - the vacuum's own fan speed. Tapping its button steps to the next option.
struct Setting { std::string entity, value; std::vector<std::string> options; };
enum { MODE = 0, SUCTION = 1, MOP = 2, SETTINGS = 3 };
struct Data {
  std::string entity, name{"Stofzuiger"}, state;
  std::vector<std::string> rooms;
  Setting set[SETTINGS];
  int battery{-1};
};
inline Data &d() { static Data x; return x; }
struct Ui { lv_obj_t *status{nullptr}, *start{nullptr}, *val[SETTINGS]{}; };
inline Ui &ui() { static Ui u; return u; }
inline bool busy() { return d().state == "cleaning"; }
inline bool shown(int i) { return i == SUCTION || !d().set[i].entity.empty(); }   // suction: the fan speed at least
inline const char *state_text() {
  const std::string &s = d().state;
  return s == "cleaning" ? "Schoonmaken" : s == "paused" ? "Gepauzeerd" : s == "returning" ? "Terug naar dock" :
         s == "docked" ? "In het dock" : s == "error" ? "Fout" : s == "idle" ? "Klaar" : s.empty() ? "Wordt geladen\xE2\x80\xA6" : s.c_str();
}
// Option values as the brands name them (Dreame, Roborock, Xiaomi, ...) -> a short NOIR word; others: "a_b" -> "A b"
inline std::string pretty(const std::string &v) {
  static const char *const M[][2] = {
    {"sweeping", "Zuigen"}, {"mopping", "Dweilen"}, {"sweeping_and_mopping", "Zuigen + dweilen"},
    {"mopping_after_sweeping", "Eerst zuigen"}, {"vacuum", "Zuigen"}, {"mop", "Dweilen"}, {"vacuum_and_mop", "Zuigen + dweilen"},
    {"quiet", "Stil"}, {"silent", "Stil"}, {"standard", "Standaard"}, {"balanced", "Standaard"}, {"strong", "Sterk"},
    {"turbo", "Turbo"}, {"max", "Max"}, {"max_plus", "Max+"}, {"gentle", "Zacht"},
    {"low", "Laag"}, {"medium", "Middel"}, {"moderate", "Middel"}, {"high", "Hoog"}, {"intense", "Hoog"}, {"off", "Uit"},
    {"slightly_dry", "Licht vochtig"}, {"moist", "Vochtig"}, {"wet", "Nat"},
  };
  std::string low;
  for (char c : v) low += (char) std::tolower((unsigned char) c);
  for (const auto &m : M) if (low == m[0]) return tr(m[1]);
  std::string out = v;
  for (char &c : out) if (c == '_') c = ' ';
  if (!out.empty()) out[0] = (char) std::toupper((unsigned char) out[0]);
  return out;
}
inline void show() {
  Ui &u = ui();
  if (u.status == nullptr) return;
  std::string t = tr(state_text());
  if (d().battery >= 0) t += " \xC2\xB7 " + std::to_string(d().battery) + "%";
  lv_label_set_text(u.status, t.c_str());
  if (u.start != nullptr) lv_label_set_text(u.start, tr(busy() ? "Pauze" : "Start"));
  for (int i = 0; i < SETTINGS; i++)
    if (u.val[i] != nullptr) lv_label_set_text(u.val[i], d().set[i].value.empty() ? "\xE2\x80\x93" : pretty(d().set[i].value).c_str());
}
}  // namespace vac

inline void vacuum_build(lv_obj_t *layer_obj, const Fonts &f) {
  const int W = lay().full, cols = lay().cols, cw = cell_w(W, cols);
  vac::Ui &u = vac::ui();
  lv_obj_t *body = body_make(layer_obj, true, true);
  label(body, vac::d().name.c_str(), 0, 0, W, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  u.status = label(body, "", 0, 28, W, f.f12, MUTED);
  // start / pause (all rooms, with the settings below)
  lv_obj_t *b = btn(body, 0, 50, W, 52, VAC_START);
  u.start = label(b, "Start", 0, 15, W, f.f16, TEXT);
  lv_obj_set_style_text_align(u.start, LV_TEXT_ALIGN_CENTER, 0);
  // settings: mode | suction | mop - tap = next option. Side by side on a wide screen, one per row on the remote.
  const char *caps[] = {"Modus", "Zuigkracht", "Dweilen"};
  int n = 0;
  for (int i = 0; i < vac::SETTINGS; i++) n += vac::shown(i) ? 1 : 0;
  const bool wide = W >= 360;
  const int sw = wide ? (W - (n - 1) * COL_GAP) / std::max(n, 1) : W;
  int x = 0, y = 110;
  for (int i = 0; i < vac::SETTINGS; i++) {
    u.val[i] = nullptr;
    if (!vac::shown(i)) continue;
    if (wide) {
      lv_obj_t *o = btn(body, x, y, sw, 50, VAC_SET + i);
      label(o, caps[i], 8, 7, sw - 16, f.f12, MUTED);
      u.val[i] = label(o, "", 8, 25, sw - 16, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
      x += sw + COL_GAP;
    } else {
      lv_obj_t *o = btn(body, 0, y, W, 36, VAC_SET + i);
      label(o, caps[i], 10, 10, 90, f.f12, MUTED);
      const lv_font_t *vf = f.f14 != nullptr ? f.f14 : f.f12;
      u.val[i] = label(o, "", 84, 9, W - 94, vf, TEXT);
      lv_obj_set_style_text_align(u.val[i], LV_TEXT_ALIGN_RIGHT, 0);
      if (vf != nullptr) lv_obj_set_height(u.val[i], lv_font_get_line_height(vf));   // one line, "..." when long
      y += 42;
    }
  }
  if (wide && n > 0) y += 58;
  // dock | locate
  const int bw = (W - COL_GAP) / 2;
  const char *names[] = {"Naar dock", "Zoek"};
  const int acts[] = {VAC_DOCK, VAC_LOCATE};
  for (int i = 0; i < 2; i++) {
    lv_obj_t *o = btn(body, i * (bw + COL_GAP), y, bw, 38, acts[i]);
    lv_obj_t *l = label(o, names[i], 2, 10, bw - 4, f.f14 != nullptr ? f.f14 : f.f12, TEXT2);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  y += 48;
  // rooms (one room only)
  const auto &rooms = vac::d().rooms;
  if (!rooms.empty()) label(body, "Kamers", 0, y, W, f.f12, MUTED);
  for (size_t i = 0; i < rooms.size() && (int) i < vac::MAX_ROOMS; i++) {
    const int rx = (i % cols) * (cw + COL_GAP), ry = y + 20 + (i / cols) * 52;
    lv_obj_t *r = btn(body, rx, ry, cw, 46, VAC_ROOM + (int) i);
    lv_obj_t *l = label(r, rooms[i].c_str(), 4, 14, cw - 8, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  if (!rooms.empty()) detail(body, 0, y + 20 + ((int) rooms.size() + cols - 1) / cols * 52, 1, 60, BG, 0, 0);   // room to scroll past the bottom buttons
  vac::show();
}

// ---- The calendar screen: tap a calendar tile on Home - a week or a month to page through, like a phone calendar.
// Home Assistant lays the days out (info.py cal_view); module Calendar asks for them and fills calv::d().
namespace calv {
struct Day { int dom{0}; bool in{true}, today{false}; std::vector<std::pair<std::string, std::string>> ev; };   // ev: time ("·" = all day, "+" = n more), title
struct Data {
  std::string entity, title;
  bool month{false};
  int offset{0};                 // 0 = this week / month, -1 the one before ...
  std::vector<std::string> wd;   // short weekday names, Monday first
  std::vector<Day> days;         // 7 (week) or 42 (month, from a Monday)
  bool known{false};
};
inline Data &d() { static Data x; return x; }
struct Ui { lv_obj_t *body{nullptr}, *over{nullptr}; };
inline Ui &ui() { static Ui u; return u; }
inline std::function<void()> &fetch() { static std::function<void()> f; return f; }   // the firmware: ask again now
// The key module Calendar asks Home Assistant for: "calendar.x~w~0"
inline std::string key() { return d().entity + "~" + (d().month ? "m" : "w") + "~" + std::to_string(d().offset); }
inline std::string wd_(int i) { return d().wd.size() == 7 ? d().wd[i % 7] : std::string(); }
inline void close() {
  if (ui().over != nullptr) { lv_obj_delete_async(ui().over); ui().over = nullptr; }
}
inline void show();
// A new week / month: forget the old days, show "loading" and ask at once
inline void go() {
  close();
  d().known = false;
  d().days.clear();
  show();
  if (fetch()) fetch()();
}
inline void open(const std::string &entity) {
  if (entity != d().entity) { d().entity = entity; d().month = false; }
  d().offset = 0;
  go();
}
// One day's events over the screen (tap a day in the month, or a column in the week)
inline void day_open(int i) {
  const Fonts &f = st().fonts;
  if (i < 0 || i >= (int) d().days.size() || ui().over != nullptr) return;
  if (lv_indev_active() != nullptr) lv_indev_wait_release(lv_indev_active());
  const Day &x = d().days[i];
  lv_obj_t *o = lv_obj_create(lv_layer_top());
  ui().over = o;
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, lay().w, lay().h);
  lv_obj_set_style_bg_color(o, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(o, 175, 0);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(o, click_, LV_EVENT_CLICKED, (void *) (intptr_t) CAL_CLOSE);   // tap beside the card: close
  const int mw = std::min(320, lay().wd - 24), rows = std::max<int>(1, x.ev.size());
  const int mh = std::min(lay().hd - 60, 58 + rows * 26 + 44);
  lv_obj_t *m = detail(o, (lay().wd - mw) / 2, (lay().hd - mh) / 2, mw, mh, SURF, 255, 16);
  lv_obj_add_flag(m, LV_OBJ_FLAG_CLICKABLE);   // a tap on the card itself does not close it
  lv_obj_set_style_border_width(m, 1, 0);
  lv_obj_set_style_border_color(m, k(BORDER), 0);
  std::string head = wd_(i) + " " + std::to_string(x.dom);
  if (d().month) { const size_t sp = d().title.find(' '); if (x.in) head += " " + d().title.substr(0, sp); }
  label(m, head.c_str(), 16, 14, mw - 32, f.f16, x.today ? 0xBFC2C9 : TEXT);
  lv_obj_t *list = lv_obj_create(m);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, sc(16), sc(44));
  lv_obj_set_size(list, sc(mw - 32), sc(mh - 44 - 50));
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  const lv_font_t *rf = f.f14 != nullptr ? f.f14 : f.f12;
  if (x.ev.empty()) label(list, "Geen afspraken", 0, 2, mw - 32, rf, MUTED);
  int y = 0;
  for (const auto &e : x.ev) {
    const bool all = e.first == "\xC2\xB7", more = e.first == "+";
    if (y > 0) detail(list, 0, y - 3, mw - 32, 1, 0xFFFFFF, 18, 0);
    if (more) label(list, ("+" + e.second).c_str(), 0, y, mw - 32, rf, MUTED);
    else {
      label(list, all ? tr("Hele dag") : e.first.c_str(), 0, y, 64, rf, MUTED);
      lv_obj_t *t = label(list, e.second.c_str(), 66, y, mw - 32 - 66, rf, TEXT);
      if (rf != nullptr) lv_obj_set_height(t, lv_font_get_line_height(rf));
    }
    y += 26;
  }
  lv_obj_t *g = btn(m, 12, mh - 44, mw - 24, 32, CAL_CLOSE);
  lv_obj_t *gl = label(g, "Sluiten", 0, 8, mw - 24, f.f12, TEXT2);
  lv_obj_set_style_text_align(gl, LV_TEXT_ALIGN_CENTER, 0);
}
// a small button with centred text; on = the chosen one (Week / Maand)
inline lv_obj_t *pill_(lv_obj_t *p, const char *t, int x, int y, int w, int h, int a, bool on, const Fonts &f) {
  lv_obj_t *b = btn(p, x, y, w, h, a);
  if (on) { lv_obj_set_style_bg_color(b, k(0xBFC2C9), 0); lv_obj_set_style_bg_grad_color(b, k(0xBFC2C9), 0); }
  lv_obj_t *l = label(b, t, 0, (h - 16) / 2, w, f.f12, on ? BG : TEXT2);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return b;
}
// the day number; today in a filled accent circle
inline void dom_(lv_obj_t *p, const Day &x, int xx, int y, int w, const Fonts &f, bool center) {
  const std::string n = std::to_string(x.dom);
  if (x.today) {
    const int cx = center ? xx + w / 2 - 11 : xx;
    detail(p, cx, y - 2, 22, 22, 0xBFC2C9, 255, LV_RADIUS_CIRCLE);
    lv_obj_t *l = label(p, n.c_str(), cx, y + 1, 22, f.f12, BG);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return;
  }
  lv_obj_t *l = label(p, n.c_str(), xx, y + 1, center ? w : 24, f.f12, x.in ? TEXT : MUTED);
  if (center) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
}
inline void week_(lv_obj_t *b, int y0, int W, int H, const Fonts &f) {
  const auto &days = d().days;
  const lv_font_t *rf = f.f12;
  if (W >= 420) {   // wide: 7 columns, like a phone in landscape
    const int gap = 4, cw = (W - 6 * gap) / 7, rh = 36;   // room for a time and one line at least
    for (int i = 0; i < 7 && i < (int) days.size(); i++) {
      const Day &x = days[i];
      const int cx = i * (cw + gap);
      lv_obj_t *c = btn(b, cx, y0, cw, H - y0, CAL_DAY + i);
      if (x.today) { lv_obj_set_style_border_color(c, k(0xBFC2C9), 0); lv_obj_set_style_border_opa(c, LV_OPA_COVER, 0); }
      label(c, wd_(i).c_str(), 8, 8, cw - 40, rf, MUTED);
      dom_(c, x, cw - 30, 8, 22, f, true);
      int y = 36;
      for (const auto &e : x.ev) {
        if (y + rh > H - y0 - 4) { label(c, "\xE2\x80\xA6", 8, y, cw - 16, rf, MUTED); break; }
        const bool all = e.first == "\xC2\xB7", more = e.first == "+";
        if (all) {   // all day: a soft bar with the title
          lv_obj_t *bar = detail(c, 4, y, cw - 8, 22, 0xBFC2C9, 46, 6);
          label(bar, e.second.c_str(), 5, 3, cw - 18, rf, TEXT);
          y += 26;
          continue;
        }
        if (more) { label(c, ("+" + e.second).c_str(), 8, y, cw - 16, rf, MUTED); break; }
        label(c, e.first.c_str(), 8, y, cw - 16, rf, MUTED);
        y += 15 + title2_(c, e.second, 8, y + 15, cw - 16, rf, TEXT) + 4;
      }
    }
    return;
  }
  // narrow (remote): one row per day - "ma 30 | 10:00 Tandarts", scroll for the rest of the week
  int y = y0;
  for (int i = 0; i < 7 && i < (int) days.size(); i++) {
    const Day &x = days[i];
    const int n = std::max<int>(1, std::min<int>(3, x.ev.size())), h = 12 + n * 18;
    lv_obj_t *c = btn(b, 0, y, W, h, CAL_DAY + i);
    if (x.today) { lv_obj_set_style_border_color(c, k(0xBFC2C9), 0); lv_obj_set_style_border_opa(c, LV_OPA_COVER, 0); }
    label(c, wd_(i).c_str(), 8, 7, 28, rf, MUTED);
    dom_(c, x, 32, 6, 22, f, false);
    if (x.ev.empty()) label(c, "\xE2\x80\x93", 62, 7, W - 70, rf, MUTED);
    for (int j = 0; j < n && j < (int) x.ev.size(); j++) {
      const auto &e = x.ev[j];
      const bool rest = j == 2 && x.ev.size() > 3;   // the third line: "+2" when more follow
      std::string t = rest ? "+" + std::to_string(x.ev.size() - 2) : e.first == "+" ? "+" + e.second :
                      e.first == "\xC2\xB7" ? e.second : e.first + "  " + e.second;
      label(c, t.c_str(), 62, 7 + j * 18, W - 70, rf, rest || e.first == "+" ? MUTED : TEXT);
    }
    y += h + 6;
  }
}
inline void month_(lv_obj_t *b, int y0, int W, int H, const Fonts &f) {
  const auto &days = d().days;
  const int gap = W >= 420 ? 4 : 2, cw = (W - 6 * gap) / 7;
  for (int i = 0; i < 7; i++) {
    lv_obj_t *l = label(b, wd_(i).c_str(), i * (cw + gap), y0, cw, f.f12, MUTED);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  const int gy = y0 + 20, ch = std::max(36, (H - gy - 5 * gap) / 6);   // the remote: taller cells, the month scrolls
  const int lines = cw >= 70 ? std::max(0, (ch - 28) / 16) : 0;   // room for titles, or dots only
  for (int i = 0; i < 42 && i < (int) days.size(); i++) {
    const Day &x = days[i];
    const int cx = (i % 7) * (cw + gap), cy = gy + (i / 7) * (ch + gap);
    lv_obj_t *c = btn(b, cx, cy, cw, ch, CAL_DAY + i);
    lv_obj_set_style_radius(c, rnd(8), 0);
    if (!x.in) lv_obj_set_style_bg_opa(c, 110, 0);
    if (x.today) { lv_obj_set_style_border_color(c, k(0xBFC2C9), 0); lv_obj_set_style_border_opa(c, LV_OPA_COVER, 0); }
    dom_(c, x, lines > 0 ? 5 : 0, 4, lines > 0 ? 22 : cw, f, lines == 0);
    if (lines > 0) {
      int k_ = 0;
      for (const auto &e : x.ev) {
        if (k_ >= lines) break;
        const bool all = e.first == "\xC2\xB7", more = e.first == "+";
        const bool last = k_ == lines - 1 && (int) x.ev.size() > lines;
        std::string t = last ? "+" + std::to_string(x.ev.size() - k_) : more ? "+" + e.second : e.second;
        lv_obj_t *l;
        if (all && !last) { lv_obj_t *bar = detail(c, 3, 26 + k_ * 16, cw - 6, 15, 0xBFC2C9, 46, 4); l = label(bar, t.c_str(), 3, 0, cw - 12, f.f12, TEXT); }
        else l = label(c, t.c_str(), 5, 26 + k_ * 16, cw - 10, f.f12, last || more ? MUTED : x.in ? TEXT2 : MUTED);
        (void) l;
        k_++;
      }
    } else if (!x.ev.empty()) {   // dots: one per event, up to 3
      const int n = std::min<int>(3, x.ev.size()), dw = n * 5 + (n - 1) * 3;
      for (int j = 0; j < n; j++) detail(c, (cw - dw) / 2 + j * 8, ch - 9, 5, 5, x.in ? 0xBFC2C9 : MUTED, 255, LV_RADIUS_CIRCLE);
    }
  }
}
inline void show() {
  lv_obj_t *b = ui().body;
  if (b == nullptr || !alive(b)) return;
  const Fonts &f = st().fonts;
  lv_obj_clean(b);
  const int W = lay().full, H = lay().hd - 96;
  const bool wide = W >= 420;
  // header: < title >   ... Vandaag  Week | Maand (wide: one row, narrow: two)
  pill_(b, "<", 0, 0, 36, 32, CAL_PREV, false, f);
  const int tw = wide ? W - 36 * 2 - 8 - 260 : W - 80;
  const lv_font_t *hf = wide && f.f16 != nullptr ? f.f16 : f.f14 != nullptr ? f.f14 : f.f12;
  lv_obj_t *t = label(b, d().title.empty() ? tr("Agenda") : d().title.c_str(), 42, wide ? 6 : 8, tw - 4, hf, TEXT);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  if (hf != nullptr) lv_obj_set_height(t, lv_font_get_line_height(hf));   // one line
  pill_(b, ">", 42 + tw, 0, 36, 32, CAL_NEXT, false, f);
  const int ry = wide ? 0 : 40, rx = wide ? W - 252 : 0, pw = wide ? 80 : (W - 2 * COL_GAP) / 3;
  pill_(b, "Vandaag", rx, ry, pw, 32, CAL_TODAY, false, f);
  pill_(b, "Week", rx + pw + (wide ? 6 : COL_GAP), ry, pw, 32, CAL_WEEK, !d().month, f);
  pill_(b, "Maand", rx + 2 * (pw + (wide ? 6 : COL_GAP)), ry, pw, 32, CAL_MONTH, d().month, f);
  const int y0 = wide ? 42 : 80;
  if (!d().known) { label(b, "Wordt geladen\xE2\x80\xA6", 0, y0 + 10, W, f.f14, MUTED); return; }
  if (d().month) month_(b, y0, W, H, f); else week_(b, y0, W, H, f);
}
// Buttons of the calendar screen (module Calendar and the simulator)
inline bool action(int a) {
  if (a >= CAL_DAY && a < CAL_DAY + 42) { day_open(a - CAL_DAY); return true; }
  switch (a) {
    case CAL_PREV: d().offset = std::max(-60, d().offset - 1); go(); return true;
    case CAL_NEXT: d().offset = std::min(60, d().offset + 1); go(); return true;
    case CAL_TODAY: if (d().offset != 0) { d().offset = 0; go(); } return true;
    case CAL_WEEK: if (d().month) { d().month = false; d().offset = 0; go(); } return true;
    case CAL_MONTH: if (!d().month) { d().month = true; d().offset = 0; go(); } return true;
    case CAL_CLOSE: close(); return true;
    default: return false;
  }
}
}  // namespace calv

inline void calendar_build(lv_obj_t *layer_obj, const Fonts &) {
  calv::ui().body = body_make(layer_obj, !(lay().full >= 420), true);   // the remote's week list scrolls
  calv::show();
}

inline void toast(const char *text_s, uint32_t ms);   // below
// ---- The music screen: Music Assistant on the wall - the rooms (its players), what plays there with its cover, and
// your playlists / radio / albums as tiles that play in the chosen room. Home Assistant lays it out (music.py, "m:"
// keys in /states); module Music asks while the screen is open. Covers come as pictures (pics::get, quiet).
inline void show_screen(int cur_screen);
namespace mus {
struct Player { std::string entity, name, state; };
struct Item { std::string name, sub, art, uri, type; };
struct Data {
  std::vector<Player> players;
  std::string sel;                       // the room shown ("" = let Home Assistant pick)
  int tab{0};                            // 0 playlists, 1 radio, 2 albums, 3 search
  std::string query;                     // the search (tab 3)
  std::string open_uri, open_name, open_type;   // an opened playlist / album: lib = its songs
  std::string title, artist, state, art, repeat{"off"};
  float pos{-1}, dur{-1};                // seconds; pos counted on from at_ms while playing
  uint32_t at_ms{0};
  int vol{-1};
  bool shuffle{false}, known{false}, lib_known{false}, none{false};   // none: Music Assistant has no players
  bool list{false};                      // the remote: the list page (tabs + list) instead of Now playing
  std::vector<Item> lib;
};
inline Data &d() { static Data x; return x; }
constexpr int MUS_MAX = 60;   // library tiles (music.py LIB_N; action codes MUS_ITEM .. MUS_ITEM + 59)
struct Art { lv_obj_t *box; std::string id; int w, h; };
struct Ui {
  lv_obj_t *body{nullptr}, *title{nullptr}, *artist{nullptr}, *play{nullptr}, *shuf{nullptr}, *rep{nullptr}, *vol{nullptr};
  lv_obj_t *bar{nullptr}, *fill{nullptr}, *t_pos{nullptr}, *t_dur{nullptr}, *cover{nullptr};
  int bar_w{0}, cover_s{0};
  std::string sig, cover_id;
  std::vector<Art> arts;
};
inline Ui &ui() { static Ui u; return u; }
inline std::function<void()> &fetch() { static std::function<void()> f; return f; }   // the firmware: ask again now
inline bool &want_lib() { static bool w = true; return w; }
// What module Music asks Home Assistant for: "<player>~<tab>~<1 = with the library>[~<search, hex>]"
inline std::string key() {
  std::string k = d().sel + "~" + std::to_string(d().tab) + "~" + (want_lib() ? "1" : "0");
  auto hex = [&k](const std::string &t) {   // hex: any letter is safe in the URL and between the ~ and ,
    k += "~";
    char h[3];
    for (unsigned char c : t) { snprintf(h, sizeof h, "%02x", c); k += h; }
  };
  if (d().tab == 3 || !d().open_uri.empty()) hex(d().tab == 3 ? d().query : "");
  if (!d().open_uri.empty()) hex(d().open_uri);   // an opened playlist / album: its songs
  return k;
}
constexpr int TAB_N = 4;
static const char *const TABS[] = {"Lijsten", "Radio", "Albums", "Zoeken"};

inline std::string mmss_(float s) {
  if (s < 0) return "";
  const int t = (int) s;
  char b[12];
  snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
  return b;
}
inline float pos_now() {
  const Data &x = d();
  if (x.pos < 0) return -1;
  float p = x.pos + (x.state == "playing" ? (lv_tick_get() - x.at_ms) / 1000.0f : 0.0f);
  return x.dur > 0 ? std::min(p, x.dur) : p;
}
// A picture in box (w x h dp): now if it is there, else a note until it arrives (art_ready)
inline void art_(lv_obj_t *box, const std::string &id, int w, int h, const Fonts &f) {
  const void *src = id.empty() ? nullptr : pics::get(id, sc(w), sc(h), true);
  if (src != nullptr) {
    lv_obj_t *im = lv_image_create(box);
    lv_image_set_src(im, src);
    lv_obj_set_pos(im, 0, 0);
    lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
    return;
  }
  if (f.ico != nullptr) { lv_obj_t *g = glyph_label(box, "\U000F075A", 0, 0, f, MUTED); lv_obj_center(g); }   // mdi:music
  if (!id.empty()) ui().arts.push_back({box, id, w, h});
}
inline lv_obj_t *art_box_(lv_obj_t *p, int x, int y, int w, int h) {
  lv_obj_t *b = detail(p, x, y, w, h, 0x2B3038, 255, 10);
  lv_obj_set_style_clip_corner(b, true, 0);
  return b;
}
// A picture arrived (module Pictures): put it in the boxes that wait for it
inline void art_ready() {
  for (Art &a : ui().arts) {
    if (a.box == nullptr || !alive(a.box)) { a.box = nullptr; continue; }
    const void *src = pics::get(a.id, sc(a.w), sc(a.h), true);
    if (src == nullptr) continue;
    lv_obj_clean(a.box);
    lv_obj_t *im = lv_image_create(a.box);
    lv_image_set_src(im, src);
    lv_obj_set_pos(im, 0, 0);
    lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
    a.box = nullptr;
  }
}
inline lv_obj_t *icon_btn_(lv_obj_t *p, const char *g, int x, int y, int s, int a, bool accent, const Fonts &f) {
  lv_obj_t *b = btn(p, x, y, s, s, a);
  if (accent) { lv_obj_set_style_bg_color(b, k(0xBFC2C9), 0); lv_obj_set_style_bg_grad_color(b, k(0xBFC2C9), 0); }
  lv_obj_t *l = lv_label_create(b);
  lv_label_set_text(l, g);
  if (f.ico != nullptr) lv_obj_set_style_text_font(l, f.ico, 0);
  lv_obj_set_style_text_color(l, k(accent ? BG : TEXT2), 0);
  lv_obj_center(l);
  return l;
}
inline void vol_cb_(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_RELEASED) return;
  d().vol = lv_slider_get_value((lv_obj_t *) lv_event_get_target(e));
  if (st().actie) st().actie(MUS_VOL);
}
// The parts that change while it plays: no new screen, just these
inline void update() {
  Ui &u = ui();
  const Data &x = d();
  if (u.title == nullptr || !alive(u.title)) return;
  lv_label_set_text(u.title, x.title.empty() ? tr(x.state == "off" ? "Uit" : "Niets aan het afspelen") : x.title.c_str());
  lv_label_set_text(u.artist, x.artist.c_str());
  lv_label_set_text(u.play, x.state == "playing" ? "\U000F03E4" : "\U000F040A");   // pause / play
  lv_obj_set_style_text_color(u.shuf, k(x.shuffle ? 0xBFC2C9 : MUTED), 0);
  lv_label_set_text(u.rep, x.repeat == "one" ? "\U000F0458" : "\U000F0456");
  lv_obj_set_style_text_color(u.rep, k(x.repeat == "off" ? MUTED : 0xBFC2C9), 0);
  if (u.vol != nullptr && x.vol >= 0 && !lv_obj_has_state(u.vol, LV_STATE_PRESSED)) lv_slider_set_value(u.vol, x.vol, LV_ANIM_OFF);
  if (u.cover != nullptr && alive(u.cover) && x.art != u.cover_id) {   // another song: its cover
    u.cover_id = x.art;
    lv_obj_clean(u.cover);
    art_(u.cover, x.art, u.cover_s, u.cover_s, st().fonts);
  }
  const float p = pos_now();
  if (u.fill != nullptr) lv_obj_set_width(u.fill, sc(x.dur > 0 && p >= 0 ? (int) (u.bar_w * p / x.dur) : 0));
  if (u.t_pos != nullptr) lv_label_set_text(u.t_pos, mmss_(p).c_str());
  if (u.t_dur != nullptr) lv_label_set_text(u.t_dur, mmss_(x.dur).c_str());
}
// Now playing: cover, title, artist, the time bar, the buttons and the volume - in box at x, y, w wide
inline int now_playing_(lv_obj_t *b, int x, int y, int w, int cs, bool beside, const Fonts &f) {
  Ui &u = ui();
  u.cover_s = cs;
  u.cover_id = d().art;
  u.cover = art_box_(b, x, y, cs, cs);
  art_(u.cover, d().art, cs, cs, f);
  const int tx = beside ? x + cs + 12 : x, tw = beside ? w - cs - 12 : w;
  int ty = beside ? y + 4 : y + cs + 12;
  const lv_font_t *tf = f.f20 != nullptr && !beside ? f.f20 : f.f16;
  u.title = label(b, "", tx, ty, tw, tf, TEXT);
  if (tf != nullptr) lv_obj_set_height(u.title, lv_font_get_line_height(tf));
  ty += tf != nullptr ? dp(lv_font_get_line_height(tf)) + 2 : 22;
  u.artist = label(b, "", tx, ty, tw, f.f14 != nullptr ? f.f14 : f.f12, MUTED);
  int y2 = beside ? y + cs + 10 : ty + 26;
  u.bar_w = w;
  u.bar = detail(b, x, y2, w, 4, 0x36393F, 255, 2);
  u.fill = detail(u.bar, 0, 0, 0, 4, 0xBFC2C9, 255, 2);
  u.t_pos = label(b, "", x, y2 + 8, 60, f.f12, MUTED);
  u.t_dur = label(b, "", x + w - 60, y2 + 8, 60, f.f12, MUTED);
  lv_obj_set_style_text_align(u.t_dur, LV_TEXT_ALIGN_RIGHT, 0);
  y2 += 30;
  // shuffle | previous | play | next | repeat
  const int s = std::min(52, (w - 4 * 10) / 5), big = s + 8, gap = (w - 4 * s - big) / 4;
  int bx = x;
  u.shuf = icon_btn_(b, "\U000F049D", bx, y2 + 4, s, MUS_SHUFFLE, false, f); bx += s + gap;
  icon_btn_(b, "\U000F04AE", bx, y2 + 4, s, MUS_PREV, false, f); bx += s + gap;
  u.play = icon_btn_(b, "\U000F040A", bx, y2, big, MUS_PLAY, true, f); bx += big + gap;
  icon_btn_(b, "\U000F04AD", bx, y2 + 4, s, MUS_NEXT, false, f); bx += s + gap;
  u.rep = icon_btn_(b, "\U000F0456", bx, y2 + 4, s, MUS_REPEAT, false, f);
  y2 += big + 18;
  // volume
  u.vol = lv_slider_create(b);
  lv_obj_set_pos(u.vol, sc(x + 6), sc(y2));
  lv_obj_set_size(u.vol, sc(w - 12), sc(5));
  lv_slider_set_range(u.vol, 0, 100);
  lv_slider_set_value(u.vol, std::max(0, d().vol), LV_ANIM_OFF);
  lv_obj_set_style_bg_color(u.vol, k(0x36393F), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(u.vol, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(u.vol, k(0xBFC2C9), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(u.vol, k(0xF2F3F5), LV_PART_KNOB);
  lv_obj_set_style_pad_all(u.vol, sc(6), LV_PART_KNOB);
  lv_obj_set_style_outline_width(u.vol, 0, LV_STATE_FOCUSED);
  lv_obj_set_ext_click_area(u.vol, sc(14));
  lv_obj_add_event_cb(u.vol, vol_cb_, LV_EVENT_RELEASED, nullptr);
  return y2 + 20;
}
inline lv_obj_t *pill_(lv_obj_t *p, const char *t, int x, int y, int w, int h, int a, bool on, const Fonts &f) {
  lv_obj_t *b = btn(p, x, y, w, h, a);
  if (on) { lv_obj_set_style_bg_color(b, k(0xBFC2C9), 0); lv_obj_set_style_bg_grad_color(b, k(0xBFC2C9), 0); }
  lv_obj_t *l = label(b, t, 4, (h - 16) / 2, w - 8, f.f12, on ? BG : TEXT2);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return b;
}
// Text rows (the remote's library, the songs of a playlist): one row each - no covers, so it scrolls smoothly
inline void rows_(lv_obj_t *list, int w, const Fonts &f) {
  const auto &lib = d().lib;
  for (size_t i = 0; i < lib.size() && i < (size_t) MUS_MAX; i++) {
    lv_obj_t *t = btn(list, 0, (int) i * 50, w, 44, MUS_ITEM + (int) i);
    lv_obj_t *n = label(t, lib[i].name.c_str(), 12, lib[i].sub.empty() ? 13 : 5, w - 24, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
    if (f.f14 != nullptr) lv_obj_set_height(n, lv_font_get_line_height(f.f14));
    if (!lib[i].sub.empty()) label(t, lib[i].sub.c_str(), 12, 24, w - 24, f.f12, MUTED);
  }
}
inline lv_obj_t *list_box_(lv_obj_t *b, int x, int y, int w, int h) {   // its own scroll: Now playing stays where it is
  lv_obj_t *list = lv_obj_create(b);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, sc(x), sc(y));
  lv_obj_set_size(list, sc(w), sc(std::max(60, h - y)));
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  return list;
}
// An opened playlist / album: Back + its name, Play all | Shuffle, its songs (tap = play from that song)
inline void songs_(lv_obj_t *b, int x, int y, int w, int h, const Fonts &f) {
  lv_obj_t *back = pill_(b, "", x, y, 40, 30, MUS_CLOSE, false, f);
  if (f.ico != nullptr) glyph_label(back, "\U000F004D", 10, 5, f, TEXT2);   // mdi:arrow-left
  lv_obj_t *n = label(b, d().open_name.c_str(), x + 50, y + 6, w - 50, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
  y += 40;
  const int hw = (w - 8) / 2;
  const char *glyphs[] = {"\U000F040A", "\U000F049D"}, *names[] = {"Speel alles", "Shuffle"};   // mdi play, shuffle
  for (int i = 0; i < 2; i++) {
    lv_obj_t *bt = btn(b, x + i * (hw + 8), y, hw, 36, i == 0 ? MUS_ALL : MUS_SHUF);
    const bool narrow = hw < 140;   // the remote: smaller text, so "Speel alles" stays on one line
    if (f.ico != nullptr) glyph_label(bt, glyphs[i], narrow ? 6 : 10, 7, f, TEXT2);
    lv_obj_t *t = label(bt, names[i], narrow ? 32 : 38, narrow ? 11 : 10, hw - (narrow ? 36 : 44),
                        narrow || f.f14 == nullptr ? f.f12 : f.f14, TEXT);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
  }
  y += 46;
  if (!d().lib_known) { label(b, "Wordt geladen\xE2\x80\xA6", x, y + 6, w, f.f14, MUTED); return; }
  if (d().lib.empty()) { label(b, "Niets gevonden", x, y + 6, w, f.f14, MUTED); return; }
  rows_(list_box_(b, x, y, w, h), w, f);
}
// The library: tabs and tiles (wide) or rows (the remote), from y in a box x, w
inline void library_(lv_obj_t *b, int x, int y, int w, int h, bool grid, const Fonts &f) {
  if (!d().open_uri.empty()) { songs_(b, x, y, w, h, f); return; }
  if (grid) {
    const int tw = (w - (TAB_N - 1) * 6) / TAB_N;
    for (int i = 0; i < TAB_N; i++) pill_(b, TABS[i], x + i * (tw + 6), y, tw, 30, MUS_TAB + i, d().tab == i, f);
  } else {   // the remote: three words and a magnifier for the search
    const int sw = 40, tw = (w - sw - (TAB_N - 1) * 6) / (TAB_N - 1);
    for (int i = 0; i < TAB_N - 1; i++) pill_(b, TABS[i], x + i * (tw + 6), y, tw, 30, MUS_TAB + i, d().tab == i, f);
    lv_obj_t *s = pill_(b, "", x + w - sw, y, sw, 30, MUS_TAB + 3, d().tab == 3, f);
    if (f.ico != nullptr) glyph_label(s, "\U000F0349", (sw - 20) / 2, 5, f, d().tab == 3 ? BG : TEXT2);   // mdi:magnify
  }
  y += 40;
  if (d().tab == 3) {   // the search: a box - tap it for the keyboard
    lv_obj_t *s = btn(b, x, y, w, 36, MUS_FIND);
    if (f.ico != nullptr) glyph_label(s, "\U000F0349", 8, 6, f, MUTED);   // mdi:magnify
    lv_obj_t *q = label(s, d().query.empty() ? "Tik om te zoeken" : d().query.c_str(), 36, 9, w - 44, f.f14, d().query.empty() ? MUTED : TEXT);
    lv_label_set_long_mode(q, LV_LABEL_LONG_MODE_CLIP);
    y += 46;
    if (d().query.empty()) return;
  }
  const auto &lib = d().lib;
  if (!d().lib_known) { label(b, "Wordt geladen\xE2\x80\xA6", x, y + 6, w, f.f14, MUTED); return; }
  if (lib.empty()) { label(b, d().tab == 3 ? "Niets gevonden" : "Niets gevonden in Music Assistant", x, y + 6, w, f.f14, MUTED); return; }
  lv_obj_t *list = list_box_(b, x, y, w, h);
  if (grid) {
    const int gap = 10, cols = std::max(2, (w + gap) / (100 + gap)), cw = (w - (cols - 1) * gap) / cols;
    for (size_t i = 0; i < lib.size() && i < (size_t) MUS_MAX; i++) {
      const int cx = (i % cols) * (cw + gap), cy = (i / cols) * (cw + 44 + gap);
      lv_obj_t *t = btn(list, cx, cy, cw, cw + 44, MUS_ITEM + (int) i);
      lv_obj_t *box = art_box_(t, 6, 6, cw - 12, cw - 12);
      art_(box, lib[i].art, cw - 12, cw - 12, f);
      lv_obj_t *n = label(t, lib[i].name.c_str(), 8, cw - 2, cw - 16, f.f12, TEXT);
      if (f.f12 != nullptr) lv_obj_set_height(n, lv_font_get_line_height(f.f12));
      label(t, lib[i].sub.c_str(), 8, cw + 15, cw - 16, f.f12, MUTED);
    }
    return;
  }
  rows_(list, w, f);   // the remote
}
// The whole screen; only when the rooms, the room or the library changed (else update())
inline void show() {
  Ui &u = ui();
  lv_obj_t *b = u.body;
  if (b == nullptr || !alive(b)) return;
  const Data &x = d();
  std::string sig = x.sel + "|" + std::to_string(x.tab) + "|" + x.query + "|" + (x.known ? "k" : "") + (x.lib_known ? "l" : "") + (x.none ? "n" : "") + (x.list ? "L" : "") + "|" + x.open_uri;
  for (const Player &p : x.players) sig += p.entity + "," + p.name + ";";
  for (const Item &i : x.lib) sig += i.uri + ";";
  if (sig == u.sig) { update(); return; }
  u.sig = sig;
  const Fonts &f = st().fonts;
  lv_obj_clean(b);
  u.arts.clear();
  u.title = u.artist = u.play = u.shuf = u.rep = u.vol = u.bar = u.fill = u.t_pos = u.t_dur = u.cover = nullptr;
  const int W = lay().full, H = lay().hd - 96;
  const bool wide = W >= 420;
  if (!x.known) { label(b, "Wordt geladen\xE2\x80\xA6", 0, 10, W, f.f14, MUTED); return; }
  if (x.none) { label(b, "Geen Music Assistant gevonden in Home Assistant", 0, 10, W, f.f14, MUTED); return; }
  lv_obj_scroll_to_y(b, 0, LV_ANIM_OFF);
  if (!wide && x.list) {   // the remote's list page: the tabs on top, the list fills the screen (Back = Now playing)
    library_(b, 0, 0, W, H, false, f);
    return;
  }
  // the rooms
  const int n = std::max<int>(1, x.players.size());
  const int pw = wide ? std::min(170, (W - (n - 1) * 8) / n) : (W - 8) / 2;
  const bool rooms = x.players.size() > 1;   // one speaker: no room chips, Now playing moves up
  for (int i = 0; rooms && i < (int) x.players.size(); i++) {
    const Player &p = x.players[i];
    const int px = wide ? i * (pw + 8) : (i % 2) * (pw + 8), py = wide ? 0 : (i / 2) * 38;
    lv_obj_t *c = pill_(b, p.name.c_str(), px, py, pw, 32, MUS_PLAYER + i, p.entity == x.sel, f);
    if (p.state == "playing" && p.entity != x.sel) detail(c, pw - 14, 13, 6, 6, 0xBFC2C9, 255, LV_RADIUS_CIRCLE);   // plays there
  }
  const int y0 = !rooms ? 0 : wide ? 46 : ((int) x.players.size() + 1) / 2 * 38 + 8;
  if (wide) {
    const int lw = std::min(360, W * 2 / 5), cs = std::min(lw, H - y0 - 170);
    now_playing_(b, 0, y0, lw, cs, false, f);
    library_(b, lw + 24, y0, W - lw - 24, H, true, f);
  } else {
    now_playing_(b, 0, y0, W, 72, true, f);   // the remote: the list has its own page (bottom button Lijsten)
  }
  update();
}
inline void open() {
  want_lib() = true;
  d().lib_known = false;
  d().list = false;   // always starts at Now playing
  d().open_uri.clear();
  ui().sig.clear();
  show();
  if (fetch()) fetch()();
}
// The wall panel: a full keyboard for the search, over the screen (the remote keeps the letter wheel)
namespace find {
struct Kb { lv_obj_t *box{nullptr}, *typed{nullptr}; std::string text; };
inline Kb &kb() { static Kb k; return k; }
inline void close() { Kb &kk = kb(); if (kk.box != nullptr && alive(kk.box)) lv_obj_delete_async(kk.box); kk.box = kk.typed = nullptr; }   // async: called from its own key event
inline void show_() { Kb &kk = kb(); if (kk.typed != nullptr) lv_label_set_text(kk.typed, (kk.text + "_").c_str()); }
inline void search(const std::string &q);   // below: the music search with this text
inline void key_(lv_event_t *e) {
  lv_obj_t *m = (lv_obj_t *) lv_event_get_target(e);
  const uint32_t id = lv_buttonmatrix_get_selected_button(m);
  if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
  const char *t = lv_buttonmatrix_get_button_text(m, id);
  if (t == nullptr) return;
  Kb &kk = kb();
  if (!strcmp(t, tr("Wis"))) { if (!kk.text.empty()) { kk.text.pop_back(); while (!kk.text.empty() && (kk.text.back() & 0xC0) == 0x80) kk.text.pop_back(); } }
  else if (!strcmp(t, tr("Spatie"))) { if (kk.text.size() < 40) kk.text += " "; }
  else if (!strcmp(t, tr("Sluiten"))) { close(); return; }
  else if (!strcmp(t, tr("Zoeken"))) { const std::string q = kk.text; close(); search(q); return; }
  else if (kk.text.size() < 40) kk.text += t;
  show_();
}
inline void open(const std::string &start) {
  close();
  Kb &kk = kb();
  kk.text = start;
  const Fonts &f = st().fonts;
  const int W = lay().wd, H = lay().hd, mw = std::min(W - 40, 980), mx = (W - mw) / 2;
  kk.box = detail(lv_layer_top(), 0, 0, W, H, BG, 235, 0);
  lv_obj_add_flag(kk.box, LV_OBJ_FLAG_CLICKABLE);   // taps do not fall through to the screen below
  lv_obj_t *field = detail(kk.box, mx, 40, mw, 56, SURF2, 255, 14);
  lv_obj_set_style_border_width(field, 1, 0);
  lv_obj_set_style_border_color(field, k(BORDER), 0);
  if (f.ico != nullptr) glyph_label(field, "\U000F0349", 16, 18, f, MUTED);   // mdi:magnify
  kk.typed = label(field, "", 52, 14, mw - 68, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  lv_label_set_long_mode(kk.typed, LV_LABEL_LONG_MODE_CLIP);
  static const char *map[64];
  int n = 0;
  const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm-'"};
  static char keys[4][11][2];
  for (int r = 0; r < 4; r++) {
    for (int i = 0; rows[r][i] != 0; i++) { keys[r][i][0] = rows[r][i]; keys[r][i][1] = 0; map[n++] = keys[r][i]; }
    if (r == 2) map[n++] = tr("Wis");
    map[n++] = "\n";
  }
  map[n++] = tr("Sluiten"); map[n++] = tr("Spatie"); map[n++] = tr("Zoeken"); map[n++] = "";
  lv_obj_t *m = lv_buttonmatrix_create(kk.box);
  lv_buttonmatrix_set_map(m, map);
  lv_buttonmatrix_set_button_width(m, 40, 4);   // the space bar (after 39 keys and 1 Sluiten: index 40)
  lv_buttonmatrix_set_button_ctrl(m, 41, LV_BUTTONMATRIX_CTRL_CHECKED);   // Zoeken stands out
  lv_obj_set_pos(m, sc(mx), sc(120));
  lv_obj_set_size(m, sc(mw), sc(std::min(H - 150, 420)));
  lv_obj_set_style_bg_opa(m, 0, 0);
  lv_obj_set_style_border_width(m, 0, 0);
  lv_obj_set_style_pad_all(m, 0, 0);
  lv_obj_set_style_pad_gap(m, sc(8), 0);
  lv_obj_set_style_bg_color(m, k(SURF), LV_PART_ITEMS);
  lv_obj_set_style_bg_opa(m, 255, LV_PART_ITEMS);
  lv_obj_set_style_radius(m, sc(12), LV_PART_ITEMS);
  lv_obj_set_style_border_width(m, 1, LV_PART_ITEMS);
  lv_obj_set_style_border_color(m, k(BORDER), LV_PART_ITEMS);
  lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
  lv_obj_set_style_text_color(m, k(TEXT), LV_PART_ITEMS);
  if (f.f20 != nullptr) lv_obj_set_style_text_font(m, f.f20, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(m, k(0xBFC2C9), (lv_style_selector_t) LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_color(m, k(BG), (lv_style_selector_t) LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(m, k(0xBFC2C9), (lv_style_selector_t) LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_set_style_text_color(m, k(BG), (lv_style_selector_t) LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_add_event_cb(m, key_, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(kk.box, [](lv_event_t *) { kb().box = kb().typed = nullptr; }, LV_EVENT_DELETE, nullptr);
  show_();
}
}  // namespace find
// The buttons of the music screen (module Music and the simulator)
inline bool action(int a) {
  Data &x = d();
  const std::string &e = x.sel;
  auto call = [&](const char *svc, noir::Data data) { data["entity_id"] = e; if (ha() && !e.empty()) ha()(svc, data); if (fetch()) fetch()(); };
  if (a >= MUS_PLAYER && a < MUS_PLAYER + 8) {
    const int i = a - MUS_PLAYER;
    if (i < (int) x.players.size() && x.players[i].entity != x.sel) { x.sel = x.players[i].entity; x.title.clear(); x.artist.clear(); x.art.clear(); show(); if (fetch()) fetch()(); }
    return true;
  }
  if (a == MUS_FIND && lay().big) { find::open(x.query); return true; }   // the wall panel: a full keyboard
  if (a == MUS_FIND) {   // the remote: the letter wheel types the search; Enter = search, back to the music
    keys::kb().text = x.query;
    keys::target() = [](const std::string &q) {
      Data &m = d();
      m.query = q.substr(0, 40); m.tab = 3; m.list = true; m.open_uri.clear(); m.lib.clear(); m.lib_known = false; want_lib() = true;
      show_screen(S_MUSIC); show(); if (fetch()) fetch()();   // straight to the results
    };
    show_screen(S_KEYS);
    keys::show_();
    return true;
  }
  auto reload = [&x]() { x.lib.clear(); x.lib_known = false; want_lib() = true; show(); if (fetch()) fetch()(); };
  if (a == MUS_LIST) { x.list = true; show(); return true; }
  if ((a == MUS_CLOSE || a == BACK) && st().cur_screen == S_MUSIC && !x.open_uri.empty()) { x.open_uri.clear(); reload(); return true; }   // back to the playlists
  if (a == MUS_ALL && !x.open_uri.empty()) {   // in order, from the first song
    call("media_player.shuffle_set", {{"shuffle", "false"}});
    call("music_assistant.play_media", {{"media_id", x.open_uri}, {"media_type", x.open_type}, {"enqueue", "replace"}});
    toast(x.open_name.c_str(), 1500);
    return true;
  }
  if (a == MUS_SHUF && !x.open_uri.empty()) {   // Music Assistant's shuffle on, then the playlist / album
    call("media_player.shuffle_set", {{"shuffle", "true"}});
    call("music_assistant.play_media", {{"media_id", x.open_uri}, {"media_type", x.open_type}, {"enqueue", "replace"}});
    toast(tr("Shuffle"), 1500);
    return true;
  }
  if (a == BACK && st().cur_screen == S_MUSIC && x.list && !lay().big) { x.list = false; show(); return true; }   // the list page: back to Now playing
  if (a >= MUS_TAB && a < MUS_TAB + TAB_N) {
    if (x.tab != a - MUS_TAB || !x.open_uri.empty()) { x.tab = a - MUS_TAB; x.open_uri.clear(); x.lib.clear(); x.lib_known = false; want_lib() = true; show(); if (fetch()) fetch()(); }
    return true;
  }
  if (a >= MUS_ITEM && a < MUS_ITEM + MUS_MAX) {
    const int i = a - MUS_ITEM;
    if (i >= (int) x.lib.size()) return true;
    const Item it = x.lib[i];
    if (!x.open_uri.empty()) {   // a song of the opened playlist / album: play from there on
      call("noir_remote.music_play", {{"uri", x.open_uri}, {"index", std::to_string(i)}});
      toast(it.name.c_str(), 1500);
    } else if (it.type == "playlist" || it.type == "album") {   // open it: its songs
      x.open_uri = it.uri; x.open_name = it.name; x.open_type = it.type;
      reload();
    } else {
      call("music_assistant.play_media", {{"media_id", it.uri}, {"media_type", it.type}, {"enqueue", "replace"}});
      toast(it.name.c_str(), 1500);
    }
    return true;
  }
  switch (a) {
    case MUS_PLAY: x.state = x.state == "playing" ? "paused" : "playing"; x.pos = pos_now(); x.at_ms = lv_tick_get(); update(); call("media_player.media_play_pause", {}); return true;
    case MUS_PREV: call("media_player.media_previous_track", {}); return true;
    case MUS_NEXT: call("media_player.media_next_track", {}); return true;
    case MUS_SHUFFLE: x.shuffle = !x.shuffle; update(); call("media_player.shuffle_set", {{"shuffle", x.shuffle ? "true" : "false"}}); return true;
    case MUS_REPEAT:
      x.repeat = x.repeat == "off" ? "all" : x.repeat == "all" ? "one" : "off";
      update();
      call("media_player.repeat_set", {{"repeat", x.repeat}});
      return true;
    case MUS_VOL: {
      char v[8];
      snprintf(v, sizeof v, "%.2f", std::max(0, x.vol) / 100.0f);
      call("media_player.volume_set", {{"volume_level", v}});
      return true;
    }
    default: return false;
  }
}
// Every second while the screen shows: the time bar moves on
inline void tick_(lv_timer_t *) {
  if (st().cur_screen == S_MUSIC && st().visible && d().state == "playing") update();
}
}  // namespace mus
inline void mus::find::search(const std::string &q) {
  mus::Data &m = mus::d();
  std::string t = q;
  while (!t.empty() && t.back() == ' ') t.pop_back();
  m.query = t.substr(0, 40); m.lib.clear(); m.lib_known = false; mus::want_lib() = true;
  mus::show(); if (mus::fetch()) mus::fetch()();
}

inline void music_build(lv_obj_t *layer_obj, const Fonts &) {
  mus::ui() = mus::Ui();
  mus::ui().body = body_make(layer_obj, !(lay().full >= 420), true);   // the remote scrolls
  static lv_timer_t *t = lv_timer_create(mus::tick_, 1000, nullptr);
  (void) t;
  mus::show();
}

// ---- IPTV channel list (NOIR Builder > TV, your TiviBro favourites - custom_components/noir_remote/iptv.py) ----
// One source (e.g. TiviBro) shows your channels instead of the big logo: a scrolling list, logo + name. A tap or OK
// sends only the stream id to Home Assistant (noir_remote.iptv_zap), which checks it against the saved list and makes
// the TV jump there. Logos come from Home Assistant at 34 px (raw RGB565, like your pictures) and only for the rows
// in view (and one screen around them); they sit in the small LRU of pictures::quiet_keep, so memory stays small.
// The button "Lijsten" (instead of Thuis) shows TiviBro's own lists, read by Home Assistant from TiviBro
// (tivibro.py): text only, asked when opened ("l:" the names, "l:<list>.<from>" 50 channels of one). A channel of
// a list = noir_remote.tivibro_play with its position; Home Assistant plays only channels of the list it holds.
// Hold key 45: the D-pad drives TiviBro on the TV instead of this screen (module Mouse / Tv), "Bedient tv / remote".
namespace iptv {
constexpr int MAX = 300, ROW = 46, TROW = 50, LOGO = 34, PAGE = 50;
enum View { MINE = 0, LISTS = 1, LIST = 2 };
struct Ch { int sid; std::string name, logo; };
struct Data {
  std::vector<Ch> ch;              // your channels (NOIR Builder), with logos
  std::string src;                 // the TV source that shows them
  int last{0};                     // stream id of the channel chosen last (from Home Assistant, or our own tap)
  int sel{-1};                     // the row the D-pad is on
  bool tv{false};                  // hold key 45: the D-pad drives TiviBro on the TV instead of this screen (starts off)
  int view{MINE};
  // TiviBro's lists (Home Assistant: tivibro.py)
  int rev{0};                      // their version: plays name it, so a newer list is never played by position
  std::vector<std::string> lists;  // the names ("l:")
  bool lists_known{false};
  int open{-1}, off{0}, total{0};  // the list shown, from which channel, how many it has
  std::vector<std::string> page;   // its channels from off ("l:<open>.<off>"): name, with the number in front
  std::vector<int> sub;            // per row: a list it opens (a show: its seasons, a season: its episodes), 0 = plays
  struct Up { int open, off, sel; };
  std::vector<Up> up;              // the lists opened on the way down (Back goes up one)
  bool page_known{false};
  int lists_sel{0};                // the list the ring was on (Back from a list)
  lv_obj_t *box{nullptr};          // the body the rows are in
  lv_obj_t *home_btn{nullptr}, *lists_btn{nullptr};
  std::vector<lv_obj_t *> rows, art, bars, names;
  int top{0}, row_h{ROW}, cols{1}, logo_px{LOGO};   // your channels: a grid of logo tiles (cols), the lists: rows
};
inline Data &d() { static Data x; return x; }
inline bool shows(const std::string &source) { return !d().ch.empty() && source == d().src; }
inline bool more() { return d().view == LIST && d().off + (int) d().page.size() < d().total; }   // a row "Meer…"
inline int count() {
  const Data &x = d();
  return x.view == LISTS ? (int) x.lists.size() : x.view == LIST ? (int) x.page.size() + (more() ? 1 : 0) : (int) x.ch.size();
}
inline int index_of(int sid) {   // in your channels
  const auto &c = d().ch;
  for (size_t i = 0; i < c.size(); i++) if (c[i].sid == sid) return (int) i;
  return -1;
}
inline bool here() { return d().box != nullptr && alive(d().box) && st().cur_screen == S_TVNOW; }   // the list is on screen
inline void dim_() {   // the D-pad drives the TV: the list dimmed, so you see who you are driving
  for (lv_obj_t *r : d().rows) if (r != nullptr && alive(r)) lv_obj_set_style_opa(r, d().tv ? 110 : 255, 0);
}
inline void drive_tv(bool on) {   // switch who the D-pad drives (key 45 held); a toast says which
  d().tv = on;
  dim_();
  toast(on ? tr("Bedient tv") : tr("Bedient remote"), 1500);
}
inline void style_(int i) {   // the last channel: accent bar + name in the accent colour; the D-pad's row: a ring
  Data &x = d();
  if (i < 0 || i >= (int) x.rows.size() || x.rows[i] == nullptr || !alive(x.rows[i])) return;
  lv_obj_t *r = x.rows[i];
  const bool last = x.view == MINE && x.ch[i].sid == x.last, sel = i == x.sel;
  const lv_color_t acc = pics::accent() != 0 ? lv_color_hex(pics::accent() & 0xFFFFFF) : k(0xBFC2C9);
  lv_obj_set_style_border_color(r, sel ? acc : k(BORDER), 0);
  lv_obj_set_style_border_width(r, sel ? sc(2) : 1, 0);
  lv_obj_set_style_border_opa(r, sel ? 255 : 115, 0);
  if (x.bars[i] != nullptr) {
    lv_obj_set_style_bg_color(x.bars[i], acc, 0);
    if (last) lv_obj_remove_flag(x.bars[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(x.bars[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (x.names[i] != nullptr) lv_obj_set_style_text_color(x.names[i], last ? acc : k(TEXT2), 0);
}
inline void logos() {   // the logos of the rows in view (and a screen above and below): ask, or draw what came
  Data &x = d();
  if (x.box == nullptr || !alive(x.box) || x.view != MINE) return;
  const int sy = lv_obj_get_scroll_y(x.box), h = lv_obj_get_height(x.box);
  for (size_t i = 0; i < x.rows.size() && i < x.art.size() && i < x.ch.size(); i++) {
    lv_obj_t *im = x.art[i];
    if (im == nullptr || !alive(im)) continue;
    const int y = sc(x.top + (int) i / x.cols * x.row_h);
    if (y + sc(x.row_h) < sy - h || y > sy + 2 * h) {   // far out of view: let go of it (the LRU may free it)
      if (lv_image_get_src(im) != nullptr) { lv_image_set_src(im, (const void *) nullptr); lv_obj_add_flag(im, LV_OBJ_FLAG_HIDDEN); }
      continue;
    }
    const void *img = pics::get(x.ch[i].logo, sc(x.logo_px), sc(x.logo_px), true);   // also keeps a drawn one the newest
    if (img != nullptr && lv_image_get_src(im) != img) { lv_image_set_src(im, img); lv_obj_remove_flag(im, LV_OBJ_FLAG_HIDDEN); }
  }
}
inline void scrolled_(lv_event_t *) { logos(); }
inline void show_sel() {
  Data &x = d();
  if (x.sel >= 0 && x.sel < (int) x.rows.size() && x.rows[x.sel] != nullptr && alive(x.rows[x.sel])) lv_obj_scroll_to_view(x.rows[x.sel], LV_ANIM_ON);
  logos();
}
inline void select(int i) {   // the D-pad: move the ring
  Data &x = d();
  if (count() == 0) return;
  const int old = x.sel;
  x.sel = std::max(0, std::min(count() - 1, i));
  style_(old);
  style_(x.sel);
  show_sel();
}
inline void set_last(int sid) {   // Home Assistant or a tap: this channel is on now
  Data &x = d();
  if (sid == x.last) return;
  const int old = index_of(x.last);
  x.last = sid;
  if (x.view != MINE) return;
  style_(old);
  style_(index_of(sid));
}
// Show another view (the caller fills the screen again). Your channels: the ring on the one on now.
inline void view(int v) {
  Data &x = d();
  if (x.view == LISTS) x.lists_sel = std::max(0, x.sel);
  x.view = v;
  if (v == MINE) x.sel = std::max(0, index_of(x.last));
  else if (v == LISTS) { x.sel = x.lists_sel; x.lists_known = false; x.up.clear(); }   // asked again each time: TiviBro may have changed
  else x.sel = 0;
}
inline void open_list(int i, int from) {   // a list of TiviBro, from that channel (pages of PAGE)
  Data &x = d();
  if (x.view == LISTS) x.lists_sel = std::max(0, x.sel);
  if (x.view == LISTS) x.up.clear();   // a list of the lists: from the top
  x.view = LIST; x.open = i; x.off = std::max(0, from); x.page.clear(); x.sub.clear(); x.page_known = false; x.total = 0; x.sel = 0;
}
// the rows from y (dp) in body; W = the body's width. Your channels with logos, the lists and their channels text only.
inline int fill(lv_obj_t *body, int y, int W, const Fonts &f) {
  Data &x = d();
  x.box = body;
  x.top = y;
  const bool mine = x.view == MINE;
  x.row_h = mine ? ROW : TROW;
  const int n = count();
  x.rows.assign(n, nullptr); x.art.assign(n, nullptr); x.bars.assign(n, nullptr); x.names.assign(n, nullptr);
  if (x.sel < 0 || x.sel >= n) x.sel = mine ? std::max(0, index_of(x.last)) : 0;
  if (n == 0) {
    const bool waiting = (x.view == LISTS && !x.lists_known) || (x.view == LIST && !x.page_known);
    lv_obj_t *l = label(body, waiting ? "Laden\xE2\x80\xA6" : (x.view == LISTS ? "Geen lijsten - koppel TiviBro in NOIR Builder" : "Leeg"),
                        0, y + 10, W, f.f14 != nullptr ? f.f14 : f.f12, MUTED);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return y + 60;
  }
  const lv_font_t *fn = f.f16 != nullptr ? f.f16 : f.f14;
  // your channels: tiles with only the logo, COLS in a row (a channel without a logo: its name in the tile)
  constexpr int COLS = 3, GAP = 6;
  const int tw = (W - GAP * (COLS - 1)) / COLS;
  x.cols = mine ? COLS : 1;
  if (mine) { x.row_h = tw + GAP; x.logo_px = tw - 12; }
  for (int i = 0; i < n; i++) {
    if (mine) {
      lv_obj_t *r = btn(body, (i % COLS) * (tw + GAP), y + i / COLS * x.row_h, tw, tw, IPTV_CH + i);
      x.bars[i] = detail(r, (tw - 22) / 2, tw - 7, 22, 3, 0xBFC2C9, 255, 2);           // "on now" bar under the logo
      lv_obj_t *frame = detail(r, 6, 6, x.logo_px, x.logo_px, 0x000000, 255, 8);      // the logo's black frame
      lv_obj_set_style_clip_corner(frame, true, 0);
      if (!x.ch[i].logo.empty()) {
        lv_obj_t *im = lv_image_create(frame);
        lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(im, LV_OBJ_FLAG_HIDDEN);   // shown once the picture is there
        x.art[i] = im;
      } else {   // no logo: its name in the tile
        lv_obj_t *nm = lv_label_create(frame);
        lv_label_set_text(nm, x.ch[i].name.c_str());
        lv_obj_set_width(nm, sc(x.logo_px - 6));
        lv_obj_set_style_text_font(nm, f.f12 != nullptr ? f.f12 : fn, 0);
        lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_center(nm);
        x.names[i] = nm;
      }
      x.rows[i] = r;
      style_(i);
      continue;
    }
    lv_obj_t *r = btn(body, 0, y + i * x.row_h, W, x.row_h - 6, IPTV_CH + i);
    const bool meer = x.view == LIST && i == (int) x.page.size();
    const int tx = 16;
    lv_obj_t *nm = lv_label_create(r);   // names as they are: no translation (but "Meer…")
    lv_label_set_text(nm, meer ? tr("Meer\xE2\x80\xA6") : x.view == LISTS ? x.lists[i].c_str() : x.page[i].c_str());
    lv_obj_set_width(nm, sc(W - tx - (x.view == LISTS ? 30 : 8)));
    {   // TiviBro's names can be long ("NETHERLANDS | General"): two lines, a size smaller, vertically centred
      const lv_font_t *f14 = f.f14 != nullptr ? f.f14 : fn;
      lv_obj_set_style_text_font(nm, f14, 0);
      lv_obj_set_style_text_line_space(nm, 0, 0);
      lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_WRAP);
      lv_label_set_text(nm, lv_label_get_text(nm));
      lv_obj_update_layout(nm);
      const int lh = lv_font_get_line_height(f14), h = std::min<int>(lv_obj_get_height(nm), 2 * lh);
      lv_obj_set_height(nm, h);   // at most two lines; more is cut (dots on the second)
      if (lv_obj_get_height(nm) >= 2 * lh) lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_pos(nm, sc(tx), (sc(x.row_h - 6) - h) / 2);
    }
    lv_obj_remove_flag(nm, LV_OBJ_FLAG_CLICKABLE);
    if (x.view == LISTS) { lv_obj_t *ar = label(r, ">", W - 22, (x.row_h - 6) / 2 - 9, 14, fn, MUTED); (void) ar; }
    x.names[i] = nm;
    x.rows[i] = r;
    style_(i);
  }
  if (mine) {
    lv_obj_add_event_cb(body, scrolled_, LV_EVENT_SCROLL_END, nullptr);
    lv_obj_add_event_cb(body, scrolled_, LV_EVENT_SCROLL, nullptr);
  }
  dim_();
  return y + (n + x.cols - 1) / x.cols * x.row_h;
}
// the TV screen's bottom buttons: "Lijsten" instead of "Thuis" on the source with the list
inline void buttons(bool on) {
  Data &x = d();
  if (x.home_btn == nullptr || x.lists_btn == nullptr || !alive(x.home_btn) || !alive(x.lists_btn)) return;
  if (on) { lv_obj_add_flag(x.home_btn, LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(x.lists_btn, LV_OBJ_FLAG_HIDDEN); }
  else { lv_obj_remove_flag(x.home_btn, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(x.lists_btn, LV_OBJ_FLAG_HIDDEN); }
}
}  // namespace iptv

// ---- The TV, driving one source: after you pick a source (PS5, Netflix) the TV screen goes one level deeper - big
// logo (or your own picture), the TV's status, on/off, mouse and the source's own buttons. Arrows, OK, Back and Home now
// go to the TV (module Tv); hold Back = back to the sources ("Terug" goes one step back).
inline void tv_status(const std::string &state, const std::string &src);
inline void tvnow_fill() {
  UiState &s = st();
  if (s.tvnow_body == nullptr) return;
  lv_obj_clean(s.tvnow_body);
  const Fonts &f = s.fonts;
  lv_obj_t *body = s.tvnow_body;
  const int W = lay().full;
  const auto &apps = tv_apps();
  const int i = tv_now();
  const TvApp *a = i >= 0 && i < (int) apps.size() ? &apps[i] : nullptr;
  s.tvnow_status = label(body, "", 0, 0, W, f.f12, MUTED);
  if (a != nullptr && iptv::shows(a->source)) {   // an IPTV source: your channels (or TiviBro's lists) instead of the big logo
    iptv::buttons(true);
    const iptv::Data &x = iptv::d();
    const bool mine = x.view == iptv::MINE;
    const lv_font_t *tf = x.view == iptv::LIST && f.f16 != nullptr ? f.f16 : f.f20 != nullptr ? f.f20 : f.f16;   // a list's name: smaller
    lv_obj_t *nm = label(body, "", 0, 26, mine ? W - 96 : W, tf, TEXT);
    lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(nm, lv_font_get_line_height(tf));   // one line: a long name ends in dots instead of running over the rows
    if (x.view == iptv::LISTS) lv_label_set_text(nm, tr("Lijsten"));
    else if (x.view == iptv::LIST && x.open >= 0 && x.open < (int) x.lists.size()) {
      std::string t = x.lists[x.open];   // a list's name as it is: no translation
      if (x.total > iptv::PAGE) t += "  " + std::to_string(x.off + 1) + "-" + std::to_string(x.off + (int) x.page.size()) + "/" + std::to_string(x.total);
      lv_label_set_text(nm, t.c_str());
    } else lv_label_set_text(nm, a->name.c_str());
    if (mine) {
      lv_obj_t *pw = btn(body, W - 88, 20, 88, 32, TV_POWER);
      lv_obj_t *pl = label(pw, "Aan/uit", 0, 8, 88, f.f14 != nullptr ? f.f14 : f.f12, TEXT2);
      lv_obj_set_style_text_align(pl, LV_TEXT_ALIGN_CENTER, 0);
    }
    const int end = iptv::fill(body, 62, W, f);
    detail(body, 0, end, 1, 50, BG, 0, 0);   // room to scroll past the bottom buttons
    tv_status(s.tv_state, s.tv_src);
    lv_obj_update_layout(body);
    iptv::show_sel();
    return;
  }
  iptv::buttons(false);
  iptv::d().box = nullptr;
  const int vh = lay().hd >= 400 ? 140 : 92;   // the picture: big, but leave room for the buttons
  const void *art = a != nullptr && pics::on() ? pics::get(a->img, sc(W), sc(vh)) : nullptr;
  if (art != nullptr) {
    lv_obj_t *box = detail(body, 0, 22, W, vh, 0x000000, 255, 16);   // the picture comes whole on black
    lv_obj_set_style_clip_corner(box, true, 0);
    lv_obj_t *im = lv_image_create(box);
    lv_image_set_src(im, art);
  } else if (a != nullptr && logo_src(a->logo) != nullptr) {
    lv_obj_t *im = lv_image_create(body);
    lv_image_set_src(im, img_transform_ok() ? logo_scalable(a->logo) : logo_src(a->logo));
    if (img_transform_ok()) lv_image_set_scale(im, (uint32_t) lroundf(256 * 2.0f * lay().u));   // the logo twice as big
    lv_obj_set_pos(im, sc(W / 2) - sc(24), sc(22 + vh / 2) - sc(24));
    lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_obj_t *nm = label(body, a != nullptr ? a->name.c_str() : "TV", 0, 28 + vh, W, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  lv_obj_set_style_text_align(nm, LV_TEXT_ALIGN_CENTER, 0);
  // on/off | mouse
  int y = 60 + vh;
  const int bw = tv_mouse() ? (W - COL_GAP) / 2 : W;
  lv_obj_t *pw = btn(body, 0, y, bw, 38, TV_POWER);
  lv_obj_t *pl = label(pw, "Aan/uit", 0, 10, bw, f.f14 != nullptr ? f.f14 : f.f12, TEXT2);
  lv_obj_set_style_text_align(pl, LV_TEXT_ALIGN_CENTER, 0);
  if (tv_mouse()) {
    lv_obj_t *m = btn(body, bw + COL_GAP, y, bw, 38, MOUSE);
    lv_obj_t *ml = label(m, "Muis", 0, 10, bw, f.f14 != nullptr ? f.f14 : f.f12, TEXT2);
    lv_obj_set_style_text_align(ml, LV_TEXT_ALIGN_CENTER, 0);
  }
  y += 46;
  // the source's own buttons (NOIR Builder > TV), two per row
  if (a != nullptr) {
    const int ew = (W - COL_GAP) / 2;
    for (size_t j = 0; j < a->extra.size() && j < 4; j++) {
      lv_obj_t *e = btn(body, (j % 2) * (ew + COL_GAP), y + (int) (j / 2) * 46, ew, 38, TV_EXTRA + (int) j);
      lv_obj_t *el = label(e, a->extra[j].label.c_str(), 4, 10, ew - 8, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
      lv_obj_set_style_text_align(el, LV_TEXT_ALIGN_CENTER, 0);
    }
    y += (int) ((std::min<size_t>(a->extra.size(), 4) + 1) / 2) * 46;
  }
  lv_obj_t *hint = label(body, "Pijltjes en OK gaan naar de TV \xC2\xB7 lang Terug = bronnen", 0, y + 2, W, f.f12, MUTED);
  lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_WRAP);
  detail(body, 0, y + 40, 1, 50, BG, 0, 0);   // room to scroll past the bottom buttons
  tv_status(s.tv_state, s.tv_src);
}
inline void tvnow_build(lv_obj_t *layer_obj, const Fonts &f) {
  (void) f;
  st().tvnow_body = body_make(layer_obj, true, true);
  tvnow_fill();
}

// NOIR TV (simulator build(1)): title, status from HA, on/off, the source tiles (scrolls), Back / Home
inline void tv_build(lv_obj_t *layer_obj, const Fonts &f, const ImageSet &bl) {
  UiState &s = st();
  const int W = lay().full, n = lay().cols, cw = cell_w(W, n);
  lv_obj_t *body = body_make(layer_obj, true, true);
  label(body, "TV", 0, 0, 150, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  s.tv_status = label(body, "Apparaten en apps", 0, 31, W - (tv_mouse() ? 108 : 56), f.f12, MUTED);
  if (f.f12 != nullptr) lv_obj_set_height(s.tv_status, lv_font_get_line_height(f.f12));   // one line, "..." when long
  if (tv_mouse()) {   // the TV shows a cursor from NOIR (LG webOS): the touchpad screen
    lv_obj_t *m = btn(body, W - 52 - 8 - 44, 20, 44, 34, MOUSE);
    if (f.ico != nullptr) glyph_label(m, "\U000F037D", 12, 7, f, TEXT2);   // mdi:mouse
  }
  lv_obj_t *pw = btn(body, W - 52, 20, 52, 34, TV_POWER);
  if (f.ico != nullptr) {
    lv_obj_t *i = lv_label_create(pw);
    lv_label_set_text(i, ICO_POWER);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
    lv_obj_center(i);
  }
  const auto &apps = tv_apps();
  if (apps.empty()) {
    label(body, "Kies je bronnen in de NOIR Builder", 0, 76, W, f.f12, MUTED);
  }
  for (size_t i = 0; i < apps.size() && i < 8; i++) {
    const int x = (i % n) * (cw + COL_GAP), y = 60 + (i / n) * 80;
    lv_obj_t *b = btn(body, x, y, cw, 76, TV_APP + (int) i);
    if (const void *art = pics::on() ? pics::get(apps[i].img, sc(cw), sc(52)) : nullptr) {   // skin Custom: your picture, whole above the name
      lv_obj_set_style_clip_corner(b, true, 0);
      lv_obj_set_style_bg_color(b, lv_color_hex(0x000000), 0);
      lv_obj_t *im = lv_image_create(b);
      lv_image_set_src(im, art);
      lv_obj_set_pos(im, 0, 0);
      lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_t *strip = detail(b, 0, 52, cw, 24, 0x000000, 150, 0);
      label(strip, apps[i].name.c_str(), 8, 4, cw - 16, f.f12, 0xF2F3F5);
      continue;
    }
    const void *lg = logo_src(apps[i].logo);
    if (lg != nullptr) {
      lv_obj_t *im = lv_image_create(b);
      lv_image_set_src(im, lay().u != 1.0f && img_transform_ok() ? logo_scalable(apps[i].logo) : lg);
      img_scale(im);
      lv_obj_align(im, LV_ALIGN_TOP_MID, 0, sc(12));
      lv_obj_remove_flag(im, LV_OBJ_FLAG_CLICKABLE);
    }
    // with a logo: small name underneath; without: the name is the tile
    lv_obj_t *l = lg != nullptr ? label(b, apps[i].name.c_str(), 3, 55, cw - 6, f.f12, 0xBFC2C9)
                                : label(b, apps[i].name.c_str(), 3, 28, cw - 6, f.f16, TEXT);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  bottom_button(layer_obj, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(layer_obj, ICO_HOME, "Thuis", 124, HOME, f);
}

// ---- NOIR Verlichting (2026-11-22, simulator build(3)) ---------------------------------------------------------
// Per lamp een brede knop "Naam  ·  Aan/Uit" of (dimbaar) "Naam  ·  65%". Tikken = aan/uit, lang drukken (dimbaar)
// = dim window with a slider (light.turn_on brightness_pct on release). The real state comes from HA every 3 s
// (/api/noir_remote/states), only while the screen is open.
using Data = std::map<std::string, std::string>;
inline std::function<void(const std::string &, Data)> &ha();
inline void tv_status(const std::string &state, const std::string &src);
struct Lamp {
  std::string name_s, entity_ref;
  bool dim{false};
  std::string state;   // "" = not known yet
  int bri{-1};         // 0-255, -1 = unknown / off
  lv_obj_t *lbl{nullptr};
  lv_obj_t *home_state{nullptr}, *home_dot{nullptr};   // its row in a lamps tile on Home
};
inline std::vector<Lamp> &lamps() { static std::vector<Lamp> l; return l; }
inline bool lamp_aan(const Lamp &l) { return l.state == "on"; }
inline int lamp_pct(const Lamp &l) { return l.bri < 0 ? -1 : (l.bri * 100 + 127) / 255; }

inline void lamp_text(int i) {
  if (i < 0 || i >= (int) lamps().size()) return;
  Lamp &l = lamps()[i];
  if (l.home_state != nullptr) {   // the row in a lamps tile on Home: "70%" / "uit" and a dot
    const std::string w = l.state.empty() ? "\xE2\x80\x94" : !lamp_aan(l) ? tr("uit") : l.dim && lamp_pct(l) >= 0 ? std::to_string(std::max(1, lamp_pct(l))) + "%" : tr("aan");
    if (w != lv_label_get_text(l.home_state)) lv_label_set_text(l.home_state, w.c_str());
    if (l.home_dot != nullptr) lv_obj_set_style_bg_color(l.home_dot, k(lamp_aan(l) ? 0xBFC2C9 : 0x383C43), 0);
  }
  if (l.lbl == nullptr) return;
  std::string w;
  if (l.state.empty()) w = "\xE2\x80\x94";                                   // —
  else if (l.state == "unavailable" || l.state == "unknown") w = tr("Niet bereikbaar");
  else if (!lamp_aan(l)) w = tr("Uit");
  else if (l.dim && lamp_pct(l) >= 0) w = std::to_string(std::max(1, lamp_pct(l))) + "%";
  else w = tr("Aan");
  const std::string t = l.name_s + "  \xC2\xB7  " + w;
  if (t != lv_label_get_text(l.lbl)) lv_label_set_text(l.lbl, t.c_str());
  lv_obj_set_style_text_color(l.lbl, k(lamp_aan(l) ? 0xF2F3F5 : 0xE4E7EC), 0);
  lv_obj_set_style_text_opa(l.lbl, lamp_aan(l) || l.state.empty() ? 255 : 170, 0);
}
inline void lamps_text() { for (int i = 0; i < (int) lamps().size(); i++) lamp_text(i); }
inline void lamps_home_forget() { for (Lamp &l : lamps()) l.home_state = l.home_dot = nullptr; }
inline void lang_(lv_event_t *e);   // below: hold a lamp = the dimmer
// Lamps on Home: tap = on / off, hold a dimmable lamp = the dimmer (slider), like the Lights screen
inline void lamps_tile(lv_obj_t *body, const char *title, int px, int py, int pw, int ph, const Fonts &f) {
  lv_obj_t *b = detail(body, px, py, pw, ph, SURF, 232, theme().radius);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_border_color(b, k(BORDER), 0);
  lv_obj_set_style_border_opa(b, 115, 0);
  caption(b, *title ? title : "Verlichting", 16, 12, pw - 32, f);
  // all lamps in view: one column, or two when the tile is wide but low (e.g. a "full" tile on the wall panel)
  const int n = std::max<int>(1, (int) lamps().size());
  const int top = ph < 100 ? 30 : 34;
  const int cols = n > std::max(1, (ph - top - 4) / 22) && pw >= 180 ? 2 : 1, per = (n + cols - 1) / cols;
  const int rh = std::max(22, std::min(40, (ph - top - 4) / per)), cw = (pw - 16) / cols, sw = cols > 1 ? 0 : 64;   // two columns: the dot shows on / off
  for (size_t i = 0; i < lamps().size(); i++) {
    const int col = (int) i / per, y = top + ((int) i % per) * rh, x = 8 + col * cw;
    if (y + rh > ph - 4) continue;
    Lamp &l = lamps()[i];
    lv_obj_t *r = btn(b, x, y, cw, rh - 4, LAMP + (int) i, LV_EVENT_SHORT_CLICKED);
    if (l.dim) lv_obj_add_event_cb(r, lang_, LV_EVENT_LONG_PRESSED, (void *) (intptr_t) (LAMP + (int) i));
    lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r, 0, 0);
    if (i % per > 0) detail(b, x + 8, y - 2, cw - 16, 1, 0xFFFFFF, 18, 0);
    l.home_dot = detail(r, 8, (rh - 4) / 2 - 5, 10, 10, 0x383C43, 255, 5);
    const lv_font_t *nf = f.f14 != nullptr ? f.f14 : f.f12;
    lv_obj_t *nm = label(r, l.name_s.c_str(), 26, (rh - 4) / 2 - 9, cw - 34 - sw - 4, nf, TEXT);
    if (nf != nullptr) lv_obj_set_height(nm, lv_font_get_line_height(nf));
    lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
    l.home_state = label(r, "", cw - sw - 8, (rh - 4) / 2 - 8, std::max(1, sw), f.f12, MUTED);
    if (sw == 0) lv_obj_add_flag(l.home_state, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_align(l.home_state, LV_TEXT_ALIGN_RIGHT, 0);
    lamp_text((int) i);
  }
  if (lamps().empty()) label(b, "Nog geen lampen. Configurator \xE2\x86\x92 NOIR \xE2\x86\x92 Verlichting.", 16, 36, pw - 32, f.f12, MUTED);
}


// "Naam=entity|Naam=entity" (substitution noir_lampen) -> lampen()
inline void lamps_from_text(const char *list_obj) {
  lamps().clear();
  std::string l = list_obj != nullptr ? list_obj : "";
  while (!l.empty()) {
    const size_t p = l.find('|');
    const std::string d = l.substr(0, p);
    const size_t is = d.find('=');
    if (is != std::string::npos && is + 1 < d.size()) {
      Lamp a;
      a.name_s = d.substr(0, is);
      a.entity_ref = d.substr(is + 1);
      a.dim = a.entity_ref.rfind("light.", 0) == 0;
      lamps().push_back(a);
    }
    if (p == std::string::npos) break;
    l = l.substr(p + 1);
  }
}
// Lamps from NOIR Builder (label + entity; dim: false = not dimmable) -> lamps()
inline bool lamps_from_items(JsonArrayConst items) {
  if (items.isNull() || items.size() == 0) return false;
  std::vector<Lamp> is_new;
  for (JsonObjectConst it : items) {
    const char *e = it["entity"] | "";
    if (!*e) continue;
    Lamp a;
    a.entity_ref = e;
    a.name_s = it["label"] | e;
    a.dim = a.entity_ref.rfind("light.", 0) == 0 && (it["dim"] | true);
    for (const Lamp &o : lamps()) if (o.entity_ref == a.entity_ref) { a.state = o.state; a.bri = o.bri; }
    if (is_new.size() < lamps().size() && lamps()[is_new.size()].entity_ref == a.entity_ref) {   // same place: keep its
      a.home_state = lamps()[is_new.size()].home_state;                                         // row in a lamps tile on
      a.home_dot = lamps()[is_new.size()].home_dot;                                             // Home (no rebuild of Home)
    }
    is_new.push_back(a);
    if (is_new.size() >= 12) break;
  }
  if (is_new.empty()) return false;
  lamps() = is_new;
  return true;
}

// HTTP request in its own task: url_basis() = "http://host/api/noir_remote/states?k=..."
// A download through something else than Wi-Fi (the remote's ESP-NOW link to the NOIR Dock, modules/link.h).
// true = it handled it: status, buf (PSRAM, nullptr when not 200) and len are set.
inline std::function<bool(const std::string &, size_t, char *&, size_t &, int &)> &net_get() {
  static std::function<bool(const std::string &, size_t, char *&, size_t &, int &)> f;
  return f;
}
namespace lights_http {
inline std::function<std::string()> &url_basis() { static std::function<std::string()> f; return f; }
struct Request { volatile bool running{false}, finished{false}; std::string url; char *buf{nullptr}; size_t len{0}; int status{0};
                 void *worker{nullptr}; uint32_t next_at{0}; };
inline Request &a() { static Request x; return x; }
// Other modules hook in here: extra entities in the same request, their own reading, their own "open"
inline std::function<bool()> &extra_open() { static std::function<bool()> f; return f; }
inline std::function<std::string()> &extra_e() { static std::function<std::string()> f; return f; }
inline std::function<void(JsonDocument &)> &extra_read() { static std::function<void(JsonDocument &)> f; return f; }
#ifdef ESP_PLATFORM
inline void run_once_() {
  Request &q = a();
  {
    char *b = nullptr;
    size_t n = 0;
    int s = -1;
    if (net_get() && net_get()(q.url, 24576, b, n, s)) { q.buf = b; q.len = n; q.status = s; q.finished = true; return; }
  }
  esp_http_client_config_t cfg = {};
  cfg.url = q.url.c_str();
  cfg.timeout_ms = 3000;
  cfg.buffer_size = 512;
  cfg.buffer_size_tx = std::max<int>(512, (int) q.url.size() + 256);
  cfg.keep_alive_enable = false;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  int status = -1;
  size_t len = 0;
  char *buf = nullptr;
  if (c != nullptr && esp_http_client_open(c, 0) == ESP_OK) {
    esp_http_client_fetch_headers(c);
    status = esp_http_client_get_status_code(c);
    if (status == 200) {
      const size_t MAX = 24576;   // the calendar screen's month is the largest answer (~10 kB)
      buf = (char *) heap_caps_malloc(MAX, MALLOC_CAP_SPIRAM);
      while (buf != nullptr && len < MAX) {
        int r = esp_http_client_read(c, buf + len, MAX - len);
        if (r <= 0) break;
        len += r;
      }
    }
  }
  if (c != nullptr) { esp_http_client_close(c); esp_http_client_cleanup(c); }
  q.buf = buf; q.len = len; q.status = status; q.finished = true;
}
inline void worker_(void *) {
  UBaseType_t lowest = ~0u;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    run_once_();
    const UBaseType_t free_ = uxTaskGetStackHighWaterMark(nullptr);   // minst vrije stapel tot nu toe (bytes)
    if (free_ < lowest) { lowest = free_; ESP_LOGD("noir", "%s: stapel minimaal %u bytes vrij", pcTaskGetName(nullptr), (unsigned) free_); }
  }
}
inline void start_() {
  Request &q = a();
  if (q.worker == nullptr) {
    static StaticTask_t tcb;
    const size_t size_px = 8192;   // 4096 was too small for esp_http_client (DNS / lwIP) - the overflow caused panics
    auto *pile = (StackType_t *) heap_caps_malloc(size_px, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (pile != nullptr) q.worker = xTaskCreateStaticPinnedToCore(worker_, "noir_licht", size_px, nullptr, 1, pile, &tcb, tskNO_AFFINITY);
  }
  if (q.worker == nullptr) return;
  q.running = true;
  q.finished = false;
  xTaskNotifyGive((TaskHandle_t) q.worker);
}
#else
inline void start_() {}
#endif
// Antwort {"light.x": ["on", 128, -1, ""], ...} -> lampen()
inline void evaluate_() {
  Request &q = a();
  if (q.status == 200 && q.buf != nullptr && q.len > 0) {
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, q.buf, q.len);
#ifdef ESP_PLATFORM
    if (err) ESP_LOGW("noir", "States: answer not readable (%s, %u bytes)", err.c_str(), (unsigned) q.len);
#endif
    if (!err) {
      for (Lamp &l : lamps()) {
        JsonArrayConst v = doc[l.entity_ref];
#ifdef ESP_PLATFORM
        if (v.isNull() && q.url.find(l.entity_ref) != std::string::npos) ESP_LOGW("noir", "States: no state for %s", l.entity_ref.c_str());
#endif
        if (v.isNull()) continue;
        l.state = v[0] | "";
        l.bri = v[1] | -1;
      }
      lamps_text();
      if (extra_read()) extra_read()(doc);
    }
  }
#ifdef ESP_PLATFORM
  if (q.buf != nullptr) heap_caps_free(q.buf);
#endif
#ifdef ESP_PLATFORM
  if (q.status != 200) ESP_LOGW("noir", "States: HTTP %d", q.status);
#endif
  q.buf = nullptr;
  q.len = 0;
}
// Elke 100 ms vanuit de firmware; open = NOIR Verlichting is te zien (scherm aan, startpagina)
inline void poll_tick(uint32_t now_ms, bool open) {
  Request &q = a();
  if (q.finished) { q.finished = false; q.running = false; evaluate_(); }
  const bool extra = extra_open() && extra_open()();
  if ((!open && !extra) || q.running || (lamps().empty() && !extra) || !url_basis() || (int32_t) (now_ms - q.next_at) < 0) return;
  q.next_at = now_ms + (extra ? 2000 : 3000);
  const std::string base = url_basis()();
  if (base.empty()) return;
  std::string list_obj;
  if (open) for (const Lamp &l : lamps()) { list_obj += l.entity_ref; list_obj += ","; }
  if (extra && extra_e()) list_obj += extra_e()();
  q.url = base + "&e=" + list_obj;
  start_();
}
inline void soon(uint32_t now_ms, uint32_t ms) { a().next_at = now_ms + ms; }   // after a tap: fetch the state again soon
}  // namespace licht_http

inline void lamp_toggle(int i, uint32_t now_ms) {
  if (i < 0 || i >= (int) lamps().size() || !ha()) return;
  Lamp &l = lamps()[i];
  const std::string &e = l.entity_ref;
  const char *svc = e.rfind("light.", 0) == 0 ? "light.toggle" : e.rfind("switch.", 0) == 0 ? "switch.toggle" : "homeassistant.toggle";
  ha()(svc, {{"entity_id", e}});
  if (!l.state.empty()) { l.state = lamp_aan(l) ? "off" : "on"; lamp_text(i); }   // show at once, HA confirms
  lights_http::soon(now_ms, 900);
}

// Dimvenster (simulator open_dimmer): over alles op lv_layer_top
struct Dimmer { lv_obj_t *over{nullptr}, *value_lbl{nullptr}; int lamp{-1}; };
inline Dimmer &dimmer() { static Dimmer d; return d; }
inline void dimmer_close() {
  Dimmer &d = dimmer();
  if (d.over != nullptr) { lv_obj_delete_async(d.over); d.over = nullptr; d.value_lbl = nullptr; }
  d.lamp = -1;
}
inline void dimmer_value_(lv_event_t *e) {
  lv_obj_t *sl = (lv_obj_t *) lv_event_get_target(e);
  const int v = lv_slider_get_value(sl);
  Dimmer &d = dimmer();
  if (d.value_lbl != nullptr) lv_label_set_text_fmt(d.value_lbl, "%d%%", v);
  if (lv_event_get_code(e) != LV_EVENT_RELEASED || d.lamp < 0 || d.lamp >= (int) lamps().size() || !ha()) return;
  Lamp &l = lamps()[d.lamp];
  if (v <= 0) { ha()("light.turn_off", {{"entity_id", l.entity_ref}}); l.state = "off"; }
  else { ha()("light.turn_on", {{"entity_id", l.entity_ref}, {"brightness_pct", std::to_string(v)}}); l.state = "on"; l.bri = (v * 255 + 50) / 100; }
  lamp_text(d.lamp);
  lights_http::soon(lv_tick_get(), 1500);
}
inline void dimmer_open(int i) {
  UiState &s = st();
  if (i < 0 || i >= (int) lamps().size() || !lamps()[i].dim || dimmer().over != nullptr) return;
  if (lv_indev_active() != nullptr) lv_indev_wait_release(lv_indev_active());   // the release is no tap on the button
  Lamp &l = lamps()[i];
  Dimmer &d = dimmer();
  d.lamp = i;
  d.over = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(d.over);
  lv_obj_add_flag(d.over, LV_OBJ_FLAG_USER_4);
  lv_obj_set_size(d.over, lay().w, lay().h);
  lv_obj_set_style_bg_color(d.over, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(d.over, 175, 0);
  lv_obj_add_flag(d.over, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(d.over, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *m = lv_obj_create(d.over);
  lv_obj_set_pos(m, sc(panel_x() + 16), sc(80 + (lay().hd - 320) / 2));
  lv_obj_set_size(m, sc(208), sc(162));
  lv_obj_set_style_bg_color(m, k(SURF), 0);
  lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(m, rnd(16), 0);
  lv_obj_set_style_border_width(m, 1, 0);
  lv_obj_set_style_border_color(m, k(BORDER), 0);
  lv_obj_set_style_border_opa(m, LV_OPA_60, 0);
  lv_obj_set_style_pad_all(m, 0, 0);
  lv_obj_set_style_shadow_width(m, 0, 0);
  lv_obj_remove_flag(m, LV_OBJ_FLAG_SCROLLABLE);
  label(m, l.name_s.c_str(), 16, 15, 176, s.fonts.f16, TEXT);
  const int pct = lamp_aan(l) ? std::max(1, lamp_pct(l) < 0 ? 100 : lamp_pct(l)) : 0;
  d.value_lbl = label(m, "", 16, 45, 176, s.fonts.f20 != nullptr ? s.fonts.f20 : s.fonts.f16, TEXT);
  lv_label_set_text_fmt(d.value_lbl, "%d%%", pct);
  lv_obj_t *sl = lv_slider_create(m);
  lv_obj_set_pos(sl, sc(18), sc(88));
  lv_obj_set_size(sl, sc(172), sc(5));
  lv_slider_set_range(sl, 0, 100);
  lv_slider_set_value(sl, pct, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(sl, k(0x36393F), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(sl, k(0xBFC2C9), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(sl, k(0xF2F3F5), LV_PART_KNOB);
  lv_obj_set_style_pad_all(sl, sc(6), LV_PART_KNOB);
  lv_obj_set_style_outline_width(sl, 0, LV_STATE_FOCUSED);
  lv_obj_set_ext_click_area(sl, sc(14));
  lv_obj_add_event_cb(sl, dimmer_value_, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(sl, dimmer_value_, LV_EVENT_RELEASED, nullptr);
  lv_obj_t *g = btn(m, 12, 116, 184, 32, DIM_DONE);
  lv_obj_t *gl = label(g, "Gereed", 0, 0, 174, s.fonts.f12, 0xE4E7EC);
  lv_obj_set_style_text_align(gl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(gl);
}
inline void lang_(lv_event_t *e) { dimmer_open((int) (intptr_t) lv_event_get_user_data(e) - LAMP); }

inline void lights_build(lv_obj_t *layer_obj, const Fonts &f) {
  UiState &s = st();
  const int W = lay().full, n = std::max(1, lay().cols / 2), cw = cell_w(W, n);   // a lamp needs two tile columns
  lv_obj_t *body = s.lights_body = body_make(layer_obj, true, true);
  label(body, "Verlichting", 0, 0, W, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  if (lamps().empty()) {
    lv_obj_t *l = label(body, "Nog geen lampen. Configurator \xE2\x86\x92 NOIR \xE2\x86\x92 Verlichting.", 0, 42, W, f.f12, MUTED);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  }
  for (int i = 0; i < (int) lamps().size(); i++) {
    Lamp &l = lamps()[i];
    lv_obj_t *b = btn(body, (i % n) * (cw + COL_GAP), 42 + (i / n) * 55, cw, 47, LAMP + i, LV_EVENT_SHORT_CLICKED);
    l.lbl = label(b, "", 0, 0, cw - 16, f.f12, 0xE4E7EC);
    lv_obj_set_style_text_align(l.lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l.lbl);
    if (l.dim) {   // dimmable: a light border, hold = the dimmer
      lv_obj_add_event_cb(b, lang_, LV_EVENT_LONG_PRESSED, (void *) (intptr_t) (LAMP + i));
      lv_obj_set_style_border_color(b, k(0xBFC2C9), 0);
      lv_obj_set_style_border_opa(b, 85, 0);
    }
  }
  if (!lamps().empty()) {
    lv_obj_t *h = label(body, "Lang drukken = dimmen", 0, 42 + ((int) lamps().size() + n - 1) / n * 55, W, f.f12, MUTED);
    lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
  }
  lamps_text();
}

// ---- NOIR Airco (2026-11-22): Mitsubishi Heavy Industries via infrarood ----------------------------------------
// Remote control RLA502A704A (SRK..ZS). Every change sends the airco its WHOLE state in one frame (152 bits):
// header (5 bytes) | mode+on | temperature | fan | 3D auto | louvres | tail, each data byte as (inverted, real).
// The bits below are in sending order (as in the community's decoding of this remote control:
// github.com/peterhinch/micropython_ir issue 46). Timing: kop 3200/1600 us, bit = 400 us aan + 1200 (1) of 430 (0) uit.
// The remote cannot read the airco's state - it remembers what it sent last (global).
namespace airco {
// NOIR Airco - brand-free. Up to 4 units (rooms). Each unit is driven by its module (modules/airco.h):
//   a climate entity in Home Assistant (any brand: ESPHome module, Daikin, SmartIR, ...) - the screen shows the modes,
//   fan and swing settings that entity has; or the remote's own infrared with a brand profile (now: Mitsubishi Heavy).
// The screen only reads and changes st(); the module sends it (debounced) and fills in what the unit can do.
static const int MODES = 5;   // 0 auto, 1 cool, 2 dry, 3 fan, 4 heat
static const char *MODE_NAME[MODES] = {"Automatisch", "Koelen", "Ontvochtigen", "Ventileren", "Verwarmen"};
static const char *MODE_ICON[MODES] = {"\U000F0BED", "\U000F0717", "\U000F058C", "\U000F0210", "\U000F05A8"};   // alpha-a-circle-outline, snowflake, water, fan, white-balance-sunny
static const int MAX_UNITS = 4;
struct Unit {
  std::string name_s;                 // "Woonkamer"
  bool is_on{false};
  int mode{1}, temp{22};
  int fan{0}, swing{0};             // index in fans / swings
  int room{-1000};                 // room temperature (unknown = -1000)
  bool mode_list[MODES]{true, true, true, true, true};   // what the unit can do
  std::vector<std::string> fans{"Auto"}, swings{"Uit", "Aan"};
  int tmin{16}, tmax{30};
  bool known{true};                // state known (HA: after the first poll)
};
struct Data { std::vector<Unit> units{Unit{}}; int cur{0}; };
inline Data &d() { static Data x; return x; }
inline Unit &u() { Data &x = d(); if (x.units.empty()) x.units.push_back(Unit{}); x.cur = std::max(0, std::min(x.cur, (int) x.units.size() - 1)); return x.units[x.cur]; }
// The module sends unit i (after a change, debounced). Simulator: prints.
inline std::function<void(int)> &on_change() { static std::function<void(int)> f; return f; }
inline std::function<void(const std::string &)> &sender() { static std::function<void(const std::string &)> z; return z; }   // simulator

inline lv_timer_t *&timer_() { static lv_timer_t *t = nullptr; return t; }
inline void send_now() { if (on_change()) on_change()(d().cur); }
inline void schedule_send(uint32_t ms = 600) {   // wait a moment: holding + does not send every step
  if (timer_() != nullptr) { lv_timer_reset(timer_()); return; }
  timer_() = lv_timer_create([](lv_timer_t *) { timer_() = nullptr; send_now(); }, ms, nullptr);
  lv_timer_set_repeat_count(timer_(), 1);
}

struct Ui {
  lv_obj_t *title{nullptr}, *status{nullptr}, *is_on{nullptr}, *on_i{nullptr}, *swap{nullptr}, *arc_obj{nullptr}, *temp{nullptr}, *deg{nullptr};
  lv_obj_t *min{nullptr}, *plus{nullptr}, *fan{nullptr}, *swing{nullptr};
  lv_obj_t *mode[MODES]{};
};
inline Ui &ui() { static Ui x; return x; }
static const uint32_t ICE = 0x9FD8F0;   // icy blue: arc and the active mode

inline void tile_show() {   // the airco tile on Home
  AircoTile &t = airco_tile();
  if (t.arc_obj == nullptr) return;
  Unit &n = u();
  const int span = std::max(1, n.tmax - n.tmin);
  lv_arc_set_value(t.arc_obj, std::max(0, std::min(100, (n.temp - n.tmin) * 100 / span)));
  lv_obj_set_style_arc_opa(t.arc_obj, n.is_on ? 255 : 90, LV_PART_INDICATOR);
  lv_label_set_text(t.temp, std::to_string(n.temp).c_str());
  lv_obj_set_style_text_opa(t.temp, n.is_on ? 255 : 120, 0);
  lv_label_set_text(t.mode_lbl, !n.known ? tr("Niet bereikbaar") : n.is_on ? tr(MODE_NAME[n.mode]) : tr("Uit"));
}
inline void show() {
  tile_show();
  Ui &x = ui();
  if (x.temp == nullptr) return;
  Unit &n = u();
  const bool more = d().units.size() > 1;
  lv_label_set_text(x.title, more && !n.name_s.empty() ? n.name_s.c_str() : "Airco");
  if (x.swap != nullptr) { if (more) lv_obj_remove_flag(x.swap, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(x.swap, LV_OBJ_FLAG_HIDDEN); }
  char t[64];
  lv_label_set_text(x.temp, std::to_string(n.temp).c_str());
  lv_obj_set_style_text_opa(x.temp, n.is_on ? 255 : 110, 0);
  lv_obj_set_style_text_opa(x.deg, n.is_on ? 220 : 90, 0);
  std::string st = !n.known ? std::string(tr("Niet bereikbaar")) : n.is_on ? std::string(tr(MODE_NAME[n.mode])) : std::string(tr("Uit"));
  if (n.room > -1000) { snprintf(t, sizeof(t), " \xC2\xB7 %s %d\xC2\xB0", tr("kamer"), n.room); st += t; }
  lv_label_set_text(x.status, st.c_str());
  // power: light pill when on
  lv_obj_set_style_bg_color(x.is_on, k(n.is_on ? 0xE8EEF3 : SURF), 0);
  lv_obj_set_style_bg_grad_color(x.is_on, k(n.is_on ? 0xD9E2EA : SURF2), 0);
  lv_obj_set_style_text_color(x.on_i, k(n.is_on ? BG : TEXT2), 0);
  // arc: where the set temperature is between min and max
  const int span = std::max(1, n.tmax - n.tmin);
  lv_arc_set_value(x.arc_obj, std::max(0, std::min(100, (n.temp - n.tmin) * 100 / span)));
  lv_obj_set_style_arc_opa(x.arc_obj, n.is_on ? 255 : 90, LV_PART_INDICATOR);
  for (int i = 0; i < MODES; i++) {
    lv_obj_t *b = x.mode[i];
    if (b == nullptr) continue;
    const bool sel = n.is_on && i == n.mode;
    if (n.mode_list[i]) { lv_obj_remove_flag(b, LV_OBJ_FLAG_HIDDEN); } else { lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_set_style_bg_color(b, k(sel ? ICE : SURF), 0);
    lv_obj_set_style_bg_grad_color(b, k(sel ? 0x86C9E6 : SURF2), 0);
    lv_obj_set_style_border_opa(b, sel ? 0 : 115, 0);
    lv_obj_t *l = lv_obj_get_child(b, -1);
    if (l != nullptr) lv_obj_set_style_text_color(l, k(sel ? BG : TEXT2), 0);
  }
  if (!n.fans.empty()) lv_label_set_text(lv_obj_get_child(x.fan, -1), n.fans[std::min<int>(n.fan, n.fans.size() - 1)].c_str());
  if (n.fans.size() > 1) lv_obj_remove_flag(x.fan, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(x.fan, LV_OBJ_FLAG_HIDDEN);
  if (!n.swings.empty()) {
    snprintf(t, sizeof(t), "Swing %s", n.swings[std::min<int>(n.swing, n.swings.size() - 1)].c_str());
    lv_label_set_text(lv_obj_get_child(x.swing, -1), n.swing == 0 ? "Swing" : t);
    lv_obj_set_style_border_color(x.swing, k(n.swing ? 0xBFC2C9 : BORDER), 0);
  }
  if (n.swings.size() > 1) lv_obj_remove_flag(x.swing, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(x.swing, LV_OBJ_FLAG_HIDDEN);
}

// ---- actions (AIRCO_* in Actie) ----
inline void temp_stap(int dt) { Unit &n = u(); n.temp = std::max(n.tmin, std::min(n.tmax, n.temp + dt)); if (!n.is_on) n.is_on = true; show(); schedule_send(); }
inline void toggle_power() { u().is_on = !u().is_on; show(); schedule_send(150); }
inline void uit() { u().is_on = false; show(); schedule_send(150); }   // always send off (state may have changed elsewhere)
inline void mode(int m) { if (m < 0 || m >= MODES || !u().mode_list[m]) return; u().mode = m; u().is_on = true; show(); schedule_send(150); }
inline void fan_next() { Unit &n = u(); if (n.fans.size() < 2) return; n.fan = (n.fan + 1) % n.fans.size(); show(); schedule_send(); }
inline void swing_next() { Unit &n = u(); if (n.swings.size() < 2) return; n.swing = (n.swing + 1) % n.swings.size(); show(); schedule_send(); }
inline void unit_next() { Data &x = d(); if (x.units.size() < 2) return; x.cur = (x.cur + 1) % x.units.size(); show(); }

// ---- Mitsubishi Heavy (SRK..ZS, remote RLA502A704A) - infrared profile "mhi" -----------------------------------
// One frame carries the whole state. Fan list of this profile: Auto, 1, 2, 3, 4, HI, Eco.
namespace mhi {
struct Install {
  int hi{9}, eco{6};          // fan code of HI POWER and ECONO
  int hor{3}, ver{6};         // louvres without swing (horizontal 0-8, vertical 0-12)
  int hor_sw{0}, ver_sw{0};   // louvres with swing
  int start{3200};            // start pulse in us
};
inline Install &install() { static Install i; return i; }
inline const std::vector<std::string> &fans() { static std::vector<std::string> v{"Auto", "1", "2", "3", "4", "HI", "Eco"}; return v; }
inline const std::vector<std::string> &swings() { static std::vector<std::string> v{"Uit", "Op/neer", "Links/rechts", "Alles"}; return v; }
inline std::string lsb_(int v, int n) { std::string o; for (int i = 0; i < n; i++) o += (v >> i) & 1 ? '1' : '0'; return o; }
inline std::string pair_(const std::string &b) { std::string o; for (char c : b) o += c == '1' ? '0' : '1'; return o + b; }
// mode index (auto, cool, dry, fan, heat) is the protocol's own order
inline std::string bits(const Unit &s) {
  std::string b = "0100101001110101110000110101100010100111";   // header
  b += pair_(lsb_(s.mode, 3) + (s.is_on ? "1" : "0") + "0000");
  b += pair_(lsb_(std::max(17, std::min(31, s.temp)) - 17, 4) + "0000");   // 17 + 0..15
  b += pair_(lsb_(s.fan <= 4 ? s.fan : s.fan == 5 ? install().hi : install().eco, 4) + "0000");
  const int hor = (s.swing & 2) ? install().hor_sw : install().hor, ver = (s.swing & 1) ? install().ver_sw : install().ver;
  const std::string panel = lsb_(hor, 4) + lsb_(ver, 4);
  b += pair_("00000" + panel.substr(5));   // 3D auto off
  b += pair_(panel);
  b += "11111111000000001111111000000001";   // tail
  return b;
}
inline std::vector<int32_t> timings(const Unit &s) {
  std::vector<int32_t> t{install().start, -1600};
  for (char c : bits(s)) { t.push_back(400); t.push_back(c == '1' ? -1200 : -430); }
  t.push_back(400);
  return t;
}
// state <-> int (flash: infrared gets no feedback, so the remote remembers what it sent)
inline int pack(const Unit &s) { return (s.is_on ? 1 : 0) | (s.mode & 7) << 1 | ((s.temp - 16) & 31) << 4 | (s.fan & 7) << 9 | (s.swing & 3) << 12 | 1 << 15; }
inline void unpack(Unit &s, int v) {
  if (!(v & (1 << 15))) return;
  s.is_on = v & 1; s.mode = std::min(4, (v >> 1) & 7); s.temp = std::max(s.tmin, std::min(s.tmax, ((v >> 4) & 31) + 16));
  s.fan = std::min(6, (v >> 9) & 7); s.swing = (v >> 12) & 3;
}
}  // namespace mhi

}  // namespace airco

static const char *ICO_MIN = "\U000F0374", *ICO_PLUS = "\U000F0415";   // mdi:minus, mdi:plus

inline lv_obj_t *icon_button_(lv_obj_t *p, int x, int y, int w, int h, int actie, const char *ico, const Fonts &f) {
  lv_obj_t *b = btn(p, x, y, w, h, actie);
  if (f.ico != nullptr) {
    lv_obj_t *i = lv_label_create(b);
    lv_label_set_text(i, ico);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
    lv_obj_center(i);
  }
  return b;
}
inline lv_obj_t *text_button_(lv_obj_t *p, int x, int y, int w, int h, int actie, const char *t, const Fonts &f) {
  lv_obj_t *b = btn(p, x, y, w, h, actie);
  lv_obj_t *l = label(b, t, 0, 0, w - 2, f.f12, 0xE4E7EC);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(l);
  return b;
}

// NOIR Airco, design B "Boog": title + power, status, a dial arc around the temperature with - and +,
// the modes as icons, fan and swing. More units: the swap button next to power picks the next room.
static const char *ICO_SWAP = "\U000F04E1", *ICO_SWING = "\U000F1C91", *ICO_FAN = "\U000F0210";   // swap-horizontal, arrow-oscillating, fan
inline lv_obj_t *pill_(lv_obj_t *p, int x, int y, int w, int h, int actie, const char *ico, const Fonts &f) {
  lv_obj_t *b = btn(p, x, y, w, h, actie);
  lv_obj_set_style_radius(b, sc(h) / 2, 0);
  if (f.ico != nullptr) {
    lv_obj_t *i = lv_label_create(b);
    lv_label_set_text(i, ico);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
    lv_obj_align(i, LV_ALIGN_LEFT_MID, sc(14), 0);
  }
  lv_obj_t *l = label(b, "", 0, 0, w - 46, f.f12, TEXT2);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
  lv_obj_align(l, LV_ALIGN_LEFT_MID, sc(40), 0);
  return b;
}
inline void airco_build(lv_obj_t *layer_obj, const Fonts &f) {
  airco::Ui &u = airco::ui();
  lv_obj_t *body = body_make(layer_obj, false);
  u.title = label(body, "Airco", 0, 0, 120, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  u.status = label(body, "", 0, 26, 150, f.f12, MUTED);
  u.swap = icon_button_(body, 120, 0, 38, 34, AIRCO_UNIT, ICO_SWAP, f);
  u.is_on = icon_button_(body, 164, 0, 52, 34, AIRCO_POWER, ICO_POWER, f);
  lv_obj_set_style_radius(u.is_on, sc(17), 0);
  u.on_i = lv_obj_get_child(u.is_on, -1);
  // dial arc (270 degrees) with the temperature in the middle
  u.arc_obj = lv_arc_create(body);
  lv_obj_set_size(u.arc_obj, sc(104), sc(104));   // everything fits the 230 dp body: arc 40-144, modes 152-184, pills 194-224
  lv_obj_set_pos(u.arc_obj, sc(56), sc(40));
  lv_arc_set_bg_angles(u.arc_obj, 135, 45);
  lv_arc_set_range(u.arc_obj, 0, 100);
  lv_obj_remove_style(u.arc_obj, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(u.arc_obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(u.arc_obj, sc(4), LV_PART_MAIN);
  lv_obj_set_style_arc_color(u.arc_obj, k(BORDER), LV_PART_MAIN);
  lv_obj_set_style_arc_width(u.arc_obj, sc(5), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(u.arc_obj, k(airco::ICE), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(u.arc_obj, true, LV_PART_INDICATOR);
  const lv_font_t *large = f.large != nullptr ? f.large : (f.f20 != nullptr ? f.f20 : f.f16);
  u.temp = label(body, "", 58, 40 + (104 - dp(lv_font_get_line_height(large))) / 2, 100, large, TEXT);
  lv_obj_set_style_text_align(u.temp, LV_TEXT_ALIGN_CENTER, 0);
  u.deg = label(body, "\xC2\xB0", 136, 58, 16, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  u.min = icon_button_(body, 0, 70, 44, 44, AIRCO_MIN, ICO_MIN, f);
  u.plus = icon_button_(body, 172, 70, 44, 44, AIRCO_PLUS, ICO_PLUS, f);
  lv_obj_set_style_radius(u.min, sc(22), 0);
  lv_obj_set_style_radius(u.plus, sc(22), 0);
  // modes as icons
  const int bw = (216 - 4 * 6) / 5;
  for (int i = 0; i < airco::MODES; i++) {
    u.mode[i] = icon_button_(body, i * (bw + 6), 152, bw, 32, AIRCO_MODE + i, airco::MODE_ICON[i], f);
    lv_obj_set_style_radius(u.mode[i], sc(12), 0);
  }
  u.fan = pill_(body, 0, 194, 104, 30, AIRCO_FAN, ICO_FAN, f);
  u.swing = pill_(body, 112, 194, 104, 30, AIRCO_SWING, ICO_SWING, f);
  airco::show();
}

// ---- NOIR Thermostat (CV): a climate entity as one big dial - the set temperature, the room temperature, - and +.
// While it heats a small flame flickers in the dial, while it cools snow falls. A Home tile "thermostat" (NOIR Builder:
// "Thermostat") shows it and opens it; module Thermostat (modules/thermostat.h) fetches the state and sends the change.
namespace cv {
struct Unit {
  bool known{false};
  std::string state, action;            // hvac mode ("heat", "off", ...) and what it does now ("heating", "cooling", "idle")
  float target{-1000}, current{-1000}, step{0.5f}, tmin{5}, tmax{30};
  uint32_t changed{0};                  // last change here (ms): a poll waits a moment before overwriting it
};
inline std::map<std::string, Unit> &units() { static std::map<std::string, Unit> m; return m; }
inline std::string &cur() { static std::string e; return e; }       // the entity on the screen
inline std::string &title() { static std::string t; return t; }     // the name of its tile
inline Unit &u() { return units()[cur()]; }
// module Thermostat sends the new set temperature (debounced); the simulator prints it
inline std::function<void(const std::string &, float)> &sender() { static std::function<void(const std::string &, float)> f; return f; }
// Smart heating (NOIR Remote app, smart.py): airco or central heating, whichever is cheapest. Its state rides along
// in the states poll as "k:" [mode, code, target, cv works, airco works, window start, heating entity, away, until,
// [power, gas, heat airco, heat gas, cop, outside]].
struct Smart {
  bool on{false}, cv_on{false}, ac_on{false}, away{false};
  std::string mode, code, start, ent, until;   // until: away until "dd-mm" ("" = until switched off)
  float target{-1000};
  // the prices behind the choice (NAN = unknown): power EUR/kWh, gas EUR/m3, heat from the airco / the gas EUR/kWh,
  // the airco's COP now, outside degrees
  float power{NAN}, gas{NAN}, heat_ac{NAN}, heat_gas{NAN}, cop{NAN}, outside{NAN}, saved{NAN};   // saved: EUR this year
  bool prices{false};   // the wall: the price panel is open
};
inline Smart &smart() { static Smart s; return s; }
inline bool smart_here() { return smart().on && smart().ent == cur(); }   // this screen's heating is the smart one
inline std::string smart_line() {   // what it does now, in words
  const Smart &m = smart();
  const char *what = m.code == "ac" ? "Airco verwarmt" : m.code == "ac_cv" ? "Airco + CV" : m.code == "cv" ? "CV verwarmt"
                   : m.code == "pre" ? "Voorverwarmen" : m.code == "cool" ? "Airco koelt" : m.code == "neg" ? "Gratis stroom: airco"
                   : m.code == "noroom" ? "Geen kamertemperatuur" : m.code == "warm" ? "Warm genoeg" : "Uit tot";
  if (m.away) return m.until.empty() ? std::string(tr("Weg")) : std::string(tr("Weg tot")) + " " + m.until;
  std::string t = std::string(tr(m.mode == "heat" ? "Verwarmen" : m.mode == "cool" ? "Koelen" : "Slim")) + " \xC2\xB7 " + tr(what);
  if (m.code == "idle" || m.code.empty()) t += " " + m.start;
  return t;
}

enum Fx { FX_NONE, FX_FLAME, FX_SNOW };
inline Fx fx_of(const Unit &n) {
  if (!n.known || n.state == "off") return FX_NONE;
  if (n.action == "heating" || n.action == "preheating") return FX_FLAME;
  if (n.action == "cooling") return FX_SNOW;
  if (!n.action.empty() || n.current < -999 || n.target < -999) return FX_NONE;
  // this thermostat reports no hvac_action: judge by its mode and the temperatures
  const bool heat = n.state == "heat" || n.state == "heat_cool" || n.state == "auto";
  const bool cool = n.state == "cool" || n.state == "heat_cool" || n.state == "auto";
  return heat && n.current < n.target - 0.05f ? FX_FLAME : cool && n.current > n.target + 0.05f ? FX_SNOW : FX_NONE;
}
static const uint32_t FLAME = 0xFF8A3D, ICE_C = 0x9FD8F0, IDLE = 0x8A8F98;
inline const char *status(const Unit &n) {
  if (!n.known) return "Niet bereikbaar";
  if (n.state == "off") return "Uit";
  const Fx x = fx_of(n);
  return x == FX_FLAME ? "Verwarmt" : x == FX_SNOW ? "Koelt" : "Op temperatuur";
}
inline uint32_t tint(const Unit &n) { const Fx x = fx_of(n); return x == FX_FLAME ? FLAME : x == FX_SNOW ? ICE_C : IDLE; }
inline bool halves(const Unit &n) { return n.step < 0.99f; }
inline char sep() { return english() && texts().empty() ? '.' : ','; }   // 20,5 (nl, de, fr, es) - 20.5 (en)
inline std::string num(float v, bool decimals) {
  char b[16];
  if (decimals) snprintf(b, sizeof b, "%.1f", v); else snprintf(b, sizeof b, "%d", (int) lroundf(v));
  for (char &c : b) if (c == '.') c = sep();
  return b;
}

// ---- the effects: plain shapes with soft gradients that move (no images, no transforms: cheap on both screens) ----
inline void a_h_(void *o, int32_t v) { lv_obj_set_height((lv_obj_t *) o, v); }
inline void a_x_(void *o, int32_t v) { lv_obj_set_style_translate_x((lv_obj_t *) o, v, 0); }
inline void a_y_(void *o, int32_t v) { lv_obj_set_style_translate_y((lv_obj_t *) o, v, 0); }
inline void a_opa_(void *o, int32_t v) { lv_obj_set_style_bg_opa((lv_obj_t *) o, (lv_opa_t) v, 0); }
inline void a_topa_(void *o, int32_t v) { lv_obj_set_style_text_opa((lv_obj_t *) o, (lv_opa_t) v, 0); }
inline void anim_(lv_obj_t *o, lv_anim_exec_xcb_t cb, int32_t a, int32_t b, uint32_t ms, uint32_t phase, bool back,
                  lv_anim_path_cb_t path = lv_anim_path_ease_in_out) {
  lv_anim_t an;
  lv_anim_init(&an);
  lv_anim_set_var(&an, o);
  lv_anim_set_exec_cb(&an, cb);
  lv_anim_set_values(&an, a, b);
  lv_anim_set_duration(&an, ms);
  if (back) lv_anim_set_reverse_duration(&an, ms);
  lv_anim_set_repeat_count(&an, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_path_cb(&an, path);
  an.act_time = (int32_t) (phase % ms);   // start part-way: the flakes are spread out from the first frame on
  lv_anim_start(&an);
}
// a soft rounded shape standing on its bottom edge: colour top -> bottom, each with its own opacity; solid from
// `solid` (0-255 of its height, from the top) down
inline lv_obj_t *blob_(lv_obj_t *p, int w, int h, int x, int bottom, uint32_t top_c, uint32_t bot_c, int top_opa, int bot_opa, int solid = 255) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(o, sc(w), sc(h));
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(o, 255, 0);
  lv_obj_set_style_bg_color(o, k(top_c), 0);
  lv_obj_set_style_bg_grad_color(o, k(bot_c), 0);
  lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_bg_main_opa(o, (lv_opa_t) top_opa, 0);
  lv_obj_set_style_bg_grad_opa(o, (lv_opa_t) bot_opa, 0);
  lv_obj_set_style_bg_grad_stop(o, (lv_opa_t) solid, 0);
  lv_obj_align(o, LV_ALIGN_BOTTOM_MID, sc(x), -sc(bottom));   // grows upwards when its height changes
  return o;
}
// The flame: a warm glow on the floor and three layers (red-orange, orange, a white-yellow core). Each layer is a
// round belly with a tongue and a thin tip above it that fade out upwards - together a drop shape. The tongues
// and tips flicker in their own rhythm and sway a little; a few sparks rise and fade. d = the dial's inside (dp).
inline void flame_(lv_obj_t *p, int d) {
  const int fh = std::max(26, d * (lay().big ? 30 : 24) / 100), b = d * 8 / 100;
  const int bw = fh * 52 / 100;
  lv_obj_t *glow = blob_(p, bw * 5 / 2, bw, 0, b - bw / 4, 0xFF6A10, 0xFF4A00, 0, 70, 220);
  anim_(glow, a_opa_, 120, 255, 900, 0, true);
  struct Layer { int pct; uint32_t c0, c1; int opa; uint32_t ms; int sway; };
  const Layer layers[] = {{100, 0xFF3D00, 0xFF6418, 235, 420, 2}, {68, 0xFF8A1E, 0xFFB040, 250, 330, -2}, {38, 0xFFE9B8, 0xFFFFFF, 255, 260, 1}};
  for (const Layer &l : layers) {
    const int w = std::max(4, bw * l.pct / 100), h = fh * l.pct / 100, lift = b + w * 30 / 100;
    blob_(p, w, w, 0, b, l.c1, l.c1, l.opa, l.opa);                                                // the belly
    lv_obj_t *tongue = blob_(p, w * 70 / 100, h * 78 / 100, 0, lift, l.c0, l.c1, 0, l.opa, 150);    // the body
    lv_obj_t *tip = blob_(p, std::max(3, w * 34 / 100), h, 0, lift, l.c0, l.c1, 0, l.opa, 110);     // the thin top
    anim_(tongue, a_h_, sc(h * 78 / 100 * 85 / 100), sc(h * 78 / 100 * 108 / 100), l.ms, 0, true);
    anim_(tip, a_h_, sc(h * 80 / 100), sc(h * 115 / 100), l.ms * 7 / 10, l.ms / 3, true);
    anim_(tip, a_x_, -sc(l.sway), sc(l.sway), l.ms * 3, 0, true);
    anim_(tongue, a_x_, sc(l.sway) / 2, -sc(l.sway) / 2, l.ms * 4, 0, true);
  }
  for (int i = 0; i < 3; i++) {   // sparks
    lv_obj_t *s = blob_(p, 3, 3, (i - 1) * bw / 3, b + fh * 85 / 100, 0xFFD27A, 0xFFB347, 255, 255);
    anim_(s, a_y_, 0, -sc(d * 9 / 100), 1200, i * 400, false, lv_anim_path_ease_out);
    anim_(s, a_opa_, 255, 0, 1200, i * 400, false, lv_anim_path_linear);
  }
}
// Snow: flakes of different sizes fall at their own speed and drift sideways; a few real snowflake icons in between.
inline void snow_(lv_obj_t *p, int d, const Fonts &f) {
  const int n = lay().big ? 30 : 22;
  for (int i = 0; i < n; i++) {
    const int sz = 2 + (i * 7) % 4 + d / 140, x = 6 + (i * 37) % 88 * d / 100;
    lv_obj_t *s = lv_obj_create(p);
    lv_obj_remove_style_all(s);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(s, sc(sz), sc(sz));
    lv_obj_set_pos(s, sc(x), -sc(8));
    lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s, k(0xEAF6FF), 0);
    lv_obj_set_style_bg_opa(s, (lv_opa_t) (130 + (i * 53) % 120), 0);
    const uint32_t fall = 3200 + (i * 613) % 3000;
    anim_(s, a_y_, 0, sc(d + 16), fall, (i * 1777) % fall, false, lv_anim_path_linear);
    anim_(s, a_x_, -sc(4), sc(4), 1100 + (i * 131) % 900, i * 97, true);
  }
  if (f.ico == nullptr) return;
  for (int i = 0; i < 4; i++) {
    lv_obj_t *g = glyph_label(p, "\U000F0717", d * (14 + i * 22) / 100, -24, f, 0xCFEAF8);   // mdi:snowflake
    lv_obj_set_style_text_opa(g, 95, 0);
    const uint32_t fall = 7000 + i * 900;
    anim_(g, a_y_, 0, sc(d + 40), fall, i * fall / 4 + 1500, false, lv_anim_path_linear);
    anim_(g, a_x_, -sc(6), sc(6), 1700 + i * 300, i * 400, true);
  }
}

struct Ui {
  lv_obj_t *title{nullptr}, *status{nullptr}, *ring{nullptr}, *disc{nullptr}, *fx{nullptr}, *whole{nullptr}, *frac{nullptr}, *now{nullptr};
  lv_obj_t *chip[2]{}, *chip_i[2]{}, *chip_t[2]{}, *mode[4]{}, *smart_box{nullptr};
  lv_obj_t *price_box{nullptr}, *price_v[7]{}, *price_best{nullptr};   // rows: power, gas, heat airco, heat CV, COP, outside, saved   // the wall: the prices behind the choice   // the wall's right column
  int fx_on{-1}, d{0};   // the effect that runs (-1: none built yet), size of the dial's inside (dp)
};
inline Ui &ui() { static Ui x; return x; }
inline bool on_screen() { return st().cur_screen == S_CV && st().visible; }
inline void effect_(Fx want) {
  Ui &x = ui();
  if (x.fx == nullptr || x.fx_on == (int) want) return;
  x.fx_on = want;
  lv_obj_clean(x.fx);   // deleting the shapes also ends their animations
  if (want == FX_FLAME) flame_(x.fx, x.d);
  else if (want == FX_SNOW) snow_(x.fx, x.d, st().fonts);
  // the inside of the dial: warm from below while heating, cold from above while cooling
  lv_obj_set_style_bg_color(x.disc, k(want == FX_SNOW ? 0x0F2533 : SURF), 0);
  lv_obj_set_style_bg_grad_color(x.disc, k(want == FX_FLAME ? 0x2E1608 : SURF2), 0);
}
inline void show() {
  Ui &x = ui();
  if (x.whole == nullptr) return;
  const Unit &n = u();
  lv_label_set_text(x.title, title().empty() ? tr("Thermostaat") : title().c_str());
  const bool sm = smart_here();
  lv_label_set_text(x.status, sm ? smart_line().c_str() : tr(status(n)));
  lv_obj_set_style_text_color(x.status, k(fx_of(n) == FX_NONE ? MUTED : tint(n)), 0);
  if (x.smart_box != nullptr) {   // the wall: who works, and the mode
    if (sm) lv_obj_remove_flag(x.smart_box, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(x.smart_box, LV_OBJ_FLAG_HIDDEN);
    const Smart &m = smart();
    const bool lit[2] = {sm ? m.cv_on : fx_of(n) == FX_FLAME, sm && m.ac_on};
    const uint32_t col[2] = {FLAME, ICE_C}, bg[2] = {0x3A1C0A, 0x102A38};
    for (int i = 0; i < 2; i++) {
      if (x.chip[i] == nullptr) continue;
      lv_obj_set_style_bg_color(x.chip[i], k(lit[i] ? bg[i] : SURF), 0);
      lv_obj_set_style_border_color(x.chip[i], k(lit[i] ? col[i] : BORDER), 0);
      lv_obj_set_style_text_color(x.chip_i[i], k(lit[i] ? col[i] : MUTED), 0);
      lv_obj_set_style_text_color(x.chip_t[i], k(lit[i] ? TEXT : MUTED), 0);
    }
    const char *modes[4] = {"smart", "heat", "cool", "away"};
    for (int i = 0; i < 4; i++) {
      if (x.mode[i] == nullptr) continue;
      const bool sel = i == 3 ? m.away : !m.away && m.mode == modes[i];
      lv_obj_set_style_bg_color(x.mode[i], k(sel ? TEXT : SURF), 0);
      lv_obj_set_style_text_color(lv_obj_get_child(x.mode[i], 0), k(sel ? BG : 0xE4E7EC), 0);
    }
  }
  if (x.price_box != nullptr) {   // the prices behind the choice
    const Smart &m = smart();
    const bool open = sm && m.prices;
    if (open) lv_obj_remove_flag(x.price_box, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(x.price_box, LV_OBJ_FLAG_HIDDEN);
    auto eur = [](float v) {   // EUR 0,24
      if (std::isnan(v)) return std::string("-");
      char b[24];
      snprintf(b, sizeof b, "\xE2\x82\xAC %.2f", v);
      for (char &c : b) if (c == '.') c = sep();
      return std::string(b);
    };
    if (open) {
      lv_label_set_text(x.price_v[0], eur(m.power).c_str());
      lv_label_set_text(x.price_v[1], eur(m.gas).c_str());
      lv_label_set_text(x.price_v[2], eur(m.heat_ac).c_str());
      lv_label_set_text(x.price_v[3], eur(m.heat_gas).c_str());
      lv_label_set_text(x.price_v[4], std::isnan(m.cop) ? "-" : num(m.cop, true).c_str());
      lv_label_set_text(x.price_v[5], std::isnan(m.outside) ? "-" : (num(m.outside, true) + "\xC2\xB0").c_str());
      lv_label_set_text(x.price_v[6], eur(m.saved).c_str());
      lv_obj_set_style_text_color(x.price_v[6], k(std::isnan(m.saved) ? TEXT : 0x7BD88F), 0);
      const bool known = !std::isnan(m.heat_ac) && !std::isnan(m.heat_gas);
      const bool ac_best = known && m.heat_ac < m.heat_gas;
      lv_label_set_text(x.price_best, !known ? tr("Prijs onbekend: CV") : ac_best ? tr("Goedkoopst: airco") : tr("Goedkoopst: CV"));
      lv_obj_set_style_text_color(x.price_best, k(!known ? MUTED : ac_best ? ICE_C : FLAME), 0);
      lv_obj_set_style_text_color(x.price_v[2], k(ac_best ? ICE_C : TEXT), 0);
      lv_obj_set_style_text_color(x.price_v[3], k(known && !ac_best ? FLAME : TEXT), 0);
    }
  }
  // big: the room temperature; small: the set one. While you change it (- / + / the ring) the set temperature is
  // big for a moment, so you see what you choose.
  const bool adjusting = n.changed != 0 && lv_tick_get() - n.changed < 2500;
  const bool big_now = n.current > -999 && !adjusting;
  const float big_v = big_now ? n.current : n.target;
  std::string w = "--", fr = "\xC2\xB0";
  if (big_v > -999) {
    const std::string s = num(big_v, big_now ? true : halves(n));
    const size_t p = s.find(sep());
    w = s.substr(0, p);
    if (p != std::string::npos) fr = s.substr(p) + fr;
  }
  lv_label_set_text(x.whole, w.c_str());
  lv_label_set_text(x.frac, fr.c_str());
  const lv_opa_t opa = n.known && n.state != "off" ? 255 : 110;
  lv_obj_set_style_text_opa(x.whole, opa, 0);
  lv_obj_set_style_text_opa(x.frac, opa, 0);
  if (big_now) lv_label_set_text(x.now, n.target > -999 ? (std::string(tr("Ingesteld")) + " " + num(n.target, halves(n)) + "\xC2\xB0").c_str() : "");
  else lv_label_set_text(x.now, n.current > -999 ? (std::string(tr("Nu")) + " " + num(n.current, true) + "\xC2\xB0").c_str() : "");
  if (adjusting) {   // back to the room temperature once you stop
    static lv_timer_t *back = nullptr;
    if (back != nullptr) lv_timer_delete(back);
    back = lv_timer_create([](lv_timer_t *) { back = nullptr; show(); }, 2600, nullptr);
    lv_timer_set_repeat_count(back, 1);
  }
  const float span = std::max(0.5f, n.tmax - n.tmin);
  lv_arc_set_value(x.ring, n.target > -999 ? std::max(0, std::min(1000, (int) lroundf((n.target - n.tmin) * 1000 / span))) : 0);
  lv_obj_set_style_arc_color(x.ring, k(tint(n)), LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(x.ring, opa, LV_PART_INDICATOR);
  effect_(on_screen() ? fx_of(n) : FX_NONE);   // only while you look at it
}

// - and + : one step of the thermostat - at least half a degree (a thermostat that steps by 0.1 would take a hundred
// taps from 7 to 20 degrees); sent when you stop tapping
inline lv_timer_t *&timer_() { static lv_timer_t *t = nullptr; return t; }
inline float step_of(const Unit &n) { return std::max(0.5f, n.step); }
inline void set_(float t, uint32_t wait_ms) {
  Unit &n = u();
  const float s = step_of(n);
  n.target = std::max(n.tmin, std::min(n.tmax, roundf(t / s) * s));
  n.changed = lv_tick_get();
  show();
  info_refresh({cur()});
  if (timer_() != nullptr) lv_timer_delete(timer_());
  timer_() = lv_timer_create([](lv_timer_t *) { timer_() = nullptr; if (sender()) sender()(cur(), u().target); }, wait_ms, nullptr);
  lv_timer_set_repeat_count(timer_(), 1);
}
// The preset buttons under the dial: Thuis 20, Eco 18, Uit 7 degrees (sent at once)
inline void preset(float t) {
  const Unit &n = u();
  if (!n.known) return;
  set_(t, 150);
}
inline void step(int dir) {
  const Unit &n = u();
  if (!n.known || n.target < -999) return;
  set_(n.target + dir * step_of(n), 700);
}
// Sliding over the ring (touch): the set temperature follows the finger in half degrees; sent when you let go
inline void drag(int v, bool released) {
  const Unit &n = u();
  if (!n.known || n.target < -999) { show(); return; }
  const float span = std::max(0.5f, n.tmax - n.tmin);
  set_(n.tmin + v * span / 1000.0f, released ? 150 : 60000);
}

// The Home tile: name, set temperature, what it does and the room temperature; a small round badge with a flame
// (heating) or a snowflake (cooling). No animation on Home.
inline void tile(lv_obj_t *b, const std::string &e, const char *name, int w, int h, const Fonts &f) {
  auto it = units().find(e);
  const Unit n = it == units().end() ? Unit{} : it->second;
  const Fx x = fx_of(n);
  const char *nm = *name ? name : "Thermostaat";
  // big: the room temperature (the set one when the thermostat reports none), small: the set temperature
  const bool cur_big = n.current > -999;
  const std::string t = cur_big ? num(n.current, true) + "\xC2\xB0" : n.target > -999 ? num(n.target, halves(n)) + "\xC2\xB0" : "--";
  if (h < 60) {   // one row: name and temperature
    lv_obj_t *l = label(b, nm, 14, 0, w - 90, f.f12, TEXT2);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, sc(14), 0);
    lv_obj_t *v = label(b, t.c_str(), 0, 0, 70, f.f16, x == FX_NONE ? TEXT : tint(n));
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -sc(12), 0);
    return;
  }
  const bool small = w < 150, low = h < 100;   // one cell / one row on the wall panel: tighter
  const int bs = small || low ? 30 : 38, pad = small ? 12 : 16;
  caption(b, nm, pad, small || low ? 12 : 16, w - bs - pad - 16, f);
  const lv_font_t *big = f.f20 != nullptr ? f.f20 : f.f16;
  label(b, t.c_str(), pad, small ? h / 2 - 12 : low ? 28 : 36, w - pad * 2, big, TEXT);
  std::string sub = small ? std::string() : std::string(tr(status(n)));
  if (cur_big && n.target > -999) sub += (sub.empty() ? std::string() : std::string(" \xC2\xB7 ")) + tr(small ? "Ingesteld" : "ingesteld") + " " + num(n.target, halves(n)) + "\xC2\xB0";
  if (!sub.empty()) label(b, sub.c_str(), pad, h - (small || low ? 22 : 28), w - pad * 2, f.f12, x == FX_NONE ? MUTED : tint(n));
  lv_obj_t *badge = detail(b, w - bs - 10, 10, bs, bs, x == FX_FLAME ? 0x3A1C0A : x == FX_SNOW ? 0x102A38 : SURF2, 255, bs / 2);
  lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(badge, 1, 0);
  lv_obj_set_style_border_color(badge, k(x == FX_NONE ? BORDER : tint(n)), 0);
  lv_obj_set_style_border_opa(badge, x == FX_NONE ? 150 : 200, 0);
  if (f.ico != nullptr) {
    lv_obj_t *g = glyph_label(badge, x == FX_SNOW ? "\U000F0717" : "\U000F0238", 0, 0, f, x == FX_NONE ? MUTED : tint(n));   // mdi snowflake / fire
    lv_obj_center(g);
  }
}
}  // namespace cv

// The thermostat screen: name and status on top, the dial in the middle (an arc for where the set temperature is
// between min and max, inside it the number, the room temperature and the flame / snow), - and + next to it.
inline void cv_build(lv_obj_t *layer_obj, const Fonts &f) {
  cv::Ui &x = cv::ui();
  const Layout &L = lay();
  const bool big = L.big;
  // wall: the dial left, who heats / the presets / the mode right; remote: the dial in the middle
  const int col = big ? L.wd * 58 / 100 : L.wd;   // the right column starts here (wall)
  const int cx = big ? col / 2 : L.wd / 2, D = big ? std::min(250, L.hd - 150) : 150, top = big ? 84 : 78;
  x = cv::Ui();
  x.title = label(layer_obj, "", cx - 140, top - (big ? 54 : 46), 280, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  lv_obj_set_style_text_align(x.title, LV_TEXT_ALIGN_CENTER, 0);
  x.status = label(layer_obj, "", cx - 140, top - (big ? 28 : 22), 280, f.f14 != nullptr ? f.f14 : f.f12, MUTED);
  lv_obj_set_style_text_align(x.status, LV_TEXT_ALIGN_CENTER, 0);
  // the arc: 270 degrees, open at the bottom
  const int rw = big ? 8 : 6;
  x.ring = lv_arc_create(layer_obj);
  lv_obj_set_size(x.ring, sc(D), sc(D));
  lv_obj_set_pos(x.ring, sc(cx - D / 2), sc(top));
  lv_arc_set_bg_angles(x.ring, 135, 45);
  lv_arc_set_range(x.ring, 0, 1000);
  // touch: slide the knob over the ring (the knob's padding makes the ring wide enough for a finger)
  lv_obj_remove_flag(x.ring, LV_OBJ_FLAG_GESTURE_BUBBLE);   // a slide over the ring is not a swipe to another screen
  lv_obj_set_style_bg_color(x.ring, k(TEXT), LV_PART_KNOB);
  lv_obj_set_style_bg_opa(x.ring, 255, LV_PART_KNOB);
  lv_obj_set_style_pad_all(x.ring, sc(big ? 7 : 5), LV_PART_KNOB);
  lv_obj_set_style_shadow_width(x.ring, sc(8), LV_PART_KNOB);
  lv_obj_set_style_shadow_opa(x.ring, 90, LV_PART_KNOB);
  lv_obj_add_event_cb(x.ring, [](lv_event_t *e) {
    const lv_event_code_t c = lv_event_get_code(e);
    lv_obj_t *r = (lv_obj_t *) lv_event_get_target(e);
    if (c == LV_EVENT_VALUE_CHANGED) cv::drag(lv_arc_get_value(r), false);
    else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) cv::drag(lv_arc_get_value(r), true);
  }, LV_EVENT_ALL, nullptr);
  lv_obj_set_style_arc_width(x.ring, sc(rw), LV_PART_MAIN);
  lv_obj_set_style_arc_color(x.ring, k(BORDER), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(x.ring, 170, LV_PART_MAIN);
  lv_obj_set_style_arc_width(x.ring, sc(rw), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(x.ring, true, LV_PART_INDICATOR);
  // the inside: a round disc that clips the flame / snow
  x.d = D - 2 * (rw + (big ? 12 : 9));
  x.disc = detail(layer_obj, cx - x.d / 2, top + (D - x.d) / 2, x.d, x.d, SURF, 255, 0);
  lv_obj_set_style_radius(x.disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_clip_corner(x.disc, true, 0);
  lv_obj_set_style_bg_grad_color(x.disc, k(SURF2), 0);
  lv_obj_set_style_bg_grad_dir(x.disc, LV_GRAD_DIR_VER, 0);
  lv_obj_set_style_border_width(x.disc, 1, 0);
  lv_obj_set_style_border_color(x.disc, k(BORDER), 0);
  lv_obj_set_style_border_opa(x.disc, 140, 0);
  lv_obj_remove_flag(x.disc, LV_OBJ_FLAG_SCROLLABLE);
  x.fx = detail(x.disc, 0, 0, x.d, x.d, BG, 0, 0);   // the effects, below the text
  lv_obj_remove_flag(x.fx, LV_OBJ_FLAG_SCROLLABLE);
  x.fx_on = -1;
  // the number: whole degrees large, ",5°" small next to it at the top
  lv_obj_t *row = lv_obj_create(x.disc);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_align(row, LV_ALIGN_CENTER, 0, -sc(x.d * 15 / 100));
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  const lv_font_t *num_f = big && f.huge != nullptr ? f.huge : f.large != nullptr ? f.large : f.f20;
  const lv_font_t *frac_f = big && f.huge != nullptr && f.large != nullptr ? f.large : f.f20 != nullptr ? f.f20 : f.f16;
  x.whole = lv_label_create(row);
  lv_obj_set_style_text_font(x.whole, num_f, 0);
  lv_obj_set_style_text_color(x.whole, k(TEXT), 0);
  x.frac = lv_label_create(row);
  lv_obj_set_style_text_font(x.frac, frac_f, 0);
  lv_obj_set_style_text_color(x.frac, k(TEXT2), 0);
  lv_obj_set_style_pad_top(x.frac, sc(big ? 10 : 6), 0);
  x.now = lv_label_create(x.disc);
  lv_obj_set_style_text_font(x.now, big && f.f20 != nullptr ? f.f20 : f.f14 != nullptr ? f.f14 : f.f12, 0);
  lv_obj_set_style_text_color(x.now, k(MUTED), 0);
  lv_obj_align(x.now, LV_ALIGN_CENTER, 0, sc(x.d * (big ? 9 : 12) / 100));
  // - and +: next to the dial (wall), in its lower corners beside the arc's opening (remote)
  const int bs = big ? 64 : 44;
  const int bx = big ? D / 2 - 30 : 62, by = big ? top + D - bs + 4 : top + D / 2 + 52 - bs / 2;   // beside the open bottom of the arc
  lv_obj_t *mn = icon_button_(layer_obj, cx - bx - bs, by, bs, bs, CV_MIN, ICO_MIN, f);
  lv_obj_t *pl = icon_button_(layer_obj, cx + bx, by, bs, bs, CV_PLUS, ICO_PLUS, f);
  lv_obj_set_style_radius(mn, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_radius(pl, LV_RADIUS_CIRCLE, 0);
  if (big) {   // the right column: who works (smart heating), the presets, the mode
    const int rx = col, rw2 = L.wd - col - 24, ph = 44, gap = 12, pw3 = (rw2 - 2 * gap) / 3;
    const lv_font_t *hf = f.f14 != nullptr ? f.f14 : f.f12;
    const int y2 = top + 24 + ph + 8 + 26, y3 = y2 + ph + 26;
    label(layer_obj, tr("Temperatuur"), rx, y2 - 24, rw2, hf, MUTED);
    const int acts[3] = {CV_HOME, CV_ECO, CV_OFF};
    const char *names[3] = {"Thuis 20\xC2\xB0", "Eco 18\xC2\xB0", "Uit 7\xC2\xB0"};
    for (int i = 0; i < 3; i++) lv_obj_set_style_radius(text_button_(layer_obj, rx + i * (pw3 + gap), y2, pw3, ph, acts[i], tr(names[i]), f), sc(ph / 2), 0);
    // only with smart heating: who works now (tap Airco = its own screen) and the mode
    x.smart_box = lv_obj_create(layer_obj);
    lv_obj_remove_style_all(x.smart_box);
    lv_obj_set_pos(x.smart_box, sc(rx), sc(top));
    lv_obj_set_size(x.smart_box, sc(rw2), sc(y3 + ph - top + 4));
    lv_obj_remove_flag(x.smart_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(x.smart_box, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_flag(x.smart_box, LV_OBJ_FLAG_CLICKABLE);
    label(x.smart_box, tr("Wie werkt"), 0, 0, rw2, hf, MUTED);
    lv_obj_add_flag(x.smart_box, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_t *pb = text_button_(x.smart_box, rw2 - 112, -8, 112, 30, CV_PRICES, tr("\xE2\x82\xAC Prijzen"), f);   // the prices
    lv_obj_set_style_radius(pb, sc(15), 0);
    const int cw = (rw2 - gap) / 2;
    const char *ico[2] = {"\U000F0238", "\U000F0717"};   // mdi fire / snowflake
    const char *nm[2] = {"CV", "Airco"};
    for (int i = 0; i < 2; i++) {
      x.chip[i] = btn(x.smart_box, i * (cw + gap), 24, cw, ph + 8, i == 0 ? 0 : CV_AIRCO);
      lv_obj_set_style_radius(x.chip[i], sc((ph + 8) / 2), 0);
      if (i == 0) lv_obj_remove_flag(x.chip[i], LV_OBJ_FLAG_CLICKABLE);   // the heating: shows only
      x.chip_i[i] = glyph_label(x.chip[i], ico[i], 0, 0, f, MUTED);
      lv_obj_align(x.chip_i[i], LV_ALIGN_LEFT_MID, sc(18), 0);
      x.chip_t[i] = label(x.chip[i], nm[i], 0, 0, cw / 2, f.f16 != nullptr ? f.f16 : f.f14, MUTED);
      lv_obj_align(x.chip_t[i], LV_ALIGN_LEFT_MID, sc(52), 0);
    }
    label(x.smart_box, tr("Regeling"), 0, y3 - 24 - top, rw2, hf, MUTED);
    const int macts[4] = {CV_SMART, CV_HEAT, CV_COOL, CV_AWAY}, pw4 = (rw2 - 3 * 8) / 4;
    const char *modes[4] = {"Slim", "CV", "Koelen", "Weg"};   // CV = heating only (the status line says Verwarmen)
    for (int i = 0; i < 4; i++) {
      x.mode[i] = text_button_(x.smart_box, i * (pw4 + 8), y3 - top, pw4, ph, macts[i], tr(modes[i]), f);
      lv_obj_set_style_radius(x.mode[i], sc(ph / 2), 0);
    }
    // the price panel: over the right column (solid), tap it to close
    const int bh = y3 + ph - top + 12;
    x.price_box = btn(layer_obj, rx, top - 8, rw2, bh, CV_PRICES);
    lv_obj_set_style_radius(x.price_box, sc(20), 0);
    lv_obj_set_style_bg_color(x.price_box, k(0x111317), 0);
    lv_obj_set_style_bg_grad_dir(x.price_box, LV_GRAD_DIR_NONE, 0);
    lv_obj_set_style_bg_opa(x.price_box, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(x.price_box, 0, 0);
    label(x.price_box, tr("Prijzen nu"), 18, 10, rw2 - 36, hf, MUTED);
    const char *pn[7] = {"Stroom (kWh)", "Gas (m3)", "Warmte airco", "Warmte CV", "COP airco", "Buiten", "Bespaard dit jaar"};
    const int rh = (bh - 38 - 30) / 7, vx = rw2 * 55 / 100;
    for (int i = 0; i < 7; i++) {
      const int py2 = 36 + i * rh;
      label(x.price_box, tr(pn[i]), 18, py2, vx - 24, hf, MUTED);
      x.price_v[i] = label(x.price_box, "-", vx, py2, rw2 - vx - 14, hf, TEXT);
    }
    x.price_best = label(x.price_box, "", 18, 36 + 7 * rh + 2, rw2 - 36, f.f16 != nullptr ? f.f16 : hf, TEXT);
    lv_obj_add_flag(x.price_box, LV_OBJ_FLAG_HIDDEN);
    cv::show();
    return;
  }
  // Thuis 20 / Eco 18 / Uit 7 under the dial (on the remote only when the screen has room for them)
  const int pw = big ? 120 : 64, ph = big ? 44 : 30, gap = big ? 16 : 6, py = top + D + (big ? 14 : 8);
  if (py + ph <= L.hd - 54) {   // above Terug / Thuis (bottom_button: hd - 50)
    const int x0 = cx - (3 * pw + 2 * gap) / 2;
    const int acts[3] = {CV_HOME, CV_ECO, CV_OFF};
    const char *names[3] = {"Thuis 20\xC2\xB0", "Eco 18\xC2\xB0", "Uit 7\xC2\xB0"};
    for (int i = 0; i < 3; i++) {
      lv_obj_t *b = text_button_(layer_obj, x0 + i * (pw + gap), py, pw, ph, acts[i], tr(names[i]), f);
      lv_obj_set_style_radius(b, sc(ph / 2), 0);
    }
  }
  cv::show();
}

// ---- NOIR key test: try the D-pad and OK without TV / HA ------------------------------------------------------
// The same path as normal use (on_key -> driver with debounce -> here), but nothing goes out.
// Grid 3 x 3: the arrows move the cursor, OK counts on the tile. "Suspect" = the same key pressed again
// binnen 120 ms na loslaten (zo snel drukt niemand - dat is dender of een dubbel gelezen druk).
namespace keytest {
struct UiState {
  int cur{4};
  int count_[6]{};                 // ^ v < > OK anders
  int per[128]{};               // presses per key code (to see which key ghosts)
  int ok_op[9]{};
  int suspect{0};
  uint32_t release_ms[128]{}, press_ms[128]{};
  std::string latest{"Druk op een pijl of OK"};
  lv_obj_t *tile[9]{}, *info{nullptr}, *counter{nullptr}, *susp_lbl{nullptr}, *large{nullptr};
  lv_timer_t *flash_obj{nullptr};
  int flash_tile{-1};
};
inline UiState &st_() { static UiState s; return s; }
inline const char *name_lbl(int t) {   // names as used by NOIR (const.py KEYCODES, modules/*.h)
  switch (t) { case 14: return "Op"; case 35: return "Neer"; case 15: return "Links"; case 32: return "Rechts";
               case 34: return "OK"; case 13: return "Terug"; case 3: return "Menu"; case 31: return "Info";
               case 41: return "Home"; case 2: return "Play"; case 5: return "Stop"; case 4: return "Terugspoelen";
               case 11: return "Vooruitspoelen"; case 42: return "Kanaal +"; case 22: return "Kanaal -";
               case 23: return "Rood"; case 25: return "Groen"; case 24: return "Geel"; case 21: return "Blauw";
               case 33: return "Volume +"; case 43: return "Volume -"; case 44: return "Mute"; case 102: return "Aan/uit";
               default: return nullptr; }
}
inline void show() {
  UiState &s = st_();
  if (s.info == nullptr) return;
  for (int i = 0; i < 9; i++) {
    if (s.tile[i] == nullptr) continue;
    const bool sel = i == s.cur;
    lv_obj_set_style_border_color(s.tile[i], k(sel ? 0xBFC2C9 : BORDER), 0);
    lv_obj_set_style_border_opa(s.tile[i], sel ? 230 : 90, 0);
    lv_obj_set_style_border_width(s.tile[i], sel ? 2 : 1, 0);
    lv_label_set_text_fmt(lv_obj_get_child(s.tile[i], -1), "%d", s.ok_op[i]);
  }
  lv_label_set_text(s.info, s.latest.c_str());
  // "overige": the four keys pressed most outside the arrows and OK, e.g. "41x18 31x8"
  std::string top;
  bool done[128]{};
  for (int n = 0; n < 4; n++) {
    int best = 0;
    for (int t = 1; t < 128; t++)
      if (!done[t] && t != 14 && t != 35 && t != 15 && t != 32 && t != 34 && s.per[t] > s.per[best]) best = t;
    if (best == 0 || s.per[best] == 0) break;
    done[best] = true;
    top += (top.empty() ? "" : "  ") + std::to_string(best) + "x" + std::to_string(s.per[best]);
  }
  lv_label_set_text_fmt(s.counter, "Op %d   Neer %d   Links %d   Rechts %d\nOK %d   overige %d\n%s",
                        s.count_[0], s.count_[1], s.count_[2], s.count_[3], s.count_[4], s.count_[5], top.c_str());
  lv_label_set_text_fmt(s.susp_lbl, "Verdacht (dubbel < 120 ms): %d", s.suspect);
  lv_obj_set_style_text_color(s.susp_lbl, k(s.suspect ? 0xF2F3F5 : 0x969AA3), 0);
}
// OK: the tile lights up for 180 ms
inline void flash_obj(int i) {
  UiState &s = st_();
  if (i < 0 || i > 8 || s.tile[i] == nullptr) return;
  if (s.flash_obj != nullptr) { lv_timer_delete(s.flash_obj); s.flash_obj = nullptr; if (s.flash_tile >= 0 && s.tile[s.flash_tile]) lv_obj_remove_state(s.tile[s.flash_tile], LV_STATE_PRESSED); }
  s.flash_tile = i;
  lv_obj_add_state(s.tile[i], LV_STATE_PRESSED);   // the same look as a tap
  s.flash_obj = lv_timer_create([](lv_timer_t *) {
    UiState &z = st_();
    if (z.flash_tile >= 0 && z.tile[z.flash_tile] != nullptr) lv_obj_remove_state(z.tile[z.flash_tile], LV_STATE_PRESSED);
    z.flash_obj = nullptr;
    z.flash_tile = -1;
  }, 180, nullptr);
  lv_timer_set_repeat_count(s.flash_obj, 1);
}
inline void reset() {
  UiState &s = st_();
  for (int &v : s.count_) v = 0;
  for (int &v : s.ok_op) v = 0;
  for (int &v : s.per) v = 0;
  s.suspect = 0;
  s.cur = 4;
  s.latest = "Teller op nul";
  show();
}
// From on_key. true = handled; the menu key (31) stays free to leave.
inline bool key_in(int t, bool is_down) {
  if (t < 1 || t > 127) return false;
  UiState &s = st_();
  const uint32_t now_ms = lv_tick_get();
  if (!is_down) {
    s.release_ms[t] = now_ms;
    const char *n = name_lbl(t);
    char b[64];
    snprintf(b, sizeof(b), "%s%s losgelaten na %u ms", n ? n : "Toets ", n ? "" : std::to_string(t).c_str(), (unsigned) (now_ms - s.press_ms[t]));
    s.latest = b;
    show();
    return true;
  }
  const bool double_hit = s.release_ms[t] != 0 && now_ms - s.release_ms[t] < 120;
  if (double_hit) s.suspect++;
  s.press_ms[t] = now_ms;
  int r = s.cur / 3, c = s.cur % 3;
  switch (t) {
    case 14: s.count_[0]++; r = (r + 2) % 3; break;
    case 35: s.count_[1]++; r = (r + 1) % 3; break;
    case 15: s.count_[2]++; c = (c + 2) % 3; break;
    case 32: s.count_[3]++; c = (c + 1) % 3; break;
    case 34: s.count_[4]++; s.ok_op[s.cur]++; flash_obj(s.cur); break;
    default: s.count_[5]++; s.per[t]++; break;
  }
  s.cur = r * 3 + c;
  char b[64];
  const char *n = name_lbl(t);
  if (n) snprintf(b, sizeof(b), "%s (%d) ingedrukt%s", n, t, double_hit ? "  \xE2\x80\x94 VERDACHT" : "");
  else snprintf(b, sizeof(b), "Toets %d ingedrukt%s", t, double_hit ? "  \xE2\x80\x94 VERDACHT" : "");
  s.latest = b;
  if (s.large != nullptr) {   // the last key large on screen (red-white when suspect)
    lv_label_set_text(s.large, n ? n : std::to_string(t).c_str());
    lv_obj_set_style_text_opa(s.large, 255, 0);
  }
  show();
  return true;
}
}  // namespace knoptest

inline void test_build(lv_obj_t *layer_obj, const Fonts &f) {
  keytest::UiState &s = keytest::st_();
  lv_obj_t *body = body_make(layer_obj, false);
  label(body, "Knoppentest", 0, 0, 150, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  text_button_(body, 150, 0, 66, 30, TEST_RESET, "Reset", f);
  // grid left (3 x 3, 44 px), the last key large on the right
  for (int i = 0; i < 9; i++) {
    lv_obj_t *b = btn(body, (i % 3) * 46, 36 + (i / 3) * 40, 42, 34, -1);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);   // keys only
    lv_obj_t *l = label(b, "0", 0, 0, 38, f.f14, 0xE4E7EC);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
    s.tile[i] = b;
  }
  s.large = label(body, "", 140, 70, 76, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  lv_obj_set_style_text_align(s.large, LV_TEXT_ALIGN_CENTER, 0);
  label(body, "laatste", 140, 100, 76, f.f12, MUTED);
  lv_obj_set_style_text_align(lv_obj_get_child(body, -1), LV_TEXT_ALIGN_CENTER, 0);
  s.info = label(body, "", 0, 156, 216, f.f12, TEXT);
  s.counter = label(body, "", 0, 174, 216, f.f12, MUTED);
  lv_label_set_long_mode(s.counter, LV_LABEL_LONG_MODE_WRAP);
  s.susp_lbl = label(body, "", 0, 228, 216, f.f12, MUTED);
  keytest::show();
}

// ---- NOIR Scènes (2026-11-22) ---------------------------------------------------------------------------------
// Tiles = the scenes from NOIR Builder (name, icon, steps: HA, IR, wait ...) - changed without
// compiling. Always first: the built-in scene "All off" (lamps, TV, speaker and airco off).
static const char *ICO_OFF = "\U000F0425";   // mdi:power
inline void scenes_build(lv_obj_t *layer_obj, const Fonts &f, const ImageSet &bl, JsonArrayConst items) {
  UiState &s = st();
  const int W = lay().full, cols = lay().cols, cw = cell_w(W, cols);
  lv_obj_t *body = s.scenes_body = body_make(layer_obj, true, true);
  label(body, "Sc\xC3\xA8nes", 0, 0, W, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  int n = 0;
  auto slot = [&](int i, int &x, int &y) { x = (i % cols) * (cw + COL_GAP); y = 36 + (i / cols) * 64; };
  int x, y;
  slot(n++, x, y);
  tile(body, "Alles uit", x, y, SCENE_ALL_OFF, nullptr, f, cw, 56, ICO_OFF);
  int i = 0;
  for (JsonObjectConst it : items) {
    if (i >= 30) break;
    const char *name_s = it["label"] | "";
    if (!*name_s && (it["t"] | std::string()) == "text") { i++; continue; }
    const char *icon = it["icon"] | "";
    const void *img_src = noir_beeld(icon, bl);
    const std::string glyph = img_src == nullptr ? mdi_teken(icon) : std::string();
    slot(n++, x, y);
    tile(body, name_s, x, y, SCENE + i, img_src, f, cw, 56, glyph.empty() ? nullptr : glyph.c_str());
    i++;
  }
  if (items.isNull() || items.size() == 0) {
    slot(n, x, y);
    lv_obj_t *h = label(body, "Eigen sc\xC3\xA8nes: configurator \xE2\x86\x92 NOIR \xE2\x86\x92 Sc\xC3\xA8nes.", 0, y + 8, W, f.f12, MUTED);
    lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
  }
}

// ---- NOIR Audio: one speaker in Home Assistant (on/off, sources, volume, subwoofer, now playing) -------------------
// The screen reads audio::d(); module Audio (modules/audio.h) fills it from /states and sends the actions via ha().
namespace audio {
static const int MAX_SOURCES = 6;   // at most 6 source buttons on the Audio screen
// Sources of the speaker: names on the buttons + source values of its media_player (NOIR Builder > Audio).
// Default: the KEF LSX II (simulator).
inline std::vector<std::string> &source_name() { static std::vector<std::string> v{"Wi-Fi", "Bluetooth", "TV", "Optical", "Aux", "USB"}; return v; }
inline std::vector<std::string> &source_id() { static std::vector<std::string> v{"wifi", "bluetooth", "tv", "optical", "analog", "usb"}; return v; }
inline int src_list() { return std::min<int>(MAX_SOURCES, std::min(source_name().size(), source_id().size())); }
inline std::string &speaker_name() { static std::string n{"KEF LSX II"}; return n; }
struct Data {
  std::string speaker_e, muziek, sub_e;    // entities: speaker, player for "now playing", subwoofer level (number.*)
  std::string speaker_state;              // on/off/unavailable
  int src{-1};                       // index in bron_id(), -1 = unknown
  int volume{-1};                     // 0-100
  int sub{0};                         // subwoofer in dB (-10..+10)
  bool sub_known{false};
  std::string sp_state, title, artist;
};
inline Data &d() { static Data x; return x; }
struct Ui {
  lv_obj_t *status{nullptr}, *is_on{nullptr}, *np_title{nullptr}, *np_sub{nullptr}, *np_source{nullptr};
  lv_obj_t *src[MAX_SOURCES]{};
  lv_obj_t *vol_sld{nullptr}, *vol_w{nullptr}, *sub_sld{nullptr}, *sub_w{nullptr};
};
inline Ui &ui() { static Ui u; return u; }
inline std::string sub_text_(int db) { char b[12]; snprintf(b, sizeof(b), db > 0 ? "+%d dB" : "%d dB", db); return b; }
inline bool playing() { return d().sp_state == "playing" || d().sp_state == "paused"; }

// Everything visible from d() (after every poll)
inline void show() {
  Ui &u = ui();
  Data &x = d();
  const bool speaker_on = x.speaker_state == "on" || x.speaker_state == "playing" || x.speaker_state == "paused" || x.speaker_state == "idle";
  if (u.status != nullptr) {
    std::string t = speaker_name() + " \xC2\xB7 ";
    if (x.speaker_state.empty() || x.speaker_state == "unavailable" || x.speaker_state == "unknown") t += tr("niet bereikbaar");
    else if (!speaker_on) t += tr("uit");
    else t += x.src >= 0 && x.src < src_list() ? source_name()[x.src] : tr("aan");
    lv_label_set_text(u.status, t.c_str());
    lv_obj_set_style_border_color(u.is_on, k(speaker_on ? 0xBFC2C9 : BORDER), 0);
    lv_obj_set_style_border_opa(u.is_on, speaker_on ? 220 : 115, 0);
  }
  for (int i = 0; i < src_list(); i++) {
    if (u.src[i] == nullptr) continue;
    const bool sel = speaker_on && i == x.src;
    lv_obj_set_style_border_color(u.src[i], k(sel ? 0xBFC2C9 : BORDER), 0);
    lv_obj_set_style_border_opa(u.src[i], sel ? 230 : 115, 0);
    lv_obj_t *l = lv_obj_get_child(u.src[i], -1);
    if (l != nullptr) lv_obj_set_style_text_opa(l, sel ? 255 : 150, 0);
  }
  if (u.vol_sld != nullptr && !lv_obj_has_state(u.vol_sld, LV_STATE_PRESSED)) {
    lv_slider_set_value(u.vol_sld, std::max(0, x.volume), LV_ANIM_OFF);
    lv_label_set_text(u.vol_w, x.volume < 0 ? "\xE2\x80\x94" : std::to_string(x.volume).c_str());
  }
  if (u.sub_sld != nullptr && !lv_obj_has_state(u.sub_sld, LV_STATE_PRESSED)) {
    lv_slider_set_value(u.sub_sld, x.sub, LV_ANIM_OFF);
    lv_label_set_text(u.sub_w, x.sub_known ? sub_text_(x.sub).c_str() : "\xE2\x80\x94");
  }
  if (u.np_title != nullptr) {
    lv_label_set_text(u.np_title, playing() ? x.title.c_str() : tr("Niets aan het afspelen"));
    lv_label_set_text(u.np_sub, playing() ? x.artist.c_str() : "");
  }
}
// /states rows of speaker, subwoofer and player: [state, bri, volume 0-100, unit, title, artist, ..., source]
inline std::string entities_() {
  std::string e;
  for (const std::string *x : {&d().speaker_e, &d().sub_e, &d().muziek}) if (!x->empty()) { e += *x; e += ","; }
  return e;
}
inline void read_(JsonDocument &doc) {
  Data &x = d();
  if (!x.speaker_e.empty()) {
    JsonArrayConst v = doc[x.speaker_e];
    if (!v.isNull()) {
      x.speaker_state = v[0] | "";
      x.volume = v[2] | -1;
      const std::string src = v[10] | "";
      x.src = -1;
      for (int i = 0; i < src_list(); i++) if (src == source_id()[i]) x.src = i;
    }
  }
  if (!x.sub_e.empty()) {
    JsonArrayConst v = doc[x.sub_e];
    if (!v.isNull()) {
      const char *w = v[0] | "";
      if (*w && strcmp(w, "unavailable") != 0 && strcmp(w, "unknown") != 0) { x.sub = (int) lroundf(atof(w)); x.sub_known = true; }
    }
  }
  if (!x.muziek.empty()) {
    JsonArrayConst v = doc[x.muziek];
    if (!v.isNull()) { x.sp_state = v[0] | ""; x.title = v[4] | ""; x.artist = v[5] | ""; }
  }
  show();
}
// ---- actions of the screen ----
inline void source_select(int i) {
  Data &x = d();
  if (i < 0 || i >= src_list() || x.speaker_e.empty() || !ha()) return;
  x.src = i;
  ha()("media_player.select_source", {{"entity_id", x.speaker_e}, {"source", source_id()[i]}});
  show();
}
inline void toggle_power() {
  Data &x = d();
  if (x.speaker_e.empty() || !ha()) return;
  const bool is_on = x.speaker_state == "off" || x.speaker_state.empty() || x.speaker_state == "standby";
  ha()(is_on ? "media_player.turn_on" : "media_player.turn_off", {{"entity_id", x.speaker_e}});
  x.speaker_state = is_on ? "on" : "off";
  show();
}
}  // namespace audio

// Slider (volume 0-100, subwoofer -10..+10 dB): the value live in the label, to HA on release
inline lv_obj_t *slider_(lv_obj_t *body, int y, const char *name_s, int min, int max, lv_obj_t *&value_lbl, bool sub, const Fonts &f) {
  label(body, name_s, 0, y, 120, f.f12, TEXT2);
  value_lbl = label(body, "\xE2\x80\x94", 136, y, 80, f.f12, MUTED);
  lv_obj_set_style_text_align(value_lbl, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_t *s = lv_slider_create(body);
  lv_obj_set_pos(s, sc(6), sc(y + 22));
  lv_obj_set_size(s, sc(204), sc(6));
  lv_slider_set_range(s, min, max);
  lv_obj_set_style_bg_color(s, k(SURF), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(s, sc(3), LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, k(0xBFC2C9), LV_PART_INDICATOR);
  lv_obj_set_style_radius(s, sc(3), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, k(TEXT), LV_PART_KNOB);
  lv_obj_set_style_pad_all(s, sc(5), LV_PART_KNOB);
  lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB);
  lv_obj_set_ext_click_area(s, sc(14));
  if (sub) lv_slider_set_mode(s, LV_SLIDER_MODE_SYMMETRICAL);
  auto cb = [](lv_event_t *e) {
    lv_obj_t *o = (lv_obj_t *) lv_event_get_target(e);
    const bool is_sub = lv_event_get_user_data(e) != nullptr;
    const int v = lv_slider_get_value(o);
    audio::Ui &u = audio::ui();
    if (is_sub) lv_label_set_text(u.sub_w, audio::sub_text_(v).c_str());
    else lv_label_set_text(u.vol_w, std::to_string(v).c_str());
    if (lv_event_get_code(e) != LV_EVENT_RELEASED) return;
    audio::Data &x = audio::d();
    if (is_sub) {
      x.sub = v; x.sub_known = true;
      if (!x.sub_e.empty() && ha()) ha()("number.set_value", {{"entity_id", x.sub_e}, {"value", std::to_string(v)}});
    }
    else {
      x.volume = v;
      char lv[12]; snprintf(lv, sizeof(lv), "%.2f", v / 100.0f);
      if (!x.speaker_e.empty() && ha()) ha()("media_player.volume_set", {{"entity_id", x.speaker_e}, {"volume_level", lv}});
    }
  };
  // only these two: with LV_EVENT_ALL setting the label would redraw on every draw event (endless loop)
  lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, sub ? (void *) 1 : nullptr);
  lv_obj_add_event_cb(s, cb, LV_EVENT_RELEASED, sub ? (void *) 1 : nullptr);
  return s;
}
static const char *ICO_NOTE = "\U000F0388";

// NOIR Audio: speaker status + on/off, "now playing" (tap = play/pause), sources, volume and subwoofer
inline void audio_build(lv_obj_t *layer_obj, const Fonts &f) {
  UiState &s = st();
  audio::Ui &u = audio::ui();
  lv_obj_t *body = s.audio_body = body_make(layer_obj, true);
  label(body, "Audio", 0, 0, 150, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  u.status = label(body, "", 0, 26, 160, f.f12, MUTED);
  u.is_on = icon_button_(body, 164, 0, 52, 34, AUDIO_POWER, ICO_POWER, f);
  // Nu speelt
  lv_obj_t *np = btn(body, 0, 48, 216, 76, AUDIO_NOW);
  if (f.ico != nullptr) {
    lv_obj_t *i = lv_label_create(np);
    lv_label_set_text(i, ICO_NOTE);
    lv_obj_set_style_text_font(i, f.ico, 0);
    lv_obj_set_style_text_color(i, k(TEXT2), 0);
    lv_obj_set_pos(i, sc(26), sc(27));
  }
  u.np_source = label(np, "MUZIEK", 76, 9, 80, f.f12, TEXT2);
  u.np_title = label(np, "", 76, 25, 130, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
  u.np_sub = label(np, "", 76, 45, 130, f.f12, MUTED);
  // Ingang
  label(body, "Ingang", 0, 136, 120, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
  const int bw = (216 - 2 * 6) / 3;
  for (int i = 0; i < audio::MAX_SOURCES; i++) u.src[i] = nullptr;
  for (int i = 0; i < audio::src_list(); i++)
    u.src[i] = text_button_(body, (i % 3) * (bw + 6), 158 + (i / 3) * 38, bw, 32, AUDIO_SOURCE + i, audio::source_name()[i].c_str(), f);
  // Niveau
  label(body, "Niveau", 0, 242, 120, f.f14 != nullptr ? f.f14 : f.f12, TEXT);
  u.vol_sld = slider_(body, 266, "Volume", 0, 100, u.vol_w, false, f);
  u.sub_sld = slider_(body, 310, "Subwoofer", -10, 10, u.sub_w, true, f);
  lv_obj_t *h = label(body, "Volumetoetsen op de remote regelen deze speaker.", 0, 352, 216, f.f12, MUTED);
  lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
  audio::show();
}

// ---- Skin (Settings): colours + corner radius. The firmware keeps the choice (opslaan -> flash). ----------------------
inline std::function<void(int)> &save_skin() { static std::function<void(int)> f; return f; }   // skin number
inline void rebuild_all();
inline void theme_colors_() {
  Theme &t = theme();
  const int n = std::max(0, std::min(CUSTOM, t.skin));
  t.bg = SKIN_COLOR[n][0]; t.surf = SKIN_COLOR[n][1]; t.text = SKIN_COLOR[n][2]; t.accent = SKIN_COLOR[n][3];
  if (n == CUSTOM && pics::accent() != 0) t.accent = pics::accent() & 0xFFFFFF;   // skin Custom: your accent (NOIR Builder > Look)
}
// At start (saved value) - before bouwen()
inline void theme_load(int skin) {
  Theme &t = theme();
  t.skin = std::max(0, std::min(CUSTOM, skin));
  t.radius = SKIN_RADIUS[t.skin];
  theme_colors_();
}
inline void skin_choose(int nr) {
  theme_load(nr);
  if (save_skin()) save_skin()(theme().skin);
  rebuild_all();
}

// Choice list (Settings > Skin): LVGL is built without lv_dropdown, so our own list of buttons over the screen
// (lv_layer_top), in NOIR style.
struct Choice { lv_obj_t *over{nullptr}; };
inline Choice &choice() { static Choice k; return k; }
inline void choice_close() {
  Choice &ch = choice();
  if (ch.over != nullptr) { lv_obj_delete_async(ch.over); ch.over = nullptr; }
}
inline void choice_picked_(lv_event_t *e) {
  const int v = (int) (intptr_t) lv_event_get_user_data(e);
  choice_close();
  if (v >= 0 && v != theme().skin) skin_choose(v);   // v < 0: background = cancel
}
inline void choice_open_(lv_event_t *e) {
  (void) e;
  Choice &ch = choice();
  if (ch.over != nullptr) return;
  const Fonts &f = st().fonts;
  const char *const *name_list = SKIN_NAMES;
  const int n = SKINS + (pics::own_look() ? 1 : 0), chosen = theme().skin;   // "Eigen / Custom" once the Builder set a look
  ch.over = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(ch.over);
  lv_obj_set_size(ch.over, lay().w, lay().h);
  lv_obj_set_style_bg_color(ch.over, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(ch.over, 175, 0);
  lv_obj_add_flag(ch.over, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(ch.over, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(ch.over, choice_picked_, LV_EVENT_CLICKED, (void *) (intptr_t) -1);
  const int h = 16 + 22 + n * 42 + 8;
  lv_obj_t *m = lv_obj_create(ch.over);
  lv_obj_set_size(m, sc(208), sc(h));
  lv_obj_align(m, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_bg_color(m, k(SURF), 0);
  lv_obj_set_style_bg_opa(m, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(m, rnd(16), 0);
  lv_obj_set_style_border_width(m, 1, 0);
  lv_obj_set_style_border_color(m, k(BORDER), 0);
  lv_obj_set_style_border_opa(m, LV_OPA_60, 0);
  lv_obj_set_style_pad_all(m, 0, 0);
  lv_obj_set_style_shadow_width(m, 0, 0);
  lv_obj_remove_flag(m, LV_OBJ_FLAG_SCROLLABLE);
  label(m, "Skin", 14, 12, 180, f.f12, MUTED);
  for (int i = 0; i < n; i++) {
    lv_obj_t *b = btn(m, 8, 34 + i * 42, 192, 36, -1);
    lv_obj_add_event_cb(b, choice_picked_, LV_EVENT_CLICKED, (void *) (intptr_t) i);
    lv_obj_t *l = label(b, name_list[i], 12, 0, 168, f.f12, 0xE4E7EC);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, sc(12), 0);
    if (i == chosen) {   // huidige keuze: lichte rand
      lv_obj_set_style_border_color(b, k(0xBFC2C9), 0);
      lv_obj_set_style_border_opa(b, 200, 0);
    }
  }
}
// Button "Name  v" that opens the choice list (instead of a dropdown)
inline lv_obj_t *choice_list_(lv_obj_t *body, int y, const Fonts &f) {
  lv_obj_t *b = btn(body, 0, y, 216, 34, -1);
  lv_obj_add_event_cb(b, choice_open_, LV_EVENT_CLICKED, nullptr);
  const char *name_s = SKIN_NAMES[theme().skin];
  lv_obj_t *l = label(b, name_s, 12, 0, 170, f.f12, TEXT);
  lv_obj_align(l, LV_ALIGN_LEFT_MID, sc(12), 0);
  if (f.ico != nullptr) {
    lv_obj_t *p = lv_label_create(b);
    lv_label_set_text(p, "\U000F0140");   // mdi:chevron-down
    lv_obj_set_style_text_font(p, f.ico, 0);
    lv_obj_set_style_text_color(p, k(MUTED), 0);
    lv_obj_align(p, LV_ALIGN_RIGHT_MID, sc(-10), 0);
  }
  return b;
}
inline void btn_text_(lv_obj_t *b, const char *t, const Fonts &f) {
  lv_obj_t *l = label(b, t, 0, 0, dp(lv_obj_get_style_width(b, LV_PART_MAIN)) - 10, f.f12, 0xE4E7EC);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(l);
}
// Settings: "IP 192.168.1.23" (from the firmware every second; "" = no Wi-Fi)
inline void ip_show(const std::string &ip) {
  UiState &s = st();
  s.ip = ip;
  if (s.ip_lbl == nullptr) return;
  const std::string t = ip.empty() ? std::string("IP \xE2\x80\x94 ") + tr("geen wifi") : "IP " + ip;
  if (t != lv_label_get_text(s.ip_lbl)) lv_label_set_text(s.ip_lbl, t.c_str());
}
inline void settings_build(lv_obj_t *layer_obj, const Fonts &f) {
  // NOIR Remote: only what matters - mode, skin, Wi-Fi
  lv_obj_t *body = body_make(layer_obj, ir_via() >= 0);   // with the infrared choice it is longer: it scrolls
  label(body, "Instellingen", 0, 0, 216, f.f20 != nullptr ? f.f20 : f.f16, TEXT);
  label(body, "Modus", 0, 34, 216, f.f12, MUTED);
  auto mode = [&](int x, int actie, const char *name_s, bool is_on) {
    lv_obj_t *b = btn(body, x, 52, 104, 40, actie);
    btn_text_(b, name_s, f);
    if (is_on) { lv_obj_set_style_border_color(b, k(0xBFC2C9), 0); lv_obj_set_style_border_opa(b, 230, 0); }
  };
  mode(0, SET_FULL, "Full", !eco_mode());
  mode(112, SET_ECO, "Eco", eco_mode());
  int y = 218;
  label(body, "Skin", 0, 104, 216, f.f12, MUTED);
  choice_list_(body, 122, f);
  btn_text_(btn(body, 0, 170, 104, 40, SET_WIFI), "Wi-Fi", f);
  btn_text_(btn(body, 112, 170, 104, 40, KEYTEST), "Knoppentest", f);
  // the device's address on your network (no need to look it up in the router)
  if (ir_via() >= 0) {   // who sends the TV's infrared (also in the NOIR Builder > TV); one only - both at once garbles it
    label(body, "TV-infrarood", 0, 218, 216, f.f12, MUTED);
    lv_obj_t *r = btn(body, 0, 236, 104, 40, SET_IR_REMOTE);
    btn_text_(r, "Remote", f);
    lv_obj_t *d = btn(body, 112, 236, 104, 40, SET_IR_DOCK);
    btn_text_(d, "Dock", f);
    lv_obj_t *on = ir_via() == 1 ? d : r;
    lv_obj_set_style_border_color(on, k(0xBFC2C9), 0);
    lv_obj_set_style_border_opa(on, 230, 0);
    y = 284;
  }
  st().ip_lbl = label(body, "", 0, y, 216, f.f12, MUTED);
  ip_show(st().ip);
}

// Lagen over page_home bouwen (eenmalig). home = page_home->obj.
inline void build_all(lv_obj_t *home, const Fonts &f, const ImageSet &bl, JsonArrayConst home_items = JsonArrayConst()) {
  UiState &s = st();
  if (s.toast_font == nullptr) s.toast_font = f.f14;
  if (s.layer_obj != nullptr || home == nullptr) return;
  s.home = home;
  s.fonts = f;
  s.images = bl;
  s.layer_obj = layer_make(home, bl);
  home_build(s.layer_obj, f, bl, home_items);
  if (!lay().big) {   // big screens: Home needs no Back / Home - the tiles get the room
    bottom_button(s.layer_obj, ICO_BACK, "Terug", 12, BACK, f);
    bottom_button(s.layer_obj, ICO_HOME, "Thuis", 124, HOME, f);
  }
  s.tv = layer_make(home, bl);
  tv_build(s.tv, f, bl);
  s.light = layer_make(home, bl);
  lights_build(s.light, f);
  bottom_button(s.light, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.light, ICO_HOME, "Thuis", 124, HOME, f);
  s.airco = layer_make(home, bl);
  airco_build(s.airco, f);
  bottom_button(s.airco, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.airco, ICO_HOME, "Thuis", 124, HOME, f);
  s.scenes = layer_make(home, bl);
  scenes_build(s.scenes, f, bl, s.scenes_items ? s.scenes_items() : JsonArrayConst());
  bottom_button(s.scenes, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.scenes, ICO_HOME, "Thuis", 124, HOME, f);
  s.audio = layer_make(home, bl);
  audio_build(s.audio, f);
  bottom_button(s.audio, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.audio, ICO_HOME, "Thuis", 124, HOME, f);
  s.test = layer_make(home, bl);
  test_build(s.test, f);
  bottom_button(s.test, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.test, ICO_HOME, "Thuis", 124, HOME, f);
  s.mouse = layer_make(home, bl);
  mouse_build(s.mouse, f);
  bottom_button(s.mouse, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.mouse, ICO_HOME, "Thuis", 124, HOME, f);
  s.tvnow = layer_make(home, bl);
  tvnow_build(s.tvnow, f);
  bottom_button(s.tvnow, ICO_BACK, "Terug", 12, BACK, f);   // one step back (IPTV: list -> lists -> your channels), then the sources
  iptv::d().home_btn = bottom_button(s.tvnow, ICO_HOME, "Thuis", 124, HOME, f);
  iptv::d().lists_btn = bottom_button(s.tvnow, nullptr, "Lijsten", 124, IPTV_LISTS, f);   // instead of Thuis on the IPTV source
  lv_obj_add_flag(iptv::d().lists_btn, LV_OBJ_FLAG_HIDDEN);
  s.vacuum = layer_make(home, bl);
  vacuum_build(s.vacuum, f);
  bottom_button(s.vacuum, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.vacuum, ICO_HOME, "Thuis", 124, HOME, f);
  s.music = layer_make(home, bl);
  music_build(s.music, f);
  bottom_button(s.music, ICO_BACK, "Terug", 12, BACK, f);
  if (lay().big) bottom_button(s.music, ICO_HOME, "Thuis", 124, HOME, f);
  else bottom_button(s.music, "\U000F075A", "Lijsten", 124, MUS_LIST, f);   // the remote: the list page (playlists, radio, albums, search); Back = Home
  s.cv = layer_make(home, bl);
  cv_build(s.cv, f);
  bottom_button(s.cv, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.cv, ICO_HOME, "Thuis", 124, HOME, f);
  s.cal = layer_make(home, bl);
  calendar_build(s.cal, f);
  bottom_button(s.cal, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.cal, ICO_HOME, "Thuis", 124, HOME, f);
  s.keys = layer_make(home, bl);
  keys_build(s.keys, f);
  bottom_button(s.keys, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.keys, ICO_HOME, "Thuis", 124, HOME, f);
  s.settings = layer_make(home, bl);
  settings_build(s.settings, f);
  bottom_button(s.settings, ICO_BACK, "Terug", 12, BACK, f);
  bottom_button(s.settings, ICO_HOME, "Thuis", 124, HOME, f);
  topbar_make(s.layer_obj, f);
}

// New configuration: rebuild the Home tiles (status bar and Back / Home stay)
inline void body_replace_(lv_obj_t *layer_obj, lv_obj_t *&body, const std::function<void()> &make) {
  if (layer_obj == nullptr) return;
  if (body != nullptr) { lv_obj_delete(body); body = nullptr; }
  make();
  lv_obj_move_background(body);
  // the wallpaper stays at the bottom
  for (uint32_t c = 0; c < lv_obj_get_child_count(layer_obj); c++)
    if (lv_obj_check_type(lv_obj_get_child(layer_obj, c), &lv_image_class)) { lv_obj_move_background(lv_obj_get_child(layer_obj, c)); break; }
}
inline void home_rebuild(JsonArrayConst items) {
  UiState &s = st();
  body_replace_(s.layer_obj, s.home_body, [&]() { home_build(s.layer_obj, s.fonts, s.images, items); });
}
// Nieuwe scènes (configurator): NOIR Scènes opnieuw
inline void scenes_rebuild() {
  UiState &s = st();
  body_replace_(s.scenes, s.scenes_body, [&]() { scenes_build(s.scenes, s.fonts, s.images, s.scenes_items ? s.scenes_items() : JsonArrayConst()); });
}
// Nieuwe lijsten of laatst gestart: NOIR Netflix opnieuw (detail: nf_detail_tonen)
inline void show_screen(int cur_screen);
// Nieuwe lampenlijst (configurator): NOIR Verlichting opnieuw
inline void lights_rebuild() {
  UiState &s = st();
  for (Lamp &l : lamps()) l.lbl = nullptr;
  body_replace_(s.light, s.lights_body, [&]() { lights_build(s.light, s.fonts); });
}

inline lv_obj_t *layer_of(int cur_screen) {
  UiState &s = st();
  return cur_screen == S_TV ? s.tv : cur_screen == S_LIGHTS ? s.light : cur_screen == S_SETTINGS ? s.settings : cur_screen == S_AIRCO ? s.airco : cur_screen == S_TEST ? s.test : cur_screen == S_SCENES ? s.scenes : cur_screen == S_AUDIO ? s.audio : cur_screen == S_MOUSE ? s.mouse : cur_screen == S_KEYS ? s.keys : cur_screen == S_VACUUM ? s.vacuum : cur_screen == S_TVNOW ? s.tvnow : cur_screen == S_CAL ? s.cal : cur_screen == S_MUSIC ? s.music : cur_screen == S_CV ? s.cv : s.layer_obj;
}

// Show one screen (hide the others); the status bar moves along
inline void show_screen(int cur_screen) {
  UiState &s = st();
  if (s.layer_obj == nullptr) return;
  if (cur_screen != S_LIGHTS) dimmer_close();
  if (cur_screen != S_CAL) calv::close();
  s.cur_screen = cur_screen;
  s.visible = true;
  for (int i = 0; i < S_COUNT; i++) {
    lv_obj_t *l = layer_of(i);
    if (l == nullptr) continue;
    if (i == cur_screen) { lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(l); }
    else lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
  }
  if (s.topbar != nullptr) { lv_obj_set_parent(s.topbar, layer_of(cur_screen)); lv_obj_move_foreground(s.topbar); }
  if (cur_screen == S_LIGHTS) lights_http::soon(lv_tick_get(), 0);   // fetch the real state at once
}
inline bool at_lights() { return st().visible && st().cur_screen == S_LIGHTS; }

// NOIR on (last shown screen) or hidden (display off)
inline void show_page(bool an) {
  UiState &s = st();
  if (s.layer_obj == nullptr) return;
  if (an) { show_screen(s.cur_screen); return; }
  s.visible = false;
  dimmer_close();
  for (int i = 0; i < S_COUNT; i++) if (layer_of(i) != nullptr) lv_obj_add_flag(layer_of(i), LV_OBJ_FLAG_HIDDEN);
}

// Skin or language changed: every layer again (after the running event - the choice list that reported it is
// deleted itself)
inline void rebuild_all() {
  static bool planned = false;
  if (planned || st().layer_obj == nullptr) return;
  planned = true;
  lv_async_call([](void *) {
    planned = false;
    UiState &s = st();
    if (s.layer_obj == nullptr || s.home == nullptr) return;
    theme_colors_();
    dimmer_close();
    choice_close();
    const bool vis = s.visible;
    const int cur_screen = s.cur_screen;
    lv_obj_t *gone[] = {s.layer_obj, s.tv, s.light, s.settings, s.airco, s.test, s.scenes, s.audio, s.mouse, s.keys, s.vacuum, s.tvnow, s.cal, s.music, s.cv};
    for (lv_obj_t *o : gone) if (o != nullptr) lv_obj_delete(o);   // the status bar hangs on one of them
    s.layer_obj = s.tv = s.light = s.settings = s.airco = s.test = s.scenes = s.scenes_body = s.audio = s.audio_body = s.mouse = s.keys = s.vacuum = s.tvnow = s.tvnow_body = s.tvnow_status = s.cal = s.music = s.cv = nullptr;
    calv::ui() = calv::Ui();
    mus::ui() = mus::Ui();
    cv::ui() = cv::Ui();
    vac::ui() = vac::Ui();
    keys::kb().wheel = keys::kb().typed = nullptr;
    audio::ui() = audio::Ui();
    for (auto &t : keytest::st_().tile) t = nullptr;
    keytest::st_().info = nullptr;
    airco::ui() = airco::Ui();
    s.big_clock = nullptr;
    s.clock_date = nullptr;
    s.ip_lbl = nullptr;
    s.topbar = s.clock = s.batt_txt = s.batt_fill = s.ha_dot = s.tv_status = s.home_body = s.lights_body = nullptr;
    for (Lamp &l : lamps()) l.lbl = nullptr;
    build_all(s.home, s.fonts, s.images, s.items ? s.items() : JsonArrayConst());
    tv_status(s.tv_state, s.tv_src);
    s.cur_screen = cur_screen;
    if (vis) show_screen(cur_screen);
  }, nullptr);
}

// TV status from HA (the media_player's state, attribute source) on the TV screen
inline void tv_status(const std::string &state, const std::string &src) {
  UiState &s = st();
  s.tv_state = state;
  if (!src.empty() || state == "off") s.tv_src = src;
  std::string t;
  if (state == "off") t = std::string("\xE2\x97\x8F ") + tr("Uit");
  else if (state.empty() || state == "unknown" || state == "unavailable") t = std::string("\xE2\x97\x8F ") + tr("Niet bereikbaar");
  else { t = std::string("\xE2\x97\x8F ") + tr("Aan"); if (!src.empty()) t += " \xC2\xB7 " + src; }
  for (lv_obj_t *l : {s.tv_status, s.tvnow_status})
    if (l != nullptr && t != lv_label_get_text(l)) lv_label_set_text(l, t.c_str());
}
inline bool tv_aan() { return st().tv_state == "on" || st().tv_state == "playing" || st().tv_state == "paused" || st().tv_state == "idle"; }

// Update the status bar (every second from the firmware). pct < 0 = unknown.
// rssi: Wi-Fi signal in dBm, 0 = no Wi-Fi (bars dim, the first red)
inline void status(int uu, int mm, int pct, bool charging, bool ha, int rssi = -50) {
  UiState &s = st();
  if (s.topbar == nullptr || !s.visible) return;
  char t[16];
  if (uu >= 0) snprintf(t, sizeof(t), "%02d:%02d", uu, mm); else snprintf(t, sizeof(t), "--:--");
  snprintf(s.time_txt, sizeof(s.time_txt), "%s", t);
  if (strcmp(lv_label_get_text(s.clock), t) != 0) lv_label_set_text(s.clock, t);
  if (s.big_clock != nullptr && strcmp(lv_label_get_text(s.big_clock), t) != 0) lv_label_set_text(s.big_clock, t);
  if (pct >= 0) snprintf(t, sizeof(t), "%d%%", pct); else t[0] = 0;
  if (strcmp(lv_label_get_text(s.batt_txt), t) != 0) lv_label_set_text(s.batt_txt, t);
  const int w = pct < 0 ? 0 : 1 + (pct * 18 + 50) / 100;   // 19 px = vol
  lv_obj_set_width(s.batt_fill, sc(w));
  lv_obj_set_style_bg_color(s.batt_fill, k(charging ? 0xF2F3F5 : BATT_F), 0);
  lv_obj_set_style_bg_opa(s.ha_dot, ha ? 220 : 45, 0);
  // calm bars: a running average of the signal (once a second); odd readings (below -100 dBm - the Wi-Fi chip of
  // the wall panel sometimes reports one) are left out. No Wi-Fi (0) shows at once.
  static float avg = 0;
  if (rssi >= 0) avg = 0;
  else if (rssi > -100) avg = avg == 0 ? rssi : avg * 0.85f + rssi * 0.15f;
  const int r = (int) lroundf(avg);
  const int n = rssi >= 0 || avg == 0 ? 0 : r >= -55 ? 4 : r >= -65 ? 3 : r >= -75 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    if (s.wifi[i] == nullptr) continue;
    lv_obj_set_style_bg_color(s.wifi[i], k(n == 0 && i == 0 ? 0xE5484D : STAT), 0);
    lv_obj_set_style_bg_opa(s.wifi[i], n == 0 ? (i == 0 ? 230 : 45) : (i < n ? 220 : 45), 0);
  }
}

// Short message at the top (goes by itself after ms). Its own label on lv_layer_top - the firmware's pill
// belongs to the follow mode and does not go by itself.
// ---- Charging screen: shown when the charger goes in (module Power). A calm overlay: the clock, an arc that fills
// with the battery %, "Opladen · 34%" (or "Vol"). A tap or a key closes it; it also goes when the charger comes out.
struct Charge { lv_obj_t *over{nullptr}, *clock{nullptr}, *arc{nullptr}, *pct{nullptr}, *text{nullptr}; };
inline Charge &charge() { static Charge c; return c; }
inline bool charge_open() { return charge().over != nullptr; }
// true while the charger is in (module Power): the charging screen stays, a tap or a key does not close it
inline bool &charge_lock() { static bool b = false; return b; }
inline void charge_hide() {
  Charge &c = charge();
  if (c.arc != nullptr) lv_anim_delete(c.arc, nullptr);
  if (c.over != nullptr) lv_obj_delete_async(c.over);
  c = Charge();
}
inline void charge_update(int pct) {
  Charge &c = charge();
  if (c.over == nullptr) return;
  const int p = std::max(0, std::min(100, pct));
  lv_arc_set_value(c.arc, p);
  // charging: the ring breathes (current is going in); full: it stands still
  const bool pulse = p < 99, pulsing = lv_anim_get(c.arc, nullptr) != nullptr;
  if (pulse && !pulsing) {
    lv_anim_t an;
    lv_anim_init(&an);
    lv_anim_set_var(&an, c.arc);
    lv_anim_set_values(&an, 90, 255);
    lv_anim_set_duration(&an, 900);
    lv_anim_set_reverse_duration(&an, 900);
    lv_anim_set_repeat_count(&an, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_exec_cb(&an, [](void *o, int32_t v) { lv_obj_set_style_arc_opa((lv_obj_t *) o, (lv_opa_t) v, LV_PART_INDICATOR); });
    lv_anim_start(&an);
  } else if (!pulse && pulsing) {
    lv_anim_delete(c.arc, nullptr);
    lv_obj_set_style_arc_opa(c.arc, LV_OPA_COVER, LV_PART_INDICATOR);
  }
  lv_label_set_text_fmt(c.pct, "%d", p);   // the large font has digits only; the % is in the line below
  std::string t = p >= 99 ? std::string(tr("Vol")) : std::string(tr("Opladen")) + " \xC2\xB7 " + std::to_string(p) + "%";
  lv_label_set_text(c.text, t.c_str());
  if (st().clock != nullptr) lv_label_set_text(c.clock, lv_label_get_text(st().clock));
}
inline void charge_show(int pct) {
  Charge &c = charge();
  const Fonts &f = st().fonts;
  if (c.over == nullptr) {
    c.over = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(c.over);
    lv_obj_set_size(c.over, lay().w, lay().h);
    lv_obj_set_style_bg_color(c.over, k(BG), 0);
    lv_obj_set_style_bg_opa(c.over, LV_OPA_COVER, 0);
    lv_obj_add_flag(c.over, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(c.over, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(c.over, [](lv_event_t *) { if (!charge_lock()) charge_hide(); }, LV_EVENT_CLICKED, nullptr);
    const int x = panel_x(), y = (lay().hd - 320) / 2;   // the 240 x 320 design, in the middle of any screen
    c.clock = label(c.over, "--:--", x + 20, y + 28, 200, f.f20 != nullptr ? f.f20 : f.f16, MUTED);
    lv_obj_set_style_text_align(c.clock, LV_TEXT_ALIGN_CENTER, 0);
    c.arc = lv_arc_create(c.over);
    lv_obj_set_size(c.arc, sc(150), sc(150));
    lv_obj_set_pos(c.arc, sc(x + 45), sc(y + 74));
    lv_arc_set_bg_angles(c.arc, 135, 45);
    lv_arc_set_range(c.arc, 0, 100);
    lv_obj_remove_style(c.arc, nullptr, LV_PART_KNOB);
    lv_obj_remove_flag(c.arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(c.arc, sc(5), LV_PART_MAIN);
    lv_obj_set_style_arc_color(c.arc, k(BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_width(c.arc, sc(6), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(c.arc, k(0xBFC2C9), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(c.arc, true, LV_PART_INDICATOR);
    const lv_font_t *big = f.large != nullptr ? f.large : f.f20;
    c.pct = label(c.over, "", x + 45, y + 74 + (150 - dp(lv_font_get_line_height(big))) / 2, 150, big, TEXT);
    lv_obj_set_style_text_align(c.pct, LV_TEXT_ALIGN_CENTER, 0);
    c.text = label(c.over, "", x + 20, y + 240, 200, f.f16, TEXT2);
    lv_obj_set_style_text_align(c.text, LV_TEXT_ALIGN_CENTER, 0);
  }
  charge_update(pct);
  lv_obj_move_foreground(c.over);
}

inline void toast(const char *text_s, uint32_t ms = 1500) {
  static lv_obj_t *t = nullptr;
  static lv_timer_t *gone = nullptr;
  if (t == nullptr) {
    t = lv_label_create(lv_layer_top());
    lv_obj_add_flag(t, LV_OBJ_FLAG_USER_4);
    lv_obj_set_style_bg_opa(t, 240, 0);
    if (st().toast_font != nullptr) lv_obj_set_style_text_font(t, st().toast_font, 0);
    lv_obj_set_style_radius(t, sc(14), 0);
    lv_obj_set_style_border_width(t, 1, 0);
    lv_obj_set_style_border_color(t, k(BORDER_P), 0);
    lv_obj_set_style_pad_hor(t, sc(16), 0);
    lv_obj_set_style_pad_ver(t, sc(8), 0);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, sc(6));
    lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_obj_set_style_bg_color(t, k(SURF), 0);   // the skin may have changed meanwhile
  lv_obj_set_style_text_color(t, k(TEXT), 0);
  lv_obj_set_style_border_color(t, k(BORDER_P), 0);
  lv_label_set_text(t, tr(text_s));
  lv_obj_remove_flag(t, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(t);
  if (gone != nullptr) lv_timer_delete(gone);
  gone = lv_timer_create([](lv_timer_t *) { lv_obj_add_flag(t, LV_OBJ_FLAG_HIDDEN); gone = nullptr; }, ms, nullptr);
  lv_timer_set_repeat_count(gone, 1);
}

// ---- HA-aanroep en ingedrukt-houden (gedeeld door KEF en TV) ---------------------------------------------------
// HA-aanroep van de firmware (tk_cfg->ha_aufruf: via wifi, Bluetooth-link of dock, met wachtrij na het wekken)
inline std::function<void(const std::string &, Data)> &ha() {
  static std::function<void(const std::string &, Data)> z;
  return z;
}
struct Hold { int key_in{0}; int n{0}; uint32_t since{0}; std::function<void()> f; };
inline Hold &hold() { static Hold h; return h; }
static const uint32_t REPEAT_MS = 300;
static const int REPEAT_MAX = 30;
inline void hold_start(int key_in, std::function<void()> f) { Hold &h = hold(); h.key_in = key_in; h.n = 0; h.since = 0; h.f = std::move(f); }
inline void hold_release(int key_in) { if (hold().key_in == key_in) hold().key_in = 0; }
// Every ~100 ms from the firmware (interval): holding a key repeats
inline void repeat_tick(uint32_t now_ms) {
  Hold &h = hold();
  if (h.key_in == 0) { h.since = 0; return; }
  if (h.since == 0) { h.since = now_ms; return; }
  if (now_ms - h.since < REPEAT_MS) return;
  h.since = now_ms;
  if (++h.n > REPEAT_MAX) { h.key_in = 0; return; }   // the release never arrived
  if (h.f) h.f();
}

// ---- Speaker: hardware volume keys on every screen -------------------------------------------------------------
namespace speaker_e {

static const int T_LOUDER = 33, T_QUIETER = 43, T_MUTE = 44;
using noir::Data;

inline std::string &entity_ref() { static std::string e; return e; }
inline std::function<void(const std::string &, Data)> &sender() { return noir::ha(); }
inline std::function<void(const char *)> &notice() { static std::function<void(const char *)> m; return m; }

inline bool is_volume(int t) { return t == T_LOUDER || t == T_QUIETER || t == T_MUTE; }
inline bool actief() { return !entity_ref().empty() && sender() != nullptr; }

inline void send_(int key_in) {
  const char *svc = key_in == T_LOUDER ? "media_player.volume_up" : key_in == T_QUIETER ? "media_player.volume_down" : nullptr;
  if (svc != nullptr) sender()(svc, {{"entity_id", entity_ref()}});
}

// From on_key, before everything: true = handled (nothing else gets the key)
inline bool key_in(int t, bool is_down) {
  if (!actief() || !is_volume(t)) return false;
  if (!is_down) { hold_release(t); return true; }
  if (t == T_MUTE) {
    // Toggle mute. The remote does not know the speaker's real mute state: it switches between
    // is_volume_muted true/false itself (HA converts the text "true"/"false").
    static bool muted = false;
    muted = !muted;
    sender()("media_player.volume_mute", {{"entity_id", entity_ref()}, {"is_volume_muted", muted ? "true" : "false"}});
    if (notice()) notice()(muted ? "Gedempt" : "Geluid aan");
    return true;
  }
  send_(t);
  hold_start(t, [t]() { send_(t); });
  return true;
}
// old name (interval in the YAML)
inline void repeat_tick(uint32_t now_ms) { noir::repeat_tick(now_ms); }

}  // namespace kef

// ---- TV: the TV's media_player in Home Assistant (module Tv sets it) -----------------------------------------------
namespace tv {
inline std::string &entity_ref() { static std::string e; return e; }
}  // namespace tv
}  // namespace noir
