// Sparks: a note throws glowing particles up from its key that arc and fall
// back, leaving short trails where they cross the lines. Accents launch a
// shell that bursts at the top of its flight. A held key keeps a small
// fountain going.
#include "Walk.h"

namespace wv {
namespace {

RGBf glow[kMaxLeds] WV_BIG;

class Sparks : public Instrument {
  struct P {
    float u, v, vu, vv, age, life, amp, seed;
    RGBf col;
    bool shell;
  };
  static constexpr int kMax = 420;
  P parts[kMax];
  int np = 0;
  float glowMax = 0.f;
  Rng rng;

  void add(const P& p) {
    if (np < kMax) parts[np++] = p;
  }

  void burst(const P& s) {
    for (int k = 0; k < 22; k++) {
      float ang = rng.range(0.f, kTau), sp = rng.range(50.f, 150.f);
      add(P{s.u, s.v, fcos(ang) * sp, fsin(ang) * sp + 30.f, 0.f, rng.range(0.8f, 1.6f), 0.9f * s.amp,
            rng.range(0.f, 100.f), whiten(s.col, rng.range(0.1f, 0.5f)), false});
    }
  }

  void throwSparks(const Voice& v, int n, float speed, float amp) {
    for (int k = 0; k < n; k++) {
      float ang = kPi * 0.5f + rng.range(-0.5f, 0.5f);
      float sp = speed * rng.range(0.5f, 1.f);
      add(P{v.u + rng.range(-3.f, 3.f), v.v - 2.f, fcos(ang) * sp, fsin(ang) * sp, 0.f, rng.range(0.9f, 1.9f), amp,
            rng.range(0.f, 100.f), whiten(v.color, rng.range(0.f, 0.3f)), false});
    }
  }

 public:
  const char* name() const override { return "Sparks"; }

  void reset(Engine& e) override {
    np = 0;
    glowMax = 0.f;
    for (int i = 0; i < e.map.n; i++) glow[i] = RGBf{0, 0, 0};
  }

  void noteOn(Engine& e, int vi) override {
    const Voice& v = e.voices[vi];
    int n = 3 + (int)(20.f * v.power * (0.4f + 0.6f * v.reach));
    throwSparks(v, n, 80.f + 300.f * v.reach, 0.12f + 0.8f * v.power);
    if (v.accent || (v.power > 0.9f && v.reach > 0.7f))
      add(P{v.u, v.v, rng.range(-20.f, 20.f), 200.f + 230.f * v.reach, 0.f, 3.f, 1.f, 0.f, whiten(v.color, 0.3f), true});
  }

  void notePulse(Engine& e, int vi, float k) override {
    const Voice& v = e.voices[vi];
    throwSparks(v, 1 + (int)(5.f * k), 80.f + 200.f * v.reach, (0.15f + 0.7f * v.power) * k);
  }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    if (np == 0 && glowMax < 0.001f) return;
    float decay = fexp(-dt / 0.14f);
    glowMax = 0.f;
    for (int i = 0; i < m.n; i++) {
      glow[i] = glow[i] * decay;
      glowMax = maxf(glowMax, glow[i].r + glow[i].g + glow[i].b);
    }
    for (int k = 0; k < np;) {
      P& p = parts[k];
      float pu = p.u, pv = p.v;
      p.vv -= 240.f * dt;
      p.vu *= 1.f - 0.6f * dt;
      p.u += p.vu * dt;
      p.v += p.vv * dt;
      p.age += dt;
      if (p.shell && p.vv < 40.f) {
        P s = p;
        parts[k] = parts[--np];
        burst(s);
        continue;
      }
      if (p.age > p.life || p.v < -10.f || p.u < -30.f || p.u > m.uMax + 30.f) {
        parts[k] = parts[--np];
        continue;
      }
      float life = 1.f - p.age / p.life;
      float I = p.amp * life * sqrtf(life) * (p.shell ? 1.f : 0.75f + 0.25f * fsin(p.age * 40.f + p.seed));
      float du = p.u - pu, dv = p.v - pv;
      int steps = (int)(sqrtf(du * du + dv * dv) * 0.5f) + 1;
      for (int s = 1; s <= steps; s++) {
        float t = (float)s / steps;
        m.forEachNear(pu + du * t, pv + dv * t, 4.5f, [&](int i, float d2) {
          maxInto(glow[i], p.col * (I * fexp(-d2 * (1.f / 9.7f))));
        });
      }
      glowMax = maxf(glowMax, I);
      k++;
    }
    for (int i = 0; i < m.n; i++) f.add(i, glow[i], 1.f);
  }
};

Sparks instance;

}  // namespace

Instrument* instSparks() { return &instance; }

}  // namespace wv
