// Helpers shared by the show's acts.
#pragma once
#include "../Engine.h"
#include "../FastMath.h"
#include "../Show.h"

namespace wv {

// Field cache keys for distances from a junction: kNodeFieldKey + node.
constexpr int kNodeFieldKey = 2000;

// Perceived brightness 0..1 -> linear light. The eye is roughly cubic: half
// the light still looks three quarters as bright, so soft shapes need this
// to have a visible centre and a dark edge.
inline float glow(float x) {
  x = clampf(x, 0.f, 1.f);
  return x * x * (0.3f + 0.7f * x);
}

// A faint wash of the palette over the whole network, so the wall never looks
// switched off behind an act that only lights a small part of it.
inline void ambient(const WallMap& m, const Show& s, Frame& out, float t, float level) {
  for (int i = 0; i < m.n; i++)
    out.add(i, s.wrap(m.u[i] * 0.0011f + m.v[i] * 0.0007f + t * 0.01f), level * (0.55f + 0.45f * vnoise1((uint32_t)i, t * 0.35f)));
}

// atan2 in turns, -0.5..0.5, good to ~0.001 turn.
inline float fatan2t(float y, float x) {
  float ax = fabsf(x), ay = fabsf(y);
  float a = minf(ax, ay) / (maxf(ax, ay) + 1e-9f);
  float s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0.f) r = 3.14159274f - r;
  if (y < 0.f) r = -r;
  return r * (1.f / kTau);
}

// Which junction every LED and line belongs to, for acts that grow something
// out of the junctions along their lines: the rays of a star, the petals of
// a flower. A junction is a node where three lines meet; it has no LED of its
// own, only the end LEDs of those lines.
struct JunctionMap {
  uint8_t ofLed[kMaxLeds];                   // the junction an end LED sits at, 0xFF along a line
  uint8_t endA[kMaxEdges], endB[kMaxEdges];  // the junctions a line runs between, 0xFF = an open end
  uint16_t led[kMaxNodes];                   // one of the LEDs at each junction, kNone if the node is not one
  void build(const WallMap& m);
};

// The same wall for every act, so they share one (each builds it when it starts).
JunctionMap& junctionMap();

// The junction nearest to a point, -1 if the wall has none.
int nearestJunction(const WallMap& m, float u, float v);

// A coarse grid laid over the wall, for fields that are too slow to compute
// for every LED (noise): fill the grid, then read it smoothly per LED.
struct CoarseGrid {
  static constexpr int kMax = 40 * 28;
  float* val = nullptr;  // kMax entries, owned by the act
  float cell = 12.f, inv = 1.f / 12.f;
  int w = 1, h = 1;

  void fit(const WallMap& m, float* memory, float cellSize) {
    val = memory;
    cell = cellSize;
    for (;; cell += 1.f) {
      w = (int)(m.uMax / cell) + 2;
      h = (int)(m.vMax / cell) + 2;
      if (w * h <= kMax) break;
    }
    inv = 1.f / cell;
  }
  template <class F>
  void fill(F&& f) {  // f(u, v) at every grid point
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) val[y * w + x] = f(x * cell, y * cell);
  }
  float at(float u, float v) const {
    float fx = clampf(u * inv, 0.f, w - 1.001f), fy = clampf(v * inv, 0.f, h - 1.001f);
    int x = (int)fx, y = (int)fy;
    float tx = fx - x, ty = fy - y;
    const float* p = val + y * w + x;
    return lerpf(lerpf(p[0], p[1], tx), lerpf(p[w], p[w + 1], tx), ty);
  }
};

// Memory for a CoarseGrid that an act fills and reads within one call of
// render(). Nothing in it lasts from frame to frame, so acts can share it.
float* scratchGrid();

}  // namespace wv
