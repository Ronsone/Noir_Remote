#pragma once
#include "core.h"
#include "link.h"   // link::use_dock: pictures through the dock in Eco mode
// Module Pictures: your own look from the NOIR Builder > Look.
//   look.accent  "#rrggbb" - accent colour instead of the skin's ("" = the skin's)
//   look.bg      picture id - background instead of NOIR's wallpaper
//   home[].img   picture id - tile art instead of the icon
// The screens ask noir::pics::get(id, w, h) for what they draw; this module fetches each picture once from Home
// Assistant at that exact pixel size (raw RGB565, images.py - nothing to decode here), keeps it in PSRAM and rebuilds
// the screens when the last one arrived. A picture that fails is not asked again until the next configuration.
namespace noirapp {

struct Pictures : Module {
  struct Job { volatile bool busy{false}, done{false}; std::string url; uint8_t *buf{nullptr}; size_t want{0}, len{0}; int status{0}; void *task{nullptr}; };
  Job job;
  noir::pics::Want cur;
  std::set<std::string> failed;
  bool arrived{false};
  uint32_t wait_until{0};   // no connection: try again from this time
  std::string sig;
  const char *name() const override { return "images"; }

  void configure(JsonObjectConst cfg) override {
    JsonObjectConst lk = cfg["look"];
    const std::string acc = lk["accent"] | "", bg = lk["bg"] | "";
    std::string art;   // your pictures on tiles / TV sources also make it "a look" (skin Custom)
    for (JsonObjectConst it : cfg["home"].as<JsonArrayConst>()) art += std::string(it["img"] | "");
    for (JsonObjectConst a : cfg["tv"]["apps"].as<JsonArrayConst>()) art += std::string(a["img"] | "");
    uint32_t a = 0;
    if (acc.size() == 7 && acc[0] == '#') a = 0x1000000 | (uint32_t) strtoul(acc.c_str() + 1, nullptr, 16);
    if (acc + "|" + bg + "|" + art != sig) {
      sig = acc + "|" + bg + "|" + art;
      noir::pics::has_art() = !art.empty();
      noir::pics::accent() = a;
      noir::pics::bg() = bg;
      failed.clear();
      noir::pics::failed_n() = 0;
      // a new look from the Builder: show it (skin Custom); no look any more: back to Obsidian. You can still pick another
      // skin under Settings > Skin.
      int skin = noir::theme().skin;
      if (noir::pics::own_look()) skin = noir::CUSTOM;
      else if (skin == noir::CUSTOM) skin = 0;
      if (skin != noir::theme().skin && noir::save_skin()) noir::save_skin()(skin);
      noir::theme_load(skin);   // also before the screens exist (the saved config at start): the colours
      if (app().built) noir::rebuild_all();
    }
  }

  static void task_(void *arg) {
    Job &j = *(Job *) arg;
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      {
        char *b = nullptr;
        size_t n = 0;
        int s = -1;
        if (noir::net_get() && noir::net_get()(j.url, j.want, b, n, s)) {
          j.buf = (uint8_t *) b; j.len = n; j.status = s; j.done = true;
          continue;
        }
      }
      esp_http_client_config_t c = {};
      c.url = j.url.c_str();
      c.timeout_ms = 10000;
      c.buffer_size = 2048;
      esp_http_client_handle_t h = esp_http_client_init(&c);
      int status = -1;
      size_t len = 0;
      uint8_t *buf = nullptr;
      if (h != nullptr && esp_http_client_open(h, 0) == ESP_OK) {
        esp_http_client_fetch_headers(h);
        status = esp_http_client_get_status_code(h);
        if (status == 200) buf = (uint8_t *) heap_caps_malloc(j.want, MALLOC_CAP_SPIRAM);
        while (buf != nullptr && len < j.want) {
          const int r = esp_http_client_read(h, (char *) buf + len, j.want - len);
          if (r <= 0) break;
          len += r;
        }
      }
      if (h != nullptr) { esp_http_client_close(h); esp_http_client_cleanup(h); }
      j.buf = buf; j.len = len; j.status = status; j.done = true;
    }
  }
  void start(const noir::pics::Want &w) {
    if (job.task == nullptr) {
      static StaticTask_t tcb;
      const size_t size = 8192;
      auto *stack = (StackType_t *) heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (stack != nullptr) job.task = xTaskCreateStaticPinnedToCore(task_, "noir_img", size, &job, 1, stack, &tcb, tskNO_AFFINITY);
      if (job.task == nullptr) return;
    }
    cur = w;
    job.url = "http://" + app().host + "/api/noir_remote/img?k=" + app().key + "&id=" + w.id + "&w=" + std::to_string(w.w) + "&h=" + std::to_string(w.h) +
              (w.quiet || w.id == noir::pics::bg() ? "" : "&fit=whole");   // your icons: whole, as big as fits (the background fills)
    job.want = (size_t) w.w * w.h * 2;
    job.busy = true;
    job.done = false;
    xTaskNotifyGive((TaskHandle_t) job.task);
  }
  void finish() {
    job.done = false;
    job.busy = false;
    auto &wants = noir::pics::wants();
    const std::string key = noir::pics::key(cur.id, cur.w, cur.h);
    if (job.status == 200 && job.buf != nullptr && job.len == job.want) {
      auto *d = (lv_image_dsc_t *) heap_caps_calloc(1, sizeof(lv_image_dsc_t), MALLOC_CAP_SPIRAM);
      if (d != nullptr) {
        d->header.magic = LV_IMAGE_HEADER_MAGIC;
        d->header.cf = LV_COLOR_FORMAT_RGB565;
        d->header.w = cur.w;
        d->header.h = cur.h;
        d->header.stride = cur.w * 2;
        d->data = job.buf;
        d->data_size = job.len;
        noir::pics::have()[key] = d;
        job.buf = nullptr;
        if (cur.quiet) quiet_keep(key); else arrived = true;   // music art: only its own boxes, no rebuild
      }
    } else if (job.status < 0) {   // no connection (Wi-Fi not up yet at start): keep it, try again in 10 s
      ESP_LOGD("noir", "Picture %s: no connection, trying again", key.c_str());
      wait_until = millis() + 10000;
      if (job.buf != nullptr) { heap_caps_free(job.buf); job.buf = nullptr; }
      return;
    } else {
      ESP_LOGW("noir", "Picture %s not loaded (HTTP %d, %u of %u bytes)", key.c_str(), job.status, (unsigned) job.len, (unsigned) job.want);
      failed.insert(key);
      noir::pics::failed_n() = (int) failed.size();
    }
    if (job.buf != nullptr) { heap_caps_free(job.buf); job.buf = nullptr; }
    for (size_t i = 0; i < wants.size(); i++)
      if (wants[i].id == cur.id && wants[i].w == cur.w && wants[i].h == cur.h) { wants.erase(wants.begin() + i); break; }
  }
  // Music art: keep the newest 100 (more than one screen: up to 60 library tiles and the cover), free the oldest. The music screen asks for every picture it shows on each redraw
  // (pics::get makes it the newest), so only pictures that are no longer on the screen get old.
  static void quiet_keep(const std::string &key) {
    auto &r = noir::pics::recent();
    r.push_back(key);
    while (r.size() > 100) {
      auto it = noir::pics::have().find(r.front());
      if (it != noir::pics::have().end()) {
        heap_caps_free((void *) it->second->data);
        heap_caps_free(it->second);
        noir::pics::have().erase(it);
      }
      r.erase(r.begin());
    }
    if (noir::pics::quiet_arrived()) noir::pics::quiet_arrived()();   // the music screen
    noir::media_art_ready();                                            // the Now playing tiles
    noir::iptv::logos();                                                // the IPTV channel list
  }
  void tick(uint32_t now) override {
    if (job.done) finish();
    if (job.busy || (int32_t) (now - wait_until) < 0) return;
    // only once Home Assistant is connected: at start the saved configuration asks for pictures before Wi-Fi is up
    // (or through the NOIR Dock in Eco mode, Wi-Fi off: the logos of the IPTV list, music art)
    const bool api = esphome::api::global_api_server != nullptr && esphome::api::global_api_server->is_connected();
    if (!api && !link::use_dock()) return;
    auto &wants = noir::pics::wants();
    while (!wants.empty() && failed.count(noir::pics::key(wants[0].id, wants[0].w, wants[0].h))) wants.erase(wants.begin());
    if (!wants.empty()) {
      // through the dock (Eco, Wi-Fi off - also after every wake from sleep): everything, the smallest first (logos and
      // music art, then your tiles, the background last). Waiting for Wi-Fi left your own pictures away after a sleep.
      auto it = api ? wants.begin() : std::min_element(wants.begin(), wants.end(), [](const noir::pics::Want &a, const noir::pics::Want &b) {
        return (long) a.w * a.h < (long) b.w * b.h;
      });
      if (it != wants.end() && !app().host.empty() && !app().key.empty()) start(*it);
      if (it != wants.end() || api) return;
    }
    if (arrived && app().built) { arrived = false; noir::rebuild_all(); }   // all there: draw them
  }
};

}  // namespace noirapp
