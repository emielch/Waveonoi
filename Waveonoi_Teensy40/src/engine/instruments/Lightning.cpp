// Lightning: a note fires a bolt from its key up through the network: a fast
// dim leader finds the path, then the channel flashes white-hot, flickers
// and glows out in the note's colour. Side branches fork at junctions.
// While the key is held the channel keeps humming and strikes again and
// again, now and then growing a new branch.
#include "Walk.h"

namespace wv {
namespace {

constexpr int kBolts = 10;
constexpr int kPath = 480;
constexpr int kStrikes = 6;

struct Bolt {
  bool on;
  uint8_t vi;
  uint32_t vid;
  float t, leader, amp, mainLen, lastStrike;
  RGBf col, hot;
  int n, ns;
  float strikes[kStrikes];  // ring buffer of strike times
  uint16_t led[kPath];
  uint16_t d[kPath];  // distance from the key, 1/2 units
  uint8_t branch[kPath];
};

Bolt bolts[kBolts] WV_BIG;
float topDist[kMaxLeds] WV_BIG;  // distance along the strips to the top edge
uint8_t visited[kMaxLeds] WV_BIG;

class Lightning : public Instrument {
  Rng rng;

  void push(Bolt& b, int led, float dist, bool br) {
    if (b.n >= kPath) return;
    b.led[b.n] = (uint16_t)led;
    b.d[b.n] = (uint16_t)minf(dist * 2.f, 65535.f);
    b.branch[b.n] = br;
    b.n++;
    visited[led] = 1;
  }

  // A side branch from `at`, coming from `prev`, wandering mostly upward.
  void grow(const WallMap& m, Bolt& b, int prev, int at, float bd, float len) {
    push(b, at, bd, true);
    float walked = 0.f;
    while (walked < len && b.n < kPath) {
      int next = randomStep(m, rng, prev, at, 1.2f, [&](int i) { return visited[i] != 0; });
      if (next == kNone) break;
      float l = m.linkLen(at, next);
      walked += l;
      bd += l;
      prev = at;
      at = next;
      push(b, at, bd, true);
    }
  }

  void generate(const WallMap& m, Bolt& b, const Voice& v) {
    memset(visited, 0, m.n);
    b.n = 0;
    float maxLen = 60.f + 460.f * v.reach;
    int cur = m.nearest(v.u, v.v), prev = kNone;
    push(b, cur, 0.f, false);
    struct Fork {
      uint16_t led, from;
      float d;
    } forks[8];
    int nf = 0;
    float dist = 0.f;
    while (b.n < kPath && dist < maxLen && topDist[cur] > 3.f) {
      int c[kMaxNbr], k = 0;
      for (int q = 0; q < m.deg[cur]; q++) {
        int nb = m.nbr[cur][q];
        if (!visited[nb] && canStep(m, prev, nb)) c[k++] = nb;
      }
      if (!k) break;
      int pick = 0;
      if (k > 1) {
        if (rng.chance(0.12f)) {
          pick = rng.below(k);
        } else {
          float best = 1e9f;
          for (int q = 0; q < k; q++) {
            float s = topDist[c[q]] + rng.range(0.f, 18.f);
            if (s < best) {
              best = s;
              pick = q;
            }
          }
        }
        for (int q = 0; q < k; q++)
          if (q != pick && nf < 8 && rng.chance(0.2f + 0.4f * v.reach)) forks[nf++] = {(uint16_t)c[q], (uint16_t)cur, dist};
      }
      dist += m.linkLen(cur, c[pick]);
      prev = cur;
      cur = c[pick];
      push(b, cur, dist, false);
    }
    b.mainLen = dist;
    for (int fk = 0; fk < nf; fk++) {
      if (visited[forks[fk].led]) continue;
      grow(m, b, forks[fk].from, forks[fk].led, forks[fk].d + m.linkLen(forks[fk].from, forks[fk].led),
           rng.range(12.f, 25.f + 70.f * v.reach));
    }
  }

  void strike(Bolt& b, float at) {
    b.strikes[b.ns % kStrikes] = at;
    b.ns++;
    b.lastStrike = at;
  }

 public:
  const char* name() const override { return "Lightning"; }

  void reset(Engine& e) override {
    const WallMap& m = e.map;
    for (auto& b : bolts) b.on = false;
    for (int i = 0; i < m.n; i++) topDist[i] = m.v[i] > m.vMax - 8.f ? 0.f : 1e9f;
    m.relax(topDist);
  }

  void noteOn(Engine& e, int vi) override {
    const Voice& v = e.voices[vi];
    Bolt* b = &bolts[0];
    for (auto& q : bolts) {
      if (!q.on) {
        b = &q;
        break;
      }
      if (q.t - q.lastStrike > b->t - b->lastStrike) b = &q;  // replace the most faded one
    }
    generate(e.map, *b, v);
    b->on = true;
    b->vi = (uint8_t)vi;
    b->vid = v.id;
    b->t = 0.f;
    b->leader = b->mainLen / 1600.f + 0.02f;
    b->amp = 0.15f + 1.f * v.power;
    b->col = v.color;
    b->hot = mix(v.color, RGBf{0.8f, 0.88f, 1.f}, 0.7f);
    b->ns = 0;
    strike(*b, b->leader);
    int extra = (rng.chance(v.power) ? 1 : 0) + (rng.chance(0.4f) ? 1 : 0);
    for (int k = 0; k < extra; k++) strike(*b, b->lastStrike + rng.range(0.05f, 0.16f));
  }

  void notePulse(Engine& e, int vi, float k) override {
    for (auto& b : bolts) {
      if (!b.on || b.vid != e.voices[vi].id || b.t < b.leader) continue;
      strike(b, b.t + rng.range(0.f, 0.08f));
      if (rng.chance(0.5f) && b.n < kPath - 20) {
        // grow a new branch from a junction on the channel
        memset(visited, 0, e.map.n);
        for (int q = 0; q < b.n; q++) visited[b.led[q]] = 1;
        for (int tries = 0; tries < 6; tries++) {
          int q = rng.below(b.n);
          int at = b.led[q];
          if (e.map.deg[at] < 3) continue;
          int nb = randomStep(e.map, rng, kNone, at, 1.f, [&](int i) { return visited[i] != 0; });
          if (nb == kNone) continue;
          grow(e.map, b, at, nb, b.d[q] * 0.5f + e.map.linkLen(at, nb), rng.range(15.f, 50.f) * (0.5f + k));
          break;
        }
      }
    }
  }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    float sky = 0.f;
    RGBf skyCol{0, 0, 0};
    for (auto& b : bolts) {
      if (!b.on) continue;
      b.t += dt;
      bool held = voiceValid(e, b.vi, b.vid) && e.voices[b.vi].held;
      if (!held && b.t > b.lastStrike + 2.5f) {
        b.on = false;
        continue;
      }
      float a = b.amp;
      if (b.t < b.leader) {
        float front = b.t / b.leader * b.mainLen * 2.f;  // in 1/2 units
        for (int k = 0; k < b.n; k++) {
          if (b.d[k] > front || b.branch[k]) continue;
          float tip = fexp(-(front - b.d[k]) * (1.f / 20.f));
          f.add(b.led[k], b.hot, a * (0.1f + 0.7f * tip));
        }
        continue;
      }
      float flash = 0.f;
      int nst = b.ns < kStrikes ? b.ns : kStrikes;
      for (int k = 0; k < nst; k++) {
        float s = b.strikes[k];
        if (b.t >= s && b.t - s < 0.6f) flash += fexp(-(b.t - s) / 0.045f);
      }
      float glowK = 0.45f * fexp(-(b.t - b.lastStrike) / 0.6f);
      // the held channel hums: a restless glow between the strikes
      float hum = held ? 0.12f * (0.6f + 0.4f * vnoise1((uint32_t)(b.vid & 0xFFFF), b.t * 9.f)) : 0.f;
      for (int k = 0; k < b.n; k++) {
        float w = b.branch[k] ? 0.5f : 1.f;
        f.add(b.led[k], b.hot, a * w * flash);
        f.add(b.led[k], b.col, a * w * (glowK + hum));
      }
      if (b.amp > 0.9f) {
        sky += flash * a * 0.015f;
        skyCol += b.col * (flash * a);
      }
    }
    if (sky > 0.001f) {
      float s = skyCol.r + skyCol.g + skyCol.b;
      RGBf c = whiten(skyCol * (1.f / maxf(s, 1e-4f)), 0.5f);
      for (int i = 0; i < m.n; i++) f.add(i, c, sky);
    }
  }
};

Lightning instance;

}  // namespace

Instrument* instLightning() { return &instance; }

}  // namespace wv
