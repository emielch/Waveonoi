// Rain: drops run down the lines of the network like rain down a window.
// They pick up speed, fork where the lines fork, and splash at the bottom.
#include "../instruments/Walk.h"
#include "ActKit.h"

namespace wv {
namespace {

RGBf rainGlow[kMaxLeds] WV_BIG;

class Rain : public Act {
  struct Drop {
    bool on;
    uint16_t cur, next;
    uint8_t rise;
    float p, len, speed, hue, amp;
  };
  static constexpr int kDrops = 48, kTops = 160;
  Drop drops[kDrops];
  uint16_t tops[kTops];
  int nTops = 0;
  float next = 0.f, t = 0.f;

  Drop* freeDrop() {
    for (auto& d : drops)
      if (!d.on) return &d;
    return nullptr;
  }

  static void splash(const WallMap& m, int at, const RGBf& col) {
    RGBf hot = whiten(col, 0.6f);
    m.forEachNear(m.u[at], m.v[at], 11.f, [&](int i, float d2) { maxInto(rainGlow[i], hot * (1.3f * (1.f - d2 * (1.f / 121.f)))); });
  }

 public:
  const char* name() const override { return "Rain"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    for (int i = 0; i < m.n; i++) rainGlow[i] = RGBf{0, 0, 0};
    for (auto& d : drops) d.on = false;
    // where drops start: the LEDs along the top of the wall
    int count = 0;
    for (int i = 0; i < m.n; i++) count += m.v[i] > m.vMax - 24.f;
    nTops = 0;
    int seen = 0;
    for (int i = 0; i < m.n && nTops < kTops; i++) {
      if (m.v[i] <= m.vMax - 24.f) continue;
      if (seen++ * kTops / (count > kTops ? count : kTops) >= nTops) tops[nTops++] = (uint16_t)i;
    }
    next = 0.f;
    t = e.rng.range(0.f, 60.f);
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float decay = fexp(-dt / 0.55f);
    for (int i = 0; i < m.n; i++) rainGlow[i] = rainGlow[i] * decay;

    next -= dt;
    for (int k = 0; k < 4 && next <= 0.f; k++) {
      next += e.rng.range(0.05f, 0.17f) * (1.6f - 1.f * s.drive);
      Drop* d = freeDrop();
      if (!d || !nTops) break;
      int at = tops[e.rng.below(nTops)];
      int nx = randomStep(m, e.rng, kNone, at, -4.f);
      if (nx == kNone) continue;
      *d = Drop{true, (uint16_t)at, (uint16_t)nx, 0, 0.f, maxf(m.linkLen(at, nx), 0.5f), e.rng.range(40.f, 75.f),
                m.u[at] / m.uMax * 0.6f + t * 0.012f + e.rng.range(-0.04f, 0.04f), e.rng.range(0.55f, 1.f)};
    }
    if (next < 0.f) next = 0.f;

    for (auto& d : drops) {
      if (!d.on) continue;
      d.speed = minf(d.speed + 75.f * dt, 200.f);
      RGBf col = s.wrap(d.hue) * d.amp;
      float step = d.speed * dt;
      while (step > 0.f) {
        float rest = (1.f - d.p) * d.len;
        if (step < rest) {
          d.p += step / d.len;
          break;
        }
        step -= rest;
        int from = d.cur, at = d.next;
        maxInto(rainGlow[at], col);
        d.rise = m.v[at] > m.v[from] ? d.rise + 1 : 0;
        int nx = randomStep(m, e.rng, from, at, -4.f);
        if (nx == kNone || m.v[at] < 4.f) {  // the bottom, or the end of a line
          splash(m, at, col);
          d.on = false;
          break;
        }
        if (d.rise > 5) {  // it would have to climb: it drips off
          d.on = false;
          break;
        }
        if (m.deg[at] >= 3 && e.rng.chance(0.3f)) {  // a fork: sometimes it takes both ways
          Drop* q = freeDrop();
          int alt = q ? randomStep(m, e.rng, from, at, -4.f, [&](int i) { return i == nx; }) : kNone;
          if (alt != kNone && branchRise(m, at, alt) < 0.2f) {
            *q = d;
            q->cur = (uint16_t)at;
            q->next = (uint16_t)alt;
            q->len = maxf(m.linkLen(at, alt), 0.5f);
            q->p = 0.f;
            q->amp = d.amp * 0.85f;
          }
        }
        d.cur = (uint16_t)at;
        d.next = (uint16_t)nx;
        d.len = maxf(m.linkLen(at, nx), 0.5f);
        d.p = 0.f;
      }
      if (!d.on) continue;
      RGBf hot = whiten(col, 0.65f);
      maxInto(rainGlow[d.cur], col * (1.f - d.p));
      out.add(d.cur, hot, 1.f - d.p);
      out.add(d.next, hot, d.p);
    }
    for (int i = 0; i < m.n; i++) out.add(i, rainGlow[i], 1.f);
  }
};

Rain instance;

}  // namespace

Act* actRain() { return &instance; }

}  // namespace wv
