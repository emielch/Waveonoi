// Veins: a note sends a pulse of light from its key through the lines
// themselves, splitting at every junction like roots. Junctions flare as the
// front passes. Reach sets how far it gets; a held key sends more, smaller
// pulses.
#include "Walk.h"

namespace wv {
namespace {

class Veins : public Instrument {
  struct Pulse {
    bool on;
    int8_t slot;
    float t, speed, reach, amp;
    RGBf col;
  };
  Pulse pulses[kFieldSlots];

  void kill(Engine& e, Pulse& p) {
    e.fields.release(p.slot);
    p.on = false;
  }

  void spawn(Engine& e, const Voice& v, float k, float reachK) {
    Pulse* p = nullptr;
    for (auto& q : pulses)
      if (!q.on) {
        p = &q;
        break;
      }
    if (!p) {  // all busy: drop the oldest pulse
      p = &pulses[0];
      for (auto& q : pulses)
        if (q.t > p->t) p = &q;
      kill(e, *p);
    }
    // keys three semitones apart (under 6 units) share one distance field
    int group = v.note / 3;
    int slot = e.fields.acquire(group, e.map, e.keyU(group * 3 + 1), v.v, 4);
    if (slot < 0) return;
    float reach = v.reach * reachK;
    p->on = true;
    p->slot = (int8_t)slot;
    p->t = 0.f;
    p->speed = 120.f + 200.f * minf(v.vn, 1.f) + 80.f * reach;
    p->reach = 30.f + 380.f * reach * reach;
    p->amp = (0.08f + 1.1f * v.power) * k * (v.role == kInner ? 0.8f : 1.f);
    p->col = v.color;
  }

 public:
  const char* name() const override { return "Veins"; }

  void reset(Engine& e) override {
    for (auto& p : pulses)
      if (p.on) kill(e, p);
  }

  void noteOn(Engine& e, int vi) override { spawn(e, e.voices[vi], 1.f, 1.f); }
  void notePulse(Engine& e, int vi, float k) override { spawn(e, e.voices[vi], 0.5f * k, 0.7f); }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    const float inv = 1.f / FieldCache::kScale;
    for (auto& p : pulses) {
      if (!p.on) continue;
      p.t += dt;
      float front = p.speed * p.t;
      float a = p.amp * fexp(-p.t / 4.f);
      float maxG = p.reach * logf(maxf(a, 0.0041f) / 0.004f);
      if (a < 0.004f || front > maxG + 200.f) {
        kill(e, p);
        continue;
      }
      const uint16_t* F = e.fields.field(p.slot);
      RGBf hot = whiten(p.col, 0.7f);
      float invReach = 1.f / p.reach;
      // only LEDs near the front (or in its fading tail) and not too far away
      float gHi = minf(front + 8.f, maxG), gLo = front - 160.f;
      uint16_t hi = (uint16_t)clampf(gHi * FieldCache::kScale, 0.f, 65535.f);
      uint16_t lo = (uint16_t)clampf(gLo * FieldCache::kScale, 0.f, 65535.f);
      if (gHi < 0.f) continue;
      for (int i = 0; i < m.n; i++) {
        if (F[i] > hi || F[i] < lo) continue;
        float g = F[i] * inv;
        float x = g - front;
        float I = a * fexp(-g * invReach);
        if (I < 0.002f) continue;
        float head = fexp(-x * x * (1.f / 16.f));
        float tail = x < 0.f ? 0.3f * fexp(x * (1.f / 45.f)) : 0.f;
        f.add(i, p.col, I * (head + tail));
        f.add(i, hot, I * head * (0.25f + 1.6f * m.jglow[i]));
      }
    }
  }
};

Veins instance;

}  // namespace

Instrument* instVeins() { return &instance; }

}  // namespace wv
