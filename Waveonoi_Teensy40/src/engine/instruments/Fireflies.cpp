// Fireflies: a note releases a glowing comet that wanders the network,
// picking a random branch at every junction and breathing softly. It lives
// as long as the note sounds, so with the pedal down the wall fills up.
// A held key releases more comets; two comets that meet flash briefly.
#include "Walk.h"

namespace wv {
namespace {

RGBf glow[kMaxLeds] WV_BIG;

class Fireflies : public Instrument {
  struct Fly {
    bool on, released;
    uint8_t vi;
    uint32_t vid;
    uint16_t prev, cur, next;
    float p, len, speed, amp, phase, fade, age, flash, cool;
    RGBf col;
  };
  static constexpr int kFlies = 64;
  Fly flies[kFlies];
  float glowMax = 0.f;
  Rng rng;

  void spawn(Engine& e, int vi, float k) {
    const WallMap& m = e.map;
    const Voice& v = e.voices[vi];
    Fly* f = &flies[0];
    for (auto& q : flies) {
      if (!q.on) {
        f = &q;
        break;
      }
      if (q.age > f->age) f = &q;
    }
    f->on = true;
    f->released = false;
    f->vi = (uint8_t)vi;
    f->vid = v.id;
    f->cur = (uint16_t)m.nearest(v.u, v.v);
    f->prev = kNone;
    int next = randomStep(m, rng, kNone, f->cur, 3.f);
    f->next = (uint16_t)(next == kNone ? f->cur : next);
    f->len = maxf(m.linkLen(f->cur, f->next), 0.5f);
    f->p = 0.f;
    f->speed = (30.f + 100.f * minf(v.vn, 1.f)) * (0.6f + 0.4f * v.reach) * rng.range(0.85f, 1.15f);
    f->amp = (0.08f + 0.9f * v.power) * k;
    f->phase = rng.range(0.f, kTau);
    f->fade = 1.f;
    f->age = 0.f;
    f->flash = 0.f;
    f->cool = 0.f;
    f->col = v.color;
  }

  float fu(const WallMap& m, const Fly& f) const { return m.u[f.cur] + (m.u[f.next] - m.u[f.cur]) * f.p; }
  float fv(const WallMap& m, const Fly& f) const { return m.v[f.cur] + (m.v[f.next] - m.v[f.cur]) * f.p; }

 public:
  const char* name() const override { return "Fireflies"; }

  void reset(Engine& e) override {
    for (auto& f : flies) f.on = false;
    glowMax = 0.f;
    for (int i = 0; i < e.map.n; i++) glow[i] = RGBf{0, 0, 0};
  }

  void noteOn(Engine& e, int vi) override { spawn(e, vi, 1.f); }

  void notePulse(Engine& e, int vi, float k) override {
    int mine = 0;
    for (auto& f : flies) mine += f.on && f.vid == e.voices[vi].id;
    // calm music keeps to one or two comets per key
    if (mine < 1 + (int)(3.f * e.listener.energy) && rng.chance(0.2f + 0.5f * e.listener.energy)) spawn(e, vi, 0.6f * k);
  }

  void release(Engine& e, int vi) override {
    for (auto& f : flies)
      if (f.on && f.vid == e.voices[vi].id) f.released = true;
  }

  void render(Engine& e, Frame& fr, float dt) override {
    const WallMap& m = e.map;
    int count = 0;
    for (auto& f : flies) count += f.on;
    if (!count && glowMax < 0.001f) return;
    float decay = fexp(-dt / 0.45f);
    glowMax = 0.f;
    for (int i = 0; i < m.n; i++) {
      glow[i] = glow[i] * decay;
      glowMax = maxf(glowMax, glow[i].r + glow[i].g + glow[i].b);
    }

    // Two comets that meet flash (at most every 1.5 s each).
    for (int a = 0; a < kFlies; a++) {
      Fly& A = flies[a];
      if (!A.on || A.cool > 0.f) continue;
      for (int b = a + 1; b < kFlies; b++) {
        Fly& B = flies[b];
        if (!B.on || B.cool > 0.f) continue;
        float du = fu(m, A) - fu(m, B), dv = fv(m, A) - fv(m, B);
        if (du * du + dv * dv < 9.f) {
          A.flash = B.flash = 1.f;
          A.cool = B.cool = 1.5f;
          break;
        }
      }
    }

    for (auto& f : flies) {
      if (!f.on) continue;
      f.age += dt;
      f.cool -= dt;
      f.flash *= fexp(-dt / 0.15f);
      if (!voiceValid(e, f.vi, f.vid) || f.age > 45.f) f.released = true;
      if (f.released) {
        f.fade -= dt / 1.2f;
        if (f.fade <= 0.f) {
          f.on = false;
          continue;
        }
      }
      float I = f.amp * f.fade * (0.55f + 0.45f * fsin(f.age * kTau * 0.55f + f.phase));
      RGBf c = f.col * I;
      float step = f.speed * dt;
      while (step > 0.f) {
        float rest = (1.f - f.p) * f.len;
        if (step < rest) {
          f.p += step / f.len;
          break;
        }
        step -= rest;
        maxInto(glow[f.next], c);
        int nx = randomStep(m, rng, f.cur, f.next, f.age < 1.5f ? 2.f : 0.f);
        f.prev = f.cur;
        f.cur = f.next;
        f.next = (uint16_t)(nx == kNone ? f.prev : nx);  // dead end: turn around
        f.len = maxf(m.linkLen(f.cur, f.next), 0.5f);
        f.p = 0.f;
      }
      maxInto(glow[f.cur], c * (1.f - f.p));
      maxInto(glow[f.next], c * f.p);
      RGBf hot = whiten(f.col, 0.5f);
      float head = I * 0.5f + f.flash * f.amp * 1.2f;
      fr.add(f.cur, hot, head * (1.f - f.p));
      fr.add(f.next, hot, head * f.p);
      if (f.flash > 0.05f)
        m.forEachNear(fu(m, f), fv(m, f), 7.f, [&](int i, float d2) {
          fr.add(i, hot, f.flash * f.amp * 0.5f * fexp(-d2 * (1.f / 12.f)));
        });
    }
    for (int i = 0; i < m.n; i++) fr.add(i, glow[i], 1.f);
  }
};

Fireflies instance;

}  // namespace

Instrument* instFireflies() { return &instance; }

}  // namespace wv
