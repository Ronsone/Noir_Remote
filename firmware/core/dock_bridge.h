#pragma once
// NOIR Dock bridge: the remote in Eco mode has its Wi-Fi off and talks to Home Assistant through the dock over
// ESP-NOW. The other half is firmware/core/modules/link.h (packet layout there). Also the TV keys (NOIR 1 packets).
//   A  an action          -> Home Assistant action (the dock's API link; NOIR Remote allows the dock to run them)
//   B  the remote's battery -> the dock's sensors "Remote battery", "Remote battery voltage", "Remote charging"
//   G  a NOIR Remote URL  -> the dock fetches it over Wi-Fi and sends the answer back in chunks, one at a time: the
//                           next chunk goes when the remote confirmed the last one (K), so nothing overflows
// Every packet carries the token NOIR Remote gave the dock (action noir_token); others are ignored.
#include "esphome/components/espnow/espnow_component.h"
#include "esphome/components/api/custom_api_device.h"
#include "esphome/components/api/api_server.h"
#include "esp_http_client.h"
#include "esp_now.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <ArduinoJson.h>
#include <functional>
#include <string>

namespace noirdock {

static const size_t HDR = 7;          // 'N' 'L' type token(4)
static const size_t CHUNK = 1400;     // data per answer packet (ESP-NOW v2: up to 1470 with the headers)

struct Bridge {
  esphome::espnow::ESPNowComponent *now{nullptr};
  std::function<uint32_t()> token;
  std::function<void(int, int, int)> nec;   // address, command, repeats
  std::function<void(float, int, bool)> battery;   // the remote's battery (volt, %, charging) - it has no Wi-Fi in Eco
  // the one GET in progress
  SemaphoreHandle_t ack{nullptr};
  TaskHandle_t task{nullptr};
  volatile uint16_t id{0}, acked{0xFFFF};
  volatile bool want{false}, cancel{false};
  std::string url;
  uint8_t peer[6]{};
};
inline Bridge &b() { static Bridge x; return x; }

inline bool token_ok(const uint8_t *d) {
  const uint32_t t = (uint32_t) d[3] << 24 | (uint32_t) d[4] << 16 | (uint32_t) d[5] << 8 | d[6];
  const uint32_t mine = b().token ? b().token() : 0;
  return mine != 0 && t == mine;
}

// ---- action -> Home Assistant -------------------------------------------------------------------------------------
inline void action_(const uint8_t *d, size_t n) {
  JsonDocument doc;
  if (deserializeJson(doc, (const char *) d, n)) { ESP_LOGW("dock", "Action not readable"); return; }
  const std::string svc = doc["s"] | "";
  std::map<std::string, std::string> data;
  for (JsonPairConst kv : doc["d"].as<JsonObjectConst>()) data[kv.key().c_str()] = kv.value().as<std::string>();
  if (svc.empty()) return;
  if (esphome::api::global_api_server == nullptr || !esphome::api::global_api_server->is_connected()) {
    ESP_LOGW("dock", "%s: no Home Assistant link", svc.c_str());
    return;
  }
  static esphome::api::CustomAPIDevice dev;
  dev.call_homeassistant_service(svc, data);
  ESP_LOGD("dock", "Remote -> %s", svc.c_str());
}

// ---- GET: fetch over Wi-Fi, answer in chunks ------------------------------------------------------------------------
inline bool send_chunk_(uint16_t id, uint16_t chunk, bool last, int status, const uint8_t *data, size_t n) {
  Bridge &x = b();
  const uint32_t t = x.token();
  std::vector<uint8_t> p{'N', 'L', 'R', (uint8_t) (t >> 24), (uint8_t) (t >> 16), (uint8_t) (t >> 8), (uint8_t) t,
                         (uint8_t) (id >> 8), (uint8_t) id, (uint8_t) (chunk >> 8), (uint8_t) chunk, (uint8_t) (last ? 1 : 0),
                         (uint8_t) (status >> 8), (uint8_t) status};
  p.insert(p.end(), data, data + n);
  const uint32_t want = (uint32_t) id << 16 | chunk;
  for (int attempt = 0; attempt < 5 && !x.cancel; attempt++) {
    xSemaphoreTake(x.ack, 0);
    x.now->send(x.peer, p);
    // wait for the remote's K for exactly this chunk
    const uint32_t until = millis() + 400;
    while ((int32_t) (until - millis()) > 0 && !x.cancel) {
      if (xSemaphoreTake(x.ack, pdMS_TO_TICKS(50)) == pdTRUE && ((uint32_t) x.id << 16 | x.acked) == want) return true;
    }
  }
  return false;
}
inline void get_task_(void *) {
  Bridge &x = b();
  static uint8_t data[CHUNK];
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (!x.want) continue;
    x.want = false;
    x.cancel = false;
    const uint16_t id = x.id;
    const std::string url = x.url;
    esp_http_client_config_t c = {};
    c.url = url.c_str();
    c.timeout_ms = 6000;
    c.buffer_size = 1536;
    c.keep_alive_enable = false;
    esp_http_client_handle_t h = esp_http_client_init(&c);
    int status = -1;
    if (h != nullptr && esp_http_client_open(h, 0) == ESP_OK) {
      esp_http_client_fetch_headers(h);
      status = esp_http_client_get_status_code(h);
    }
    uint16_t chunk = 0;
    bool ok = true;
    if (status == 200) {
      for (;;) {
        size_t n = 0;
        while (n < CHUNK) {   // fill a whole chunk (fewer packets)
          const int r = esp_http_client_read(h, (char *) data + n, CHUNK - n);
          if (r <= 0) break;
          n += r;
        }
        if (n == 0) break;
        if (!(ok = send_chunk_(id, chunk++, false, status, data, n))) break;
      }
    }
    if (h != nullptr) { esp_http_client_close(h); esp_http_client_cleanup(h); }
    if (ok && !x.cancel) send_chunk_(id, chunk, true, status, nullptr, 0);   // the end (and the status)
    ESP_LOGD("dock", "GET %u: HTTP %d, %u chunks%s", id, status, chunk, ok ? "" : " - remote stopped confirming");
  }
}
inline void get_(const uint8_t *src, const uint8_t *d, size_t n) {
  Bridge &x = b();
  if (n < 3) return;
  const std::string url((const char *) d + 2, n - 2);
  // only NOIR Remote's own addresses (states, configuration, pictures)
  if (url.rfind("http://", 0) != 0 || url.find("/api/noir_remote/") == std::string::npos) {
    ESP_LOGW("dock", "GET refused: %s", url.c_str());
    return;
  }
  x.cancel = true;   // a new question replaces the old one
  memcpy(x.peer, src, 6);
  x.url = url;
  x.id = d[0] << 8 | d[1];
  x.acked = 0xFFFF;
  x.want = true;
  xTaskNotifyGive(x.task);
}

// ---- incoming -----------------------------------------------------------------------------------------------------
inline void packet_(const esphome::espnow::ESPNowRecvInfo &info, const uint8_t *d, uint16_t n) {
  Bridge &x = b();
  // TV key (the older, short format)
  if (n >= 12 && memcmp(d, "NOIR", 4) == 0 && d[4] == 1) {
    const uint32_t t = (uint32_t) d[5] << 24 | (uint32_t) d[6] << 16 | (uint32_t) d[7] << 8 | d[8];
    const uint32_t mine = x.token ? x.token() : 0;
    if (mine == 0 || t != mine) { ESP_LOGW("dock", "TV key with a wrong token - ignored"); return; }
    if (x.nec) x.nec(d[9], d[10], d[11]);
    return;
  }
  if (n < HDR || d[0] != 'N' || d[1] != 'L') return;
  if (!token_ok(d)) { ESP_LOGW("dock", "Packet with a wrong token - ignored"); return; }
  if (!esp_now_is_peer_exist(info.src_addr)) x.now->add_peer(info.src_addr);   // to answer it
  const uint8_t *body = d + HDR;
  const size_t len = n - HDR;
  switch (d[2]) {
    case 'A': action_(body, len); break;
    case 'G': get_(info.src_addr, body, len); break;
    case 'B':
      if (len >= 4 && x.battery) x.battery((body[0] << 8 | body[1]) / 1000.0f, (int8_t) body[2], body[3] != 0);
      break;
    case 'K':
      if (len >= 4 && (body[0] << 8 | body[1]) == x.id) { x.acked = body[2] << 8 | body[3]; xSemaphoreGive(x.ack); }
      break;
  }
}
struct Handler : public esphome::espnow::ESPNowReceivedPacketHandler, public esphome::espnow::ESPNowUnknownPeerHandler {
  bool on_receive(const esphome::espnow::ESPNowRecvInfo &info, const uint8_t *data, uint16_t size) override {
    packet_(info, data, size);
    return true;
  }
  bool on_unknown_peer(const esphome::espnow::ESPNowRecvInfo &info, const uint8_t *data, uint16_t size) override {
    packet_(info, data, size);
    return true;
  }
};

inline void setup(esphome::espnow::ESPNowComponent *now, std::function<uint32_t()> token, std::function<void(int, int, int)> nec,
                  std::function<void(float, int, bool)> battery = nullptr) {
  Bridge &x = b();
  x.now = now;
  x.token = std::move(token);
  x.nec = std::move(nec);
  x.battery = std::move(battery);
  x.ack = xSemaphoreCreateBinary();
  xTaskCreate(get_task_, "noir_get", 6144, nullptr, 2, &x.task);
  static Handler h;
  now->register_receive_handler(&h);
  now->register_unknown_peer_handler(&h);
}

}  // namespace noirdock
