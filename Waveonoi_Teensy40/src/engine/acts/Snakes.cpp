// Snakes: long snakes of colour hunt through the network for glowing fruit,
// always taking the shortest way there. Every fruit makes a snake longer,
// until it bursts into sparks and starts again small.
#include "../instruments/Walk.h"
#include "ActKit.h"

namespace wv {
namespace {

constexpr int kLedFieldKey = 4000;  // field cache keys for distances from an LED

class Snakes : public Act {
  static constexpr int kSnakes = 4, kBody = 150, kFruit = 2, kStart = 14;
  struct Snake {
    uint16_t body[kBody];  // ring buffer, body[head] is the head
    uint16_t next;
    int head, len;
    float p, link, speed, hue, pulse, burst;
  };
  struct Fruit {
    int16_t slot;  // distance field from the fruit, -1 while there is none
    uint16_t led;
    float age, eatT, eatU, eatV;
  };
  Snake snakes[kSnakes];
  Fruit fruit[kFruit];
  float t = 0.f;

  uint16_t at(const Snake& s, int j) const { return s.body[(s.head - j + 2 * kBody) % kBody]; }

  void place(Engine& e, Fruit& f) {
    const WallMap& m = e.map;
    int led = e.rng.below(m.n);
    int slot = e.fields.acquire(kLedFieldKey + led, m, m.u[led], m.v[led]);
    if (slot < 0) return;  // try again on the next frame
    f.slot = (int16_t)slot;
    f.led = (uint16_t)led;
    f.age = 0.f;
  }

  // The next LED for a snake: towards the nearest fruit, never straight back.
  int choose(Engine& e, int prev, int cur) {
    const WallMap& m = e.map;
    const uint16_t* F = nullptr;
    for (const Fruit& f : fruit) {
      if (f.slot < 0) continue;
      const uint16_t* G = e.fields.field(f.slot);
      if (!F || G[cur] < F[cur]) F = G;
    }
    int best = kNone;
    if (F && !(m.deg[cur] >= 3 && e.rng.chance(0.1f))) {  // now and then a detour
      for (int q = 0; q < m.deg[cur]; q++) {
        int nb = m.nbr[cur][q];
        if (canStep(m, prev, nb) && (best == kNone || F[nb] < F[best])) best = nb;
      }
    } else {
      best = randomStep(m, e.rng, prev, cur, 0.f);
    }
    return best == kNone ? prev : best;
  }

 public:
  const char* name() const override { return "Snakes"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    t = e.rng.range(0.f, 60.f);
    for (Fruit& f : fruit) f = Fruit{-1, 0, 0.f, 10.f, 0.f, 0.f};
    for (int k = 0; k < kSnakes; k++) {
      Snake& s = snakes[k];
      int led = e.rng.below(m.n);
      for (int j = 0; j < kBody; j++) s.body[j] = (uint16_t)led;
      s.head = 0;
      s.len = kStart;
      s.next = (uint16_t)choose(e, kNone, led);
      if (s.next == kNone) s.next = (uint16_t)led;
      s.link = maxf(m.linkLen(led, s.next), 0.5f);
      s.p = 0.f;
      s.speed = e.rng.range(70.f, 95.f);
      s.hue = (float)k / kSnakes;
      s.pulse = 1e3f;
      s.burst = 0.f;
    }
  }

  void stop(Engine& e, Show&) override {
    for (Fruit& f : fruit) {
      e.fields.release(f.slot);
      f.slot = -1;
    }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    ambient(m, s, out, t, 0.012f);  // the network itself, faintly, so the maze shows

    for (Fruit& f : fruit) {
      f.eatT += dt;
      if (f.eatT < 0.5f) {  // where one was just eaten
        RGBf hot = whiten(s.color(0.9f), 0.7f);
        float k = 1.f - f.eatT / 0.5f;
        m.forEachNear(f.eatU, f.eatV, 28.f, [&](int i, float d2) { out.add(i, hot, k * k * fexp(-d2 * (1.f / 150.f))); });
      }
      if (f.slot < 0) {
        place(e, f);
        continue;
      }
      f.age += dt;
      RGBf col = whiten(s.color(0.9f), 0.5f);
      float k = minf(1.f, f.age * 2.f) * (0.65f + 0.35f * fsin(f.age * 7.f));
      m.forEachNear(m.u[f.led], m.v[f.led], 10.f, [&](int i, float d2) {
        float x = 1.f - d2 * (1.f / 100.f);
        out.add(i, col, k * x * x);
      });
    }

    float pace = 0.85f + 0.4f * s.drive;
    for (Snake& sn : snakes) {
      sn.pulse += 130.f * dt;  // a bump of light running down the body after a meal
      if (sn.burst > 0.f) {    // too long: it falls apart in sparks
        sn.burst -= dt;
        float k = sn.burst / 1.4f;
        RGBf hot = whiten(s.wrap(sn.hue), 0.6f);
        for (int j = 0; j < sn.len; j++) {
          int led = at(sn, j);
          float tw = vnoise1((uint32_t)led, t * 9.f);
          out.add(led, hot, k * k * (tw > 0.55f ? 1.6f : 0.15f));
        }
        if (sn.burst <= 0.f) sn.len = kStart;
        continue;
      }
      float step = sn.speed * pace * dt;
      while (step > 0.f) {
        float rest = (1.f - sn.p) * sn.link;
        if (step < rest) {
          sn.p += step / sn.link;
          break;
        }
        step -= rest;
        int prev = sn.body[sn.head], cur = sn.next;
        sn.head = (sn.head + 1) % kBody;
        sn.body[sn.head] = (uint16_t)cur;
        for (Fruit& f : fruit) {
          if (f.slot < 0 || e.fields.field(f.slot)[cur] > 3.f * FieldCache::kScale) continue;
          f.eatT = 0.f;
          f.eatU = m.u[f.led];
          f.eatV = m.v[f.led];
          e.fields.release(f.slot);
          f.slot = -1;
          sn.len += 16;
          sn.pulse = 0.f;
          if (sn.len > kBody - 4) {
            sn.len = kBody - 4;
            sn.burst = 1.4f;
          }
        }
        sn.next = (uint16_t)choose(e, prev, cur);
        sn.link = maxf(m.linkLen(cur, sn.next), 0.5f);
        sn.p = 0.f;
        if (sn.burst > 0.f) break;
      }
      RGBf hot = whiten(s.wrap(sn.hue), 0.7f);
      float inv = 1.f / sn.len;
      for (int j = 0; j < sn.len; j++) {
        float k = 0.85f - 0.6f * j * inv;
        float x = (j - sn.pulse) * 0.25f;
        k += 0.9f * fexp(-x * x);
        if (j == sn.len - 1) k *= 1.f - sn.p;  // the tail lets go smoothly
        out.add(at(sn, j), s.wrap(sn.hue + j * 0.0035f), k);
      }
      out.add(sn.next, hot, sn.p);
      out.add(sn.body[sn.head], hot, 0.6f);
    }
  }
};

Snakes instance;

}  // namespace

Act* actSnakes() { return &instance; }

}  // namespace wv
