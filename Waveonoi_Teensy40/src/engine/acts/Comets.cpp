// Comets: a handful of bright heads race around the wall in wide orbits and
// draw long tails of colour that fade behind them.
#include "ActKit.h"

namespace wv {
namespace {

RGBf trail[kMaxLeds] WV_BIG;

class Comets : public Act {
  struct Comet {
    float u, v, du, dv, hue;
  };
  static constexpr int kComets = 5;
  Comet comets[kComets];
  float t = 0.f;

 public:
  const char* name() const override { return "Comets"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    t = e.rng.range(0.f, 100.f);
    for (int i = 0; i < m.n; i++) trail[i] = RGBf{0, 0, 0};
    for (int k = 0; k < kComets; k++) {
      Comet& c = comets[k];
      float a = e.rng.range(0.f, kTau), r = e.rng.range(50.f, 150.f);
      c.u = m.uMax * 0.5f + r * fcos(a);
      c.v = m.vMax * 0.5f + r * fsin(a) * 0.7f;
      float dir = k & 1 ? 1.f : -1.f, spd = e.rng.range(130.f, 190.f);
      c.du = -fsin(a) * spd * dir;
      c.dv = fcos(a) * spd * dir;
      c.hue = k * 0.618034f;
    }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float decay = fexp(-dt / 0.9f);
    for (int i = 0; i < m.n; i++) trail[i] = trail[i] * decay;
    // the centre they orbit wanders, so the orbits keep changing
    float cu = m.uMax * (0.5f + 0.2f * fsin(t * 0.13f)), cv = m.vMax * (0.5f + 0.18f * fsin(t * 0.17f + 2.f));
    float cruise = 150.f + 70.f * s.drive;
    int steps = (int)(dt / 0.006f) + 1;
    float h = dt / steps;
    for (int k = 0; k < kComets; k++) {
      Comet& c = comets[k];
      RGBf col = s.wrap(c.hue + t * 0.01f), hot = whiten(col, 0.45f);
      for (int q = 0; q < steps; q++) {
        float du = c.u - cu, dv = c.v - cv;
        float d = sqrtf(du * du + dv * dv) + 1e-3f;
        float pull = 380.f / (d + 70.f);  // like a spring close by, steady far away
        c.du -= du * pull * h;
        c.dv -= dv * pull * 1.7f * h;  // the wall is wider than it is high: so are the orbits
        float spd = sqrtf(c.du * c.du + c.dv * c.dv) + 1e-3f;
        float adj = 1.f + (cruise - spd) / spd * minf(1.f, h * 1.5f);
        c.du *= adj;
        c.dv *= adj;
        c.u += c.du * h;
        c.v += c.dv * h;
        m.forEachNear(c.u, c.v, 15.f, [&](int i, float d2) {
          float x = 1.f - d2 * (1.f / 225.f);
          maxInto(trail[i], col * (x * x));
        });
      }
      m.forEachNear(c.u, c.v, 14.f, [&](int i, float d2) {
        float x = 1.f - d2 * (1.f / 196.f);
        out.add(i, hot, x * x);
      });
    }
    for (int i = 0; i < m.n; i++) out.add(i, trail[i], 1.f);
    ambient(m, s, out, t, 0.012f);
  }
};

Comets instance;

}  // namespace

Act* actComets() { return &instance; }

}  // namespace wv
