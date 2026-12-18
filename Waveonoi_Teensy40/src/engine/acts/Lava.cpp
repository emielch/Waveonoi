// Lava: blobs of colour rise and sink like in a lava lamp. They melt
// together when they meet and pull apart again; their rims glow brightest.
#include "ActKit.h"

namespace wv {
namespace {

class Lava : public Act {
  struct Ball {
    float u0, au, fu, pu, fv, pv, r, hue;
  };
  static constexpr int kBalls = 7;
  Ball balls[kBalls];
  float t = 0.f;

 public:
  const char* name() const override { return "Lava"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    t = e.rng.range(0.f, 100.f);
    for (int k = 0; k < kBalls; k++) {
      Ball& b = balls[k];
      b.u0 = m.uMax * (k + 0.5f) / kBalls + e.rng.range(-20.f, 20.f);
      b.au = e.rng.range(25.f, 75.f);
      b.fu = e.rng.range(0.05f, 0.13f);
      b.pu = e.rng.range(0.f, kTau);
      b.fv = e.rng.range(0.1f, 0.22f);
      b.pv = e.rng.range(0.f, kTau);
      b.r = e.rng.range(42.f, 68.f);
      b.hue = k * 0.618034f;
    }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt * (0.7f + 0.6f * s.drive);
    float bu[kBalls], bv[kBalls], r2[kBalls];
    RGBf col[kBalls];
    for (int k = 0; k < kBalls; k++) {
      const Ball& b = balls[k];
      bu[k] = b.u0 + b.au * fsin(b.fu * t + b.pu);
      bv[k] = m.vMax * (0.5f + 0.56f * fsin(b.fv * t + b.pv));
      float r = b.r * (1.f + 0.15f * fsin(t * 0.5f + b.pu));
      r2[k] = r * r;
      col[k] = s.wrap(b.hue + t * 0.008f);
    }
    for (int i = 0; i < m.n; i++) {
      float u = m.u[i], v = m.v[i];
      float F = 0.f, ws = 0.f;
      RGBf acc{0, 0, 0};
      for (int k = 0; k < kBalls; k++) {
        float du = u - bu[k], dv = v - bv[k];
        float q = r2[k] / (du * du + dv * dv + 20.f);
        float f = q * q;
        if (f < 0.004f) continue;
        F += f;
        float w = f * f;
        acc += col[k] * w;
        ws += w;
      }
      if (F < 0.35f) continue;
      float in = smoothstepf(0.8f, 1.1f, F);        // inside a blob
      float core = smoothstepf(1.4f, 6.f, F);       // deep inside: dimmer than the rim
      float halo = 0.06f * smoothstepf(0.35f, 0.8f, F) * (1.f - in);
      float I = in * (0.85f - 0.5f * core) + halo;
      out.add(i, acc, I / ws);
    }
  }
};

Lava instance;

}  // namespace

Act* actLava() { return &instance; }

}  // namespace wv
