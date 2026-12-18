// Flames: the wall as a fireplace. Tongues of fire lick up from the bottom,
// in the colours of the palette, and sparks fly up out of them.
#include "ActKit.h"

namespace wv {
namespace {

float gridF[CoarseGrid::kMax] WV_BIG;

class Flames : public Act {
  struct Spark {
    bool on;
    float u, v, du, dv, age, life, wob;
  };
  static constexpr int kSparks = 14;
  Spark sparks[kSparks];
  CoarseGrid G;
  float t = 0.f, next = 0.f, ox = 0.f;

 public:
  const char* name() const override { return "Flames"; }

  void start(Engine& e, Show&) override {
    G.fit(e.map, gridF, 12.f);
    for (auto& p : sparks) p.on = false;
    t = 0.f;
    next = 0.5f;
    ox = e.rng.range(0.f, 100.f);
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    const float tt = t, lift = 1.f / (0.8f + 0.45f * s.drive), ih = 1.f / m.vMax;
    G.fill([&](float u, float v) {
      float x = u * 0.02f + ox, y = v * 0.013f - tt * 0.8f;
      float n = vnoise3(x, y, tt * 0.3f) * 0.62f + vnoise3(x * 2.2f + 5.f, y * 2.2f - tt * 0.6f, tt * 0.45f) * 0.38f;
      return n * 1.7f + 0.02f - v * ih * 1.4f * lift;
    });
    for (int i = 0; i < m.n; i++) {
      float f = G.at(m.u[i], m.v[i]);
      if (f <= 0.01f) continue;
      f = minf(f, 1.f);
      out.add(i, s.color(f * f * 0.92f), glow(f) * 0.8f);
    }
    // sparks
    next -= dt;
    if (next <= 0.f) {
      next = e.rng.range(0.15f, 0.6f) * (1.4f - 0.7f * s.drive);
      for (auto& p : sparks)
        if (!p.on) {
          p = Spark{true, e.rng.range(0.f, m.uMax), m.vMax * e.rng.range(0.15f, 0.45f), e.rng.range(-12.f, 12.f),
                    e.rng.range(55.f, 110.f), 0.f, e.rng.range(1.2f, 2.4f), e.rng.range(0.f, kTau)};
          break;
        }
    }
    RGBf hot = whiten(s.color(0.9f), 0.4f);
    for (auto& p : sparks) {
      if (!p.on) continue;
      p.age += dt;
      if (p.age >= p.life) {
        p.on = false;
        continue;
      }
      p.u += (p.du + 22.f * fsin(p.age * 5.f + p.wob)) * dt;
      p.v += p.dv * dt;
      float k = 1.f - p.age / p.life;
      m.forEachNear(p.u, p.v, 7.f, [&](int i, float d2) { out.add(i, hot, k * fexp(-d2 * (1.f / 10.f))); });
    }
  }
};

Flames instance;

}  // namespace

Act* actFlames() { return &instance; }

}  // namespace wv
