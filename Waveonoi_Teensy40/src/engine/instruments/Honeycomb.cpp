// Honeycomb: the cell above the key lights its outline, then the light hops
// outward cell by cell like falling dominoes. Reach sets how many cells it
// travels (calm bass: just its own cell). A held key makes the cell breathe
// and send out smaller waves.
#include "Walk.h"

namespace wv {
namespace {

class Honeycomb : public Instrument {
  struct Wave {
    bool on;
    uint8_t start, vi, maxHop;
    uint32_t vid;
    float t, amp, hop, fall;
    RGBf col;
  };
  static constexpr int kWaves = 32;
  Wave waves[kWaves];
  RGBf acc[kMaxCells];

  static int startCell(const WallMap& m, float u, float v) {
    int i = m.nearest(u, v + 4.f);
    int best = -1;
    float bd = 1e9f;
    for (int k = 0; k < 2; k++) {
      int c = m.cellOf[i][k];
      if (c == 0xFF || m.cells[c].outside) continue;
      float du = m.cells[c].cu - u, dv = m.cells[c].cv - v;
      float d = du * du + dv * dv;
      if (d < bd) {
        bd = d;
        best = c;
      }
    }
    return best;
  }

  void spawn(Engine& e, int vi, float amp, int maxHop) {
    const Voice& v = e.voices[vi];
    int c = startCell(e.map, v.u, v.v);
    if (c < 0) return;
    Wave* w = &waves[0];
    for (auto& q : waves) {
      if (!q.on) {
        w = &q;
        break;
      }
      if (q.t > w->t) w = &q;
    }
    w->on = true;
    w->start = (uint8_t)c;
    w->vi = (uint8_t)vi;
    w->vid = v.id;
    w->t = 0.f;
    w->amp = amp;
    w->maxHop = (uint8_t)maxHop;
    w->hop = 0.2f - 0.08f * minf(v.vn, 1.f);
    w->fall = 0.42f + 0.33f * minf(v.vn, 1.f);
    w->col = v.color;
  }

 public:
  const char* name() const override { return "Honeycomb"; }

  void reset(Engine&) override {
    for (auto& w : waves) w.on = false;
  }

  void noteOn(Engine& e, int vi) override {
    const Voice& v = e.voices[vi];
    spawn(e, vi, 0.07f + 1.f * v.power, hopsFor(v));
  }

  // calm: the cell itself, intense: a cascade over much of the wall
  static int hopsFor(const Voice& v) { return (int)(v.reach * v.reach * 8.f + 0.5f); }

  void notePulse(Engine& e, int vi, float k) override {
    const Voice& v = e.voices[vi];
    int hops = hopsFor(v);
    spawn(e, vi, (0.05f + 0.5f * v.power) * k, hops < 2 ? hops : 2);
  }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    bool any = false;
    for (auto& w : waves) any |= w.on;
    if (!any) return;
    for (int c = 0; c < m.cellCount; c++) acc[c] = RGBf{0, 0, 0};
    for (auto& w : waves) {
      if (!w.on) continue;
      w.t += dt;
      float sustain = 0.f;
      if (voiceValid(e, w.vi, w.vid) && e.voices[w.vi].sounding()) sustain = e.voices[w.vi].level * 0.35f;
      if (w.t > w.maxHop * w.hop + 1.2f && sustain < 0.003f) {
        w.on = false;
        continue;
      }
      float pw[32];
      pw[0] = w.amp;
      for (int h = 1; h < 32; h++) pw[h] = pw[h - 1] * w.fall;
      const uint8_t* hops = m.cellHop[w.start];
      for (int c = 0; c < m.cellCount; c++) {
        int h = hops[c];
        if (h > w.maxHop || h >= 32 || m.cells[c].outside) continue;
        float x = w.t - h * w.hop;
        if (x < 0.f) continue;
        // Sharp fall-off: on the LEDs' perceptual curve even 10% linear
        // still reads as "lit", so a soft tail would flood the wall.
        float y = (x - 0.04f) * (h ? 6.5f : 2.f);
        float k = pw[h] * (x < 0.04f ? x / 0.04f : fexp(-y * y));
        if (h == 0) k += sustain;
        if (k < 0.002f) continue;
        acc[c] += whiten(w.col, 0.4f * fexp(-(float)h)) * k;
      }
    }
    for (int i = 0; i < m.n; i++) {
      RGBf best{0, 0, 0};
      for (int k = 0; k < 2; k++) {
        int c = m.cellOf[i][k];
        if (c != 0xFF) maxInto(best, acc[c]);
      }
      if (best.r + best.g + best.b > 0.f) f.add(i, best, 1.f);
    }
  }
};

Honeycomb instance;

}  // namespace

Instrument* instHoneycomb() { return &instance; }

}  // namespace wv
