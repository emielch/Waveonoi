// Flow: colour streams through the network. Bands of the palette travel
// along every line, away from two springs that wander from junction to
// junction; they split at each fork and meet head-on in between.
#include "ActKit.h"

namespace wv {
namespace {

class Flow : public Act {
  struct Spring {
    int16_t slot[2];  // distance fields: from, to
    int16_t node;
    float blend, hopT, hue;
  };
  Spring src[2];
  float t = 0.f;

  // Move a spring to a junction not too near and not too far.
  void hop(Engine& e, Spring& s) {
    const WallMap& m = e.map;
    int cand[24], n = 0;
    float cu = s.node >= 0 ? m.nodes[s.node].u : m.uMax * e.rng.uni();
    float cv = s.node >= 0 ? m.nodes[s.node].v : m.vMax * e.rng.uni();
    for (int k = 0; k < m.nodeCount && n < 24; k++) {
      if (m.nodes[k].degree < 3 || k == s.node) continue;
      float du = m.nodes[k].u - cu, dv = m.nodes[k].v - cv;
      float d2 = du * du + dv * dv;
      if (d2 > 40.f * 40.f && d2 < 130.f * 130.f) cand[n++] = k;
    }
    if (!n) cand[n++] = e.rng.below(m.nodeCount);
    int node = cand[e.rng.below(n)];
    int slot = e.fields.acquire(kNodeFieldKey + node, m, m.nodes[node].u, m.nodes[node].v);
    if (slot < 0) return;  // no field this frame: try again on the next
    e.fields.release(s.slot[0]);
    s.slot[0] = s.slot[1];
    s.slot[1] = (int16_t)slot;
    s.node = (int16_t)node;
    s.blend = 0.f;
    s.hopT = e.rng.range(8.f, 13.f);
  }

 public:
  const char* name() const override { return "Flow"; }

  void start(Engine& e, Show&) override {
    for (Spring& s : src) s = Spring{{-1, -1}, -1, 1.f, 0.f, 0.f};
    src[1].hue = 0.3f;
    t = e.rng.range(0.f, 100.f);
  }

  void stop(Engine& e, Show&) override {
    for (Spring& s : src)
      for (int k = 0; k < 2; k++) {
        e.fields.release(s.slot[k]);
        s.slot[k] = -1;
      }
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt * (0.7f + 0.7f * s.drive);
    const uint16_t* A[2];
    const uint16_t* B[2];
    float b[2];
    int live = 0;
    for (Spring& p : src) {
      p.hopT -= dt;
      if (p.node < 0 || p.hopT <= 0.f) hop(e, p);
      p.blend = minf(1.f, p.blend + dt / 4.f);
      if (p.slot[1] < 0) continue;
      A[live] = e.fields.field(p.slot[0] >= 0 ? p.slot[0] : p.slot[1]);
      B[live] = e.fields.field(p.slot[1]);
      b[live] = smooth01(p.blend);
      live++;
    }
    if (!live) return;
    const float inv = 1.f / FieldCache::kScale;
    for (int i = 0; i < m.n; i++) {
      float g = (A[0][i] + (B[0][i] - (float)A[0][i]) * b[0]) * inv;
      float hue = src[0].hue;
      if (live > 1) {
        float g1 = (A[1][i] + (B[1][i] - (float)A[1][i]) * b[1]) * inv;
        if (g1 < g) {
          g = g1;
          hue = src[1].hue;
        }
      }
      if (g > 4000.f) continue;  // not connected
      float crest = 0.5f + 0.5f * fcos(kTau * (g * (1.f / 58.f) - t * 0.7f));
      out.add(i, s.wrap(hue + g * (1.f / 340.f) - t * 0.06f), glow(0.2f + 0.8f * crest * crest) * 0.7f);
    }
  }
};

Flow instance;

}  // namespace

Act* actFlow() { return &instance; }

}  // namespace wv
