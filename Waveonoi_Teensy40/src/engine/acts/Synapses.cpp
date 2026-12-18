// Synapses: the network fires like nerve cells. Pulses race along the lines;
// where one reaches a junction it flashes and sends new pulses down the other
// lines, a little further along the palette each time. Chain reactions
// spread over the wall, run into each other and die out, and a new one starts
// somewhere else.
#include "../instruments/Walk.h"
#include "ActKit.h"

namespace wv {
namespace {

RGBf synGlow[kMaxLeds] WV_BIG;
uint8_t synNode[kMaxLeds] WV_BIG;  // junction of each junction LED, 0xFF elsewhere

class Synapses : public Act {
  struct Pulse {
    bool on;
    uint16_t cur, next;
    float p, len, speed, hue;
  };
  static constexpr int kPulses = 56;
  Pulse pulses[kPulses];
  float flash[kMaxNodes], rest[kMaxNodes], nodeHue[kMaxNodes];
  float t = 0.f, quiet = 0.f, base = 0.f;
  int count = 0;

  // A pulse leaving junction LED `from` down its own line.
  void send(const WallMap& m, int from, float hue, float speed) {
    int nx = kNone;
    for (int q = 0; q < m.deg[from]; q++)
      if (m.deg[m.nbr[from][q]] < 3) nx = m.nbr[from][q];
    if (nx == kNone) return;
    for (auto& p : pulses)
      if (!p.on) {
        p = Pulse{true, (uint16_t)from, (uint16_t)nx, 0.f, maxf(m.linkLen(from, nx), 0.5f), speed, hue};
        count++;
        return;
      }
  }

  // The junction at LED `at` fires: a flash, and pulses down its other lines.
  void fire(Engine& e, Show& s, int at, float hue, bool all) {
    const WallMap& m = e.map;
    int node = synNode[at];
    if (node == 0xFF) return;
    if (rest[node] > 0.f && !all) return;  // it fired a moment ago: the pulse ends here
    flash[node] = 1.f;
    nodeHue[node] = hue;
    rest[node] = 0.5f;
    // keep the crowd in check: many pulses breed less, few breed more
    float want = 10.f + 22.f * s.drive;
    float breed = clampf(1.25f - 0.5f * count / want, 0.25f, 1.f);
    float speed = e.rng.range(110.f, 160.f);
    if (all) send(m, at, hue, speed);
    for (int q = 0; q < m.deg[at]; q++) {
      int nb = m.nbr[at][q];
      if (m.deg[nb] >= 3 && (all || e.rng.chance(breed))) send(m, nb, hue + 0.035f, speed);
    }
  }

 public:
  const char* name() const override { return "Synapses"; }

  void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    for (int i = 0; i < m.n; i++) {
      synGlow[i] = RGBf{0, 0, 0};
      synNode[i] = 0xFF;
      if (m.deg[i] < 3) continue;
      float bd = 1e9f;
      for (int k = 0; k < m.nodeCount && k < 255; k++) {
        float du = m.nodes[k].u - m.u[i], dv = m.nodes[k].v - m.v[i];
        if (du * du + dv * dv < bd) {
          bd = du * du + dv * dv;
          synNode[i] = (uint8_t)k;
        }
      }
    }
    for (auto& p : pulses) p.on = false;
    for (int k = 0; k < kMaxNodes; k++) flash[k] = rest[k] = nodeHue[k] = 0.f;
    count = 0;
    quiet = 0.f;
    t = 0.f;
    base = e.rng.uni();
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    float decay = fexp(-dt / 0.3f);
    for (int i = 0; i < m.n; i++) synGlow[i] = synGlow[i] * decay;
    ambient(m, s, out, t, 0.01f);

    // when it gets quiet, a junction somewhere fires by itself
    quiet -= dt;
    if (count < 4 + (int)(6.f * s.drive) && quiet <= 0.f) {
      quiet = e.rng.range(0.25f, 0.9f);
      for (int tries = 0; tries < 30; tries++) {
        int i = e.rng.below(m.n);
        if (m.deg[i] < 3) continue;
        base += e.rng.range(0.12f, 0.3f);
        fire(e, s, i, base, true);
        break;
      }
    }

    for (auto& p : pulses) {
      if (!p.on) continue;
      RGBf col = s.wrap(p.hue);
      float step = p.speed * dt;
      while (step > 0.f) {
        float rest = (1.f - p.p) * p.len;
        if (step < rest) {
          p.p += step / p.len;
          break;
        }
        step -= rest;
        int from = p.cur, at = p.next;
        maxInto(synGlow[at], col * 0.8f);
        int nx = m.deg[at] >= 3 ? kNone : onlyStep(m, from, at);
        if (nx == kNone) {  // a junction (it fires) or the end of a line
          p.on = false;
          count--;
          if (m.deg[at] >= 3) fire(e, s, at, p.hue, false);
          break;
        }
        p.cur = (uint16_t)at;
        p.next = (uint16_t)nx;
        p.len = maxf(m.linkLen(at, nx), 0.5f);
        p.p = 0.f;
      }
      if (!p.on) continue;
      RGBf hot = whiten(col, 0.6f);
      out.add(p.cur, hot, 1.f - p.p);
      out.add(p.next, hot, p.p);
    }

    float fd = fexp(-dt / 0.22f);
    for (int k = 0; k < m.nodeCount; k++) {
      rest[k] -= dt;
      flash[k] *= fd;
    }
    for (int i = 0; i < m.n; i++) {
      out.add(i, synGlow[i], 1.f);
      if (m.jglow[i] <= 0.f) continue;
      // LEDs around a junction share its flash
      int j = i;
      for (int hop = 0; hop < 4 && synNode[j] == 0xFF; hop++) {
        int best = j;
        for (int q = 0; q < m.deg[j]; q++)
          if (m.jglow[m.nbr[j][q]] > m.jglow[best]) best = m.nbr[j][q];
        if (best == j) break;
        j = best;
      }
      int node = synNode[j];
      if (node != 0xFF && flash[node] > 0.01f)
        out.add(i, whiten(s.wrap(nodeHue[node]), 0.5f), 1.3f * flash[node] * m.jglow[i]);
    }
  }
};

Synapses instance;

}  // namespace

Act* actSynapses() { return &instance; }

}  // namespace wv
