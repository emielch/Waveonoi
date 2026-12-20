// Snow: a quiet snowfall at night. Flakes drift down the lines of the
// network, slowly, each at its own pace, wavering at every fork. Where a
// line lies flat the snow stays on it, and from the ground a blanket grows up
// the lines. A line that has gathered too much lets go: its load slides off
// and falls. Now and then the wind gets up: the flakes hurry along with it
// and a flurry of loose snow blows across the wall.
#include "../instruments/Walk.h"
#include "ActKit.h"

namespace wv {
namespace {

struct Flake {
  bool on;
  uint16_t cur, next;
  uint8_t rise;
  float p, len, speed, z, age;  // z: 0.3 small and faint .. 1 big and bright
};
constexpr int kFlakes = 84;
Flake flakes[kFlakes] WV_BIG;
float snowPile[kMaxLeds] WV_BIG;    // snow lying at each LED: 0 none .. 1 covered
uint8_t snowFlat[kMaxLeds] WV_BIG;  // how well snow stays on the line there: 0 steep .. 255 level
float snowLimit[kMaxEdges] WV_BIG;  // how much a line holds before it lets go

class Snow : public Act {
  struct Clump {  // snow that slid off a line, falling
    bool on;
    float u, v, dv, age;
  };
  static constexpr int kClumps = 36, kTops = 160;
  Clump clumps[kClumps];
  uint16_t tops[kTops];
  int nTops = 0, check = 0;
  float t = 0.f, next = 0.f, seed = 0.f, gust = 100.f, gustIn = 0.f, gustDir = 1.f;

  // The next LED for a flake at `at` that came from `from`: downhill mostly,
  // and with the wind. kNone at the end of a line.
  WV_FLASH static int stepOn(const WallMap& m, Rng& rng, int from, int at, float wind) {
    float w[kMaxNbr], sum = 0.f;
    int c[kMaxNbr], n = 0;
    for (int q = 0; q < m.deg[at]; q++) {
      int nb = m.nbr[at][q];
      if (!canStep(m, from, nb)) continue;
      float wt = 1.f;
      if (m.deg[at] > 2 || from == kNone) {  // a choice: look where each way leads
        int prev = at, cur = nb;
        for (int s = 0; s < 5; s++) {
          int nx = onlyStep(m, prev, cur);
          if (nx == kNone) break;
          prev = cur;
          cur = nx;
        }
        float du = m.u[cur] - m.u[at], dv = m.v[cur] - m.v[at], d = sqrtf(du * du + dv * dv) + 0.01f;
        wt = fexp((-3.f * dv + wind * du) / d);
      }
      c[n] = nb;
      w[n++] = wt;
      sum += wt;
    }
    if (!n) return kNone;
    float r = rng.uni() * sum;
    for (int q = 0; q < n; q++) {
      r -= w[q];
      if (r <= 0.f) return c[q];
    }
    return c[n - 1];
  }

  // A flake comes to rest: the snow there gets deeper, and a little on either
  // side. On the ground it spreads out into the blanket.
  WV_FLASH static void settle(const WallMap& m, int at, float amount) {
    if (m.v[at] < 16.f) {
      m.forEachNear(m.u[at], m.v[at], 18.f, [&](int i, float d2) {
        snowPile[i] = minf(1.2f, snowPile[i] + amount * (1.f - d2 * (1.f / 324.f)));
      });
      return;
    }
    snowPile[at] = minf(1.2f, snowPile[at] + amount);
    for (int q = 0; q < m.deg[at]; q++) {
      int nb = m.nbr[at][q];
      snowPile[nb] = minf(1.2f, snowPile[nb] + amount * 0.6f);
      for (int r = 0; r < m.deg[nb]; r++)
        if (m.nbr[nb][r] != at) snowPile[m.nbr[nb][r]] = minf(1.2f, snowPile[m.nbr[nb][r]] + amount * 0.25f);
    }
  }

  // Line k lets go of its snow if it carries more than it can hold.
  WV_FLASH void shed(Engine& e, int k) {
    const WallMap& m = e.map;
    const Edge& ed = m.edges[k];
    float sum = 0.f;
    int n = 0;
    for (int q = 0; q < ed.count; q++) {
      int i = m.edgeLeds[ed.first + q];
      if (snowFlat[i] < 77 || m.v[i] < 40.f) continue;
      sum += snowPile[i];
      n++;
    }
    if (n < 4 || sum < snowLimit[k] * n) return;
    for (int q = 0; q < ed.count; q++) {
      int i = m.edgeLeds[ed.first + q];
      if (q % 3 == 1 && snowPile[i] > 0.3f)
        for (Clump& c : clumps)
          if (!c.on) {
            c = Clump{true, m.u[i], m.v[i], -e.rng.range(4.f, 22.f), -e.rng.range(0.f, 0.3f)};
            break;
          }
      snowPile[i] *= 0.08f;
    }
    snowLimit[k] = e.rng.range(0.5f, 0.9f);
  }

 public:
  const char* name() const override { return "Snow"; }

  WV_FLASH void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    int count = 0;
    for (int i = 0; i < m.n; i++) {
      snowPile[i] = 0.f;
      snowFlat[i] = 0;
      count += m.v[i] > m.vMax - 24.f;
      if (m.deg[i] != 2) continue;
      float du = m.u[m.nbr[i][0]] - m.u[m.nbr[i][1]], dv = m.v[m.nbr[i][0]] - m.v[m.nbr[i][1]];
      snowFlat[i] = (uint8_t)(255.f * smooth01((fabsf(du) / (sqrtf(du * du + dv * dv) + 1e-3f) - 0.7f) * 5.f));
    }
    // half of the flakes come in along the top of the wall
    nTops = 0;
    int seen = 0;
    for (int i = 0; i < m.n && nTops < kTops; i++) {
      if (m.v[i] <= m.vMax - 24.f) continue;
      if (seen++ * kTops / (count > kTops ? count : kTops) >= nTops) tops[nTops++] = (uint16_t)i;
    }
    for (Flake& f : flakes) f.on = false;
    for (Clump& c : clumps) c.on = false;
    for (int k = 0; k < kMaxEdges; k++) snowLimit[k] = e.rng.range(0.5f, 0.9f);
    check = 0;
    t = 0.f;
    next = 0.f;
    seed = e.rng.range(0.f, 100.f);
    gust = 100.f;
    gustIn = e.rng.range(16.f, 24.f);
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    gust += dt;
    gustIn -= dt;
    if (gustIn <= 0.f) {
      gust = 0.f;
      gustIn = e.rng.range(20.f, 32.f);
      gustDir = e.rng.chance(0.5f) ? 1.f : -1.f;
    }
    float blow = gust < 5.f ? fsin(gust * (kPi / 5.f)) : 0.f;
    blow *= blow;
    float wind = 1.6f * (vnoise1(5U, t * 0.08f + seed) - 0.5f) + gustDir * 4.f * blow;

    // new flakes: along the top, and anywhere on the wall (they fade in)
    next -= dt;
    for (int k = 0; k < 4 && next <= 0.f; k++) {
      next += e.rng.range(0.08f, 0.2f) * (1.3f - 0.6f * s.drive);
      Flake* f = nullptr;
      for (Flake& q : flakes)
        if (!q.on) {
          f = &q;
          break;
        }
      if (!f || !nTops) break;
      int at = e.rng.chance(0.5f) ? tops[e.rng.below(nTops)] : e.rng.below(m.n);
      if (m.v[at] < m.vMax * 0.3f) continue;
      int nx = stepOn(m, e.rng, kNone, at, wind);
      if (nx == kNone) continue;
      float z = e.rng.uni();
      *f = Flake{true, (uint16_t)at, (uint16_t)nx, 0, 0.f, maxf(m.linkLen(at, nx), 0.5f), e.rng.range(15.f, 24.f), 0.3f + 0.7f * z * z, 0.f};
    }
    if (next < 0.f) next = 0.f;

    // the snow that lies packs down slowly; in a gust the lines lose some of theirs
    float pack = fexp(-dt / 140.f), strip = fexp(-dt * 0.3f * blow);
    for (int i = 0; i < m.n; i++) snowPile[i] *= m.v[i] > 40.f ? pack * strip : pack;
    if (m.edgeCount > 0) shed(e, check++ % m.edgeCount);

    const RGBf white = rgbf(0.84f, 0.92f, 1.f), night = rgbf(0.04f, 0.1f, 0.5f);
    const uint32_t tick = (uint32_t)(t * 3.f);
    const float shift = gustDir * t * 130.f;
    for (int i = 0; i < m.n; i++) {
      float b = 0.f;
      float p = minf(snowPile[i], 1.f);
      if (p > 0.01f) {  // lying snow, and a glitter on it now and then
        b = 0.3f * p * p;
        if ((hash32((uint32_t)i * 40503U + tick * 7919U) & 63) == 0) b += 0.5f * p * fsin(fractf(t * 3.f) * kPi);
      }
      if (blow > 0.01f) {  // a flurry of loose snow on the wind, in long streaks
        float row = m.v[i] * (1.f / 13.f);
        uint32_t r = (uint32_t)row;
        float x = (m.u[i] - shift) * 0.02f;
        float n = lerpf(vnoise1(r + 900U, x + r * 0.37f), vnoise1(r + 901U, x + (r + 1U) * 0.37f), row - r) - 0.6f;
        if (n > 0.f) b += 1.6f * blow * n * n;
      }
      out.add(i, night, 0.014f);
      if (b > 0.f) out.add(i, white, b);
    }

    float hurry = 1.f + 1.2f * blow;
    for (Flake& f : flakes) {
      if (!f.on) continue;
      f.age += dt;
      // quicker where the line is steep, and the big ones a little quicker than the small
      float drop = maxf(0.f, (m.v[f.cur] - m.v[f.next]) / f.len);
      float step = f.speed * (0.45f + 0.75f * drop) * (0.6f + 0.6f * f.z) * hurry * dt;
      while (step > 0.f) {
        float rest = (1.f - f.p) * f.len;
        if (step < rest) {
          f.p += step / f.len;
          break;
        }
        step -= rest;
        int from = f.cur, at = f.next;
        f.rise = m.v[at] > m.v[from] ? f.rise + 1 : 0;
        int nx = stepOn(m, e.rng, from, at, wind);
        // It comes to rest at the end of a line, where it would have to
        // climb, on a level stretch, or where snow lies already (low on the
        // wall the blanket catches everything).
        float flat = snowFlat[at] * (1.f / 255.f), low = 1.f - smooth01((m.v[at] - 12.f) * (1.f / 55.f));
        float stay = 0.045f * flat + (snowPile[at] > 0.7f ? 0.3f * maxf(flat, low) : 0.f);
        if (nx == kNone || f.rise > 4 || e.rng.chance(stay)) {
          settle(m, at, 0.3f + 0.4f * f.z);
          f.on = false;
          break;
        }
        f.cur = (uint16_t)at;
        f.next = (uint16_t)nx;
        f.len = maxf(m.linkLen(at, nx), 0.5f);
        f.p = 0.f;
      }
      if (!f.on) continue;
      float amp = (0.22f + 0.9f * f.z * f.z) * minf(1.f, f.age * 2.f);
      out.add(f.cur, white, amp * (1.f - f.p));
      out.add(f.next, white, amp * f.p);
    }

    for (Clump& c : clumps) {
      if (!c.on) continue;
      c.age += dt;
      if (c.age < 0.f) continue;  // (it hangs on a moment longer than its neighbour)
      c.dv -= 130.f * dt;
      c.v += c.dv * dt;
      c.u += wind * 6.f * dt;
      if (c.age > 1.5f || c.v < 0.f) {
        c.on = false;
        continue;
      }
      float k = 0.8f * (1.f - c.age / 1.5f);
      m.forEachNear(c.u, c.v, 7.f, [&](int i, float d2) {
        float x = 1.f - d2 * (1.f / 49.f);
        out.add(i, white, k * x * x);
      });
    }
  }
};

Snow instance;

}  // namespace

Act* actSnow() { return &instance; }

}  // namespace wv
