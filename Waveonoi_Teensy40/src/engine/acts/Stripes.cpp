// Stripes: broad bands of colour march across the wall, sharp-edged like a
// barber's pole. They sway as they go, widen and narrow, and their direction
// turns slowly.
#include "ActKit.h"

namespace wv {
namespace {

class Stripes : public Act {
  float t = 0.f, angle = 0.f, dir = 1.f;

 public:
  const char* name() const override { return "Stripes"; }

  void start(Engine& e, Show&) override {
    t = e.rng.range(0.f, 100.f);
    angle = e.rng.range(0.f, kTau);
    dir = e.rng.chance(0.5f) ? 1.f : -1.f;
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt * (0.7f + 0.6f * s.drive);
    float a = angle + 0.6f * fsin(t * 0.07f) + t * 0.025f * dir;
    float cu = fcos(a), cv = fsin(a);
    float inv = 1.f / (95.f + 20.f * fsin(t * 0.11f));  // one band and one gap
    float ou = m.uMax * 0.5f, ov = m.vMax * 0.5f;
    for (int i = 0; i < m.n; i++) {
      float du = m.u[i] - ou, dv = m.v[i] - ov;
      float along = du * cu + dv * cv, across = dv * cu - du * cv;
      float p = along * inv - t * 0.3f + 0.3f * fsin(across * (kTau / 280.f) + t * 0.45f);
      float k = floorf(p), f = p - k;
      float b = smooth01(f * 9.f) * smooth01((0.62f - f) * 9.f);
      if (b <= 0.f) continue;
      // each band keeps its colour as it travels; brightest at its leading edge
      out.add(i, s.wrap(k * 0.19f), b * (0.3f + 0.35f * f * (1.f / 0.62f)));
    }
  }
};

Stripes instance;

}  // namespace

Act* actStripes() { return &instance; }

}  // namespace wv
