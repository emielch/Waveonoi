// Holly: the lines are boughs of holly, deep green and stirring a little,
// and at every junction sits a cluster of red berries. Here and there a
// cluster opens into a Christmas star: red petals grow out along the three
// lines around a heart of gold, stay a while and fold up again, and each
// flower calls up the next one further along the bough.
#include "ActKit.h"

namespace wv {
namespace {

enum : uint8_t { kBerry, kOpening, kOpen, kClosing };
struct Cluster {
  float open, hold;         // how far the flower is open; how long it stays
  float len, heart, ripe;   // this frame: the reach of its petals, its heart, the glow of its berries
  uint8_t state;
};
Cluster clusters[kMaxNodes] WV_BIG;

class Holly : public Act {
  CoarseGrid G;
  float t = 0.f, bloomIn = 0.f, ox = 0.f;
  int flowers = 0, last = -1;

  bool junction(const WallMap& m, int k) const { return m.nodes[k].degree >= 3 && junctionMap().led[k] != kNone; }

  WV_FLASH void bloom(Engine& e) {
    const WallMap& m = e.map;
    const JunctionMap& J = junctionMap();
    int pick = -1;
    if (last >= 0 && e.rng.chance(0.65f)) {  // along the bough from the flower that opened last
      int seen = 0;
      for (int k = 0; k < m.edgeCount; k++) {
        int other = J.endA[k] == last ? J.endB[k] : (J.endB[k] == last ? J.endA[k] : 0xFF);
        if (other != 0xFF && clusters[other].state == kBerry && e.rng.below(++seen) == 0) pick = other;
      }
    }
    for (int tries = 0; tries < 12 && pick < 0; tries++) {
      int k = e.rng.below(m.nodeCount);
      if (junction(m, k) && clusters[k].state == kBerry) pick = k;
    }
    if (pick < 0) return;
    clusters[pick].state = kOpening;
    clusters[pick].hold = e.rng.range(5.f, 10.f);
    last = pick;
    flowers++;
  }

 public:
  const char* name() const override { return "Holly"; }

  WV_FLASH void start(Engine& e, Show&) override {
    junctionMap().build(e.map);
    G.fit(e.map, scratchGrid(), 16.f);
    for (Cluster& c : clusters) c = Cluster{0.f, 0.f, 0.f, 0.f, 0.f, kBerry};
    t = 0.f;
    bloomIn = 2.5f;
    ox = e.rng.range(0.f, 100.f);
    flowers = 0;
    last = -1;
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    const JunctionMap& J = junctionMap();
    t += dt;

    bloomIn -= dt;
    if (bloomIn <= 0.f) {
      float want = 5.f + 6.f * s.drive;
      bloomIn = e.rng.range(0.5f, 1.3f) * clampf(flowers / want, 0.4f, 3.f);
      bloom(e);
    }
    for (int k = 0; k < m.nodeCount; k++) {
      Cluster& c = clusters[k];
      switch (c.state) {
        case kOpening:
          c.open += dt / 2.4f;
          if (c.open >= 1.f) c.open = 1.f, c.state = kOpen;
          break;
        case kOpen:
          c.hold -= dt;
          if (c.hold <= 0.f) c.state = kClosing;
          break;
        case kClosing:
          c.open -= dt / 3.2f;
          if (c.open <= 0.f) c.open = 0.f, c.state = kBerry, flowers--;
          break;
        default:
          break;
      }
      float o = smooth01(c.open);
      c.ripe = 0.8f + 0.2f * fsin(t * 1.1f + k * 2.4f);  // the berries glow and dim
      c.len = junction(m, k) ? 5.f + (17.f + 4.f * fsin(t * 0.9f + k)) * o : 0.f;
      c.heart = o;
    }

    // a breeze through the leaves
    const float tt = t;
    G.fill([&](float u, float v) { return vnoise3(u * 0.011f + ox + tt * 0.09f, v * 0.011f, tt * 0.16f); });
    const RGBf leaf = rgbf(0.f, 0.68f, 0.09f), red = rgbf(1.f, 0.02f, 0.02f), gold = rgbf(1.f, 0.6f, 0.12f), frost = rgbf(0.8f, 1.f, 0.75f);
    const uint32_t tick = (uint32_t)(t * 2.5f);
    for (int i = 0; i < m.n; i++) {
      float petal = 0.f, bright = 0.f, core = 0.f;
      int k = m.edgeOf[i];
      if (k >= 0) {
        float d[2] = {m.edgePos[i] * m.edges[k].len, 0.f};
        d[1] = m.edges[k].len - d[0];
        const int end[2] = {J.endA[k], J.endB[k]};
        for (int q = 0; q < 2; q++) {
          if (end[q] == 0xFF) continue;
          const Cluster& a = clusters[end[q]];
          if (a.len <= 0.f || d[q] > a.len + 3.f) continue;
          float p = smooth01((a.len - d[q]) * (1.f / 3.f));
          if (p <= petal) continue;
          petal = p;
          bright = a.ripe * (1.f - 0.4f * d[q] / a.len);
          core = a.heart * smooth01((3.f - d[q]) * 0.6f);
        }
      } else if (J.ofLed[i] != 0xFF) {
        const Cluster& a = clusters[J.ofLed[i]];
        petal = 1.f;
        bright = a.ripe;
        core = a.heart;
      }
      if (petal < 1.f) {
        float breeze = G.at(m.u[i], m.v[i]);
        float tex = 0.65f + 0.35f * hash01((uint32_t)i * 2654435761U);
        out.add(i, leaf, (1.f - petal) * tex * (0.05f + 0.2f * breeze * breeze));
        // a glint on a leaf now and then
        uint32_t h = hash32((uint32_t)i * 40503U + tick * 7919U);
        if ((h & 255) == 0) out.add(i, frost, 0.3f * (1.f - petal) * fsin(fractf(t * 2.5f) * kPi));
      }
      if (petal > 0.f) out.add(i, mix(red, gold, 0.85f * core), petal * 0.62f * bright);
    }
  }
};

Holly instance;

}  // namespace

Act* actHolly() { return &instance; }

}  // namespace wv
