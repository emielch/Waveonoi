// Mandala: a great wheel of light turning around a wandering centre. Its
// arms wind up into spirals and unwind again, swaying as they go, while
// colour travels outward along them.
#include "ActKit.h"

namespace wv {
namespace {

class Mandala : public Act {
  float t = 0.f, p1 = 0.f, p2 = 0.f, p3 = 0.f, dir = 1.f;
  int arms = 3;

 public:
  const char* name() const override { return "Mandala"; }

  void start(Engine& e, Show&) override {
    t = 0.f;
    arms = 2 + e.rng.below(2);
    dir = e.rng.chance(0.5f) ? 1.f : -1.f;
    p1 = e.rng.range(0.f, kTau);
    p2 = e.rng.range(0.f, kTau);
    p3 = e.rng.range(0.f, kTau);
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt * (0.7f + 0.6f * s.drive);
    float cu = m.uMax * (0.5f + 0.22f * fsin(t * 0.07f + p1));
    float cv = m.vMax * (0.5f + 0.2f * fsin(t * 0.09f + p2));
    float twist = 0.003f * fsin(t * 0.06f + p3);  // turns per unit of radius
    float sway = 0.1f * (0.5f + 0.5f * fsin(t * 0.08f + p1));
    for (int i = 0; i < m.n; i++) {
      float du = m.u[i] - cu, dv = m.v[i] - cv;
      float r = sqrtf(du * du + dv * dv), th = fatan2t(dv, du);
      float ring = r * (1.f / 200.f) - t * 0.25f;
      float arm = arms * (th + twist * r) - dir * t * 0.085f + sway * fsin(kTau * ring);
      float a = 0.5f + 0.5f * fsin(kTau * arm);
      float b = smoothstepf(0.28f, 0.85f, a) * (0.8f + 0.2f * fsin(kTau * ring * 2.f));
      b = maxf(b, 1.f - r * (1.f / 38.f));  // the hub
      if (b <= 0.002f) continue;
      out.add(i, s.wrap(th * dir + ring * 0.6f + t * 0.01f), glow(b) * 0.85f);
    }
  }
};

Mandala instance;

}  // namespace

Act* actMandala() { return &instance; }

}  // namespace wv
