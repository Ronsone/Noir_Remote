#pragma once
// Spat - the face of the voice assistant on the wall panel: a little ink drop that listens, thinks, talks, is happy
// when it has answered and sad when something went wrong. Tap it and it giggles.
// Drawn by hand (signed distances, soft edges, glow) at half size into a small RGB565 picture, then doubled (smoothly)
// into the picture LVGL shows, with a caption under it. On the device the drawing runs in its own task (the other core):
// the main loop also sends the microphone to Home Assistant, and must never wait for Spat. Nothing runs while hidden.
// Shared by the firmware (core/voice.yaml -> noir::voice_show) and the simulator (--spat).
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#ifdef ESP_PLATFORM
#include <atomic>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

namespace noir {
namespace spat {

enum Mood { HIDDEN = 0, LISTEN = 1, THINK = 2, TALK = 3, SAD = 4, HAPPY = 5 };

struct Part { uint8_t k; float x, y, vx, vy, r, life, max; };   // k: 0 drop, 1 splat, 2 ripple, 3 tear, 4 spark
struct Rect { int x0, y0, x1, y1; };

struct State {
  lv_obj_t *ov{nullptr}, *cv{nullptr}, *cap{nullptr};
  lv_timer_t *tm{nullptr};
  uint16_t *buf{nullptr}, *out{nullptr};   // drawn at half size (W x H), shown at full size (2W x 2H)
  lv_image_dsc_t dsc{};                // out as an image (ESPHome's LVGL has no canvas)
  int W{0}, H{0};
  float R{118}, k{1}, gx{0}, gy{0};   // body radius, scale (1 = the 600 px high panel; drawing is half that), floor spot
  float tap_x{-1}, tap_y{-1};          // a tap, handled between two frames
#ifdef ESP_PLATFORM
  TaskHandle_t task{nullptr};
  std::atomic<int> job{0};             // 0 free, 1 the task draws, 2 a frame is ready
  int64_t draw_us{0}, last_log{0};
  int frames{0};
#endif
  int mood{HIDDEN};
  float st{0}, t{0}, idle{0};          // time in this mood, total time, time since the assistant last said something
  float end_at{-1};                    // the face goes away at this st (after happy / sad)
  bool manual{false};                  // the simulator steps the time itself
  // what is moving
  float sx{1}, sy{1}, es{1}, open{1}, lx{0}, ly{0}, tlx{0}, tly{0}, vly{0}, jig{0}, hop{0}, lean{0}, hue{45}, lit{.9f}, blush{0}, amp{0};
  float next_blink{2}, blink{-1}, next_look{1}, look_hold{0}, tipx{0}, tipy{0};
  float hx[2]{-1.25f, 1.25f}, hy[2]{1.05f, 1.05f}, lift[2]{0, 0}, wave{0};   // hands (globe radii from its centre), feet up, a wave
  Part parts[48];
  int np{0};
  Rect prev{0, 0, 0, 0}, cur{0, 0, 0, 0};
  uint32_t seed{12345};
  std::string heard, reply, shown;
  const lv_font_t *font{nullptr};
};
inline State &s() { static State x; return x; }

inline float rnd(float a, float b) { State &z = s(); z.seed = z.seed * 1664525u + 1013904223u; return a + (b - a) * ((z.seed >> 8) & 0xFFFF) / 65535.0f; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static const float PI_F = 3.14159265f;

// ---- drawing into the RGB565 canvas ------------------------------------------------------------------------------
struct Col { float r, g, b; };
inline Col hsl(float h, float sat, float l) {   // h in degrees, sat / l 0..1
  h = fmodf(h, 360.0f) / 360.0f;
  l = clampf(l, 0, 1);
  auto f = [&](float n) {
    float kk = fmodf(n + h * 12.0f, 12.0f);
    float a = sat * fminf(l, 1 - l);
    return l - a * fmaxf(-1.0f, fminf(fminf(kk - 3, 9 - kk), 1.0f));
  };
  return {f(0) * 255, f(8) * 255, f(4) * 255};
}
inline Col rgb(uint32_t c) { return {(float) ((c >> 16) & 255), (float) ((c >> 8) & 255), (float) (c & 255)}; }

inline void grow(int x0, int y0, int x1, int y1) {
  Rect &c = s().cur;
  if (c.x1 <= c.x0) { c = {x0, y0, x1, y1}; return; }
  if (x0 < c.x0) c.x0 = x0;
  if (y0 < c.y0) c.y0 = y0;
  if (x1 > c.x1) c.x1 = x1;
  if (y1 > c.y1) c.y1 = y1;
}
// the box a shape may touch, clipped to the canvas; false = nothing to do
inline bool box(float x0, float y0, float x1, float y1, int &ax, int &ay, int &bx, int &by) {
  State &z = s();
  ax = (int) floorf(x0); ay = (int) floorf(y0); bx = (int) ceilf(x1); by = (int) ceilf(y1);
  if (ax < 0) ax = 0;
  if (ay < 0) ay = 0;
  if (bx > z.W) bx = z.W;
  if (by > z.H) by = z.H;
  if (bx <= ax || by <= ay) return false;
  grow(ax, ay, bx, by);
  return true;
}
inline void blend(int x, int y, const Col &c, float a) {
  if (a <= 0.004f) return;
  if (a > 1) a = 1;
  uint16_t &p = s().buf[y * s().W + x];
  const float r = ((p >> 11) & 31) * (255.0f / 31), g = ((p >> 5) & 63) * (255.0f / 63), b = (p & 31) * (255.0f / 31);
  const int R = (int) (r + (c.r - r) * a), G = (int) (g + (c.g - g) * a), B = (int) (b + (c.b - b) * a);
  p = (uint16_t) (((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3));
}
inline float glow_of(float d, float w) { return d <= 0 ? 1.0f : expf(-d / w); }

// one shape = a distance function; fill (d < 0), optional stroke (|d| < sw/2) and glow outside
template <typename F>
inline void shape(float x0, float y0, float x1, float y1, F dist, const Col *fill, float fa, const Col *glow, float ga, float gw,
                  const Col *line = nullptr, float la = 0, float lw = 0) {
  const float pad = glow != nullptr ? gw * 4 : 2;
  int ax, ay, bx, by;
  if (!box(x0 - pad, y0 - pad, x1 + pad, y1 + pad, ax, ay, bx, by)) return;
  for (int y = ay; y < by; y++)
    for (int x = ax; x < bx; x++) {
      const float d = dist(x + 0.5f, y + 0.5f);
      if (glow != nullptr && d > 0) blend(x, y, *glow, ga * glow_of(d, gw));
      if (fill != nullptr) blend(x, y, *fill, fa * clampf(0.5f - d, 0, 1));
      if (line != nullptr) blend(x, y, *line, la * clampf(0.5f - (fabsf(d) - lw / 2), 0, 1));
    }
}
// distances
inline float d_ellipse(float px, float py, float cx, float cy, float rx, float ry, float rot = 0) {
  float u = px - cx, v = py - cy;
  if (rot != 0) { const float c = cosf(rot), sn = sinf(rot); const float uu = u * c + v * sn; v = -u * sn + v * c; u = uu; }
  const float m = fminf(rx, ry);
  return (sqrtf((u / rx) * (u / rx) + (v / ry) * (v / ry)) - 1) * m;
}
inline float d_seg(float px, float py, float ax, float ay, float bx, float by) {
  const float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
  float h = l > 0 ? ((px - ax) * dx + (py - ay) * dy) / l : 0;
  h = clampf(h, 0, 1);
  const float ex = px - ax - dx * h, ey = py - ay - dy * h;
  return sqrtf(ex * ex + ey * ey);
}
inline float d_arc(float px, float py, float cx, float cy, float r, float a0, float a1) {   // a0 < a1, radians, y down
  const float u = px - cx, v = py - cy;
  float a = atan2f(v, u);
  while (a < a0) a += 2 * PI_F;
  while (a >= a0 + 2 * PI_F) a -= 2 * PI_F;
  if (a <= a1) return fabsf(sqrtf(u * u + v * v) - r);
  const float e0 = hypotf(px - (cx + r * cosf(a0)), py - (cy + r * sinf(a0)));
  const float e1 = hypotf(px - (cx + r * cosf(a1)), py - (cy + r * sinf(a1)));
  return fminf(e0, e1);
}
inline void stroke_arc(float cx, float cy, float r, float a0, float a1, float w, const Col &c, float a, const Col *glow = nullptr, float ga = 0, float gw = 8) {
  shape(cx - r - w, cy - r - w, cx + r + w, cy + r + w, [&](float x, float y) { return d_arc(x, y, cx, cy, r, a0, a1) - w / 2; }, &c, a, glow, ga, gw);
}
inline void stroke_poly(const float *p, int n, float w, const Col &c, float a, const Col *glow = nullptr, float ga = 0, float gw = 8) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < n; i++) { x0 = fminf(x0, p[2 * i]); x1 = fmaxf(x1, p[2 * i]); y0 = fminf(y0, p[2 * i + 1]); y1 = fmaxf(y1, p[2 * i + 1]); }
  shape(x0 - w, y0 - w, x1 + w, y1 + w, [&](float x, float y) {
    float d = 1e9f;
    for (int i = 0; i + 1 < n; i++) d = fminf(d, d_seg(x, y, p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3]));
    return d - w / 2;
  }, &c, a, glow, ga, gw);
}
inline void ellipse(float cx, float cy, float rx, float ry, const Col &c, float a, const Col *glow = nullptr, float ga = 0, float gw = 8,
                    const Col *line = nullptr, float la = 0, float lw = 0, float rot = 0) {
  const float m = fmaxf(rx, ry);
  shape(cx - m, cy - m, cx + m, cy + m, [&](float x, float y) { return d_ellipse(x, y, cx, cy, rx, ry, rot); }, &c, a, glow, ga, gw, line, la, lw);
}
inline float fast_atan2(float y, float x) {   // |error| < 0.005 rad
  const float ax = fabsf(x), ay = fabsf(y);
  const float mx = fmaxf(ax, ay), mn = fminf(ax, ay);
  if (mx == 0) return 0;
  const float a = mn / mx, s2 = a * a;
  float r = ((-0.0464964749f * s2 + 0.15931422f) * s2 - 0.327622764f) * s2 * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0) r = 3.14159274f - r;
  if (y < 0) r = -r;
  return r;
}

// ---- the speech of Spat (no audio level here: a made-up syllable rhythm) ----------------------------------------
inline float speech(float x) {
  const float v = fmaxf(0, sinf(x * 9) * .5f + sinf(x * 13.7f) * .35f + sinf(x * 3.1f) * .4f);
  return fminf(1, v) * (sinf(x * 1.9f) > -.6f ? 1 : 0);
}

inline void add(uint8_t kind, float x, float y, float vx, float vy, float r, float life) {
  State &z = s();
  if (z.np >= (int) (sizeof(z.parts) / sizeof(z.parts[0]))) return;
  z.parts[z.np++] = {kind, x, y, vx, vy, r, life, life};
}

// ---- one step of the animation ---------------------------------------------------------------------------------
inline void update(float dt) {
  State &z = s();
  z.t += dt; z.st += dt; z.idle += dt;
  const float k = z.k;
  if (z.end_at >= 0 && z.st >= z.end_at) { z.mood = HIDDEN; return; }
  if (z.idle > 60 && (z.mood == LISTEN || z.mood == THINK || z.mood == TALK)) { z.mood = HIDDEN; return; }   // the assistant went quiet

  float Tsx = 1, Tsy = 1, Tes = 1, Thue = 45, Tlit = .9f;
  switch (z.mood) {
    case LISTEN: Tsy = 1.05f; Tsx = .97f; Tes = 1.2f + .04f * sinf(z.t * 6); Thue = 46; Tlit = 1.0f; break;
    case THINK: Thue = 52; Tlit = .8f + .2f * fabsf(sinf(z.t * 9) * sinf(z.t * 3.7f)); break;   // the light flickers while it thinks
    case TALK: { const float a = speech(z.t); z.amp = a; Tsy = 1 + a * .06f; Tsx = 1 - a * .035f; Thue = 44; Tlit = .95f + a * .2f; break; }
    case HAPPY: Thue = 40; Tlit = 1.15f; z.blush = fmaxf(z.blush, .9f); break;
    case SAD: Tsy = .93f; Tsx = 1.05f; Tes = .92f; Thue = 30; Tlit = .5f; break;
    default: break;
  }
  if (z.mood != TALK) z.amp *= expf(-dt * 10);
  const float e = 1 - expf(-dt * 8);
  z.sx += (Tsx - z.sx) * e; z.sy += (Tsy - z.sy) * e; z.es += (Tes - z.es) * e; z.hue += (Thue - z.hue) * e; z.lit += (Tlit - z.lit) * e;
  z.lean += (0 - z.lean) * e;
  z.hop = z.mood == HAPPY ? fabsf(sinf(z.st * 7)) * 26 * k : z.hop * expf(-dt * 10);
  z.jig *= expf(-dt * 3);
  if (z.mood != HAPPY) z.blush *= expf(-dt * 1.5f);

  // blinking
  if (z.mood != HAPPY && z.t > z.next_blink && z.blink < 0) { z.blink = 0; z.next_blink = z.t + rnd(2.5f, 6); }
  if (z.blink >= 0) {
    z.blink += dt;
    z.open = z.blink < .07f ? 1 - z.blink / .07f : (z.blink < .17f ? (z.blink - .07f) / .1f : 1);
    if (z.blink > .17f) { z.blink = -1; z.open = 1; }
  }
  // where Spat looks
  z.look_hold -= dt;
  if (z.look_hold <= 0) {
    switch (z.mood) {
      case THINK: z.tlx = sinf(z.t * 1.3f) * .35f; z.tly = -.65f; break;
      case LISTEN: z.tlx = 0; z.tly = -.1f; break;
      case TALK: z.tlx = sinf(z.t * .7f) * .25f; z.tly = 0; break;
      case SAD: z.tlx = 0; z.tly = .55f; break;
      default:
        if (z.t > z.next_look) { const bool c = rnd(0, 1) < .3f; z.tlx = c ? 0 : rnd(-.9f, .9f); z.tly = c ? 0 : rnd(-.5f, .5f); z.next_look = z.t + rnd(1.5f, 4.5f); }
    }
  }
  const float e2 = 1 - expf(-dt * 10), oly = z.ly;
  z.lx += (z.tlx - z.lx) * e2; z.ly += (z.tly - z.ly) * e2; z.vly = (z.ly - oly) / fmaxf(dt, 1e-3f);

  // hands and feet: where they want to be in this mood (hands in globe radii from the centre; y down)
  {
    const float tt = z.t, e3 = 1 - expf(-dt * 9);
    if (z.wave > 0) z.wave -= dt;
    for (int i = 0; i < 2; i++) {
      const float sg = i == 0 ? -1.0f : 1.0f;
      float tx = sg * 1.25f, ty = 1.05f + .07f * sinf(tt * 1.6f + sg), lf = 0;
      switch (z.mood) {
        case LISTEN:   // a hand at the ear, the other on the hip; on tiptoe
          if (i == 1) { tx = 1.08f; ty = -.38f + .04f * sinf(tt * 5); lf = 5; }
          else { tx = -1.2f; ty = .9f; }
          break;
        case THINK:    // a hand at the chin (tapping), the other holding the elbow; a foot taps
          if (i == 1) { tx = .25f; ty = .62f + .05f * fmaxf(0, sinf(tt * 7)); lf = 9 * fmaxf(0, sinf(tt * 8)); }
          else { tx = -.45f; ty = .95f; }
          break;
        case TALK: {   // both hands talk along, a little dance step
          const float g = sinf(tt * 2.3f + sg * 1.7f);
          tx = sg * (1.3f + .25f * g); ty = .55f - .5f * z.amp * (i == 0 ? .6f : 1) - .25f * sinf(tt * 3.1f + sg * 1.3f);
          lf = 6 * z.amp * fmaxf(0, sinf(tt * 4 + (i ? PI_F : 0)));
          break;
        }
        case HAPPY: tx = sg * (1.05f + .28f * sinf(tt * 14 + sg)); ty = -1.15f; break;   // arms up, waving
        case SAD: tx = sg * 1.0f; ty = 1.62f + .03f * sinf(tt * 1.2f + sg); break;   // hanging limp
        default: break;
      }
      if (i == 1 && z.wave > 0 && z.mood != HAPPY) { tx = 1.3f + .22f * sinf(tt * 16); ty = -.85f; }   // tapped: hello!
      z.hx[i] += (tx - z.hx[i]) * e3; z.hy[i] += (ty - z.hy[i]) * e3;
      z.lift[i] += (lf * k - z.lift[i]) * e3;
    }
  }

  // tears, sparkles, the rest of the bits
  const float cy = z.gy - z.R * z.sy;
  if (z.mood == SAD && rnd(0, 1) < dt * .45f) add(3, z.gx + rnd(-1, 1) * 44 * k * z.sx, cy + z.R * .1f, 0, 30 * k, 4 * k, 1.6f);
  if (z.mood == HAPPY && rnd(0, 1) < dt * 4) { const float a = rnd(0, 2 * PI_F); add(4, z.gx + cosf(a) * z.R * 1.5f, z.gy - z.R - fabsf(sinf(a)) * z.R * 1.3f, 0, 0, 6 * k, .8f); }
  for (int i = 0; i < z.np; i++) {
    Part &p = z.parts[i];
    p.life -= dt;
    if (p.k == 0) { p.vy += 900 * k * dt; p.x += p.vx * dt; p.y += p.vy * dt; if (p.y > z.gy - p.r) { p.k = 1; p.y = z.gy; p.life = p.max = .9f; } }
    else if (p.k == 2) p.r += 230 * k * dt;
    else if (p.k == 3) { p.vy += 260 * k * dt; p.y += p.vy * dt; }
  }
  int j = 0;
  for (int i = 0; i < z.np; i++) if (z.parts[i].life > 0 && !(z.parts[i].k == 2 && z.parts[i].r > 400 * k)) z.parts[j++] = z.parts[i];
  z.np = j;
}

// ---- drawing one frame -----------------------------------------------------------------------------------------
inline void draw_eye(float x, float y, int sgn) {
  State &z = s();
  const float k = z.k, es = z.es;
  const Col white = rgb(0x2A1405), glow = rgb(0x2A1405);   // dark on the bright glass
  const float ga = 0, gw = 6 * k;
  if (z.mood == HAPPY) { stroke_arc(x, y + 8 * k, 15 * k, PI_F * 1.12f, PI_F * 1.88f, 8 * k, white, 1, &glow, ga, gw); return; }
  if (z.mood == THINK) {
    float p[2 * 26];
    const float rot = z.t * 4 * sgn;
    for (int i = 0; i < 26; i++) { const float a = i * (PI_F * 3.6f / 25), r = (2 + a * 1.75f) * k; p[2 * i] = x + cosf(a + rot) * r; p[2 * i + 1] = y + sinf(a + rot) * r; }
    stroke_poly(p, 26, 4.5f * k, white, 1, &glow, ga, gw);
    return;
  }
  const float stretch = clampf(fabsf(z.vly) * .04f, 0, .3f);
  const float rx = 15 * k * es * (1 - stretch * .5f), ry = 21 * k * es * (1 + stretch) * z.open;
  if (z.open < .18f) { const float p[4] = {x - 13 * k, y, x + 13 * k, y}; stroke_poly(p, 2, 5 * k, white, 1, &glow, ga, gw); return; }
  if (z.mood == SAD) {   // droopy lids: the eye cut by a sloping line, low on the outside
    const float ax = x - 30 * k, ay = y - (sgn > 0 ? 14 : 4) * k, bx = x + 30 * k, by = y - (sgn > 0 ? 4 : 14) * k;
    float nx = by - ay, ny = -(bx - ax);   // normal of the line, pointing up
    const float l = sqrtf(nx * nx + ny * ny); nx /= l; ny /= l;
    if (ny > 0) { nx = -nx; ny = -ny; }
    shape(x - rx, y - ry, x + rx, y + ry, [&](float px, float py) {
      return fmaxf(d_ellipse(px, py, x, y, rx, ry), (px - ax) * nx + (py - ay) * ny);
    }, &white, 1, &glow, ga, gw);
    return;
  }
  ellipse(x, y, rx, ry, white, 1, &glow, ga, gw);
  const Col shine = rgb(0xFFFFFF);
  ellipse(x - 5 * k * es, y - ry * .42f, 4.5f * k * es, 4.5f * k * es, shine, 1);
  ellipse(x + 4 * k * es, y + ry * .3f, 2 * k * es, 2 * k * es, shine, .8f);
}

inline void draw_mouth(float x, float y) {
  State &z = s();
  const float k = z.k, my = y + 32 * k;
  const Col dark = rgb(0x2A1405), light = rgb(0x2A1405);
  switch (z.mood) {
    case TALK: ellipse(x, my + 2 * k, (9 + z.amp * 5) * k, (2 + z.amp * 13) * k, dark, 1, nullptr, 0, 8, &light, .75f, 2 * k); break;
    case HAPPY: {
      const float cx = x, cy = my - 6 * k, r = 14 * k;
      shape(cx - r, cy, cx + r, cy + r, [&](float px, float py) { return fmaxf(hypotf(px - cx, py - cy) - r, cy - py); }, &dark, 1, nullptr, 0, 8, &light, .75f, 2.5f * k);
      break;
    }
    case SAD: stroke_arc(x, my + 12 * k, 10 * k, PI_F * 1.15f, PI_F * 1.85f, 3.5f * k, light, .75f); break;
    case THINK: { const float p[4] = {x - 6 * k, my + 1 * k, x + 10 * k, my - 2 * k}; stroke_poly(p, 2, 3.5f * k, light, .75f); break; }
    case LISTEN: ellipse(x, my, 5 * k, 6 * k, dark, 1, nullptr, 0, 8, &light, .75f, 2 * k); break;
    default: stroke_arc(x, my - 6 * k, 9 * k, PI_F * .15f, PI_F * .85f, 3.5f * k, light, .75f);
  }
}

inline void render() {
  State &z = s();
  // wipe what the last frame drew
  for (int y = z.prev.y0; y < z.prev.y1; y++) memset(z.buf + y * z.W + z.prev.x0, 0, (size_t) (z.prev.x1 - z.prev.x0) * 2);
  z.cur = {0, 0, 0, 0};
  const float k = z.k, R = z.R, h = z.hue, L = z.lit;
  const float q = z.mood == HAPPY ? (1 - fabsf(sinf(z.st * 7))) * .1f : 0;
  const float sx = z.sx * (1 + q * .8f), sy = z.sy * (1 - q);
  const float gy = z.gy, Rb = R * .85f;   // the floor, the radius of the glass globe
  // the lamp sways, leans into what it hears, bobs with its breath and its words
  const float lean = sinf(z.t * 1.3f) * .05f + (z.mood == LISTEN ? .14f : 0) + (z.mood == THINK ? .08f * sinf(z.t * .9f) : 0) +
                     (z.mood == TALK ? sinf(z.t * 2.1f) * .07f : 0) + z.jig * .12f * sinf(z.t * 18) - z.lx * .05f;
  const float bob = sinf(z.t * 2.2f) * 3 * k + (z.mood == TALK ? z.amp * 7 * k : 0) + (z.mood == SAD ? Rb * .1f : 0);
  const float cx = z.gx + lean * Rb * 1.6f, cy = gy - 2.2f * Rb + bob - z.hop;

  // the glow on the floor
  {
    const Col c = hsl(h, 1, .55f);
    const float rx = R * 1.3f * sx, ry = 16 * k, a0 = .28f * L * (1 - z.hop / (80 * k));
    int ax, ay, bx, by;
    if (box(cx - rx, gy + 4 * k - ry, cx + rx, gy + 4 * k + ry, ax, ay, bx, by))
      for (int y = ay; y < by; y++) for (int x = ax; x < bx; x++) {
        const float u = (x + .5f - cx) / rx, v = (y + .5f - gy - 4 * k) / ry, e = sqrtf(u * u + v * v);
        if (e < 1) blend(x, y, c, a0 * (1 - e));
      }
  }
  // listening: sound coming in from both sides
  if (z.mood == LISTEN) {
    const Col c = hsl(h, 1, .7f);
    for (int i = 0; i < 3; i++) {
      const float p = fmodf(z.t * .7f + i / 3.0f, 1), rad = R * 1.25f + R * 1.3f * (1 - p), a = sinf(p * PI_F) * .45f;
      stroke_arc(cx, cy, rad, -.35f, .35f, 4 * k, c, a);
      stroke_arc(cx, cy, rad, PI_F - .35f, PI_F + .35f, 4 * k, c, a);
    }
  }

  // happy: rays all around
  if (z.mood == HAPPY) {
    const Col c = hsl(h + 8, 1, .75f);
    for (int i = 0; i < 10; i++) {
      const float an = i * (2 * PI_F / 10) + z.t * .8f, pl = .5f + .5f * sinf(z.t * 9 + i * 1.7f);
      const float r1 = Rb * (1.22f + .05f * pl), r2 = Rb * (1.42f + .18f * pl);
      const float p[4] = {cx + cosf(an) * r1, cy + sinf(an) * r1, cx + cosf(an) * r2, cy + sinf(an) * r2};
      stroke_poly(p, 2, 5 * k, c, .35f + .4f * pl);
    }
  }

  const Col brass = rgb(0xC9A15C), brass_d = rgb(0x8C6A38), limb = rgb(0xB89050), cream = rgb(0xF6EEDF), shoe = rgb(0xE0574C);
  // two-bone limb from a to the target: the joint bends to the side sg; returns the end it reached
  auto bone = [&](float ax, float ay, float tx, float ty, float l1, float l2, float sg, float w, const Col &c, float &ex, float &ey) {
    float dx = tx - ax, dy = ty - ay, d = sqrtf(dx * dx + dy * dy);
    const float dm = (l1 + l2) * .999f;
    if (d > dm) { tx = ax + dx / d * dm; ty = ay + dy / d * dm; dx = tx - ax; dy = ty - ay; d = dm; }
    if (d < 1e-3f) d = 1e-3f;
    const float base = atan2f(dy, dx), off = acosf(clampf((l1 * l1 + d * d - l2 * l2) / (2 * l1 * d), -1, 1));
    float jx = ax + l1 * cosf(base + off), jy = ay + l1 * sinf(base + off);
    const float jx2 = ax + l1 * cosf(base - off), jy2 = ay + l1 * sinf(base - off);
    if ((jx2 - ax) * sg > (jx - ax) * sg) { jx = jx2; jy = jy2; }
    const float p[6] = {ax, ay, jx, jy, tx, ty};
    stroke_poly(p, 3, w, c, 1);
    ex = tx; ey = ty;
  };

  // the legs and shoes (behind the base)
  const float hipy = cy + 1.52f * Rb, footy = gy - 6 * k;
  for (int i = 0; i < 2; i++) {
    const float sg = i == 0 ? -1.0f : 1.0f;
    const float fx = z.gx + sg * Rb * (z.mood == SAD ? .22f : .36f) + lean * Rb * .3f, fy = footy - z.lift[i] - z.hop * .55f;
    float ex, ey;
    bone(cx + sg * Rb * .15f, hipy, fx, fy, Rb * .38f, Rb * .38f, sg, 9 * k, limb, ex, ey);
    ellipse(ex + sg * 6 * k, ey + 1 * k, 15 * k, 8 * k, shoe, 1);
    ellipse(ex + sg * 2 * k, ey - 3 * k, 6 * k, 2.5f * k, rgb(0xFFB3A8), .6f);
  }
  // the screw base under the globe: brass with grooves, a dark tip
  {
    const float bcx = cx, bcy = cy + 1.1f * Rb, hw = .31f * Rb, hh = .3f * Rb;
    shape(bcx - hw, bcy - hh, bcx + hw, bcy + hh, [&](float px, float py) {
      const float qx = fabsf(px - bcx) - (hw - 6 * k), qy = fabsf(py - bcy) - (hh - 6 * k);
      return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - 6 * k;
    }, &brass, 1, nullptr, 0, 8);
    for (int g = 0; g < 3; g++) {
      const float yy = bcy - hh * .2f + g * hh * .38f;
      const float p[4] = {bcx - hw + 3 * k, yy - 3 * k, bcx + hw - 3 * k, yy + 3 * k};
      stroke_poly(p, 2, 3 * k, brass_d, .9f);
    }
    const float hl[4] = {bcx - hw * .55f, bcy - hh * .3f, bcx - hw * .55f, bcy + hh * .75f};
    stroke_poly(hl, 2, 4 * k, rgb(0xF1D9A0), .55f);
    ellipse(bcx, bcy + hh + 5 * k, hw * .45f, 8 * k, rgb(0x4A3A28), 1);
  }
  // the glass globe: warm light, brighter in the middle, a soft halo
  {
    const float rx = Rb * sx, ry = Rb * sy;
    const Col halo = hsl(h, 1, .55f), rim = hsl(h + 5, 1, .85f);
    Col grad[32];
    for (int i = 0; i < 32; i++) {
      const float g = i / 31.0f;
      const Col a = hsl(h + 8, 1, fminf(.93f, .84f * L + .05f)), b = hsl(h - 4, .95f, .52f * L);
      grad[i] = {a.r + (b.r - a.r) * g, a.g + (b.g - a.g) * g, a.b + (b.b - a.b) * g};
    }
    const float gw = 20 * k * (.6f + .5f * L), ga = .55f * fminf(1.2f, L), pad = gw * 3.2f;
    const float hx = cx - rx * .25f, hy = cy - ry * .2f, gl = 1 / (Rb * 1.3f), m = fminf(sx, sy);
    int ax, ay, bx, by;
    if (box(cx - rx - pad, cy - ry - pad, cx + rx + pad, cy + ry + pad, ax, ay, bx, by))
      for (int y = ay; y < by; y++)
        for (int x = ax; x < bx; x++) {
          const float X = (x + .5f - cx) / rx, Y = (y + .5f - cy) / ry;
          const float d = (sqrtf(X * X + Y * Y) - 1) * Rb * m;
          if (d > pad) continue;
          if (d > 0) { blend(x, y, halo, ga * glow_of(d, gw)); continue; }
          int gi = (int) (hypotf(x + .5f - hx, y + .5f - hy) * gl * 31);
          if (gi > 31) gi = 31;
          blend(x, y, grad[gi], clampf(.5f - d, 0, 1));
          if (d > -2.2f * k) blend(x, y, rim, .5f * (1 + d / (2.2f * k)));
        }
    // the filament: a hot little zigzag low in the glass, on two wires
    const Col hot = hsl(h + 15, 1, .97f), wire = hsl(h - 10, .5f, .35f);
    const float fy0 = cy + .62f * Rb, fw = .22f * Rb;
    const float w1[4] = {cx - fw, fy0, cx - fw * .6f, cy + .95f * Rb}, w2[4] = {cx + fw, fy0, cx + fw * .6f, cy + .95f * Rb};
    stroke_poly(w1, 2, 2.2f * k, wire, .8f);
    stroke_poly(w2, 2, 2.2f * k, wire, .8f);
    float zz[14];
    for (int i = 0; i < 7; i++) { zz[2 * i] = cx - fw + i * (2 * fw / 6); zz[2 * i + 1] = fy0 - ((i & 1) ? 9 : 0) * k; }
    const Col fg = hsl(h + 10, 1, .8f);
    stroke_poly(zz, 7, 2.8f * k, hot, fminf(1, .4f + .7f * L), &fg, .7f * fminf(1, L), 6 * k);
    z.tipx = cx; z.tipy = cy - ry;
    // the shine on the glass
    const Col wh = rgb(0xFFFFFF);
    ellipse(cx - rx * .5f, cy - ry * .52f, 22 * k, 10 * k, wh, .45f, nullptr, 0, 8, nullptr, 0, 0, -.7f);
    ellipse(cx - rx * .2f, cy - ry * .78f, 5 * k, 5 * k, wh, .45f);
  }

  // the face
  const float fx = cx + z.lx * 14 * k * sx, fy = cy - Rb * .12f * sy + z.ly * 10 * k;
  if (z.blush > .02f) {
    const Col pink = rgb(0xFF6E8A);
    for (int sg = -1; sg <= 1; sg += 2) ellipse(fx + sg * 58 * k * sx, fy + 18 * k, 14 * k, 7 * k, pink, .5f * z.blush);
  }
  draw_eye(fx - 36 * k * sx, fy - 6 * k, -1);
  draw_eye(fx + 36 * k * sx, fy - 6 * k, 1);
  draw_mouth(fx, fy - 4 * k);

  // the arms, in front: wires with little gloves
  for (int i = 0; i < 2; i++) {
    const float sg = i == 0 ? -1.0f : 1.0f;
    const float shx = cx + sg * Rb * .84f * sx, shy = cy + Rb * .42f * sy;
    float ex, ey;
    bone(shx, shy, cx + z.hx[i] * Rb, cy + z.hy[i] * Rb, Rb * .62f, Rb * .62f, sg, 8.5f * k, limb, ex, ey);
    ellipse(ex, ey, 11 * k, 11 * k, cream, 1, nullptr, 0, 8, &brass_d, .8f, 2 * k);
    ellipse(ex - sg * 7 * k, ey - 6 * k, 5 * k, 4 * k, cream, 1, nullptr, 0, 8, &brass_d, .8f, 1.6f * k);   // the thumb
  }

  // thinking: little ink dots going round the tip
  if (z.mood == THINK)
    for (int i = 0; i < 3; i++) {
      const float a = z.t * 2.4f + i * 2.09f;
      ellipse(z.tipx + cosf(a) * 34 * k, z.tipy - 22 * k + sinf(a) * 10 * k, (5 + 1.5f * sinf(a)) * k, (5 + 1.5f * sinf(a)) * k, hsl(h, 1, .75f), .5f + .4f * sinf(a));
    }

  // the bits
  for (int i = 0; i < z.np; i++) {
    const Part &p = z.parts[i];
    const float a = clampf(p.life / p.max, 0, 1);
    switch (p.k) {
      case 0: { const Col c = hsl(h, .9f, .45f), g = hsl(h, 1, .6f); ellipse(p.x, p.y, p.r, p.r, c, 1, &g, .5f, 5 * k); break; }
      case 1: ellipse(p.x, p.y - 2 * k, p.r * 2.3f, p.r * .55f, hsl(h, .9f, .4f), a); break;
      case 2: if (p.r > 0) stroke_arc(p.x, p.y, p.r, 0, 2 * PI_F - .001f, 3 * k, hsl(h, 1, .75f), a * .6f); break;
      case 3: ellipse(p.x, p.y, 4 * k, 6 * k, rgb(0xAAD7FF), a); break;
      case 4: {
        const float r = p.r * sinf(a * PI_F);
        const float h1[4] = {p.x - r, p.y, p.x + r, p.y}, v1[4] = {p.x, p.y - r, p.x, p.y + r};
        stroke_poly(h1, 2, 2.5f * k, rgb(0xC8E1FF), a);
        stroke_poly(v1, 2, 2.5f * k, rgb(0xC8E1FF), a);
        break;
      }
    }
  }
}

// ---- on screen -------------------------------------------------------------------------------------------------
inline void caption() {
  State &z = s();
  if (z.cap == nullptr) return;
  std::string t;
  switch (z.mood) {
    case LISTEN: t = "Ik luister\xE2\x80\xA6"; break;
    case THINK: t = z.heard.empty() ? std::string("Even denken\xE2\x80\xA6") : "\xE2\x80\x9C" + z.heard + "\xE2\x80\x9D"; break;
    case TALK: case HAPPY: {   // the answer appears as Spat says it
      size_t n = z.mood == HAPPY ? z.reply.size() : (size_t) (z.st * 18);
      if (n > z.reply.size()) n = z.reply.size();
      while (n < z.reply.size() && (((unsigned char) z.reply[n]) & 0xC0) == 0x80) n++;   // not in the middle of a letter
      t = z.reply.substr(0, n);
      break;
    }
    case SAD: t = "Oei\xE2\x80\xA6 dat lukte niet"; break;
    default: break;
  }
  if (t != z.shown) { z.shown = t; lv_label_set_text(z.cap, t.c_str()); }
}

inline void hide() {
  State &z = s();
  z.mood = HIDDEN;
  if (z.tm != nullptr) { lv_timer_delete(z.tm); z.tm = nullptr; }
  if (z.ov != nullptr) lv_obj_add_flag(z.ov, LV_OBJ_FLAG_HIDDEN);
}

inline void apply_tap() {
  State &z = s();
  if (z.tap_x < 0) return;
  const float x = z.tap_x, y = z.tap_y;
  z.tap_x = z.tap_y = -1;
  add(2, x, y, 0, 0, 4 * z.k, 1);
  add(2, x, y, 0, 0, -30 * z.k, 1);
  z.look_hold = 1.6f;
  z.tlx = clampf((x - z.gx) / (300 * z.k), -1, 1);
  z.tly = clampf((y - (z.gy - 1.87f * z.R)) / (250 * z.k), -1, 1);
  z.jig = 1;
  z.wave = 1.4f;   // waves hello
  if (hypotf(x - z.gx, y - (z.gy - 1.87f * z.R)) < z.R * 1.1f) z.blush = 1;   // tickled
}
inline void tapped(lv_event_t *e) {
  State &z = s();
  if (z.mood == HAPPY || z.mood == SAD) { hide(); return; }   // done talking: a tap closes it
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  lv_area_t o;
  lv_obj_get_coords(z.cv, &o);
  z.tap_x = (p.x - o.x1) / 2.0f;   // in drawing pixels
  z.tap_y = (p.y - o.y1) / 2.0f;
  (void) e;
}

// the drawing, doubled into the picture on screen: a new pixel between two is their average (RGB565, per channel)
inline uint16_t avg565(uint16_t a, uint16_t b) { return (uint16_t) (((a & 0xF7DE) >> 1) + ((b & 0xF7DE) >> 1) + (a & b & 0x0821)); }
inline void present(Rect a) {
  State &z = s();
  a.x0 = a.x0 > 0 ? a.x0 - 1 : 0; a.y0 = a.y0 > 0 ? a.y0 - 1 : 0;   // the pixels in between change too
  if (a.x1 > z.W) a.x1 = z.W;
  if (a.y1 > z.H) a.y1 = z.H;
  if (a.x1 <= a.x0 || a.y1 <= a.y0) return;
  const int OW = z.W * 2;
  for (int y = a.y0; y < a.y1; y++) {
    const uint16_t *r0 = z.buf + y * z.W, *r1 = y + 1 < z.H ? r0 + z.W : r0;
    uint16_t *o0 = z.out + 2 * y * OW, *o1 = o0 + OW;
    for (int x = a.x0; x < a.x1; x++) {
      const int xr = x + 1 < z.W ? x + 1 : x;
      const uint16_t p = r0[x], pr = r0[xr], pd = r1[x], pdr = r1[xr];
      const uint16_t h = avg565(p, pr), v = avg565(p, pd);
      o0[2 * x] = p; o0[2 * x + 1] = h;
      o1[2 * x] = v; o1[2 * x + 1] = avg565(h, avg565(pd, pdr));
    }
  }
  lv_area_t o;
  lv_obj_get_coords(z.cv, &o);
  lv_area_t ar = {(int32_t) (o.x1 + 2 * a.x0), (int32_t) (o.y1 + 2 * a.y0), (int32_t) (o.x1 + 2 * a.x1 - 1), (int32_t) (o.y1 + 2 * a.y1 - 1)};
  lv_obj_invalidate_area(z.cv, &ar);
}
// what changed since the last frame shown: where the last one was drawn and where this one is
inline void show_frame() {
  State &z = s();
  Rect a = z.prev, b = z.cur;
  if (a.x1 <= a.x0) a = b;
  if (b.x1 > b.x0) { a.x0 = a.x0 < b.x0 ? a.x0 : b.x0; a.y0 = a.y0 < b.y0 ? a.y0 : b.y0; a.x1 = a.x1 > b.x1 ? a.x1 : b.x1; a.y1 = a.y1 > b.y1 ? a.y1 : b.y1; }
  z.prev = z.cur;
  present(a);
  caption();
}

// time passes: move, draw, show (the simulator, step by step)
inline void step(float dt) {
  State &z = s();
  if (z.ov == nullptr || z.mood == HIDDEN) return;
  apply_tap();
  update(dt);
  if (z.mood == HIDDEN) { hide(); return; }
  render();
  show_frame();
}

#ifdef ESP_PLATFORM
// the drawing task: waits for a job, draws one frame, says it is ready
inline void draw_task(void *) {
  State &z = s();
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    const int64_t t0 = esp_timer_get_time();
    render();
    z.draw_us += esp_timer_get_time() - t0;
    z.job.store(2);
  }
}
#endif

inline void tick_cb(lv_timer_t *) {
  State &z = s();
  static uint32_t last = 0;
  const uint32_t now = lv_tick_get();
  float dt = last == 0 ? .04f : lv_tick_diff(now, last) / 1000.0f;
  if (z.manual) return;
#ifdef ESP_PLATFORM
  if (z.task == nullptr) { step(dt); last = now; return; }   // no task: draw here
  const int j = z.job.load();
  if (j == 1) return;   // still drawing: the main loop goes on
  if (j == 2) {
    show_frame();
    z.frames++;
    const int64_t us = esp_timer_get_time();
    if (us - z.last_log > 5000000) {
      if (z.frames > 0) ESP_LOGI("spat", "%d frames, drawing %.1f ms a frame", z.frames, z.draw_us / 1000.0f / z.frames);
      z.frames = 0; z.draw_us = 0; z.last_log = us;
    }
    z.job.store(0);
  }
  last = now;
  if (dt > .1f) dt = .1f;
  if (z.ov == nullptr || z.mood == HIDDEN) return;
  apply_tap();
  update(dt);
  if (z.mood == HIDDEN) { hide(); return; }
  z.job.store(1);
  xTaskNotifyGive(z.task);
#else
  last = now;
  if (dt > .1f) dt = .1f;
  step(dt);
#endif
}

inline void build(int sw, int sh) {
  State &z = s();
  const float kd = sh / 600.0f;   // the screen's scale; Spat is drawn at half of it
  z.k = kd / 2;
  z.R = 118 * z.k;
  z.W = ((int) (z.R * 5.3f)) & ~1;
  z.H = (int) (z.R * 4.05f);
  z.gx = z.W / 2.0f;
  z.gy = z.R * 3.65f;
  if (z.buf == nullptr) {
    const size_t n = (size_t) z.W * z.H * 2;
#ifdef ESP_PLATFORM
    z.buf = (uint16_t *) heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    z.out = (uint16_t *) heap_caps_malloc(n * 4, MALLOC_CAP_SPIRAM);
#else
    z.buf = (uint16_t *) malloc(n);
    z.out = (uint16_t *) malloc(n * 4);
#endif
    if (z.buf == nullptr || z.out == nullptr) { free(z.buf); free(z.out); z.buf = z.out = nullptr; return; }
    memset(z.buf, 0, n);
    memset(z.out, 0, n * 4);
  }
#ifdef ESP_PLATFORM
  if (z.task == nullptr) xTaskCreatePinnedToCore(draw_task, "spat", 6144, nullptr, 1, &z.task, tskNO_AFFINITY);
#endif
  z.ov = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(z.ov);
  lv_obj_set_size(z.ov, sw, sh);
  lv_obj_set_style_bg_color(z.ov, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(z.ov, LV_OPA_COVER, 0);
  lv_obj_add_flag(z.ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(z.ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(z.ov, tapped, LV_EVENT_CLICKED, nullptr);
  z.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  z.dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  z.dsc.header.w = z.W * 2;
  z.dsc.header.h = z.H * 2;
  z.dsc.header.stride = z.W * 4;
  z.dsc.data = (const uint8_t *) z.out;
  z.dsc.data_size = (uint32_t) z.W * z.H * 8;
  z.cv = lv_image_create(z.ov);
  lv_image_set_src(z.cv, &z.dsc);
  const int top = (int) (sh * .06f);
  lv_obj_set_pos(z.cv, (sw - 2 * z.W) / 2, top);
  lv_obj_remove_flag(z.cv, LV_OBJ_FLAG_CLICKABLE);
  z.cap = lv_label_create(z.ov);
  lv_obj_set_width(z.cap, sw - (int) (160 * kd));
  lv_obj_set_pos(z.cap, (int) (80 * kd), top + 2 * z.H + (int) (6 * kd));
  lv_label_set_long_mode(z.cap, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(z.cap, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(z.cap, lv_color_hex(0xCDD7FF), 0);
  if (z.font != nullptr) lv_obj_set_style_text_font(z.cap, z.font, 0);
  lv_label_set_text(z.cap, "");
  lv_obj_add_flag(z.ov, LV_OBJ_FLAG_HIDDEN);
}

inline bool alive_() {
  State &z = s();
  if (z.ov == nullptr) return false;
  // the top layer may have been emptied (a rebuild): then build again
  const uint32_t n = lv_obj_get_child_count(lv_layer_top());
  for (uint32_t i = 0; i < n; i++) if (lv_obj_get_child(lv_layer_top(), (int32_t) i) == z.ov) return true;
  z.ov = z.cv = z.cap = nullptr;
  return false;
}

// What the assistant does now (core/voice.yaml): 1 listening, 2 thinking, 3 talking, 4 something went wrong,
// 0 done - Spat is happy for a moment (or stays sad a little longer) and goes.
inline void mood(int phase, const lv_font_t *font = nullptr) {
  State &z = s();
  if (font != nullptr) z.font = font;
  if (phase == 0) {
    if (z.mood == TALK) { z.mood = HAPPY; z.st = 0; z.end_at = 1.6f; }
    else if (z.mood == SAD) { if (z.end_at < 0) z.end_at = z.st + 2.0f; }
    else if (z.mood != HIDDEN) hide();
    return;
  }
  if (!alive_()) build(lv_display_get_horizontal_resolution(nullptr), lv_display_get_vertical_resolution(nullptr));
  if (z.ov == nullptr) return;
  const int m = phase == 1 ? LISTEN : phase == 2 ? THINK : phase == 3 ? TALK : SAD;
  if (m == LISTEN) { z.heard.clear(); z.reply.clear(); }
  if (z.mood != m) { z.mood = m; z.st = 0; }
  z.end_at = m == SAD ? 3.0f : -1;
  z.idle = 0;
  lv_obj_remove_flag(z.ov, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(z.ov);
  if (z.tm == nullptr) z.tm = lv_timer_create(tick_cb, 40, nullptr);
}
inline void heard(const std::string &t) { s().heard = t; }    // what you said (speech-to-text)
inline void reply(const std::string &t) { s().reply = t; }    // what Spat says back
inline bool showing() { return s().mood != HIDDEN; }

}  // namespace spat
}  // namespace noir
