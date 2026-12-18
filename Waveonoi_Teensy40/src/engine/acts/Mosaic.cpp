// Mosaic: the Voronoi cells themselves light up, each outline in its own
// colour. Cells that glow together never touch, so every one stands clear;
// every few seconds the pattern jumps to other cells in a ripple across the
// wall.
#include "ActKit.h"

namespace wv {
namespace {

class Mosaic : public Act {
  float lit[kMaxCells], flash[kMaxCells], hue[kMaxCells], hueNext[kMaxCells], when[kMaxCells];
  bool on[kMaxCells], want[kMaxCells], pending[kMaxCells];
  float stepT = 0.f, base = 0.f, t = 0.f;

  // A new set of cells: none of them lit now, no two of them neighbours.
  void step(Engine& e) {
    const WallMap& m = e.map;
    const int n = m.cellCount;
    uint8_t order[kMaxCells];
    bool chosen[kMaxCells];
    for (int c = 0; c < n; c++) {
      order[c] = (uint8_t)c;
      chosen[c] = false;
    }
    for (int c = n - 1; c > 0; c--) {
      int j = e.rng.below(c + 1);
      uint8_t t = order[c];
      order[c] = order[j];
      order[j] = t;
    }
    int origin = n > 0 ? order[0] : 0;
    for (int k = 0; k < n; k++) {
      int c = order[k];
      if (m.cells[c].outside || on[c]) continue;
      bool ok = true;
      for (int d = 0; d < n && ok; d++) ok = !(chosen[d] && m.cellHop[c][d] < 2);
      chosen[c] = ok;
    }
    base += e.rng.range(0.1f, 0.3f);
    for (int c = 0; c < n; c++) {
      int h = m.cellHop[origin][c] == 0xFF ? 0 : m.cellHop[origin][c];
      want[c] = chosen[c];
      pending[c] = true;
      when[c] = 0.11f * h + e.rng.range(0.f, 0.1f);
      hueNext[c] = base + 0.05f * h + e.rng.range(-0.05f, 0.05f);
    }
  }

 public:
  const char* name() const override { return "Mosaic"; }

  void start(Engine& e, Show&) override {
    for (int c = 0; c < kMaxCells; c++) {
      lit[c] = flash[c] = hue[c] = 0.f;
      on[c] = want[c] = pending[c] = false;
    }
    stepT = 0.f;
    t = 0.f;
    base = e.rng.uni();
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    if (m.cellCount == 0) return;
    t += dt;
    stepT -= dt;
    if (stepT <= 0.f) {
      step(e);
      stepT = e.rng.range(2.2f, 3.4f) * (1.35f - 0.6f * s.drive);
    }
    RGBf col[kMaxCells];
    float amp[kMaxCells];
    float fd = fexp(-dt / 0.22f);
    for (int c = 0; c < m.cellCount; c++) {
      when[c] -= dt;
      if (pending[c] && when[c] <= 0.f) {
        pending[c] = false;
        on[c] = want[c];
        if (on[c]) {
          hue[c] = hueNext[c];
          flash[c] = 1.f;
        }
      }
      float tgt = on[c] ? 1.f : 0.f;
      lit[c] += (tgt - lit[c]) * (1.f - fexp(-dt / (on[c] ? 0.16f : 0.5f)));
      flash[c] *= fd;
      amp[c] = glow(lit[c]) * (0.5f + 0.1f * fsin(t * 2.3f + c * 2.4f));  // breathing while it waits
      col[c] = whiten(s.wrap(hue[c] + t * 0.012f), 0.5f * flash[c]) * (1.f + 0.8f * flash[c]);
    }
    for (int i = 0; i < m.n; i++)
      for (int q = 0; q < 2; q++) {
        int c = m.cellOf[i][q];
        if (c != 0xFF && amp[c] > 0.003f) out.add(i, col[c], amp[c]);
      }
  }
};

Mosaic instance;

}  // namespace

Act* actMosaic() { return &instance; }

}  // namespace wv
