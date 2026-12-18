// Rising notes: a column of light grows upward from the key while it is
// held, then detaches and floats to the top. Reach caps how long a column
// may grow. A held key sends beads of light racing up inside its column.
#include "Walk.h"

namespace wv {
namespace {

class Rising : public Instrument {
  struct Bar {
    bool on;
    uint8_t vi, nb;
    uint32_t vid;
    float u0, v0, t, tRel, speed, w, amp, maxLen;
    float beads[4];
    RGBf col;
  };
  static constexpr int kBars = 64;
  Bar bars[kBars];

 public:
  const char* name() const override { return "Rising notes"; }

  void reset(Engine&) override {
    for (auto& b : bars) b.on = false;
  }

  void noteOn(Engine& e, int vi) override {
    const Voice& v = e.voices[vi];
    Bar* b = &bars[0];
    for (auto& q : bars) {
      if (!q.on) {
        b = &q;
        break;
      }
      if (q.t > b->t) b = &q;
    }
    b->on = true;
    b->vi = (uint8_t)vi;
    b->vid = v.id;
    b->nb = 0;
    b->u0 = v.u;
    b->v0 = v.v - 4.f;
    b->t = 0.f;
    b->tRel = -1.f;
    b->speed = 60.f + 50.f * v.reach + 20.f * minf(v.vn, 1.f);
    b->w = (2.6f + 2.f * minf(v.vn, 1.f)) * (v.role == kBass ? 1.8f : (v.role == kInner ? 0.8f : 1.f));
    b->amp = 0.08f + 1.1f * v.power;
    b->maxLen = 25.f + 260.f * v.reach;
    b->col = v.color;
  }

  void notePulse(Engine& e, int vi, float k) override {
    for (auto& b : bars)
      if (b.on && b.vid == e.voices[vi].id && b.tRel < 0.f && b.nb < 4) b.beads[b.nb++] = b.t;
  }

  void keyUp(Engine& e, int vi) override {
    for (auto& b : bars)
      if (b.on && b.vid == e.voices[vi].id && b.tRel < 0.f) b.tRel = b.t;
  }

  void render(Engine& e, Frame& f, float dt) override {
    const WallMap& m = e.map;
    for (auto& b : bars) {
      if (!b.on) continue;
      b.t += dt;
      // Detach when the key is up, the column is long enough, or the voice is gone.
      if (b.tRel < 0.f &&
          (!voiceValid(e, b.vi, b.vid) || !e.voices[b.vi].held || b.speed * b.t > b.maxLen || b.t > 30.f))
        b.tRel = b.t;
      float top = b.v0 + b.speed * b.t;
      float bot = b.tRel < 0.f ? b.v0 : b.v0 + b.speed * (b.t - b.tRel);
      if (bot > m.vMax + 30.f) {
        b.on = false;
        continue;
      }
      float a = b.amp * (0.6f + 0.4f * fexp(-b.t / 0.6f));
      float halo = 3.5f * b.w;
      float invW2 = 1.f / (b.w * b.w), invH2 = 1.f / (halo * halo);
      RGBf hot = whiten(b.col, 0.6f);
      float beadV[4];
      for (int q = 0; q < b.nb; q++) beadV[q] = b.v0 + b.speed * 1.8f * (b.t - b.beads[q]);
      m.forEachInBox(b.u0 - 2.f * halo, b.u0 + 2.f * halo, bot - 14.f, top + 10.f, [&](int i) {
        float du = m.u[i] - b.u0, v = m.v[i];
        float across = fexp(-du * du * invW2) + 0.15f * fexp(-du * du * invH2);
        float along;
        if (v > top) {
          float x = (v - top) * 0.25f;
          along = fexp(-x * x);
        } else if (v < bot) {
          float x = (bot - v) * (1.f / 9.f);
          along = fexp(-x * x);
        } else {
          along = 1.f;
        }
        float hx = (v - top) * (1.f / 6.f);
        float head = fexp(-hx * hx);
        for (int q = 0; q < b.nb; q++)
          if (beadV[q] < top && beadV[q] > bot) {
            float bx = (v - beadV[q]) * (1.f / 5.f);
            head += 0.8f * fexp(-bx * bx);
          }
        f.add(i, b.col, a * across * along);
        f.add(i, hot, a * across * head * 0.6f);
      });
    }
  }
};

Rising instance;

}  // namespace

Instrument* instRising() { return &instance; }

}  // namespace wv
