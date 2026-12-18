// Ink: drops of colour land on junctions and soak through the network, each
// claiming the lines nearest to it until they meet. Then new drops fall and
// soak over the old picture.
#include "ActKit.h"

namespace wv {
namespace {

RGBf canvas[kMaxLeds] WV_BIG;
float inkDist[kMaxLeds] WV_BIG;  // distance to the nearest drop of this round
float inkWet[kMaxLeds] WV_BIG;
uint8_t inkOwner[kMaxLeds] WV_BIG;

class Ink : public Act {
  enum Phase : uint8_t { kGather, kSpread, kHold };
  static constexpr int kMaxDrops = 4;
  int drops = 0, gathered = 0;
  int16_t node[kMaxDrops];
  float hue[kMaxDrops];
  float age = 0.f, far = 0.f, hold = 0.f, base = 0.f, t = 0.f;
  Phase phase = kGather;

  void newRound(Engine& e) {
    const WallMap& m = e.map;
    drops = 2 + e.rng.below(kMaxDrops - 1);
    for (int k = 0; k < drops; k++) {
      // of a few random junctions, the one furthest from the drops so far
      int best = e.rng.below(m.nodeCount);
      float bd = -1.f;
      for (int tries = 0; tries < 8; tries++) {
        int c = e.rng.below(m.nodeCount);
        if (m.nodes[c].degree < 3) continue;
        float d = 1e9f;
        for (int q = 0; q < k; q++) {
          float du = m.nodes[c].u - m.nodes[node[q]].u, dv = m.nodes[c].v - m.nodes[node[q]].v;
          d = minf(d, du * du + dv * dv);
        }
        if (d > bd) {
          bd = d;
          best = c;
        }
      }
      node[k] = (int16_t)best;
      hue[k] = base + k * e.rng.range(0.16f, 0.26f);
    }
    base += e.rng.range(0.2f, 0.45f);
    gathered = 0;
    phase = kGather;
    for (int i = 0; i < m.n; i++) inkDist[i] = 1e9f;
  }

 public:
  const char* name() const override { return "Ink"; }

  void start(Engine& e, Show&) override {
    for (int i = 0; i < e.map.n; i++) {
      canvas[i] = RGBf{0, 0, 0};
      inkWet[i] = 0.f;
    }
    base = e.rng.uni();
    newRound(e);
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float front = -1.f;
    if (phase == kGather) {  // one distance field per frame
      int k = gathered;
      int slot = e.fields.acquire(kNodeFieldKey + node[k], m, m.nodes[node[k]].u, m.nodes[node[k]].v);
      if (slot >= 0) {
        const uint16_t* F = e.fields.field(slot);
        for (int i = 0; i < m.n; i++) {
          float d = F[i] * (1.f / FieldCache::kScale);
          if (d < inkDist[i]) {
            inkDist[i] = d;
            inkOwner[i] = (uint8_t)k;
          }
        }
        e.fields.release(slot);
        if (++gathered == drops) {
          far = 0.f;
          for (int i = 0; i < m.n; i++) {
            if (inkDist[i] > 4000.f) continue;
            inkDist[i] += 10.f * hash01((uint32_t)i * 2246822519U);  // a ragged edge
            far = maxf(far, inkDist[i]);
          }
          phase = kSpread;
          age = 0.f;
        }
      }
    } else if (phase == kSpread) {
      age += dt * (0.8f + 0.5f * s.drive);
      front = 62.f * age;
      if (front > far + 50.f) {
        phase = kHold;
        hold = e.rng.range(1.f, 2.5f);
      }
    } else {
      hold -= dt;
      if (hold <= 0.f) newRound(e);
    }

    float wd = fexp(-dt / 2.f), soak = 1.f - fexp(-dt / 0.15f);
    RGBf hot = whiten(s.color(0.5f), 0.8f);
    for (int i = 0; i < m.n; i++) {
      inkWet[i] *= wd;
      float x = front - inkDist[i];
      if (front >= 0.f && x >= 0.f) {
        RGBf c = s.wrap(hue[inkOwner[i]] + inkDist[i] * (1.f / 500.f));
        canvas[i] = mix(canvas[i], c, soak);
        inkWet[i] = maxf(inkWet[i], fexp(-x * (1.f / 40.f)));
        if (x < 12.f) out.add(i, hot, 0.8f * fexp(-x * (1.f / 3.f)));
      }
      float w = inkWet[i];
      out.add(i, canvas[i], 0.16f * (0.75f + 0.5f * vnoise1((uint32_t)i, t * 0.9f)) + 0.6f * w * w);
    }
  }
};

Ink instance;

}  // namespace

Act* actInk() { return &instance; }

}  // namespace wv
