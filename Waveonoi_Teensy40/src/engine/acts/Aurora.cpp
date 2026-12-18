// Aurora: curtains of light drift across the wall, folding and fading like
// northern lights, with fine rays shimmering inside them.
#include "ActKit.h"

namespace wv {
namespace {

float gridB[CoarseGrid::kMax] WV_BIG;
float gridC[CoarseGrid::kMax] WV_BIG;

class Aurora : public Act {
  CoarseGrid B, C;  // brightness, colour
  float t = 0.f, ox = 0.f, oy = 0.f;

 public:
  const char* name() const override { return "Aurora"; }

  void start(Engine& e, Show&) override {
    B.fit(e.map, gridB, 16.f);
    C.fit(e.map, gridC, 16.f);
    t = 0.f;
    ox = e.rng.range(0.f, 100.f);
    oy = e.rng.range(0.f, 100.f);
  }

  void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt * (0.7f + 0.7f * s.drive);
    const float tt = t;
    B.fill([&](float u, float v) {
      float x = u * 0.011f + ox, y = v * 0.011f + oy;
      x += 0.35f * fsin(y * 2.3f + tt * 0.21f);  // fold the curtains sideways
      return vnoise3(x + tt * 0.05f, y * 0.45f, tt * 0.12f) * 0.68f +
             vnoise3(x * 2.3f - tt * 0.08f, y, tt * 0.19f + 9.f) * 0.32f;
    });
    C.fill([&](float u, float v) { return vnoise3(u * 0.006f + ox + 40.f, v * 0.006f + oy, tt * 0.05f); });
    // the threshold follows the field's average, so there is always about as
    // much light as dark
    float mean = 0.f;
    for (int k = 0; k < B.w * B.h; k++) mean += B.val[k];
    mean /= B.w * B.h;
    for (int i = 0; i < m.n; i++) {
      float u = m.u[i], v = m.v[i];
      float n = B.at(u, v);
      float b = smoothstepf(mean - 0.05f, mean + 0.2f, n);
      if (b <= 0.002f) continue;
      float rays = 0.7f + 0.3f * vnoise1(11U, u * 0.17f + tt * 0.6f + n * 4.f);
      out.add(i, s.wrap(C.at(u, v) * 1.7f + n * 0.5f + tt * 0.01f), glow(b * rays) * 0.9f);
    }
  }
};

Aurora instance;

}  // namespace

Act* actAurora() { return &instance; }

}  // namespace wv
