// Stars: a clear winter night. Every junction of the network is a star, with
// rays along its three lines that lengthen and shorten as it twinkles, and
// the sky between them is dusted with small ones. High on the wall stands
// the great star: every so often a ring of its gold runs out through the
// lines, and the stars flare as it passes. A shooting star crosses now and
// then, and once in a while a sleigh: a red nose in front, the team behind
// it, and a trail of stardust drifting down.
#include "ActKit.h"

namespace wv {
namespace {

struct Star {
  float mag, rate, phase, flare;
  float amp, inv;  // this frame: how bright, and one over the length of its rays
  RGBf col;
};
Star stars[kMaxNodes] WV_BIG;

class Stars : public Act {
  struct Meteor {
    bool on;
    float u, v, du, dv, life, gone;  // gone: how far it has come
  };
  struct Mote {  // stardust
    bool on;
    float u, v, du, dv, age, life;
  };
  static constexpr int kMotes = 40;
  static constexpr float kSleighLead = 70.f, kSleighSpeed = 62.f;
  Meteor meteor;
  Mote motes[kMotes];
  int great = -1, slot = -1;
  float t = 0.f, meteorIn = 0.f, ring = -1.f, ringIn = 0.f, far = 1.f;
  float sleigh = -1.f, sleighIn = 0.f, sleighDir = 1.f, sleighV = 0.f, sleighArc = 0.f, dustIn = 0.f;

  void sleighAt(const WallMap& m, float x, float& u, float& v) const {
    u = sleighDir > 0.f ? x - kSleighLead : m.uMax + kSleighLead - x;
    v = sleighV + sleighArc * fsin(kPi * clampf(x / (m.uMax + 2.f * kSleighLead), 0.f, 1.f));
  }

  WV_FLASH static void blob(const WallMap& m, Frame& out, float u, float v, float r, const RGBf& c, float amp) {
    float inv = 1.f / (r * r);
    m.forEachNear(u, v, r, [&](int i, float d2) {
      float x = 1.f - d2 * inv;
      out.add(i, c, amp * x * x);
    });
  }

 public:
  const char* name() const override { return "Stars"; }

  WV_FLASH void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    junctionMap().build(m);
    const RGBf cool = rgbf(0.72f, 0.84f, 1.f), gold = rgbf(1.f, 0.66f, 0.2f);
    for (int k = 0; k < kMaxNodes; k++) {
      Star& st = stars[k];
      // many faint ones, some of middling brightness, a few bright
      float x = e.rng.uni(), y = e.rng.uni();
      st.mag = x < 0.68f ? 0.025f + 0.05f * y : (x < 0.92f ? 0.1f + 0.2f * y : 0.45f + 0.55f * y);
      if (k >= m.nodeCount || m.nodes[k].degree < 3) st.mag = 0.f;
      st.rate = e.rng.range(1.5f, 5.f);
      st.phase = e.rng.range(0.f, kTau);
      st.col = mix(cool, gold, e.rng.uni() * 0.8f);
      st.flare = st.amp = 0.f;
      st.inv = 1.f;
    }
    great = nearestJunction(m, m.uMax * (e.rng.chance(0.5f) ? e.rng.range(0.24f, 0.4f) : e.rng.range(0.6f, 0.76f)), m.vMax * 0.78f);
    if (great >= 0) {
      stars[great].mag = 1.5f;
      stars[great].col = mix(cool, gold, 0.68f);
      stars[great].rate = 1.3f;
    }
    slot = -1;
    meteor.on = false;
    for (Mote& p : motes) p.on = false;
    t = 0.f;
    meteorIn = e.rng.range(2.f, 5.f);
    ring = -1.f;
    ringIn = e.rng.range(5.f, 8.f);
    sleigh = -1.f;
    sleighIn = e.rng.range(13.f, 20.f);
    dustIn = 0.f;
  }

  void stop(Engine& e, Show&) override {
    e.fields.release(slot);
    slot = -1;
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    const JunctionMap& J = junctionMap();
    t += dt;
    const RGBf cool = rgbf(0.72f, 0.84f, 1.f), gold = rgbf(1.f, 0.66f, 0.2f), night = rgbf(0.03f, 0.07f, 0.5f);

    // the great star's ring: its distance through the lines to every LED
    if (slot < 0 && great >= 0) {
      slot = e.fields.acquire(kNodeFieldKey + great, m, m.nodes[great].u, m.nodes[great].v);
      if (slot >= 0) {
        const uint16_t* F = e.fields.field(slot);
        far = 1.f;
        for (int i = 0; i < m.n; i++)
          if (F[i] != 65535) far = maxf(far, F[i] * (1.f / FieldCache::kScale));
      }
    }
    const uint16_t* F = slot >= 0 ? e.fields.field(slot) : nullptr;
    float front = -1.f, before = -1.f;
    if (F) {
      ringIn -= dt;
      if (ring < 0.f && ringIn <= 0.f) {
        ring = 0.f;
        ringIn = e.rng.range(13.f, 20.f) * (1.3f - 0.6f * s.drive);
        stars[great].flare = 1.f;
      }
      if (ring >= 0.f) {
        before = 80.f * ring;
        ring += dt;
        front = 80.f * ring;
        if (front > far + 60.f) ring = -1.f;
      }
    }

    // the stars
    float fd = fexp(-dt / 0.7f);
    for (int k = 0; k < m.nodeCount; k++) {
      Star& st = stars[k];
      st.amp = 0.f;
      if (st.mag <= 0.f) continue;
      if (front >= 0.f && J.led[k] != kNone) {  // the ring reaches it
        float g = F[J.led[k]] * (1.f / FieldCache::kScale);
        if (g > before && g <= front) st.flare = maxf(st.flare, 0.3f);
      }
      st.flare *= fd;
      float tw = 0.6f + 0.3f * fsin(t * st.rate + st.phase) + 0.2f * (vnoise1((uint32_t)k * 13U, t * 6.f) - 0.5f);
      st.amp = st.mag * tw + st.flare;
      st.inv = 1.f / (1.5f + 9.f * st.mag * tw + 13.f * st.flare);
    }
    for (int i = 0; i < m.n; i++) {
      out.add(i, night, 0.015f);
      int k = m.edgeOf[i];
      if (k < 0) {
        int a = J.ofLed[i];
        if (a != 0xFF) out.add(i, stars[a].col, stars[a].amp);
        continue;
      }
      float da = m.edgePos[i] * m.edges[k].len, db = m.edges[k].len - da;
      int a = J.endA[k], b = J.endB[k];
      if (a != 0xFF && da * stars[a].inv < 5.f) out.add(i, stars[a].col, stars[a].amp * fexp(-da * stars[a].inv));
      if (b != 0xFF && db * stars[b].inv < 5.f) out.add(i, stars[b].col, stars[b].amp * fexp(-db * stars[b].inv));
      // small stars in between
      uint32_t h = hash32((uint32_t)i * 2654435761U);
      if ((h & 15) == 0 && minf(da, db) > 9.f) {
        float tw = vnoise1(h >> 4, t * 1.4f);
        out.add(i, cool, 0.015f + 0.1f * tw * tw);
      }
      if (front >= 0.f && F[i] != 65535) {
        float x = front - F[i] * (1.f / FieldCache::kScale);
        if (x > 0.f && x < 30.f) out.add(i, gold, 0.24f * fexp(-x * (1.f / 6.f)) * (1.f - 0.6f * front / (far + 60.f)));
      }
    }
    if (great >= 0) {  // the great star: a long ray down the wall, and a cross
      float gu = m.nodes[great].u, gv = m.nodes[great].v;
      float beat = 0.8f + 0.2f * fsin(t * 1.3f) + stars[great].flare;
      const RGBf col = stars[great].col;
      m.forEachNear(gu, gv, 60.f, [&](int i, float d2) {
        float c = fcos(kTau * 2.f * fatan2t(m.v[i] - gv, m.u[i] - gu));
        c *= c;
        out.add(i, col, 0.8f * beat * c * c * c * fexp(-sqrtf(d2) * (1.f / 16.f)));
        out.add(i, gold, 0.1f * beat * (1.f - d2 * (1.f / 3600.f)));
      });
      m.forEachInBox(gu - 4.f, gu + 4.f, gv - 150.f, gv - 20.f, [&](int i) {
        float du = fabsf(m.u[i] - gu), dv = gv - m.v[i];
        if (du < 4.f && dv > 20.f && dv < 150.f) out.add(i, col, 0.45f * beat * (1.f - du * 0.25f) * fexp(-dv * (1.f / 55.f)));
      });
    }

    // a shooting star: a bright head and the streak it leaves behind
    meteorIn -= dt;
    if (!meteor.on && meteorIn <= 0.f) {
      meteorIn = e.rng.range(4.f, 10.f) * (1.3f - 0.6f * s.drive);
      float dir = e.rng.chance(0.5f) ? 1.f : -1.f, a = e.rng.range(0.25f, 0.7f), spd = e.rng.range(280.f, 400.f);
      meteor = Meteor{true, m.uMax * (0.5f - dir * e.rng.range(0.05f, 0.55f)), m.vMax * e.rng.range(0.7f, 1.05f),
                      dir * spd * fcos(a), -spd * fsin(a), e.rng.range(0.6f, 1.f), 0.f};
    }
    if (meteor.on) {
      float spd = sqrtf(meteor.du * meteor.du + meteor.dv * meteor.dv);
      meteor.u += meteor.du * dt;
      meteor.v += meteor.dv * dt;
      meteor.gone += spd * dt;
      meteor.life -= dt;
      float k = clampf(meteor.life * 5.f, 0.f, 1.f);  // it burns out
      if (meteor.life <= 0.f) meteor.on = false;
      const RGBf white = whiten(cool, 0.5f);
      const float hu = meteor.u, hv = meteor.v, bu = -meteor.du / spd, bv = -meteor.dv / spd;  // (b: back along its path)
      const float tail = maxf(minf(0.35f * spd, meteor.gone), 1.f);
      float tu = hu + bu * tail, tv = hv + bv * tail;
      m.forEachInBox(minf(hu, tu) - 10.f, maxf(hu, tu) + 10.f, minf(hv, tv) - 10.f, maxf(hv, tv) + 10.f, [&](int i) {
        float du = m.u[i] - hu, dv = m.v[i] - hv;
        float along = du * bu + dv * bv, across = du * bv - dv * bu, d2 = du * du + dv * dv;
        float b = 0.f;
        if (d2 < 100.f) {
          float x = 1.f - d2 * 0.01f;
          b = 1.5f * x * x;
        }
        if (along > 0.f && along < tail && across * across < 80.f) {
          float x = 1.f - along / tail;
          b = maxf(b, 0.9f * x * x * fexp(-across * across * (1.f / 18.f)));
        }
        if (b > 0.f) out.add(i, white, b * k);
      });
      for (int n = 0; n < m.nodeCount; n++) {  // the stars it passes flare up
        float du = m.nodes[n].u - hu, dv = m.nodes[n].v - hv;
        if (stars[n].mag > 0.f && du * du + dv * dv < 24.f * 24.f) stars[n].flare = maxf(stars[n].flare, 0.45f * k);
      }
    }

    // the sleigh
    sleighIn -= dt;
    if (sleigh < 0.f && sleighIn <= 0.f) {
      sleigh = 0.f;
      sleighIn = e.rng.range(40.f, 60.f);
      sleighDir = e.rng.chance(0.5f) ? 1.f : -1.f;
      sleighV = m.vMax * e.rng.range(0.42f, 0.6f);
      sleighArc = m.vMax * e.rng.range(0.14f, 0.24f);
    }
    if (sleigh >= 0.f) {
      sleigh += kSleighSpeed * dt;
      if (sleigh > m.uMax + 2.f * kSleighLead + 80.f) sleigh = -1.f;
      const RGBf red = rgbf(1.f, 0.03f, 0.02f), amber = rgbf(1.f, 0.5f, 0.12f);
      float u, v;
      sleighAt(m, sleigh, u, v);
      blob(m, out, u, v, 8.f, red, 1.4f);  // the nose
      for (int j = 0; j < 4; j++) {        // the team, at a gallop
        sleighAt(m, sleigh - 11.f - 10.f * j, u, v);
        blob(m, out, u, v + 2.5f * fsin(t * 9.f + j * 1.7f), 6.f, amber, 0.5f);
      }
      sleighAt(m, sleigh - 60.f, u, v);
      blob(m, out, u, v, 11.f, red, 0.8f);
      blob(m, out, u, v + 3.f, 5.f, gold, 0.7f);
      dustIn -= dt;
      while (dustIn <= 0.f) {
        dustIn += 0.07f;
        for (Mote& p : motes)
          if (!p.on) {
            p = Mote{true, u + e.rng.range(-5.f, 5.f), v + e.rng.range(-5.f, 5.f), -sleighDir * e.rng.range(0.f, 14.f),
                     e.rng.range(-8.f, 5.f), 0.f, e.rng.range(1.6f, 3.f)};
            break;
          }
      }
    }
    for (Mote& p : motes) {
      if (!p.on) continue;
      p.age += dt;
      if (p.age >= p.life) {
        p.on = false;
        continue;
      }
      p.dv -= 12.f * dt;
      p.u += p.du * dt;
      p.v += p.dv * dt;
      float k = (1.f - p.age / p.life) * (vnoise1((uint32_t)(&p - motes) * 5U, t * 9.f) > 0.4f ? 1.f : 0.2f);
      blob(m, out, p.u, p.v, 6.f, gold, 0.8f * k);
    }
  }
};

Stars instance;

}  // namespace

Act* actStars() { return &instance; }

}  // namespace wv
