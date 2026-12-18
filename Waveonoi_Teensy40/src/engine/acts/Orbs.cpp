// Orbs: big soft balls of colour drift across the wall, bounce gently off the
// edges and mix where they overlap. After the wall's first animation, with a
// few small quick ones among the big slow ones.
#include "ActKit.h"

namespace wv {
namespace {

class Orbs : public Act {
  struct Orb {
    float u, v, du, dv, r, hue, phase;
  };
  static constexpr int kOrbs = 8, kBig = 5;
  Orb orbs[kOrbs];
  float t = 0.f;

 public:
  const char* name() const override { return "Orbs"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    t = 0.f;
    for (int k = 0; k < kOrbs; k++) {
      Orb& o = orbs[k];
      bool big = k < kBig;
      o.u = e.rng.range(0.f, m.uMax);
      o.v = e.rng.range(0.f, m.vMax);
      float a = e.rng.range(0.f, kTau), spd = big ? e.rng.range(20.f, 40.f) : e.rng.range(45.f, 80.f);
      o.du = spd * fcos(a);
      o.dv = spd * fsin(a);
      o.r = big ? e.rng.range(90.f, 140.f) : e.rng.range(38.f, 58.f);
      o.hue = k * 0.618034f;
      o.phase = e.rng.range(0.f, kTau);
    }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float pace = 0.75f + 0.5f * s.drive;
    RGBf col[kOrbs];
    float inv[kOrbs];
    for (int k = 0; k < kOrbs; k++) {
      Orb& o = orbs[k];
      o.u += o.du * dt * pace;
      o.v += o.dv * dt * pace;
      // past the edge it is pushed back: it drifts half out of sight and returns
      float push = 70.f * dt;
      if (o.u > m.uMax)
        o.du -= push;
      else if (o.u < 0.f)
        o.du += push;
      if (o.v > m.vMax)
        o.dv -= push;
      else if (o.v < 0.f)
        o.dv += push;
      float r = o.r * (1.f + 0.12f * fsin(t * 0.4f + o.phase));
      inv[k] = 1.f / (r * r);
      col[k] = s.wrap(o.hue + t * 0.012f) * (k < kBig ? 0.6f : 0.9f);
    }
    for (int i = 0; i < m.n; i++) {
      float u = m.u[i], v = m.v[i];
      for (int k = 0; k < kOrbs; k++) {
        float du = u - orbs[k].u, dv = v - orbs[k].v;
        float x = 1.f - (du * du + dv * dv) * inv[k];
        if (x > 0.f) out.add(i, col[k], x * x * x);
      }
    }
  }
};

Orbs instance;

}  // namespace

Act* actOrbs() { return &instance; }

}  // namespace wv
