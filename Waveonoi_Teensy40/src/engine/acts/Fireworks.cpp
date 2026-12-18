// Fireworks: rockets climb the wall and burst into showers of sparks that
// spread, sink and glitter out.
#include "ActKit.h"

namespace wv {
namespace {

RGBf fwTrail[kMaxLeds] WV_BIG;

class Fireworks : public Act {
  struct Rocket {
    bool on;
    float u, v, du, dv, fuse, hue;
  };
  struct Spark {
    bool on;
    float u, v, du, dv, age, life, hue, amp;
  };
  struct Flash {
    float u, v, age;
    RGBf col;
  };
  static constexpr int kRockets = 3, kSparks = 150;
  Rocket rockets[kRockets];
  Spark sparks[kSparks];
  Flash flash;
  float next = 0.f, t = 0.f, hue = 0.f;

  void burst(Engine& e, Show& s, const Rocket& r) {
    int n = 38 + e.rng.below(12);
    bool twoTone = e.rng.chance(0.4f);
    float speed = e.rng.range(120.f, 175.f), turn = e.rng.range(0.f, kTau);
    for (int k = 0; k < n; k++) {
      Spark* p = nullptr;
      for (auto& q : sparks)
        if (!q.on) {
          p = &q;
          break;
        }
      if (!p) break;
      bool inner = k % 3 == 2;  // a smaller shell inside the big one
      float a = turn + kTau * k / n + e.rng.range(-0.08f, 0.08f);
      float v = speed * (inner ? 0.5f : 1.f) * e.rng.range(0.85f, 1.1f);
      *p = Spark{true, r.u, r.v, v * fcos(a), v * fsin(a) + r.dv * 0.3f, 0.f, e.rng.range(1.5f, 2.3f),
                 r.hue + (twoTone && inner ? 0.25f : 0.f) + e.rng.range(-0.03f, 0.03f), e.rng.range(0.7f, 1.f)};
    }
    flash = Flash{r.u, r.v, 0.f, whiten(s.wrap(r.hue), 0.7f)};
  }

 public:
  const char* name() const override { return "Fireworks"; }

  void start(Engine& e, Show&) override {
    for (int i = 0; i < e.map.n; i++) fwTrail[i] = RGBf{0, 0, 0};
    for (auto& r : rockets) r.on = false;
    for (auto& p : sparks) p.on = false;
    flash.age = 10.f;
    next = 0.3f;
    t = 0.f;
    hue = e.rng.uni();
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float decay = fexp(-dt / 0.55f);
    for (int i = 0; i < m.n; i++) fwTrail[i] = fwTrail[i] * decay;

    next -= dt;
    if (next <= 0.f) {
      next = e.rng.range(0.6f, 1.7f) * (1.5f - 0.8f * s.drive);
      for (auto& r : rockets)
        if (!r.on) {
          hue += e.rng.range(0.13f, 0.3f);
          float top = m.vMax * e.rng.range(0.5f, 0.85f), fuse = e.rng.range(0.75f, 1.05f);
          // launched so that it has almost stopped when the fuse runs out
          r = Rocket{true, m.uMax * e.rng.range(0.1f, 0.9f), 0.f, e.rng.range(-25.f, 25.f), 0.f, fuse, hue};
          r.dv = top / fuse + 0.5f * 110.f * fuse;
          break;
        }
    }
    RGBf tail = rgbf(1.f, 0.6f, 0.25f);
    for (auto& r : rockets) {
      if (!r.on) continue;
      r.fuse -= dt;
      r.dv -= 110.f * dt;
      r.u += r.du * dt;
      r.v += r.dv * dt;
      m.forEachNear(r.u, r.v, 9.f, [&](int i, float d2) {
        float x = 1.f - d2 * (1.f / 81.f);
        maxInto(fwTrail[i], tail * (0.5f * x));
        out.add(i, tail, 0.6f * x * x);
      });
      if (r.fuse <= 0.f) {
        burst(e, s, r);
        r.on = false;
      }
    }
    flash.age += dt;
    if (flash.age < 0.35f) {
      float k = 1.f - flash.age / 0.35f;
      m.forEachNear(flash.u, flash.v, 55.f, [&](int i, float d2) { out.add(i, flash.col, 1.2f * k * k * fexp(-d2 * (1.f / 700.f))); });
    }
    float drag = fexp(-dt * 1.6f);
    for (auto& p : sparks) {
      if (!p.on) continue;
      p.age += dt;
      if (p.age >= p.life) {
        p.on = false;
        continue;
      }
      p.du *= drag;
      p.dv = p.dv * drag - 42.f * dt;
      p.u += p.du * dt;
      p.v += p.dv * dt;
      float life = p.age / p.life;
      float k = p.amp * (1.f - life * life);
      if (life > 0.55f) k *= vnoise1((uint32_t)(&p - sparks), t * 14.f) > 0.45f ? 1.f : 0.15f;  // glitter at the end
      RGBf col = s.wrap(p.hue) * k;
      m.forEachNear(p.u, p.v, 12.f, [&](int i, float d2) {
        float x = 1.f - d2 * (1.f / 144.f);
        maxInto(fwTrail[i], col * (1.3f * x * x));
      });
    }
    for (int i = 0; i < m.n; i++) out.add(i, fwTrail[i], 1.f);
    ambient(m, s, out, t, 0.006f);
  }
};

Fireworks instance;

}  // namespace

Act* actFireworks() { return &instance; }

}  // namespace wv
