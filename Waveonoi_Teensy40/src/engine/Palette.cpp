#include "Palette.h"

#include "FastMath.h"
#include "Listener.h"
#include "Voices.h"

namespace wv {

static constexpr float kBand = 0.06f;      // half width of a family (turns, ~22 degrees)
static constexpr float kDefaultHue = 0.62f;  // before the key is known: night blue

static float wrapDiff(float a) {  // to [-0.5, 0.5)
  return a - floorf(a + 0.5f);
}

void Palette::reset() {
  hue = target = kDefaultHue;
  tilt = 0.f;
  tension = 0.f;
  tonic = -1;
  minor = false;
}

void Palette::update(const Listener& L, float dt) {
  int t = L.majorTonic();
  if (t >= 0) {
    tonic = t;
    minor = L.minor;
    // circle of fifths around the wheel; minor keys sit a little further on
    target = fractf(noteHue(t) + (minor ? 0.03f : 0.f));
  }
  hue = fractf(hue + wrapDiff(target - hue) * (1.f - fexp(-dt / 1.4f)));
  float tt = clampf(L.harmony, -4.f, 4.f) * 0.015f;
  tilt += (tt - tilt) * (1.f - fexp(-dt / 0.6f));
  tension = L.tension;
}

RGBf Palette::shade(float x, float white) const {
  RGBf c = hueColor(hue + tilt + x * kBand);
  return whiten(c, white);
}

RGBf Palette::note(int note, int role, bool outOfKey) const {
  float x;
  int pc = note % 12;
  if (tonic >= 0) {
    // scale degrees by their place on the circle of fifths: F C G D A E B
    int f = (((pc - tonic) % 12 + 12) % 12) * 7 % 12;
    if (f > 6) f -= 12;
    x = clampf((f - 2) / 3.5f, -1.2f, 1.2f);
  } else {
    x = (pc - 5.5f) / 11.f;
  }
  float white = role == kLead ? 0.4f : (role == kInner ? 0.15f : 0.f);
  white += 0.3f * smoothstepf(84.f, 108.f, (float)note);
  if (minor) white *= 0.7f;
  if (outOfKey) white += 0.15f;  // chromatic notes: paler, at the edge of the family
  return shade(x, minf(white, 0.8f));
}

RGBf Palette::accent() const { return whiten(hueColor(hue + 0.5f), 0.3f); }

}  // namespace wv
