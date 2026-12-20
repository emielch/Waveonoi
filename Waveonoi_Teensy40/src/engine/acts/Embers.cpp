// Embers: the fire has burned down and the whole network glows like coals
// in the hearth: deep red where it is cooling, orange and yellow where it is
// hot, hottest low on the wall. The glow creeps along the lines and breathes
// in slow patches; a breath of air crosses now and then and makes everything
// flare; and here and there a coal pops and a spark flies up.
#include "ActKit.h"

namespace wv {
namespace {

class Embers : public Act {
  struct Spark {
    bool on;
    float u, v, du, dv, age, life, wob;
  };
  struct Pop {  // a coal that has just popped: white-hot, cooling
    bool on;
    float u, v, age;
  };
  static constexpr int kSparks = 10, kPops = 8;
  Spark sparks[kSparks];
  Pop pops[kPops];
  CoarseGrid G;
  float t = 0.f, popIn = 0.f, breath = 0.f, breathIn = 0.f, breathDir = 1.f, ox = 0.f;
  bool breathing = false;

  // The colour of a coal: black, deep red, orange, yellow, nearly white.
  WV_FLASH static RGBf coal(float x) {
    const RGBf red = rgbf(0.6f, 0.f, 0.f), orange = rgbf(1.f, 0.2f, 0.f), yellow = rgbf(1.f, 0.56f, 0.08f), hot = rgbf(1.f, 0.85f, 0.5f);
    if (x < 0.4f) return red * (x * 2.5f);
    if (x < 0.75f) return mix(red, orange, (x - 0.4f) * (1.f / 0.35f));
    if (x < 1.05f) return mix(orange, yellow, (x - 0.75f) * (1.f / 0.3f));
    return mix(yellow, hot, minf(1.f, (x - 1.05f) * 2.f));
  }

 public:
  const char* name() const override { return "Embers"; }

  WV_FLASH void start(Engine& e, Show&) override {
    G.fit(e.map, scratchGrid(), 16.f);
    for (Spark& p : sparks) p.on = false;
    for (Pop& p : pops) p.on = false;
    t = 0.f;
    popIn = 1.5f;
    breathing = false;
    breathIn = e.rng.range(7.f, 12.f);
    ox = e.rng.range(0.f, 100.f);
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    const float tt = t, ih = 1.f / m.vMax;
    G.fill([&](float u, float v) {
      return vnoise3(u * 0.0105f + ox, v * 0.0105f, tt * 0.13f) * 0.7f + vnoise3(u * 0.026f - tt * 0.05f, v * 0.026f + ox, tt * 0.21f) * 0.3f;
    });

    // a breath of air crosses the wall and the coals flare as it passes
    breathIn -= dt;
    if (!breathing && breathIn <= 0.f) {
      breathing = true;
      breath = -90.f;
      breathIn = e.rng.range(13.f, 21.f) * (1.3f - 0.6f * s.drive);
      breathDir = e.rng.chance(0.5f) ? 1.f : -1.f;
    }
    float bx = 0.f;
    if (breathing) {
      breath += 95.f * dt;
      bx = breathDir > 0.f ? breath : m.uMax - breath;
      breathing = breath < m.uMax + 90.f;
    }

    float heatUp = 0.12f * s.drive;
    for (int i = 0; i < m.n; i++) {
      float u = m.u[i], v = m.v[i];
      // the glow creeps along each line, at that line's own pace and in its own direction
      int k = m.edgeOf[i];
      float creep = 0.62f;  // (the junctions: knots that stay hot)
      if (k >= 0) {
        float pace = 0.16f + 0.3f * hash01((uint32_t)k * 97U);
        creep = vnoise1((uint32_t)k, m.edgePos[i] * m.edges[k].len * 0.055f + (k & 1 ? tt : -tt) * pace);
      }
      float x = G.at(u, v) * 0.72f + creep * 0.62f + (1.f - v * ih) * 0.42f - 0.57f + heatUp;
      if (breathing) {
        float d = (u - bx) * (1.f / 60.f);
        x += 0.42f * fexp(-d * d);
      }
      x *= 1.3f;
      if (x <= 0.02f) continue;
      x *= 0.92f + 0.08f * vnoise1((uint32_t)i + 7000U, tt * 5.f);  // the shimmer of heat
      out.add(i, coal(x), glow(minf(x, 1.f)) * 0.72f + 0.25f * maxf(0.f, x - 1.f));
    }

    // a coal pops
    popIn -= dt;
    if (popIn <= 0.f) {
      popIn = e.rng.range(0.5f, 2.2f) * (1.4f - 0.8f * s.drive);
      float pu = e.rng.range(0.f, m.uMax), pv = m.vMax * e.rng.uni() * e.rng.uni() * 0.8f;
      int at = m.nearest(pu, pv);
      if (at >= 0) {
        for (Pop& p : pops)
          if (!p.on) {
            p = Pop{true, m.u[at], m.v[at], 0.f};
            break;
          }
        for (Spark& p : sparks)
          if (!p.on) {
            p = Spark{true, m.u[at], m.v[at], e.rng.range(-18.f, 18.f), e.rng.range(50.f, 105.f), 0.f, e.rng.range(1.1f, 2.2f), e.rng.range(0.f, kTau)};
            break;
          }
      }
    }
    for (Pop& p : pops) {
      if (!p.on) continue;
      p.age += dt;
      float a = fexp(-p.age * (1.f / 0.9f));
      if (a < 0.03f) {
        p.on = false;
        continue;
      }
      const RGBf c = coal(0.45f + 0.75f * a);
      m.forEachNear(p.u, p.v, 15.f, [&](int i, float d2) { out.add(i, c, 0.55f * a * (1.f - d2 * (1.f / 225.f))); });
    }
    const RGBf hot = rgbf(1.f, 0.6f, 0.18f);
    for (Spark& p : sparks) {
      if (!p.on) continue;
      p.age += dt;
      if (p.age >= p.life) {
        p.on = false;
        continue;
      }
      p.u += (p.du + 20.f * fsin(p.age * 5.f + p.wob)) * dt;
      p.v += p.dv * dt;
      p.dv *= fexp(-dt * 0.5f);
      float a = 1.f - p.age / p.life;
      m.forEachNear(p.u, p.v, 7.f, [&](int i, float d2) { out.add(i, hot, a * fexp(-d2 * 0.1f)); });
    }
  }
};

Embers instance;

}  // namespace

Act* actEmbers() { return &instance; }

}  // namespace wv
