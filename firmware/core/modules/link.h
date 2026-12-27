#pragma once
// Link: a remote in Eco mode talks to Home Assistant through the NOIR Dock over ESP-NOW, with its Wi-Fi off.
//
// Why: Wi-Fi is what empties the battery. ESP-NOW needs no connection - a packet goes the moment the remote wants it.
// The dock (always on Wi-Fi, firmware/core/dock_bridge.h) passes everything on:
//   actions  remote -> dock -> Home Assistant action (lights, scenes, the speaker - everything ha() sends)
//   GET      remote -> dock -> the same NOIR Remote URL (states, configuration, pictures) -> the answer back in chunks
// The answer comes in chunks of up to ~1.4 kB; the remote confirms each one (K), the dock sends the next on that.
//
// When Wi-Fi is on anyway (Full mode, charging in the dock, no dock known, or the dock did not answer) everything
// goes over Wi-Fi as before. Wi-Fi goes off again in Eco mode when the dock answers and it is not charging.
//
// Packets (both ways): 'N' 'L' type | token (4, big endian) | body. The token is the one of the dock link (core.h).
//   A  remote -> dock   {"s": "light.toggle", "d": {"entity_id": "light.x"}}
//   G  remote -> dock   id (2) | URL
//   K  remote -> dock   id (2) | chunk (2)
//   R  dock -> remote   id (2) | chunk (2) | last (1) | HTTP status (2) | data
#include "core.h"
#include "power.h"   // power::quiet_ch, sleep_idle
#if defined(USE_ESPNOW)
#include "esp_now.h"
#include "freertos/semphr.h"
#include "esphome/components/wifi/wifi_component.h"
#endif

namespace noirapp {
namespace link {

static const uint8_t T_ACTION = 'A', T_GET = 'G', T_ACK = 'K', T_REPLY = 'R';
static const size_t HDR = 7;                      // 'N' 'L' type token(4)
static const uint32_t WIFI_MIN_MS = 60000;        // Wi-Fi stays at least this long once on (config, update check)
static const uint32_t FALLBACK_MS = 120000;       // the dock did not answer: Wi-Fi for this long
static const uint32_t IDLE_MS = 120000;           // on the dock, screen off and untouched this long: idle deep sleep

struct State {
  bool enabled{false};          // board with a battery: may run on the dock
  bool charging{false};
  uint32_t wifi_on_at{0};       // when Wi-Fi was switched on
  uint32_t fallback_until{0};
  bool wifi_off{false};         // we switched it off
  int fails{0};
  bool peer{false};             // the dock added as a peer after a quiet start
  uint32_t busy_until{0};       // a request through the dock is running: no sleep
};
inline State &st() { static State s; return s; }

inline bool wifi_connected() {
#if defined(USE_ESPNOW)
  return esphome::wifi::global_wifi_component != nullptr && esphome::wifi::global_wifi_component->is_connected();
#else
  return true;
#endif
}
// Through the dock: Eco, a dock with a known MAC, and no Wi-Fi at this moment
inline bool use_dock() {
  return st().enabled && app().eco && dock().mac_ok && dock().token != 0 && !wifi_connected();
}

#if defined(USE_ESPNOW)
inline void put_head(std::vector<uint8_t> &p, uint8_t type) {
  const uint32_t t = dock().token;
  p = {'N', 'L', type, (uint8_t) (t >> 24), (uint8_t) (t >> 16), (uint8_t) (t >> 8), (uint8_t) t};
}

// ---- outgoing: worker tasks queue, the main loop sends (the ESP-NOW send queue has one producer) ------------------
struct Out { SemaphoreHandle_t mtx{nullptr}; std::vector<std::vector<uint8_t>> q; };
inline Out &out() { static Out o; if (o.mtx == nullptr) o.mtx = xSemaphoreCreateMutex(); return o; }
inline void queue_(std::vector<uint8_t> &&p) {
  Out &o = out();
  xSemaphoreTake(o.mtx, portMAX_DELAY);
  if (o.q.size() < 8) o.q.push_back(std::move(p));
  xSemaphoreGive(o.mtx);
}
inline void failed_();
// ESP-NOW up and the dock a peer? Right after waking from sleep ESP-NOW starts last (and the screen takes ~1.5 s):
// a packet sent before that was lost and counted as "dock not answering" - Wi-Fi came on after every wake.
inline bool ready_() {
  if (!dock().mac_ok) return false;
  if (esp_now_is_peer_exist(dock().mac)) return true;
  return noir_espnow->add_peer(dock().mac) == ESP_OK;   // ESP_ERR_ESPNOW_NOT_INIT until ESP-NOW runs
}
inline void send_now_(const std::vector<uint8_t> &p) {
  const esp_err_t err = noir_espnow->send(dock().mac, p, [](esp_err_t e) { if (e != ESP_OK) failed_(); });
  if (err != ESP_OK) { ESP_LOGW("noir", "Dock: send failed (%s)", esp_err_to_name(err)); failed_(); }
}

// ---- GET through the dock (blocking: called from the download / states / pictures tasks) --------------------------
struct Get {
  SemaphoreHandle_t one{nullptr}, done{nullptr};
  volatile uint16_t id{0};
  uint16_t next{0};             // the chunk we wait for
  char *buf{nullptr};
  size_t max{0};
  volatile size_t len{0};
  volatile int status{-1};
  volatile bool active{false}, last{false};
  volatile uint32_t seen_ms{0};
};
inline Get &g() {
  static Get x;
  if (x.one == nullptr) { x.one = xSemaphoreCreateMutex(); x.done = xSemaphoreCreateBinary(); }
  return x;
}
// true = handled (status, buf, len set; buf is the caller's to free, nullptr when nothing came)
inline bool get(const std::string &url, size_t max, char *&buf, size_t &len, int &status) {
  if (!use_dock()) return false;
  Get &q = g();
  st().busy_until = millis() + 6000;   // no idle sleep in the middle of it
  xSemaphoreTake(q.one, portMAX_DELAY);
  buf = (char *) heap_caps_malloc(max, MALLOC_CAP_SPIRAM);
  len = 0;
  status = -1;
  if (buf != nullptr) {
    q.buf = buf; q.max = max; q.len = 0; q.status = -1; q.next = 0; q.last = false;
    q.id = q.id + 1;
    q.seen_ms = millis();
    xSemaphoreTake(q.done, 0);
    q.active = true;
    std::vector<uint8_t> p;
    put_head(p, T_GET);
    p.push_back(q.id >> 8); p.push_back(q.id & 0xFF);
    p.insert(p.end(), url.begin(), url.end());
    static const char via[] = "&via=dock";   // Home Assistant: this request comes from the dock's address
    p.insert(p.end(), via, via + sizeof(via) - 1);
    queue_(std::move(p));
    // wait: done, or 4 s without a new chunk
    while (xSemaphoreTake(q.done, pdMS_TO_TICKS(200)) != pdTRUE) {
      if (millis() - q.seen_ms > 4000) break;
    }
    q.active = false;
    len = q.len;
    status = q.last ? q.status : -1;
    if (!q.last) { ESP_LOGW("noir", "Dock: no complete answer (%u bytes)", (unsigned) len); failed_(); }
    else st().fails = 0;
  }
  if (status != 200 && buf != nullptr) { heap_caps_free(buf); buf = nullptr; len = 0; }
  xSemaphoreGive(q.one);
  return true;
}

// ---- incoming (main loop) -----------------------------------------------------------------------------------------
inline void on_reply_(const uint8_t *d, size_t n) {
  if (n < 7) return;
  Get &q = g();
  const uint16_t id = d[0] << 8 | d[1], chunk = d[2] << 8 | d[3];
  const bool last = d[4] != 0;
  const int status = d[5] << 8 | d[6];
  // always confirm (a lost K makes the dock send the same chunk again)
  std::vector<uint8_t> k;
  put_head(k, T_ACK);
  k.insert(k.end(), {d[0], d[1], d[2], d[3]});
  if (!q.active || id != q.id) { send_now_(k); return; }
  if (chunk == q.next) {
    const size_t data = n - 7, room = q.max - q.len;
    if (data > 0 && room > 0) { memcpy(q.buf + q.len, d + 7, std::min(data, room)); q.len = q.len + std::min(data, room); }
    q.status = status;
    q.next++;
    q.seen_ms = millis();
    if (last) { q.last = true; xSemaphoreGive(q.done); }
  }
  send_now_(k);
}
struct Handler : public esphome::espnow::ESPNowReceivedPacketHandler {
  bool on_receive(const esphome::espnow::ESPNowRecvInfo &info, const uint8_t *data, uint16_t size) override {
    if (size < HDR || data[0] != 'N' || data[1] != 'L' || memcmp(info.src_addr, dock().mac, 6) != 0) return false;
    const uint32_t t = (uint32_t) data[3] << 24 | (uint32_t) data[4] << 16 | (uint32_t) data[5] << 8 | data[6];
    if (t != dock().token) return true;
    if (data[2] == T_REPLY) on_reply_(data + HDR, size - HDR);
    return true;
  }
};

// ---- actions ------------------------------------------------------------------------------------------------------
inline bool action(const std::string &svc, const std::map<std::string, std::string> &data) {
  if (!use_dock()) return false;
  JsonDocument doc;
  doc["s"] = svc;
  JsonObject o = doc["d"].to<JsonObject>();
  for (auto &kv : data) o[kv.first] = kv.second;
  std::string json;
  serializeJson(doc, json);
  std::vector<uint8_t> p;
  put_head(p, T_ACTION);
  p.insert(p.end(), json.begin(), json.end());
  if (p.size() > USE_ESPNOW_MAX_PAYLOAD_SIZE) { ESP_LOGW("noir", "Dock: action too long (%u)", (unsigned) p.size()); return false; }
  send_now_(p);   // ha() runs in the main loop
  return true;
}

// ---- Wi-Fi on / off -------------------------------------------------------------------------------------------------
inline void failed_() {
  State &s = st();
  if (++s.fails >= 2) { s.fallback_until = millis() + FALLBACK_MS; s.fails = 0; ESP_LOGW("noir", "Dock not answering - Wi-Fi on"); }
}
inline void wifi_set_(bool on) {
  auto *w = esphome::wifi::global_wifi_component;
  if (w == nullptr) return;
  State &s = st();
  if (on && w->is_disabled()) {
    ESP_LOGI("noir", "Wi-Fi on");
    noir_espnow->disable();
    w->enable();
    noir_espnow->enable();
    if (dock().mac_ok) noir_espnow->add_peer(dock().mac);   // ESP-NOW forgets its peers when it restarts
    s.wifi_on_at = millis();
    s.wifi_off = false;
  } else if (!on && !w->is_disabled()) {
    const uint8_t ch = noir_espnow->get_wifi_channel();   // the dock sits on the router's channel
    ESP_LOGI("noir", "Wi-Fi off - the dock carries it (channel %u)", ch);
    noir_espnow->disable();
    w->disable();
    noir_espnow->set_wifi_channel(ch);
    noir_espnow->enable();
    if (dock().mac_ok) noir_espnow->add_peer(dock().mac);
    s.wifi_off = true;
  }
}
// From the board's on_boot (priority 950), after power::early: a key woke the remote from an idle sleep, so it starts
// with Wi-Fi off and ESP-NOW on the dock's channel - no Wi-Fi connection at every key press.
inline void early() {
  const uint8_t ch = power::quiet_ch();
  if (ch == 0 || esphome::wifi::global_wifi_component == nullptr) return;
  esphome::wifi::global_wifi_component->set_enable_on_boot(false);
  noir_espnow->set_wifi_channel(ch);
  st().wifi_off = true;
}
// every second (power tick)
// Battery through the dock: with its Wi-Fi off Home Assistant cannot see the remote's battery - the dock passes it on
// (its sensors "Remote battery", "Remote battery voltage", "Remote charging"). Body: mV (2), % (-1 unknown), charging.
static const uint8_t T_BATTERY = 'B';
static const uint32_t BATTERY_MS = 60000;
inline std::vector<uint8_t> battery_packet_(int pct, float volt, bool charging) {
  std::vector<uint8_t> p;
  put_head(p, T_BATTERY);
  const int mv = volt > 0 ? (int) (volt * 1000.0f + 0.5f) : 0;
  p.push_back((uint8_t) (mv >> 8));
  p.push_back((uint8_t) mv);
  p.push_back((uint8_t) (int8_t) std::max(-1, std::min(pct, 100)));
  p.push_back(charging ? 1 : 0);
  return p;
}
struct Battery { int pct{-1}; float volt{0}; bool charging{false}; uint32_t sent{0}; bool first{true}; bool sent_chg{false}; };
inline Battery &bat() { static Battery b; return b; }
// every second from the core
inline void battery(int pct, float volt, bool charging) {
  Battery &b = bat();
  b.pct = pct; b.volt = volt; b.charging = charging;
  auto *w = esphome::wifi::global_wifi_component;
  if (!st().enabled || w == nullptr || !w->is_disabled() || !st().peer || dock().token == 0) return;   // Wi-Fi on: the API has it
  const uint32_t now = millis();
  if (!b.first && charging == b.sent_chg && now - b.sent < BATTERY_MS) return;   // once a minute, at once on (un)docking
  b.first = false; b.sent = now; b.sent_chg = charging;
  queue_(battery_packet_(pct, volt, charging));
}

inline void tick(bool charging) {
  State &s = st();
  s.charging = charging;
  if (!s.enabled) return;
  auto *w = esphome::wifi::global_wifi_component;
  if (w == nullptr) return;
  const uint32_t now = millis();
  if (w->is_disabled() && !s.peer && dock().mac_ok) { noir_espnow->add_peer(dock().mac); s.peer = true; }
  if (!w->is_disabled() && s.wifi_on_at == 0) s.wifi_on_at = now;
  const bool want = !app().eco || !dock().mac_ok || dock().token == 0 || charging ||
                    (int32_t) (s.fallback_until - now) > 0 || app().host.empty();
  if (want) { wifi_set_(true); return; }
  // off: only once connected for a while (the configuration and the dock's channel come with it)
  if (!w->is_disabled() && w->is_connected() && now - s.wifi_on_at > WIFI_MIN_MS) wifi_set_(false);
  // nobody uses it: sleep until a key (Wi-Fi off, the dock answers, nothing on its way)
  if (w->is_disabled() && idle_ms() > IDLE_MS && !screen_on() && out().q.empty() &&
      (int32_t) (now - s.busy_until) > 0 && power::state().sleep_at == 0) {
    if (dock().token != 0 && ready_()) { send_now_(battery_packet_(bat().pct, bat().volt, bat().charging)); delay(30); }   // the last word before sleep
    power::sleep_idle(noir_espnow->get_wifi_channel());
  }
}

// every 20 ms (main loop): the queued packets go out
inline void loop() {
  Out &o = out();
  if (o.q.empty()) return;
  if (!ready_()) return;   // ESP-NOW not running yet (just woke up): the packets wait, they are not lost
  std::vector<std::vector<uint8_t>> q;
  xSemaphoreTake(o.mtx, portMAX_DELAY);
  q.swap(o.q);
  xSemaphoreGive(o.mtx);
  for (auto &p : q) send_now_(p);
  if (g().active) g().seen_ms = millis();   // a waiting GET: its 4 s start now that the question went out
}

inline void setup(bool battery) {
  st().enabled = battery;
  static Handler h;
  noir_espnow->register_receive_handler(&h);
  noir::net_get() = [](const std::string &url, size_t max, char *&buf, size_t &len, int &status) {
    return get(url, max, buf, len, status);
  };
  ha_via() = [](const std::string &svc, const std::map<std::string, std::string> &data) { return action(svc, data); };
  // Home Assistant cannot tell a remote without Wi-Fi that the configuration changed: every states answer carries its
  // version ("_v"), and a different one is fetched (through the dock)
  poll_set("_v", Poll{nullptr, nullptr, [](JsonDocument &doc) {
    const char *v = doc["_v"];
    if (v != nullptr && use_dock() && strcmp(v, app().cfg["version"] | "") != 0) fetch_config();
  }});
}
#else
inline void early() {}
inline void tick(bool) {}
inline void battery(int, float, bool) {}
inline void loop() {}
inline void setup(bool) {}
#endif

}  // namespace link
}  // namespace noirapp
