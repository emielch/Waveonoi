// Swarm: a flock of little lights flies around the wall together like
// starlings at dusk: stretching out, turning as one, scattering now and
// then and finding each other again.
#include "ActKit.h"

namespace wv {
namespace {

class Swarm : public Act {
  struct Bird {
    float u, v, du, dv;
  };
  static constexpr int kBirds = 56;
  Bird birds[kBirds];
  float t = 0.f, scare = 0.f;

 public:
  const char* name() const override { return "Swarm"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    t = e.rng.range(0.f, 100.f);
    scare = e.rng.range(8.f, 16.f);
    float cu = e.rng.range(0.3f, 0.7f) * m.uMax, cv = e.rng.range(0.3f, 0.7f) * m.vMax;
    for (Bird& b : birds) {
      float a = e.rng.range(0.f, kTau);
      b = Bird{cu + e.rng.range(-50.f, 50.f), cv + e.rng.range(-50.f, 50.f), 90.f * fcos(a), 90.f * fsin(a)};
    }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    // something to follow, so the flock tours the whole wall
    float tu = m.uMax * (0.5f + 0.42f * fsin(t * 0.23f)), tv = m.vMax * (0.5f + 0.4f * fsin(t * 0.31f + 1.f));
    float lo = 75.f + 30.f * s.drive, hi = 130.f + 50.f * s.drive;
    scare -= dt;
    bool scatter = scare <= 0.f;
    float mu = 0.f, mv = 0.f;
    if (scatter) {
      scare = e.rng.range(12.f, 24.f);
      for (const Bird& b : birds) {
        mu += b.u;
        mv += b.v;
      }
      mu /= kBirds;
      mv /= kBirds;
    }
    for (int i = 0; i < kBirds; i++) {
      Bird& b = birds[i];
      float cu = 0.f, cv = 0.f, au = 0.f, av = 0.f, su = 0.f, sv = 0.f;
      int near = 0;
      for (int j = 0; j < kBirds; j++) {
        if (j == i) continue;
        float du = birds[j].u - b.u, dv = birds[j].v - b.v;
        float d2 = du * du + dv * dv;
        if (d2 > 55.f * 55.f) continue;
        near++;
        cu += du;
        cv += dv;
        au += birds[j].du;
        av += birds[j].dv;
        if (d2 < 30.f * 30.f) {  // too close: move apart
          float k = 1.f / (d2 + 4.f);
          su -= du * k;
          sv -= dv * k;
        }
      }
      float fu = (tu - b.u) * 0.5f, fv = (tv - b.v) * 0.5f;
      if (near) {
        float inv = 1.f / near;
        fu += cu * inv * 0.8f + (au * inv - b.du) * 1.6f + su * 1500.f;
        fv += cv * inv * 0.8f + (av * inv - b.dv) * 1.6f + sv * 1500.f;
      }
      // the edges of the wall push back
      if (b.u < 25.f) fu += (25.f - b.u) * 8.f;
      if (b.u > m.uMax - 25.f) fu -= (b.u - m.uMax + 25.f) * 8.f;
      if (b.v < 25.f) fv += (25.f - b.v) * 8.f;
      if (b.v > m.vMax - 25.f) fv -= (b.v - m.vMax + 25.f) * 8.f;
      b.du += fu * dt;
      b.dv += fv * dt;
      if (scatter) {
        float du = b.u - mu, dv = b.v - mv, d = sqrtf(du * du + dv * dv) + 1.f;
        b.du += du / d * 170.f;
        b.dv += dv / d * 170.f;
      }
      float spd = sqrtf(b.du * b.du + b.dv * b.dv) + 1e-3f;
      float want = clampf(spd, lo, hi);
      float k = 1.f + (want / spd - 1.f) * minf(1.f, dt * 4.f);
      b.du *= k;
      b.dv *= k;
    }
    ambient(m, s, out, t, 0.014f);
    for (int i = 0; i < kBirds; i++) {
      Bird& b = birds[i];
      b.u += b.du * dt;
      b.v += b.dv * dt;
      RGBf col = s.wrap(i * (0.4f / kBirds) + t * 0.012f);
      RGBf hot = whiten(col, 0.15f);
      m.forEachNear(b.u, b.v, 10.f, [&](int q, float d2) {
        float x = 1.f - d2 * (1.f / 100.f);
        out.add(q, hot, x * x);
      });
      // a short tail behind it shows where it is heading
      for (int j = 1; j <= 2; j++)
        m.forEachNear(b.u - b.du * 0.07f * j, b.v - b.dv * 0.07f * j, 9.f, [&](int q, float d2) {
          float x = 1.f - d2 * (1.f / 81.f);
          out.add(q, col, (0.45f / j) * x * x);
        });
    }
  }
};

Swarm instance;

}  // namespace

Act* actSwarm() { return &instance; }

}  // namespace wv
