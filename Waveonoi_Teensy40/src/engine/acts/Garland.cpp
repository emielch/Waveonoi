// Garland: the lines are garlands of fir with a string of Christmas lights
// wound through them: a bulb every few LEDs, in the five colours of the
// palette. The string hangs on a controller box that works through its
// programmes the way the real ones do: a steady glow, a chase along the
// lines, the colours in turn, waves over the wall, twinkling, two halves
// fading in and out, and the lights coming on one by one.
#include "ActKit.h"

namespace wv {
namespace {

uint8_t bulbSeq[kMaxLeds] WV_BIG;  // a bulb's place on the string, 0xFF: no bulb here

class Garland : public Act {
  enum : uint8_t { kSteady, kChase, kTurns, kWave, kTwinkle, kHalves, kFill, kProgs };
  static constexpr float kSwitch = 1.2f;  // seconds to fade from one programme to the next
  float t = 0.f, progT = 0.f, progLen = 10.f, prevLen = 10.f;
  int prog = 0, prev = 0;
  // where the wave comes from and the filling starts, for this run and the one before
  float ax[2] = {1.f, 1.f}, ay[2] = {0.f, 0.f}, ou[2] = {0.f, 0.f}, ov[2] = {0.f, 0.f};

  // How bright a bulb is in programme p. tp = seconds into the programme, w = this run (0) or the last (1).
  WV_FLASH float level(int p, float tp, float len, int w, int i, int seq, float u, float v) const {
    uint32_t id = (uint32_t)i;
    switch (p) {
      case kChase: {  // a light runs along every line, with a tail
        float x = fractf((seq - tp * 5.f) * 0.25f);
        return 0.05f + 0.95f * (1.f - x) * (1.f - x) * (1.f - x);
      }
      case kTurns: {  // one colour at a time
        float d = fractf((tp * 0.75f - seq % 5) * 0.2f) * 5.f;
        return 0.06f + 0.94f * smooth01(d * 2.5f) * (1.f - smooth01((d - 1.1f) * 2.5f));
      }
      case kWave: {  // waves of light roll over the wall
        float c = 0.5f + 0.5f * fcos(kTau * ((u * ax[w] + v * ay[w]) * (1.f / 170.f) - tp * 0.42f));
        return 0.05f + 0.95f * c * c;
      }
      case kTwinkle: {
        float x = tp * 2.4f + hash01(id * 101U);
        uint32_t slot = (uint32_t)x;
        return hash01(id * 7919U + slot * 104729U) < 0.28f ? 0.22f + 1.1f * fexp(-(x - slot) * 3.5f) : 0.22f;
      }
      case kHalves: {  // every other bulb, in turn
        float c = 0.5f + 0.5f * fsin(tp * 1.5f + (seq & 1) * kPi);
        return 0.05f + 0.95f * c * c;
      }
      case kFill: {  // they come on one by one, spreading from one spot, and go out the same way
        float du = u - ou[w], dv = v - ov[w];
        float d = sqrtf(du * du + dv * dv) + 14.f * hash01(id * 613U);
        float on = (tp * 140.f - d) * (1.f / 6.f), off = ((tp - len + 4.2f) * 140.f - d) * (1.f / 30.f);
        return 0.04f + clampf(on, 0.f, 1.f) * (0.9f + 1.1f * fexp(-maxf(on, 0.f) * 0.25f)) * (1.f - smooth01(off));
      }
      default:  // steady, every bulb breathing a little at its own pace
        return 0.76f + 0.24f * fsin(t * (0.9f + 1.6f * hash01(id * 31U)) + kTau * hash01(id * 57U));
    }
  }

  WV_FLASH void setUp(Engine& e, int p) {
    float a = e.rng.range(0.f, kTau);
    ax[0] = fcos(a);
    ay[0] = fsin(a);
    ou[0] = e.map.uMax * e.rng.range(0.15f, 0.85f);
    ov[0] = e.map.vMax * e.rng.range(0.15f, 0.85f);
    progLen = (p == kFill ? 10.f : e.rng.range(8.f, 12.f));
  }

 public:
  const char* name() const override { return "Garland"; }

  WV_FLASH void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    for (int i = 0; i < m.n; i++) bulbSeq[i] = 0xFF;
    // a bulb on every fourth LED of each line, numbered along the string
    int seq = 0;
    for (int k = 0; k < m.edgeCount; k++) {
      const Edge& ed = m.edges[k];
      for (int q = 1; q < ed.count; q += 4) bulbSeq[m.edgeLeds[ed.first + q]] = (uint8_t)(seq++ % 240);
      seq += 2;  // (so the colours do not line up from one line to the next)
    }
    t = progT = 0.f;
    prog = prev = kFill;  // switched on: the lights spread over the wall
    setUp(e, prog);
    ax[1] = ax[0], ay[1] = ay[0], ou[1] = ou[0], ov[1] = ov[0];
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    progT += dt * (0.8f + 0.4f * s.drive);
    if (progT > progLen) {
      prev = prog;
      ax[1] = ax[0], ay[1] = ay[0], ou[1] = ou[0], ov[1] = ov[0];
      prog = (prog + 1 + e.rng.below(kProgs - 1)) % kProgs;
      progT = 0.f;
      prevLen = progLen;
      setUp(e, prog);
    }
    float blend = smooth01(progT / kSwitch);
    RGBf lights[5];
    for (int k = 0; k < 5; k++) lights[k] = whiten(s.light(k), 0.08f);
    const RGBf fir = rgbf(0.f, 0.7f, 0.1f);
    for (int i = 0; i < m.n; i++) {
      int seq = bulbSeq[i];
      if (seq == 0xFF) {
        out.add(i, fir, 0.03f + 0.014f * vnoise1((uint32_t)i, t * 0.4f));
        continue;
      }
      float u = m.u[i], v = m.v[i];
      float b = level(prog, progT, progLen, 0, i, seq, u, v);
      if (blend < 1.f) b = lerpf(level(prev, prevLen + progT, prevLen, 1, i, seq, u, v), b, blend);
      out.add(i, lights[seq % 5], 0.9f * b);
    }
  }
};

Garland instance;

}  // namespace

Act* actGarland() { return &instance; }

}  // namespace wv
