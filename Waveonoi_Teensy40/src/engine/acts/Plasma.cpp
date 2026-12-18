// Plasma: broad waves of colour roll over the whole wall from slowly turning
// directions and fold into each other.
#include "ActKit.h"

namespace wv {
namespace {

class Plasma : public Act {
  float t = 0.f;

 public:
  const char* name() const override { return "Plasma"; }

  void start(Engine& e, Show&) override { t = e.rng.range(0.f, 200.f); }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt * (0.6f + 0.8f * s.drive);
    float a1 = t * 0.05f, a2 = 2.f - t * 0.037f;
    float c1 = fcos(a1) * (kTau / 260.f), s1 = fsin(a1) * (kTau / 260.f);
    float c2 = fcos(a2) * (kTau / 190.f), s2 = fsin(a2) * (kTau / 190.f);
    float cu = m.uMax * (0.5f + 0.4f * fsin(t * 0.11f)), cv = m.vMax * (0.5f + 0.4f * fsin(t * 0.14f + 1.f));
    for (int i = 0; i < m.n; i++) {
      float u = m.u[i], v = m.v[i];
      float du = u - cu, dv = v - cv;
      float p = fsin(u * c1 + v * s1 + t * 0.6f) + fsin(u * c2 + v * s2 - t * 0.45f) +
                fsin(sqrtf(du * du + dv * dv) * (kTau / 230.f) - t * 0.8f);
      float band = 0.5f + 0.5f * fsin(p * 2.1f + t * 0.3f);
      out.add(i, s.wrap(p * 0.16f + t * 0.02f), glow(0.3f + 0.7f * band) * 0.6f);
    }
  }
};

Plasma instance;

}  // namespace

Act* actPlasma() { return &instance; }

}  // namespace wv
