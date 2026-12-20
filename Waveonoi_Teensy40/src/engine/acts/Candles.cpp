// Candles: every cell of the network is a lantern with a candle in it. One
// is lit, and the flame is passed on from lantern to lantern until the wall
// glows. Each flame flickers its own way and throws its light on the lines
// around it, strongest low in the lantern where the candle stands. A candle
// burns down after a while and is lit again from a neighbour, so the pattern
// of light and dark keeps moving; and now and then a draught runs over the
// wall: the flames duck and a few go out.
#include "ActKit.h"

namespace wv {
namespace {

struct Lantern {
  float level, strike, duck;
  float lightIn, burn, rest;  // seconds until it is lit; left to burn; before it can be lit again
  float fu, fv, reach, warmth;
  float amp, cu, cv;          // this frame: the flame's light and where it stands
  bool lit;
};
Lantern lanterns[kMaxCells] WV_BIG;

class Candles : public Act {
  float t = 0.f, draught = -1.f, draughtIn = 0.f, draughtDir = 1.f;
  int burning = 0;

  static bool lantern(const WallMap& m, int c) { return !m.cells[c].outside; }

  // Cell c is lit: before long its neighbours take the flame from it.
  WV_FLASH void light(Engine& e, int c) {
    const WallMap& m = e.map;
    Lantern& L = lanterns[c];
    L.lit = true;
    L.strike = 1.f;
    L.lightIn = -1.f;
    L.burn = e.rng.range(18.f, 38.f);
    burning++;
    for (int d = 0; d < m.cellCount; d++) {
      Lantern& N = lanterns[d];
      if (m.cellHop[c][d] == 1 && lantern(m, d) && !N.lit) {
        float in = maxf(N.rest, e.rng.range(1.3f, 3.6f));
        if (N.lightIn < 0.f || in < N.lightIn) N.lightIn = in;
      }
    }
  }

  // Cell c goes out. A neighbour that still burns will light it again.
  WV_FLASH void putOut(Engine& e, int c, float pause) {
    const WallMap& m = e.map;
    Lantern& L = lanterns[c];
    L.lit = false;
    burning--;
    L.rest = pause;
    for (int d = 0; d < m.cellCount; d++)
      if (m.cellHop[c][d] == 1 && lanterns[d].lit) L.lightIn = pause + e.rng.range(0.f, 3.f);
  }

 public:
  const char* name() const override { return "Candles"; }

  WV_FLASH void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    for (int c = 0; c < kMaxCells; c++) {
      Lantern& L = lanterns[c];
      L = Lantern{};
      L.lightIn = -1.f;
      L.warmth = e.rng.uni();
      if (c >= m.cellCount) continue;
      float r = sqrtf(m.cells[c].area * (1.f / kPi));
      L.fu = m.cells[c].cu;
      L.fv = m.cells[c].cv - 0.42f * r;  // the candle stands low in its lantern
      L.reach = 1.f / (0.34f * r * r + 1.f);
    }
    burning = 0;
    t = 0.f;
    draught = -1.f;
    draughtIn = e.rng.range(24.f, 32.f);
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    if (m.cellCount == 0) return;
    t += dt;

    // somebody strikes a match: the first candle, or a new one when they have all gone out
    bool waiting = false;
    for (int c = 0; c < m.cellCount; c++) waiting = waiting || lanterns[c].lightIn >= 0.f;
    if (burning == 0 && !waiting) {
      int best = -1;
      float bd = 1e9f, cu = m.uMax * e.rng.range(0.3f, 0.7f), cv = m.vMax * e.rng.range(0.2f, 0.5f);
      for (int c = 0; c < m.cellCount; c++) {
        float du = m.cells[c].cu - cu, dv = m.cells[c].cv - cv;
        if (lantern(m, c) && du * du + dv * dv < bd) {
          bd = du * du + dv * dv;
          best = c;
        }
      }
      if (best >= 0) lanterns[best].lightIn = 0.4f;
    }

    // a draught crosses the wall
    draughtIn -= dt;
    if (draught < 0.f && draughtIn <= 0.f) {
      draught = 0.f;
      draughtIn = e.rng.range(16.f, 26.f) * (1.3f - 0.6f * s.drive);
      draughtDir = e.rng.chance(0.5f) ? 1.f : -1.f;
    }
    float was = draught, now = -1.f;
    if (draught >= 0.f) {
      draught += 260.f * dt;
      now = draught;
      if (draught > m.uMax + 40.f) draught = -1.f;
    }

    float sd = fexp(-dt / 0.35f), dd = fexp(-dt / 1.1f);
    for (int c = 0; c < m.cellCount; c++) {
      Lantern& L = lanterns[c];
      L.amp = 0.f;
      if (!lantern(m, c)) continue;
      if (L.lightIn >= 0.f) {
        L.lightIn -= dt;
        if (L.lightIn < 0.f && !L.lit) light(e, c);
      }
      if (now >= 0.f) {
        float x = draughtDir > 0.f ? m.cells[c].cu : m.uMax - m.cells[c].cu;
        if (x > was && x <= now) {
          L.duck = 1.f;
          if (L.lit && e.rng.chance(0.22f)) putOut(e, c, e.rng.range(1.5f, 4.f));  // blown out
        }
      }
      L.rest -= dt;
      if (L.lit) {
        L.burn -= dt;
        if (L.burn <= 0.f) putOut(e, c, e.rng.range(5.f, 11.f));  // burned down
      }
      L.strike *= sd;
      L.duck *= dd;
      L.level += ((L.lit ? 1.f : 0.f) - L.level) * (1.f - fexp(-dt / (L.lit ? 0.5f : 0.25f)));
      if (L.level < 0.004f) continue;
      uint32_t id = (uint32_t)c * 3U;
      // a slow sway and a quick flutter, wilder in the draught
      float quick = vnoise1(id + 1U, t * (8.f + 9.f * L.duck));
      float flick = 0.74f + 0.18f * vnoise1(id, t * 2.7f) + (0.1f + 0.3f * L.duck) * (quick - 0.5f) * 2.f - 0.3f * L.duck;
      L.amp = L.level * maxf(0.12f, flick) + 1.2f * L.strike;
      L.cu = L.fu + 7.f * (vnoise1(id + 2U, t * 1.9f) - 0.5f) + draughtDir * 6.f * L.duck;
      L.cv = L.fv + 4.f * (quick - 0.5f);
    }

    const RGBf deep = rgbf(1.f, 0.17f, 0.f), flame = rgbf(1.f, 0.5f, 0.1f), pale = rgbf(1.f, 0.72f, 0.36f);
    for (int i = 0; i < m.n; i++) {
      float sum = 0.f, warm = 0.f;
      for (int q = 0; q < 2; q++) {
        int c = m.cellOf[i][q];
        if (c == 0xFF) continue;
        const Lantern& L = lanterns[c];
        if (L.amp <= 0.f) continue;
        float du = m.u[i] - L.cu, dv = m.v[i] - L.cv;
        float b = L.amp / (1.f + (du * du + dv * dv) * L.reach);
        sum += b;
        warm += b * L.warmth;
      }
      if (sum < 0.003f) continue;
      // faint light is deep amber, strong light the pale gold of the flame itself
      RGBf c = mix(deep, flame, smooth01(sum * 2.2f));
      c = mix(c, pale, smooth01(sum - 0.55f) * 0.8f + 0.12f * warm / sum);
      out.add(i, c, 0.85f * glow(minf(sum, 1.f)) + 0.3f * maxf(sum - 1.f, 0.f));
    }
  }
};

Candles instance;

}  // namespace

Act* actCandles() { return &instance; }

}  // namespace wv
