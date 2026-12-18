// Painters: bright heads run along the lines, each painting the network in
// its own colour. They turn at random at every fork and paint over each
// other, so the picture never settles. Where two meet they flash and trade
// colours.
#include "../instruments/Walk.h"
#include "ActKit.h"

namespace wv {
namespace {

RGBf paint[kMaxLeds] WV_BIG;
float wet[kMaxLeds] WV_BIG;

class Painters : public Act {
  struct Head {
    uint16_t cur, next;
    float p, len, speed, hue, flash, cool;
  };
  static constexpr int kHeads = 9;
  Head heads[kHeads];
  float t = 0.f;

  static float hu(const WallMap& m, const Head& h) { return m.u[h.cur] + (m.u[h.next] - m.u[h.cur]) * h.p; }
  static float hv(const WallMap& m, const Head& h) { return m.v[h.cur] + (m.v[h.next] - m.v[h.cur]) * h.p; }

 public:
  const char* name() const override { return "Painters"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    for (int i = 0; i < m.n; i++) {
      paint[i] = RGBf{0, 0, 0};
      wet[i] = 0.f;
    }
    t = e.rng.range(0.f, 100.f);
    for (int k = 0; k < kHeads; k++) {
      Head& h = heads[k];
      h.cur = (uint16_t)e.rng.below(m.n);
      int nx = randomStep(m, e.rng, kNone, h.cur, 0.f);
      h.next = (uint16_t)(nx == kNone ? h.cur : nx);
      h.len = maxf(m.linkLen(h.cur, h.next), 0.5f);
      h.p = 0.f;
      h.speed = e.rng.range(60.f, 105.f);
      h.hue = (float)k / kHeads;
      h.flash = 0.f;
      h.cool = 1.f;
    }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float dry = fexp(-dt / 20.f), wd = fexp(-dt / 0.8f);
    for (int i = 0; i < m.n; i++) {
      paint[i] = paint[i] * dry;
      wet[i] *= wd;
    }
    // two heads that meet flash and trade colours
    for (int a = 0; a < kHeads; a++) {
      Head& A = heads[a];
      if (A.cool > 0.f) continue;
      for (int b = a + 1; b < kHeads; b++) {
        Head& B = heads[b];
        if (B.cool > 0.f) continue;
        float du = hu(m, A) - hu(m, B), dv = hv(m, A) - hv(m, B);
        if (du * du + dv * dv < 16.f) {
          float h = A.hue;
          A.hue = B.hue;
          B.hue = h;
          A.flash = B.flash = 1.f;
          A.cool = B.cool = 2.f;
          break;
        }
      }
    }
    float pace = 0.8f + 0.5f * s.drive;
    for (Head& h : heads) {
      h.cool -= dt;
      h.flash *= fexp(-dt / 0.2f);
      RGBf col = s.wrap(h.hue + t * 0.006f), hot = whiten(col, 0.6f);
      float step = h.speed * pace * dt;
      while (step > 0.f) {
        float rest = (1.f - h.p) * h.len;
        if (step < rest) {
          h.p += step / h.len;
          break;
        }
        step -= rest;
        paint[h.next] = col;
        wet[h.next] = 1.f;
        int nx = randomStep(m, e.rng, h.cur, h.next, 0.f);
        uint16_t prev = h.cur;
        h.cur = h.next;
        h.next = (uint16_t)(nx == kNone ? prev : nx);  // dead end: turn around
        h.len = maxf(m.linkLen(h.cur, h.next), 0.5f);
        h.p = 0.f;
      }
      float u = hu(m, h), v = hv(m, h);
      m.forEachNear(u, v, 8.f, [&](int i, float d2) { out.add(i, hot, 0.9f * fexp(-d2 * (1.f / 9.f))); });
      if (h.flash > 0.03f)
        m.forEachNear(u, v, 24.f, [&](int i, float d2) { out.add(i, hot, h.flash * fexp(-d2 * (1.f / 110.f))); });
    }
    for (int i = 0; i < m.n; i++) out.add(i, paint[i], 0.2f + 0.65f * wet[i] * wet[i]);
  }
};

Painters instance;

}  // namespace

Act* actPainters() { return &instance; }

}  // namespace wv
