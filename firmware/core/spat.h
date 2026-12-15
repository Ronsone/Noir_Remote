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
#include "esphome/core/defines.h"
#endif
// Spat's drawings (tools/spat_art.py): only where it can show up - the panel with a voice assistant, and the simulator
#if !defined(ESP_PLATFORM) || defined(USE_VOICE_ASSISTANT)
#define SPAT_ART 1
#include "spat_art.h"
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
  float hx[2]{-1.25f, 1.25f}, hy[2]{1.05f, 1.05f}, lift[2]{0, 0}, wave{0}, warm{0}, gr{255}, gg{255}, gb{255};   // ... warm: the yellow glow of an idea (thinking)   // hands (globe radii from its centre), feet up, a wave
#ifdef SPAT_ART
  lv_obj_t *ib{nullptr}, *ifl{nullptr}, *ic{nullptr}, *ie{nullptr}, *im{nullptr};   // body, filament glow and core, eyes, mouth
  lv_obj_t *ig[2]{nullptr, nullptr}, *is[2]{nullptr, nullptr};   // gloves, shoes (left and right on the screen)
  int gsel[2]{-1, -1}, gk[2]{0, 0};    // the glove each hand shows and which of its turned pictures (it holds on to it)
  float limb[4][7]{};                  // (drawing pixels) arms 0-1, legs 2-3: from x, y, to x, y, length, side, ok
  int cvx{0}, cvy{0};                  // where the drawing sits on the screen
  float bx{0}, by{0}, br{40}, ttx{0}, tty{0}, tex{0}, tey{0}, tew{20};   // (drawing pixels) bulb centre and size, top, eyes
#endif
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
          if (i == 1) { tx = 1.22f; ty = -.02f + .04f * sinf(tt * 5); lf = 5; }
          else { tx = -1.2f; ty = .9f; }
          break;
        case THINK:    // a hand at the chin (tapping), the other holding the elbow; a foot taps
          if (i == 1) { tx = .42f; ty = 1.02f + .05f * fmaxf(0, sinf(tt * 7)); lf = 9 * fmaxf(0, sinf(tt * 8)); }
          else { tx = -.45f; ty = .95f; }
          break;
        case TALK: {   // both hands talk along, a little dance step
          const float g = sinf(tt * 2.3f + sg * 1.7f);
          tx = sg * (1.3f + .25f * g); ty = .55f - .5f * z.amp * (i == 0 ? .6f : 1) - .25f * sinf(tt * 3.1f + sg * 1.3f);
          lf = 6 * z.amp * fmaxf(0, sinf(tt * 4 + (i ? PI_F : 0)));
          break;
        }
        case HAPPY: tx = sg * (1.45f + .12f * sinf(tt * 9 + sg)); ty = -.7f + .1f * sinf(tt * 9 + sg); break;   // arms up and out, cheering
        case SAD: tx = sg * 1.12f; ty = 1.12f + .03f * sinf(tt * 1.2f + sg); break;   // hanging limp
        default: break;
      }
      if (i == 1 && z.wave > 0 && z.mood != HAPPY) { tx = 1.3f + .22f * sinf(tt * 16); ty = -.85f; }   // tapped: hello!
      z.hx[i] += (tx - z.hx[i]) * e3; z.hy[i] += (ty - z.hy[i]) * e3;
      z.lift[i] += (lf * k - z.lift[i]) * e3;
    }
  }

  // the light inside matches the mood: blue ears, a yellow idea, mint words, golden joy, a cold blue sadness
  {
    uint32_t c = 0xFFFFFF; float w = 0;
    switch (z.mood) {
      case LISTEN: c = 0x4FB6FF; w = .75f; break;
      case THINK: c = 0xFFD23A; w = 1; break;
      case TALK: c = 0x5CF2C4; w = .55f + .45f * z.amp; break;
      case HAPPY: c = 0xFF9E2C; w = 1; break;
      case SAD: c = 0x6A72FF; w = .7f; break;
      default: break;
    }
    const float e = 1 - expf(-dt * 3);
    const Col t = rgb(c);
    z.warm += (w - z.warm) * e;
    z.gr += (t.r - z.gr) * e; z.gg += (t.g - z.gg) * e; z.gb += (t.b - z.gb) * e;
  }
  // ink flies off when it talks hard or jumps for joy (it is called Spat)
  if ((z.mood == TALK && z.amp > .75f && rnd(0, 1) < dt * 4) || (z.mood == HAPPY && rnd(0, 1) < dt * 5)) {
    const float a = rnd(-2.4f, -.7f);
    add(0, z.gx + cosf(a) * z.R * .7f, z.gy - 2.2f * z.R * .85f + sinf(a) * z.R * .7f, cosf(a) * rnd(120, 260) * k, sinf(a) * rnd(160, 320) * k, rnd(3, 6) * k, 3);
  }

  // tears, sparkles, the rest of the bits
  const float cy = z.gy - z.R * z.sy;
#ifdef SPAT_ART
  if (z.mood == SAD && rnd(0, 1) < dt * .8f) add(3, z.tex + (rnd(0, 1) < .5f ? -1 : 1) * z.tew, z.tey, 0, 30 * k, 4 * k, 1.2f);
  (void) cy;
#else
  if (z.mood == SAD && rnd(0, 1) < dt * .45f) add(3, z.gx + rnd(-1, 1) * 44 * k * z.sx, cy + z.R * .1f, 0, 30 * k, 4 * k, 1.6f);
#endif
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
// ink on the black: everything is white ink, the glass is black; the light inside takes the colour of the mood
inline Col ink() { return rgb(0xF2F2EE); }
inline Col warmcol(float l) {   // white light -> the mood colour
  const State &z = s();
  const Col w = rgb(0xFFFFFF), y = {z.gr, z.gg, z.gb};
  return {(w.r + (y.r - w.r) * z.warm) * l, (w.g + (y.g - w.g) * z.warm) * l, (w.b + (y.b - w.b) * z.warm) * l};
}
// a rubber-hose limb: a soft curve from a to t, bulging to the side sg when it has slack
// where a limb from a towards t ends (it is len long at most) and the control point of its curve
inline void hose_geo(float ax, float ay, float &tx, float &ty, float len, float sg, float &cx, float &cy) {
  float dx = tx - ax, dy = ty - ay, d = sqrtf(dx * dx + dy * dy);
  const float reach = len * .88f;   // never quite straight: a rubber hose always has a bit of bend
  if (d > reach) { tx = ax + dx / d * reach; ty = ay + dy / d * reach; dx = tx - ax; dy = ty - ay; d = reach; }
  if (d < 1e-3f) d = 1e-3f;
  float px = -dy / d, py = dx / d;
  if (px * sg < 0) { px = -px; py = -py; }
  const float b = fminf(sqrtf(fmaxf(0, len * len - d * d)) * .45f, d * .45f);   // a hand close by: a soft curve, no loop
  cx = (ax + tx) / 2 + px * b; cy = (ay + ty) / 2 + py * b;
}
inline void hose(float ax, float ay, float tx, float ty, float len, float sg, float w, const Col &c, float &ex, float &ey) {
  float cx, cy;
  hose_geo(ax, ay, tx, ty, len, sg, cx, cy);
  float p[2 * 9];
  for (int i = 0; i < 9; i++) {
    const float u = i / 8.0f, v = 1 - u;
    p[2 * i] = v * v * ax + 2 * u * v * cx + u * u * tx;
    p[2 * i + 1] = v * v * ay + 2 * u * v * cy + u * u * ty;
  }
  stroke_poly(p, 9, w, c, 1);
  ex = tx; ey = ty;
}

inline void draw_eye(float x, float y, int sgn) {
  State &z = s();
  const float k = z.k, es = z.es;
  const Col w = ink(), blk = rgb(0x000000);
  if (z.mood == HAPPY) { stroke_arc(x, y + 8 * k, 14 * k, PI_F * 1.12f, PI_F * 1.88f, 7 * k, w, 1); return; }
  float rx = 22 * k * es, ry = 25 * k * es * z.open;
  if (z.mood == THINK && sgn < 0) ry *= .62f;   // one eye squints
  // the drip under the eye (long tears when sad)
  if (z.mood == SAD) {   // tears run like ink
    const float dl = (14 + 12 * fmodf(z.t * .4f + (sgn > 0 ? .5f : 0), 1)) * k;
    const float dx = x + sgn * 5 * k, d0 = y + 25 * k * es * .7f;
    const float dp[4] = {dx, d0, dx, d0 + 8 * k + dl};
    stroke_poly(dp, 2, 3.6f * k, w, 1);
    ellipse(dx, d0 + 8 * k + dl, 3.8f * k, 4.6f * k, w, 1);
  }
  if (z.open < .18f) { const float p[4] = {x - 15 * k, y, x + 15 * k, y}; stroke_poly(p, 2, 5 * k, w, 1); return; }
  // the blot: a round splash, a little ragged
  const float ph = sgn * 1.3f;
  auto blot = [&](float px, float py) {
    const float u = (px - x) / rx, v = (py - y) / ry, l = sqrtf(u * u + v * v);
    const float th = fast_atan2(v, u), r = 1 + .035f * sinf(3 * th + ph) + .02f * sinf(5 * th - ph * 2);
    return (l - r) * fminf(rx, ry);
  };
  if (z.mood == SAD) {   // droopy lids: the splash cut by a sloping line, low on the outside
    const float ax = x - 30 * k, ay = y - (sgn > 0 ? 12 : 3) * k, bx = x + 30 * k, by = y - (sgn > 0 ? 3 : 12) * k;
    float nx = by - ay, ny = -(bx - ax);
    const float l = sqrtf(nx * nx + ny * ny); nx /= l; ny /= l;
    if (ny > 0) { nx = -nx; ny = -ny; }
    shape(x - rx * 1.2f, y - ry * 1.2f, x + rx * 1.2f, y + ry * 1.2f, [&](float px, float py) { return fmaxf(blot(px, py), (px - ax) * nx + (py - ay) * ny); }, &w, 1, nullptr, 0, 8);
  } else {
    shape(x - rx * 1.2f, y - ry * 1.2f, x + rx * 1.2f, y + ry * 1.2f, blot, &w, 1, nullptr, 0, 8);
  }
  // the pupil looks around
  const float pr = (z.mood == SAD ? 12 : z.mood == LISTEN ? 9 : 10.5f) * k * es;   // big round pupils: cute
  const float px = x + z.lx * 6 * k, py = y + z.ly * 6 * k + (z.mood == SAD ? 3 * k : 2 * k);
  ellipse(px, py, pr, fminf(pr * 1.08f, ry * .82f), blk, 1);
  ellipse(px - pr * .38f, py - pr * .42f, pr * .34f, pr * .34f, w, 1);   // the sparkle
  ellipse(px + pr * .35f, py + pr * .35f, pr * .14f, pr * .14f, w, 1);
}
inline void draw_brow(float x, float y, int sgn) {   // y: the eye's centre
  State &z = s();
  const float k = z.k, by = y - 25 * k * z.es - 9 * k;
  float lift = 0, in = 0, out = 0;   // up, inner end up, outer end up (k)
  switch (z.mood) {   // only when they say something: a soft face without them
    case LISTEN: lift = 5; break;
    case THINK: if (sgn > 0) { lift = 7; in = -2; } else return; break;
    case SAD: in = 6; out = -2; break;
    default: return;
  }
  const float ix = x - sgn * 9 * k, ox = x + sgn * 9 * k;
  const float p[6] = {ix, by - (lift + in) * k, x, by - (lift + 2.5f) * k, ox, by - (lift + out) * k};
  stroke_poly(p, 3, 4 * k, ink(), 1);
}

inline void draw_mouth(float x, float y) {
  State &z = s();
  const float k = z.k, my = y + 30 * k;
  const Col w = ink(), blk = rgb(0x000000), tongue = rgb(0x9A9A96);
  switch (z.mood) {
    case TALK: {
      const float rx = (8 + z.amp * 3) * k, ry = (3 + z.amp * 10) * k;
      ellipse(x, my + 2 * k, rx, ry, blk, 1, nullptr, 0, 8, &w, 1, 4 * k);
      if (ry > 7 * k) ellipse(x + 2 * k, my + 2 * k + ry * .45f, rx * .55f, ry * .35f, tongue, 1);
      break;
    }
    case HAPPY: {   // a big grin
      const float cx = x, cy = my - 8 * k, r = 14 * k;
      shape(cx - r, cy, cx + r, cy + r, [&](float px, float py) { return fmaxf(hypotf(px - cx, py - cy) - r, cy - py); }, &w, 1, nullptr, 0, 8);
      shape(cx - r, cy, cx + r, cy + r, [&](float px, float py) { return fmaxf(hypotf(px - cx, py - cy) - (r - 4 * k), cy + 4 * k - py); }, &blk, 1, nullptr, 0, 8);
      ellipse(cx + 3 * k, cy + r * .72f, r * .42f, r * .2f, tongue, 1);
      break;
    }
    case SAD: stroke_arc(x, my + 10 * k, 8 * k, PI_F * 1.15f, PI_F * 1.85f, 4 * k, w, 1); break;
    case THINK: {
      float p[10];
      for (int i = 0; i < 5; i++) { p[2 * i] = x - 6 * k + i * 5 * k; p[2 * i + 1] = my + sinf(i * 1.9f + z.t * 3) * 2.5f * k - i * 1.2f * k; }
      stroke_poly(p, 5, 4 * k, w, 1);
      break;
    }
    case LISTEN: ellipse(x, my, 6 * k, 7 * k, blk, 1, nullptr, 0, 8, &w, 1, 3.5f * k); break;
    default: stroke_arc(x, my - 5 * k, 7 * k, PI_F * .15f, PI_F * .85f, 4 * k, w, 1);   // a small smile
  }
}

inline void render() {
  State &z = s();
  // wipe what the last frame drew
  for (int y = z.prev.y0; y < z.prev.y1; y++) memset(z.buf + y * z.W + z.prev.x0, 0, (size_t) (z.prev.x1 - z.prev.x0) * 2);
  z.cur = {0, 0, 0, 0};
  const float k = z.k, R = z.R, L = z.lit;
  const float q = z.mood == HAPPY ? (1 - fabsf(sinf(z.st * 7))) * .12f : 0;   // squash when it lands
  const float sx = z.sx * (1 + q * .8f), sy = z.sy * (1 - q);
  const float gy = z.gy, Rb = R * .85f;   // the floor, the radius of the glass globe
  const Col W = ink();
  // the lamp sways, leans into what it hears, bobs with its breath and its words
  const float lean = sinf(z.t * 1.3f) * .05f + (z.mood == LISTEN ? .14f : 0) + (z.mood == THINK ? .08f * sinf(z.t * .9f) : 0) +
                     (z.mood == TALK ? sinf(z.t * 2.1f) * .07f : 0) + z.jig * .12f * sinf(z.t * 18) - z.lx * .05f;
  const float bob = sinf(z.t * 2.2f) * 3 * k + (z.mood == TALK ? z.amp * 9 * k : 0) + (z.mood == SAD ? Rb * .1f : 0);
  float cx = z.gx + lean * Rb * 1.6f, cy = gy - 2.25f * Rb + bob - z.hop;
  const Col glow = warmcol(1);
#ifdef SPAT_ART
  // the drawn Spat (LVGL images on top): here only what goes around it, and the light it gives
  cx = z.bx; cy = z.by;
  {
    const float rg = z.br * 2.2f;
    int ax, ay, bx, by;
    if (box(cx - rg, cy - rg, cx + rg, cy + rg, ax, ay, bx, by))
      for (int y = ay; y < by; y++) for (int x = ax; x < bx; x++) {
        const float u = (x + .5f - cx) / z.br, v = (y + .5f - cy) / z.br, d2 = u * u + v * v;
        if (d2 < 4.84f) blend(x, y, glow, (.55f + .4f * z.warm) * fminf(1, L) * expf(-d2 * 1.3f));
      }
  }
#endif

  // a little ink puddle and the shadow on the floor
  {
    const float rx = Rb * 1.15f, ry = 10 * k, a0 = .16f * (1 - z.hop / (90 * k));
    int ax, ay, bx, by;
    if (box(z.gx - rx, gy + 2 * k - ry, z.gx + rx, gy + 2 * k + ry, ax, ay, bx, by))
      for (int y = ay; y < by; y++) for (int x = ax; x < bx; x++) {
        const float u = (x + .5f - z.gx) / rx, v = (y + .5f - gy - 2 * k) / ry, e = sqrtf(u * u + v * v);
        if (e < 1) blend(x, y, W, a0 * (1 - e * e));
      }
  }
  // listening: sound coming in from both sides
  if (z.mood == LISTEN)
    for (int i = 0; i < 3; i++) {
      const float p = fmodf(z.t * .7f + i / 3.0f, 1), rad = R * 1.25f + R * 1.3f * (1 - p), a = sinf(p * PI_F) * .5f;
      stroke_arc(cx, cy, rad, -.35f, .35f, 4 * k, glow, a);
      stroke_arc(cx, cy, rad, PI_F - .35f, PI_F + .35f, 4 * k, glow, a);
    }
  // happy: rays all around, like a drawn light bulb
  if (z.mood == HAPPY)
    for (int i = 0; i < 10; i++) {
      const float an = i * (2 * PI_F / 10) + z.t * .8f, pl = .5f + .5f * sinf(z.t * 9 + i * 1.7f);
      const float r1 = Rb * (1.22f + .05f * pl), r2 = Rb * (1.42f + .18f * pl);
      const float p[4] = {cx + cosf(an) * r1, cy + sinf(an) * r1, cx + cosf(an) * r2, cy + sinf(an) * r2};
      stroke_poly(p, 2, 5 * k, glow, .5f + .4f * pl);
    }

#ifdef SPAT_ART
  // arms and legs: rubber hoses, black with a white line around them (the gloves and shoes are on top)
  for (int i = 0; i < 4; i++) {
    const float *l = z.limb[i];
    if (l[6] == 0) continue;
    float ex, ey;
    hose(l[0], l[1], l[2], l[3], l[4], l[5], 15 * k, W, ex, ey);
    hose(l[0], l[1], l[2], l[3], l[4], l[5], 9 * k, rgb(0x000000), ex, ey);
  }
  z.tipx = z.ttx; z.tipy = z.tty;
  (void) sx; (void) sy; (void) q;
  if (false)
#endif
  {
  // the legs and big shoes (behind the bulb)
  const float hipy = cy + 1.62f * Rb, footy = gy - 7 * k;
  for (int i = 0; i < 2; i++) {
    const float sg = i == 0 ? -1.0f : 1.0f;
    const float fx = z.gx + sg * Rb * (z.mood == SAD ? .22f : .38f) + lean * Rb * .3f, fy = footy - z.lift[i] - z.hop * .55f;
    float ex, ey;
    hose(cx + sg * Rb * .12f, hipy, fx, fy, Rb * .78f, sg, 8.5f * k, W, ex, ey);
    ellipse(ex + sg * 8 * k, ey + 1 * k, 19 * k, 10 * k, W, 1);
    const float sole[4] = {ex - 9 * k + sg * 8 * k, ey + 5 * k, ex + 9 * k + sg * 8 * k, ey + 5 * k};
    stroke_poly(sole, 2, 2 * k, rgb(0x000000), 1);
    ellipse(ex + sg * 4 * k, ey - 4 * k, 4 * k, 2.5f * k, rgb(0x000000), 1);   // a lace hole
  }

  // the bulb: black glass with a thick white edge, a white screw base; light from the filament inside
  {
    const float ow = 5.5f * k, sm = 14 * k;
    const float g1 = cy + .5f * Rb, g2 = cy + 1.12f * Rb, b2 = cy + 1.52f * Rb, t2 = cy + 1.64f * Rb;
    const Col glass = rgb(0x0B0B0D), blk = rgb(0x000000);
    const float fcy = cy + .5f * Rb, inten = .18f + .38f * L * (.6f + .4f * z.warm);
    const float gw = 18 * k, ga = .2f * L + .25f * z.warm, pad = gw * 3;
    auto dist = [&](float px, float py, int &part) {
      const float X = (px - cx) / sx, Y = (py - cy) / sy, ax = fabsf(px - cx);
      const float dg = sqrtf(X * X + Y * Y) - Rb;
      const float tn = clampf((py - g1) / (g2 - g1), 0, 1), hn = Rb * (.62f - .27f * tn);
      const float dn = fmaxf(ax - hn, fmaxf(g1 - py, py - g2));
      const float hh = clampf(.5f + .5f * (dn - dg) / sm, 0, 1);
      const float dglass = dn * (1 - hh) + dg * hh - sm * hh * (1 - hh);   // smooth union: a pear
      const float ridge = 4.5f * k * (.5f + .5f * sinf((py - g2) / Rb * 2 * PI_F * 3.2f));
      const float db = fmaxf(ax - (Rb * .36f + ridge), fmaxf(g2 - 2 * k - py, py - b2));
      const float tw = Rb * .2f * (1 - clampf((py - b2) / (t2 - b2), 0, 1) * .5f);
      const float dt = fmaxf(ax - tw, fmaxf(b2 - py, py - t2));
      const float dbase = fminf(db, dt);
      part = dbase < dglass ? 1 : 0;
      return fminf(dglass, dbase);
    };
    int ax, ay, bx, by;
    if (box(cx - Rb * sx - pad, cy - Rb * sy - pad, cx + Rb * sx + pad, t2 + pad, ax, ay, bx, by))
      for (int y = ay; y < by; y++)
        for (int x = ax; x < bx; x++) {
          const float px = x + .5f, py = y + .5f;
          int part = 0;
          const float d = dist(px, py, part);
          if (d > pad) continue;
          if (d > 0) {   // the light around it
            if (part == 0) blend(x, y, glow, ga * glow_of(d, gw));
            blend(x, y, W, clampf(.5f - d, 0, 1));
            continue;
          }
          if (part == 1) {   // the base: white with black grooves, slanted
            const float g = sinf(((py - g2) - (px - cx) * .18f) / Rb * 2 * PI_F * 3.2f);
            blend(x, y, W, 1);
            if (d < -ow * .5f) blend(x, y, blk, clampf((g - .72f) * 6, 0, 1));   // thin grooves
            continue;
          }
          const float r = hypotf(px - cx, py - fcy) / (Rb * .6f);
          blend(x, y, glass, 1);
          blend(x, y, glow, inten * expf(-r * r));
          if (d > -ow - 1) blend(x, y, W, clampf(d + ow + .5f, 0, 1));   // the edge, soft on the inside too
        }
    // ink running down the inside of the glass
    const float xs[4] = {-.48f, -.18f, .28f, .55f};
    for (int i = 0; i < 4; i++) {
      const float xo = xs[i] * Rb, top = cy - sqrtf(fmaxf(0, 1 - xs[i] * xs[i])) * Rb + 7 * k;
      const float len = Rb * (.08f + .22f * fmodf(z.t * .07f + i * .37f, 1)) * (i == 1 ? .6f : 1);
      const float wd = (i & 1 ? 3 : 4.5f) * k;
      const float p[4] = {cx + xo, top, cx + xo, top + len};
      stroke_poly(p, 2, wd, W, .9f);
      ellipse(cx + xo, top + len, wd * .75f, wd * .9f, W, .9f);
    }
    // the shine: a white curved stroke on the glass
    stroke_arc(cx, cy, Rb * .8f, PI_F * 1.1f, PI_F * 1.38f, 5 * k, W, .95f);
    ellipse(cx + cosf(PI_F * 1.48f) * Rb * .8f, cy + sinf(PI_F * 1.48f) * Rb * .8f, 3 * k, 3 * k, W, .95f);
    // the filament: a white brush zigzag low in the glass on two wires; yellow and hot while it thinks
    const Col fc = warmcol(1), fg = warmcol(1);
    const float fy0 = cy + .58f * Rb, fw = .24f * Rb;
    const float w1[4] = {cx - fw, fy0, cx - fw * .7f, g2}, w2[4] = {cx + fw, fy0, cx + fw * .7f, g2};
    stroke_poly(w1, 2, 2.5f * k, W, .85f);
    stroke_poly(w2, 2, 2.5f * k, W, .85f);
    float zz[14];
    for (int i = 0; i < 7; i++) { zz[2 * i] = cx - fw + i * (2 * fw / 6); zz[2 * i + 1] = fy0 - ((i & 1) ? 10 : 0) * k; }
    stroke_poly(zz, 7, 4 * k, fc, 1, &fg, (.35f + .5f * z.warm) * fminf(1, L), (6 + 6 * z.warm) * k);
    z.tipx = cx; z.tipy = cy - Rb * sy;
  }

  // the face, in white ink
  const float fx = cx + z.lx * 12 * k * sx, fy = cy - Rb * .02f * sy + z.ly * 8 * k;
  for (int sg = -1; sg <= 1; sg += 2) ellipse(fx + sg * 52 * k * sx, fy + 18 * k, 13 * k, 7 * k, W, .14f + .2f * z.blush);   // soft round cheeks
  if (z.blush > .02f)   // cartoon blush: little stripes on the cheeks
    for (int sg = -1; sg <= 1; sg += 2)
      for (int j = 0; j < 3; j++) {
        const float bx = fx + sg * 52 * k * sx + (j - 1) * 6 * k, byy = fy + 18 * k;
        const float p[4] = {bx - 2 * k, byy + 4 * k, bx + 2 * k, byy - 4 * k};
        stroke_poly(p, 2, 2.2f * k, W, .8f * z.blush);
      }
  draw_eye(fx - 31 * k * sx, fy - 8 * k, -1);
  draw_eye(fx + 31 * k * sx, fy - 8 * k, 1);
  draw_brow(fx - 31 * k * sx, fy - 8 * k, -1);
  draw_brow(fx + 31 * k * sx, fy - 8 * k, 1);
  draw_mouth(fx, fy - 6 * k);

  // the arms, in front: rubber hoses with cartoon gloves
  for (int i = 0; i < 2; i++) {
    const float sg = i == 0 ? -1.0f : 1.0f;
    const float shx = cx + sg * Rb * .86f * sx, shy = cy + Rb * .4f * sy;
    float ex, ey;
    hose(shx, shy, cx + z.hx[i] * Rb, cy + z.hy[i] * Rb, Rb * 1.3f, sg, 8.5f * k, W, ex, ey);
    const Col blk = rgb(0x000000);
    ellipse(ex, ey, 12 * k, 11 * k, W, 1);
    ellipse(ex - sg * 9 * k, ey - 6 * k, 5.5f * k, 4.5f * k, W, 1);   // the thumb
    for (int f = -1; f <= 1; f += 2) {   // two lines between the fingers
      const float p[4] = {ex + f * 4 * k, ey + 2 * k, ex + f * 4 * k, ey + 9 * k};
      stroke_poly(p, 2, 1.8f * k, blk, 1);
    }
  }

  }

  // thinking: little dots of light going round the top
  if (z.mood == THINK)
    for (int i = 0; i < 3; i++) {
      const float a = z.t * 2.4f + i * 2.09f;
      ellipse(z.tipx + cosf(a) * 34 * k, z.tipy - 22 * k + sinf(a) * 10 * k, (5 + 1.5f * sinf(a)) * k, (5 + 1.5f * sinf(a)) * k, warmcol(1), .5f + .4f * sinf(a));
    }

  // the bits: ink drops, splats, ripples, tears, sparks
  for (int i = 0; i < z.np; i++) {
    const Part &p = z.parts[i];
    const float a = clampf(p.life / p.max, 0, 1);
    switch (p.k) {
      case 0: ellipse(p.x, p.y, p.r, p.r * 1.15f, W, 1); break;
      case 1: {   // a splat on the floor: a blob and a few specks
        ellipse(p.x, p.y - 1 * k, p.r * 2.2f, p.r * .55f, W, a);
        ellipse(p.x - p.r * 2.8f, p.y - 2 * k, p.r * .35f, p.r * .35f, W, a);
        ellipse(p.x + p.r * 2.6f, p.y - 3 * k, p.r * .3f, p.r * .3f, W, a);
        break;
      }
      case 2: if (p.r > 0) stroke_arc(p.x, p.y, p.r, 0, 2 * PI_F - .001f, 3 * k, W, a * .6f); break;
      case 3: ellipse(p.x, p.y, 4 * k, 6 * k, W, a); break;
      case 4: {
        const float r = p.r * sinf(a * PI_F);
        const float h1[4] = {p.x - r, p.y, p.x + r, p.y}, v1[4] = {p.x, p.y - r, p.x, p.y + r};
        stroke_poly(h1, 2, 2.5f * k, W, a);
        stroke_poly(v1, 2, 2.5f * k, W, a);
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

#ifdef SPAT_ART
// the drawn Spat: which pose and face, and where (LVGL images; on the main loop, never in the drawing task)
inline const lv_image_dsc_t *dsc_of(const art::Img *i) {
  static const art::Img *key[320];   // every picture Spat has (lamps, face, shoes, all the turned gloves)
  static lv_image_dsc_t d[320];
  static int n = 0;
  for (int j = 0; j < n; j++) if (key[j] == i) return &d[j];
  if (n == 320) return nullptr;
  lv_image_dsc_t &x = d[n];
  memset(&x, 0, sizeof x);
  x.header.magic = LV_IMAGE_HEADER_MAGIC;
  x.header.cf = LV_COLOR_FORMAT_RGB565A8;
  x.header.w = i->w;
  x.header.h = i->h;
  x.header.stride = i->w * 2;
  x.data = i->px;
  x.data_size = (uint32_t) i->w * i->h * 3;
  key[n] = i;
  return &d[n++];
}
inline void put(lv_obj_t *o, const art::Img *i, float cx, float cy) {   // a picture, centred on cx, cy (screen)
  const lv_image_dsc_t *d = dsc_of(i);
  if (d == nullptr) return;
  if (lv_image_get_src(o) != d) lv_image_set_src(o, d);
  lv_obj_set_pos(o, (int32_t) lroundf(cx - i->w / 2.0f), (int32_t) lroundf(cy - i->h / 2.0f));
}
inline void put_at(lv_obj_t *o, const art::Img *i, int px, int py, float x, float y) {   // point px, py of it at x, y
  const lv_image_dsc_t *d = dsc_of(i);
  if (d == nullptr) return;
  if (lv_image_get_src(o) != d) lv_image_set_src(o, d);
  lv_obj_set_pos(o, (int32_t) lroundf(x - px), (int32_t) lroundf(y - py));
}
// a glove turned rot degrees: one of its pre-turned pictures (the panel never turns a picture itself). It keeps the
// picture it has until the angle is well past the next one, so it does not flick between two.
inline int glove_frame(const art::Glove &g, float rot, int cur) {
  const bool round = g.n * g.step >= 360;
  auto off = [&](int k) { float d = rot - (g.a0 + k * g.step); if (round) { while (d > 180) d -= 360; while (d < -180) d += 360; } return fabsf(d); };
  int k = (int) lroundf((rot - g.a0) / g.step);
  if (round) k = ((k % g.n) + g.n) % g.n;
  else k = k < 0 ? 0 : k >= g.n ? g.n - 1 : k;
  if (cur >= 0 && cur < g.n && off(cur) < g.step * .75f) return cur;
  return k;
}
inline float angle_to(float rot) { while (rot > 180) rot -= 360; while (rot < -180) rot += 360; return rot; }
inline void place() {
  State &z = s();
  if (z.ib == nullptr) return;
  const int m = z.mood;
  const float sc = 2 * z.k;   // the screen's scale (1 on the 600 px high panel); a drawing pixel is 2 screen pixels
  // moving: breathing, swaying, leaning into what it hears, bouncing with its words, hopping for joy
  const float sway = (sinf(z.t * 1.3f) * 6 + (m == LISTEN ? 8 : 0) + (m == THINK ? 6 * sinf(z.t * .9f) : 0) +
                      (m == TALK ? 6 * sinf(z.t * 2.1f) : 0) + z.jig * 9 * sinf(z.t * 18) + z.lx * 4) * sc;
  const float bob = (sinf(z.t * 2.2f) * 3 + (m == TALK ? z.amp * 7 : 0) + (m == SAD ? 10 + 2 * sinf(z.t * 1.1f) : 0)) * sc;
  // the cap turns with the way it leans
  const int li = m == LISTEN || sway > 7 * sc ? art::CAP_RIGHTER : sway < -7 * sc ? art::CAP_LEFT : art::CAP_RIGHT;
  const art::Lamp &P = art::lamps[li];
  const float gcx = (P.gx0 + P.gx1) / 2.0f, gh = (float) (P.gy1 - P.gy0), gw = (float) (P.gx1 - P.gx0);
  const float floor_y = z.cvy + 2 * z.gy, leg = 88 * sc, hop = z.hop * 2;
  const float x0 = z.cvx + z.W - gcx + sway;            // the lamp's top left
  const float y0 = floor_y - leg - P.by + bob - hop;
  put(z.ib, P.img, x0 + P.img->w / 2.0f, y0 + P.img->h / 2.0f);
  // the filament: a glow in the mood colour and a white-hot core, as bright as the light
  const float L = clampf(z.lit, 0, 1.2f) / 1.2f;
  const lv_color_t mc = lv_color_make((uint8_t) z.gr, (uint8_t) z.gg, (uint8_t) z.gb);
  put(z.ifl, P.fil, x0 + P.fx + P.fil->w / 2.0f, y0 + P.fy + P.fil->h / 2.0f);
  lv_obj_set_style_image_recolor(z.ifl, mc, 0);
  lv_obj_set_style_image_recolor_opa(z.ifl, (lv_opa_t) (255 * clampf(.55f + z.warm, 0, 1)), 0);
  lv_obj_set_style_image_opa(z.ifl, (lv_opa_t) (255 * clampf(.5f + .7f * L, 0, 1)), 0);
  put(z.ic, P.core, x0 + P.fx + P.core->w / 2.0f, y0 + P.fy + P.core->h / 2.0f);
  lv_obj_set_style_image_recolor(z.ic, mc, 0);
  lv_obj_set_style_image_recolor_opa(z.ic, (lv_opa_t) (50 * z.warm), 0);
  lv_obj_set_style_image_opa(z.ic, (lv_opa_t) (255 * clampf(.55f + .45f * L, 0, 1)), 0);
  // the face, in front of the light
  const float fx = x0 + gcx + z.lx * 6, ey = y0 + P.gy0 + gh * .36f + z.ly * 3, my = y0 + P.gy0 + gh * .56f + z.ly * 2;
  const art::Img *eyes = m == HAPPY ? &art::face_joy : z.open < .35f ? &art::face_blink : m == SAD ? &art::face_sad_eyes : &art::face_eyes;
  const art::Img *mouth = &art::face_smile;
  switch (m) {
    case LISTEN: mouth = &art::face_o; break;
    case THINK: mouth = &art::face_smirk; break;
    case TALK: mouth = z.amp < .2f ? &art::face_smile : z.amp < .55f ? &art::face_grin : &art::face_open; break;
    case HAPPY: mouth = &art::face_open; break;
    case SAD: mouth = &art::face_frown; break;
    default: break;
  }
  if (z.wave > 0 && m != HAPPY && m != SAD) mouth = &art::face_smirk;
  put(z.ie, eyes, fx, ey);
  put(z.im, mouth, fx, my);
  // the arms: from the sides of the glass to the hands (where update() wants them, in glass radii), gloves on the end
  const float gx = x0 + gcx, gy = y0 + (P.gy0 + P.gy1) / 2.0f, Rs = gw / 2;
  const int talk_hand = (int) (z.t / 1.4f) % 4;
  for (int i = 0; i < 2; i++) {
    const float sg = i == 0 ? -1.0f : 1.0f;
    const float ax = gx + sg * (Rs - 10 * sc), ay = y0 + P.gy0 + gh * .74f;
    float tx = gx + z.hx[i] * Rs, ty = gy + z.hy[i] * Rs, cx, cy;
    const float len = Rs * 1.45f;
    hose_geo(ax, ay, tx, ty, len, sg, cx, cy);
    int g = art::G_OPEN;
    switch (m) {
      case LISTEN: g = i == 1 ? art::G_CUP : art::G_OPEN; break;
      case THINK: g = art::G_FIST; break;
      case TALK: {
        static const int seq[4] = {art::G_OPEN, art::G_POINT, art::G_OPEN, art::G_THUMB};
        g = i == 1 ? seq[talk_hand] : art::G_OPEN;
        if (i == 1 && fmodf(z.st, 9.0f) > 7.2f) g = art::G_CAN;   // a little tag in between
        break;
      }
      case HAPPY: g = i == 1 ? art::G_PEACE : art::G_FIST; break;
      default: break;
    }
    if (i == 1 && z.wave > 0 && m != HAPPY && m != SAD) g = art::G_WAVE;
    const art::Glove &gl = art::gloves[g][i];
    float rot = angle_to(atan2f(ty - cy, tx - cx) * 57.29578f - gl.dir);
    if (g != art::G_OPEN && g != art::G_FIST && g != art::G_POINT) rot = clampf(rot, -45, 45);   // these stay upright
    const int k = glove_frame(gl, rot, z.gsel[i] == g ? z.gk[i] : -1);
    z.gsel[i] = g; z.gk[i] = k;
    put_at(z.ig[i], gl.rot[k].img, gl.rot[k].px, gl.rot[k].py, tx, ty);
    float *l = z.limb[i];
    l[0] = (ax - z.cvx) / 2; l[1] = (ay - z.cvy) / 2; l[2] = (tx - z.cvx) / 2; l[3] = (ty - z.cvy) / 2; l[4] = len / 2; l[5] = sg; l[6] = 1;
  }
  // the legs: from under the base to the shoes on the floor (a foot taps, both leave the floor when it jumps)
  for (int i = 0; i < 2; i++) {
    const float sg = i == 0 ? -1.0f : 1.0f;
    const float hx = x0 + P.bx + sg * 9 * sc, hy = y0 + P.by - 6 * sc;
    const int sh = hop > 8 * sc ? art::S_JUMP : z.lift[i] > 2 * z.k ? art::S_TAP : art::S_STAND;
    const art::Piece &pc = art::shoes[sh][i];
    float tx = x0 + gcx + sg * 44 * sc - sway * .3f, ty = floor_y - (pc.img->h - pc.py) - z.lift[i] * 2 - hop * .6f, cx, cy;
    const float len = leg * 1.35f;
    hose_geo(hx, hy, tx, ty, len, sg, cx, cy);   // knees out
    put_at(z.is[i], pc.img, pc.px, pc.py, tx, ty);
    float *l = z.limb[2 + i];
    l[0] = (hx - z.cvx) / 2; l[1] = (hy - z.cvy) / 2; l[2] = (tx - z.cvx) / 2; l[3] = (ty - z.cvy) / 2; l[4] = len / 2; l[5] = sg; l[6] = 1;
  }
  // for the drawing behind it (in drawing pixels): the light, the top (thinking dots), the eyes (tears)
  z.bx = (fx - z.cvx) / 2;
  z.by = (gy - z.cvy) / 2;
  z.br = Rs / 2;
  z.ttx = z.bx; z.tty = (y0 - z.cvy) / 2 + 6 * z.k;
  z.tex = z.bx; z.tey = (ey - z.cvy) / 2 + 10 * z.k; z.tew = 26 * z.k;
}
#else
inline void place() {}
#endif

// time passes: move, draw, show (the simulator, step by step)
inline void step(float dt) {
  State &z = s();
  if (z.ov == nullptr || z.mood == HIDDEN) return;
  apply_tap();
  update(dt);
  if (z.mood == HIDDEN) { hide(); return; }
  place();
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
  place();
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
#ifdef SPAT_ART
  z.cvx = (sw - 2 * z.W) / 2;
  z.cvy = top;
  lv_obj_t **imgs[9] = {&z.ib, &z.ifl, &z.ic, &z.ie, &z.im, &z.is[0], &z.is[1], &z.ig[0], &z.ig[1]};
  for (lv_obj_t **o : imgs) {
    *o = lv_image_create(z.ov);
    lv_obj_remove_flag(*o, LV_OBJ_FLAG_CLICKABLE);
  }
#endif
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
#ifdef SPAT_ART
  z.ib = z.ifl = z.ic = z.ie = z.im = nullptr;
  z.ig[0] = z.ig[1] = z.is[0] = z.is[1] = nullptr;
#endif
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
