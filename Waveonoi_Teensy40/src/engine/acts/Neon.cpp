// Neon: the straight lines between the junctions light up like neon tubes,
// each in its own colour. A tube flickers as it strikes, glows for a few
// seconds and goes dark; often the next one to strike is its neighbour, so
// figures get drawn line by line.
#include "ActKit.h"

namespace wv {
namespace {

class Neon : public Act {
  float age[kMaxEdges], life[kMaxEdges], hue[kMaxEdges], level[kMaxEdges];
  bool on[kMaxEdges];
  float t = 0.f, next = 0.f, base = 0.f;
  int last = -1, lit = 0;

  static bool touch(const WallMap& m, const Edge& p, const Edge& q) {
    const uint16_t a[2] = {p.a, p.b}, b[2] = {q.a, q.b};
    for (int i = 0; i < 2; i++)
      for (int j = 0; j < 2; j++)
        if (a[i] == b[j] || m.linked(a[i], b[j])) return true;
    return false;
  }

  void strike(Engine& e) {
    const WallMap& m = e.map;
    int pick = -1;
    if (last >= 0 && e.rng.chance(0.6f)) {  // a dark neighbour of the tube struck last
      int seen = 0;
      for (int k = 0; k < m.edgeCount; k++)
        if (k != last && !on[k] && touch(m, m.edges[last], m.edges[k]) && e.rng.below(++seen) == 0) pick = k;
    }
    for (int tries = 0; tries < 12 && pick < 0; tries++) {
      int k = e.rng.below(m.edgeCount);
      if (!on[k]) pick = k;
    }
    if (pick < 0) return;
    if (last < 0 || !touch(m, m.edges[last], m.edges[pick])) base += e.rng.range(0.15f, 0.4f);  // a new figure, a new colour
    on[pick] = true;
    age[pick] = 0.f;
    life[pick] = e.rng.range(4.f, 9.f);
    hue[pick] = base + e.rng.range(-0.04f, 0.04f);
    last = pick;
    lit++;
  }

 public:
  const char* name() const override { return "Neon"; }

  void start(Engine& e, Show&) override {
    for (int k = 0; k < kMaxEdges; k++) {
      on[k] = false;
      level[k] = age[k] = life[k] = hue[k] = 0.f;
    }
    t = 0.f;
    next = 0.f;
    base = e.rng.uni();
    last = -1;
    lit = 0;
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    if (m.edgeCount == 0) return;
    t += dt;
    // about a third of the tubes are lit: strike faster below that, slower above
    float want = m.edgeCount * (0.24f + 0.14f * s.drive);
    next -= dt;
    for (int k = 0; k < 3 && next <= 0.f; k++) {
      next += e.rng.range(0.07f, 0.22f) * clampf(lit / want, 0.35f, 3.f);
      strike(e);
    }
    if (next < 0.f) next = 0.f;

    RGBf col[kMaxEdges];
    float fade = fexp(-dt / 0.1f);
    uint32_t tick = (uint32_t)(t * 26.f);
    for (int k = 0; k < m.edgeCount; k++) {
      float b = 0.f;
      if (on[k]) {
        age[k] += dt;
        if (age[k] > life[k]) {
          on[k] = false;
          lit--;
        } else if (age[k] < 0.5f) {  // striking: it stutters before it holds
          b = hash01((uint32_t)k * 7919U + tick) < 0.35f + age[k] ? 1.f : 0.08f;
        } else {
          b = 0.9f + 0.1f * fsin(t * 9.f + k);
        }
      }
      level[k] = b > level[k] ? b : maxf(b, level[k] * fade);
      col[k] = s.wrap(hue[k]) * (level[k] * 0.62f);
    }
    for (int i = 0; i < m.n; i++) {
      int k = m.edgeOf[i];
      if (k < 0) {  // a junction LED: it belongs to the brightest tube that ends there
        for (int q = 0; q < m.deg[i]; q++) {
          int nk = m.edgeOf[m.nbr[i][q]];
          if (nk >= 0 && (k < 0 || level[nk] > level[k])) k = nk;
        }
        if (k < 0) continue;
      }
      if (level[k] > 0.004f) out.add(i, col[k], 1.f);
    }
  }
};

Neon instance;

}  // namespace

Act* actNeon() { return &instance; }

}  // namespace wv
