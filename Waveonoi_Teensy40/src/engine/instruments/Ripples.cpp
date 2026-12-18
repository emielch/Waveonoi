// Ripples: a note drops a ring that expands from its key, like rain on
// water. Melody rings are crisp, bass rings wide and slow, inner voices
// small. Junctions twinkle as a ring passes. A held key keeps dropping
// smaller rings.
#include "Walk.h"

namespace wv {
namespace {

class Ripples : public Instrument {
  struct Ring {
    bool on;
    float u0, v0, t, speed, width, amp, maxR;
    RGBf col;
  };
  static constexpr int kRings = 48;
  Ring rings[kRings];

  void spawn(const Voice& v, float k, float reachK) {
    Ring* r = &rings[0];
    for (auto& q : rings) {
      if (!q.on) {
        r = &q;
        break;
      }
      if (q.t > r->t) r = &q;  // full: replace the oldest ring
    }
    float reach = v.reach * reachK;
    bool bass = v.role == kBass;
    r->on = true;
    r->u0 = v.u;
    r->v0 = v.v - 6.f;
    r->t = 0.f;
    // calm music: small slow rings near the piano; intense: fast rings across the wall
    r->speed = (50.f + 200.f * reach * reach + 40.f * minf(v.vn, 1.f)) * (bass ? 0.75f : 1.f);
    r->width = (2.8f + 4.f * minf(v.vn, 1.f)) * (bass ? 2.2f : (v.role == kLead ? 1.f : 0.7f));
    r->amp = (0.06f + 1.2f * v.power) * k * (bass ? 0.6f : 1.f);
    r->maxR = 25.f + 430.f * reach * reach;
    r->col = v.color;
  }

 public:
  const char* name() const override { return "Ripples"; }

  void reset(Engine&) override {
    for (auto& r : rings) r.on = false;
  }

  void noteOn(Engine& e, int vi) override { spawn(e.voices[vi], 1.f, 1.f); }
  void notePulse(Engine& e, int vi, float k) override { spawn(e.voices[vi], 0.45f * k, 0.6f); }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    for (auto& r : rings) {
      if (!r.on) continue;
      r.t += dt;
      float rad = r.speed * r.t;
      float w = r.width;
      float fade = 1.f - smoothstepf(0.6f * r.maxR, r.maxR, rad);
      float a = r.amp * fexp(-r.t / 2.4f) / (1.f + rad / 140.f) * fade;
      if (a < 0.003f || rad > r.maxR + 3.f * w) {
        r.on = false;
        continue;
      }
      float outer = rad + 3.f * w, inner = rad - 10.f * w;
      float out2 = outer * outer, in2 = inner > 0.f ? inner * inner : 0.f;
      float invW = 1.f / w;
      RGBf hot = whiten(r.col, 0.6f);
      m.forEachInBox(r.u0 - outer, r.u0 + outer, r.v0 - outer, r.v0 + outer, [&](int i) {
        float du = m.u[i] - r.u0, dv = m.v[i] - r.v0;
        float d2 = du * du + dv * dv;
        if (d2 > out2 || d2 < in2) return;
        float x = (sqrtf(d2) - rad) * invW;
        float g = fexp(-x * x);
        if (x < 0.f) {
          f.add(i, r.col, a * (g + 0.15f * fexp(x * 0.35f)));
        } else {
          f.add(i, r.col, a * g);
        }
        f.add(i, hot, a * g * (0.25f + 1.2f * m.jglow[i]));  // bright edge, junctions twinkle
      });
    }
  }
};

Ripples instance;

}  // namespace

Instrument* instRipples() { return &instance; }

}  // namespace wv
