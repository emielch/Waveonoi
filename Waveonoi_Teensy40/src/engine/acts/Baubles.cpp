// Baubles: glass Christmas balls hang on threads from the top of the wall,
// each with a band around its middle and a gleam of light on its shoulder.
// A draught sets them swinging one after the other, and now and then one of
// them catches the light and glints. They have the colours of the palette.
#include "ActKit.h"

namespace wv {
namespace {

class Baubles : public Act {
  struct Ball {
    float pu, len, r;   // where the thread hangs, its length, the ball's size
    float th, om;       // swing: angle and speed
    float kickIn, kick; // a push on its way
    float glint, glintIn;
  };
  static constexpr int kBalls = 4;
  static constexpr float kGravity = 300.f;
  Ball balls[kBalls];
  float t = 0.f, draughtIn = 0.f;

 public:
  const char* name() const override { return "Baubles"; }

  WV_FLASH void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    // short and long threads in turn, so neighbours never touch
    int shift = e.rng.below(2);
    for (int k = 0; k < kBalls; k++) {
      Ball& b = balls[k];
      b.pu = m.uMax * (k + 0.5f) / kBalls + e.rng.range(-6.f, 6.f);
      b.r = e.rng.range(56.f, 68.f);
      float hang = m.vMax * ((k + shift) & 1 ? 0.68f : 0.31f) + e.rng.range(-8.f, 8.f);  // how high the ball hangs
      b.len = maxf(8.f, m.vMax + 10.f - hang - b.r);
      b.th = e.rng.range(-0.12f, 0.12f);
      b.om = 0.f;
      b.kickIn = -1.f;
      b.kick = 0.f;
      b.glint = 10.f;
      b.glintIn = e.rng.range(1.f, 6.f);
    }
    t = 0.f;
    draughtIn = e.rng.range(3.f, 6.f);
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    const float topV = m.vMax + 10.f;

    // a draught crosses the wall and pushes each ball as it passes
    draughtIn -= dt;
    if (draughtIn <= 0.f) {
      draughtIn = e.rng.range(9.f, 16.f) * (1.3f - 0.6f * s.drive);
      float dir = e.rng.chance(0.5f) ? 1.f : -1.f, force = e.rng.range(0.14f, 0.24f);
      for (Ball& b : balls) {
        b.kickIn = (dir > 0.f ? b.pu : m.uMax - b.pu) / 230.f;
        // (long threads swing less far, or the balls would touch)
        b.kick = dir * minf(force * e.rng.range(0.8f, 1.2f), 24.f / (b.len + b.r));
      }
    }

    const RGBf gold = rgbf(1.f, 0.62f, 0.14f), white = rgbf(1.f, 0.95f, 0.85f);
    ambient(m, s, out, t, 0.006f);
    for (int k = 0; k < kBalls; k++) {
      Ball& b = balls[k];
      float arm = b.len + b.r, w2 = kGravity / arm;
      if (b.kickIn >= 0.f) {
        b.kickIn -= dt;
        if (b.kickIn < 0.f) b.om += b.kick * sqrtf(w2);
      }
      b.om += (-w2 * fsin(b.th) - 0.1f * b.om) * dt;
      b.th += b.om * dt;
      b.glint += dt;
      b.glintIn -= dt;
      if (b.glintIn <= 0.f) {
        b.glint = 0.f;
        b.glintIn = e.rng.range(4.f, 10.f);
      }

      float sn = fsin(b.th), cs = fcos(b.th);
      float cu = b.pu + arm * sn, cv = topV - arm * cs;
      RGBf body = s.light(k), band = whiten(s.light(k + 2), 0.25f);
      float r = b.r, inv = 1.f / r;
      float flare = b.glint < 0.7f ? fsin(b.glint * (kPi / 0.7f)) : 0.f;
      m.forEachNear(cu, cv, r + 2.f, [&](int i, float d2) {
        float du = (m.u[i] - cu) * inv, dv = (m.v[i] - cv) * inv;
        float d = sqrtf(d2) * inv;
        float edge = smooth01((1.f - d) * r * 0.3f);
        float nz = sqrtf(maxf(0.f, 1.f - d * d));
        // lit from the upper left
        float shade = 0.4f + 0.6f * clampf(0.75f * (-0.58f * du + 0.81f * dv) + 0.6f * nz, 0.f, 1.f);
        float along = du * sn - dv * cs;  // from the cap (-1) down to the bottom of the ball (1)
        float onBand = smooth01((0.2f - fabsf(along - 0.05f)) * r * 0.4f);
        // (the rim a little brighter, as on glass: it is what makes the ball round on the lines)
        float rim = smooth01((d - 0.8f) * 6.f);
        out.add(i, mix(body, band, onBand), edge * (0.6f * shade + 0.3f * rim));
        // the gleam on its shoulder
        float gl = -0.247f * du + 0.329f * dv + 0.911f * nz;
        gl *= gl;
        gl *= gl;
        gl *= gl;
        out.add(i, white, edge * gl * gl * gl * gl * (0.5f + 1.2f * flare));
      });
      if (flare > 0.f) {  // a glint: four rays from the gleam
        float gu = cu - 0.27f * r, gv = cv + 0.36f * r, len = 1.f / (0.3f * r);
        m.forEachNear(gu, gv, r * 1.1f, [&](int i, float d2) {
          float a = fatan2t(m.v[i] - gv, m.u[i] - gu);
          float c = fcos(kTau * 2.f * a);
          c *= c;
          out.add(i, white, 1.1f * flare * c * c * c * fexp(-sqrtf(d2) * len));
        });
      }
      // the cap, and the thread up to the top of the wall
      float tu = cu - (r + 3.f) * sn, tv = cv + (r + 3.f) * cs;
      m.forEachNear(tu, tv, 6.f, [&](int i, float d2) { out.add(i, gold, 0.6f * (1.f - d2 * (1.f / 36.f))); });
      for (float q = 5.f; q < b.len - 4.f; q += 5.f)
        m.forEachNear(b.pu + q * sn, topV - q * cs, 2.6f, [&](int i, float d2) { out.add(i, gold, 0.16f * (1.f - d2 * (1.f / 6.76f))); });
    }
  }
};

Baubles instance;

}  // namespace

Act* actBaubles() { return &instance; }

}  // namespace wv
