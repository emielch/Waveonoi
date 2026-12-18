// Coral: notes grow a lasting structure out of their key. Each note first
// sends sap up through what has already grown, then extends the structure
// into fresh territory in its own colour (longer while held). A whole piece
// paints the wall; it withers when the music stops or the scene moves on.
#include "Walk.h"

namespace wv {
namespace {

RGBf col[kMaxLeds] WV_BIG;     // colour of the grown structure
float lvl[kMaxLeds] WV_BIG;    // how alive it is, 0..1
RGBf boost[kMaxLeds] WV_BIG;   // transient light: sap pulses and growing tips

constexpr float kClaimed = 0.12f;

class Coral : public Instrument {
  struct Grower {
    bool on, sap;
    uint8_t vi;
    uint32_t vid;
    uint16_t cur, next;
    float p, len, speed, budget, sapLeft, amp;
    RGBf col;
  };
  static constexpr int kGrowers = 32;
  Grower gr[kGrowers];
  float maxLvl = 0.f;
  Rng rng;

  static bool claimed(int i) { return lvl[i] > kClaimed; }

  void paint(int i, const Grower& g) {
    col[i] = claimed(i) ? mix(col[i], g.col, 0.7f) : g.col;
    lvl[i] = 1.f;
    maxLvl = 1.f;
    maxInto(boost[i], whiten(g.col, 0.5f) * g.amp);
  }

  // Next LED for a grower standing on cur, coming from prev.
  int choose(const WallMap& m, Grower& g, int prev, int cur) {
    int fresh = randomStep(m, rng, prev, cur, 1.f, [&](int i) { return claimed(i); });
    if (g.sap) {
      if (fresh != kNone || g.sapLeft <= 0.f) {
        g.sap = false;  // found the edge of the structure: start growing
        if (fresh != kNone) return fresh;
      } else {
        return randomStep(m, rng, prev, cur, 1.5f);
      }
    }
    if (fresh != kNone) return fresh;
    if (rng.chance(0.35f)) return kNone;  // boxed in: stop
    return randomStep(m, rng, prev, cur, 0.5f);  // grow over older parts, repainting them
  }

  void spawn(Engine& e, int vi, float budget, float amp) {
    const WallMap& m = e.map;
    const Voice& v = e.voices[vi];
    Grower* g = &gr[0];
    for (auto& q : gr) {
      if (!q.on) {
        g = &q;
        break;
      }
      if (q.budget < g->budget) g = &q;
    }
    g->on = true;
    g->vi = (uint8_t)vi;
    g->vid = v.id;
    g->col = v.color;
    g->amp = amp;
    g->speed = 45.f + 70.f * minf(v.vn, 1.f);
    g->budget = budget;
    g->sapLeft = 280.f;
    g->cur = (uint16_t)m.nearest(v.u, v.v);
    g->sap = claimed(g->cur);
    if (!g->sap) paint(g->cur, *g);
    int n = choose(m, *g, kNone, g->cur);
    if (n == kNone) {
      g->on = false;
      return;
    }
    g->next = (uint16_t)n;
    g->len = maxf(m.linkLen(g->cur, n), 0.5f);
    g->p = 0.f;
  }

 public:
  const char* name() const override { return "Coral"; }

  void reset(Engine& e) override {
    for (auto& g : gr) g.on = false;
    maxLvl = 0.f;
    for (int i = 0; i < e.map.n; i++) {
      col[i] = boost[i] = RGBf{0, 0, 0};
      lvl[i] = 0.f;
    }
  }

  void noteOn(Engine& e, int vi) override {
    const Voice& v = e.voices[vi];
    // calm music grows small twigs, intense music long branches
    float budget = 4.f + 45.f * v.reach * v.reach + 8.f * v.power;
    spawn(e, vi, v.role == kInner ? budget * 0.5f : budget, 0.12f + 0.8f * v.power);
  }

  // A held key sends another pulse of sap, which then grows a little.
  void notePulse(Engine& e, int vi, float k) override {
    const Voice& v = e.voices[vi];
    spawn(e, vi, 3.f * k, (0.1f + 0.5f * v.power) * k);
  }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    bool growing = false;
    for (auto& g : gr) growing |= g.on;
    if (!growing && maxLvl < 0.003f) return;

    bool quiet = e.sinceNote > 6.f && !e.anySounding();
    // the structure lives longer when the music is intense
    float tau = quiet ? 5.f : (e.presence(index) < 0.5f ? 4.f : 20.f + 60.f * e.listener.energy);
    float wither = fexp(-dt / tau);
    float fadeBoost = fexp(-dt / 0.3f);
    maxLvl *= wither;
    for (int i = 0; i < m.n; i++) {
      lvl[i] *= wither;
      boost[i] = boost[i] * fadeBoost;
    }

    for (auto& g : gr) {
      if (!g.on) continue;
      if (voiceValid(e, g.vi, g.vid) && e.voices[g.vi].held) {
        // a held key keeps growing its branch: slowly in calm music, freely when intense
        float r2 = e.voices[g.vi].reach * e.voices[g.vi].reach;
        g.budget = minf(g.budget + g.speed * dt * (0.1f + 0.6f * r2), 40.f + 200.f * r2);
      }
      float step = (g.sap ? 330.f : g.speed) * dt;
      while (step > 0.f && g.on) {
        float rest = (1.f - g.p) * g.len;
        if (step < rest) {
          g.p += step / g.len;
          break;
        }
        step -= rest;
        int prev = g.cur;
        g.cur = g.next;
        if (g.sap) {
          maxInto(boost[g.cur], whiten(g.col, 0.4f) * (0.9f * g.amp));
          g.sapLeft -= g.len;
        } else {
          paint(g.cur, g);
          g.budget -= g.len;
          if (g.budget <= 0.f) {
            g.on = false;
            break;
          }
        }
        int n = choose(m, g, prev, g.cur);
        if (n == kNone) {
          g.on = false;
          break;
        }
        g.next = (uint16_t)n;
        g.len = maxf(m.linkLen(g.cur, n), 0.5f);
        g.p = 0.f;
      }
      if (g.on && !g.sap) maxInto(boost[g.next], whiten(g.col, 0.6f) * (g.amp * g.p));
    }

    float t = e.time * 0.4f;
    for (int i = 0; i < m.n; i++) {
      float l = lvl[i];
      if (l > 0.003f) f.add(i, col[i], l * (0.16f + 0.1f * vnoise1((uint32_t)i, t)));
      f.add(i, boost[i], 1.f);
    }
  }
};

Coral instance;

}  // namespace

Instrument* instCoral() { return &instance; }

}  // namespace wv
