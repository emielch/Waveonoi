// Pond: drops fall on the wall and send wide rings of colour across it,
// crossing each other on the way.
#include "ActKit.h"

namespace wv {
namespace {

class Pond : public Act {
  struct Ring {
    bool on;
    float u, v, age, speed, hue, amp;
  };
  static constexpr int kRings = 9;
  Ring rings[kRings];
  float next = 0.f, hue = 0.f;

 public:
  const char* name() const override { return "Pond"; }

  void start(Engine& e, Show&) override {
    for (auto& r : rings) r.on = false;
    next = 0.f;
    hue = e.rng.uni();
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    const float reach = 430.f;
    next -= dt;
    if (next <= 0.f) {
      next = e.rng.range(0.8f, 1.9f) * (1.5f - 0.8f * s.drive);
      Ring* r = &rings[0];
      for (auto& q : rings) {
        if (!q.on) {
          r = &q;
          break;
        }
        if (q.age * q.speed > r->age * r->speed) r = &q;
      }
      hue += e.rng.range(0.09f, 0.17f);
      *r = Ring{true, e.rng.range(0.05f, 0.95f) * m.uMax, e.rng.range(0.05f, 0.95f) * m.vMax, 0.f,
                e.rng.range(55.f, 85.f), hue, e.rng.range(0.7f, 1.f)};
    }
    for (auto& r : rings) {
      if (!r.on) continue;
      r.age += dt;
      float rad = r.speed * r.age, life = rad / reach;
      if (life >= 1.f) {
        r.on = false;
        continue;
      }
      float w = 9.f + 9.f * life, iw = 1.f / w;
      float fade = 1.f - life;
      float amp = r.amp * sqrtf(fade) * minf(1.f, fade * 4.f);
      RGBf col = s.wrap(r.hue), hot = whiten(col, 0.35f);
      float splash = r.age < 0.3f ? 1.f - r.age / 0.3f : 0.f;
      float outer = rad + 2.5f * w;
      for (int i = 0; i < m.n; i++) {
        float du = m.u[i] - r.u, dv = m.v[i] - r.v;
        float d2 = du * du + dv * dv;
        if (d2 > outer * outer) continue;
        float d = sqrtf(d2);
        float x = (d - rad) * iw;
        float front = fexp(-x * x);
        out.add(i, col, amp * (0.8f * front + (x < 0.f ? 0.1f * fexp(x * 0.3f) : 0.f)));
        out.add(i, hot, amp * 0.25f * front * front);
        if (splash > 0.f && d < 16.f) out.add(i, hot, splash * (1.f - d / 16.f));
      }
    }
  }
};

Pond instance;

}  // namespace

Act* actPond() { return &instance; }

}  // namespace wv
