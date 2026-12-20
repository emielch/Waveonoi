// Tree: a Christmas tree as tall as the wall, with snow falling around it.
// It grows from the ground up, its lights come on from the lowest branch to
// the top, and then the star is lit. After that the lights play like a string
// on a controller box: breathing, winding round the tree, one colour at a
// time, sparkling. Now and then the star showers its light down over the
// branches. The lights have the five colours of the palette.
#include "ActKit.h"

namespace wv {
namespace {

enum : uint8_t { kAir, kFoliage, kLight, kTrunk, kBranch, kSeen = 0x80 };  // (kBranch, kSeen: only while it is laid out)
uint8_t treeKind[kMaxLeds] WV_BIG;
uint8_t treeSeq[kMaxLeds] WV_BIG;    // a light's place on the string
uint8_t treeH[kMaxLeds] WV_BIG;      // height in the tree: 0 lowest branch .. 255 top
uint8_t treeShade[kMaxLeds] WV_BIG;  // how much green there is: 0 .. 255
uint16_t treeTodo[kMaxLeds] WV_BIG;  // (work list while the tree is laid out)

class Tree : public Act {
  struct Flake {
    float u, v, z, ph;
  };
  static constexpr int kFlakes = 20, kTiers = 3, kProgs = 4;
  static constexpr float kGrow = 4.5f, kString = 3.5f, kStrung = 9.f, kStar = 9.6f;
  Flake flakes[kFlakes];
  float cu = 0.f, v0 = 0.f, vTop = 1.f, W = 1.f;  // centre line, lowest branch, top, half the width
  float su = 0.f, sv = 0.f;                       // the star
  float t = 0.f, progT = 0.f, progLen = 12.f, shower = 100.f, showerIn = 0.f;
  int prog = 0, prev = 0;

  // How bright light i is in programme p: 0..1, a little over for a sparkle.
  WV_FLASH float level(int p, int i, float h, float side) const {
    uint32_t id = (uint32_t)i;
    switch (p) {
      case 0:  // steady, every light breathing at its own pace
        return 0.74f + 0.26f * fsin(t * (1.1f + 1.8f * hash01(id * 31U)) + kTau * hash01(id * 57U));
      case 1: {  // a band of light winds up the tree
        float c = 0.5f + 0.5f * fcos(kTau * (h * 3.f + side * 0.35f - t * 0.5f));
        return 0.06f + 0.94f * c * c * c;
      }
      case 2: {  // one colour at a time
        float d = fractf((t * 0.7f - treeSeq[i] % 5) * 0.2f) * 5.f;
        return 0.07f + 0.93f * smooth01(d * 2.5f) * (1.f - smooth01((d - 1.1f) * 2.5f));
      }
      default: {  // sparkling
        float x = t * 2.2f + hash01(id * 101U);
        uint32_t slot = (uint32_t)x;
        return hash01(id * 7919U + slot * 104729U) < 0.3f ? 0.25f + 1.1f * fexp(-(x - slot) * 3.5f) : 0.25f;
      }
    }
  }

 public:
  const char* name() const override { return "Tree"; }

  WV_FLASH void start(Engine& e, Show&) override {
    const WallMap& m = e.map;
    // The star sits on a junction near the top of the wall, where three lines
    // meet, and the tree hangs below it.
    int top = nearestJunction(m, m.uMax * e.rng.range(0.42f, 0.58f), m.vMax * 0.86f);
    su = top >= 0 ? m.nodes[top].u : m.uMax * 0.5f;
    sv = top >= 0 ? m.nodes[top].v : m.vMax * 0.86f;
    cu = su;
    vTop = sv;
    v0 = m.vMax * 0.06f;
    W = minf(m.uMax * 0.34f, (vTop - v0) * 0.62f);
    for (int i = 0; i < m.n; i++) {
      float u = m.u[i], v = m.v[i], x = fabsf(u - cu);
      float h = (v - v0) / (vTop - v0);
      float du = u - su, dv = v - sv;
      treeKind[i] = kAir;
      treeSeq[i] = du * du + dv * dv < 36.f ? 0 : 0xFF;  // (for now: steps from the star, 0xFF = not reached)
      treeH[i] = (uint8_t)(clampf(h, 0.f, 1.f) * 255.f);
      treeShade[i] = 0;
      if (h >= 0.f && h <= 1.f) {
        // tiers of branches: each one wide at its lower edge, a little narrower under the next
        float tier = fractf(h * kTiers), taper = 1.f - h;
        float in = smooth01((W * powf(taper, 0.8f) * (1.08f - 0.2f * tier) + 4.f - x) / 5.f);
        if (in > 0.02f) {
          treeKind[i] = in > 0.6f ? kBranch : kFoliage;
          treeShade[i] = (uint8_t)(255.f * in * (1.f - 0.5f * tier) * (0.75f + 0.25f * hash01((uint32_t)i * 2654435761U)));
        }
      }
      if (treeKind[i] == kAir && x < 11.f && v < v0 + 3.f) treeKind[i] = kTrunk;
    }
    // The outline comes to a point at the star, too fine to hold any LEDs. So
    // the top of the tree is the lines that run down from the star, as far as
    // the place where they reach the branches.
    int head = 0, tail = 0, limit = 0xFE;
    for (int i = 0; i < m.n; i++)
      if (treeSeq[i] == 0) treeTodo[tail++] = (uint16_t)i;
    while (head < tail) {
      int i = treeTodo[head++];
      if (treeSeq[i] >= limit) break;
      if (treeKind[i] == kBranch && treeSeq[i] >= 4) {
        if (limit == 0xFE) limit = treeSeq[i] + 10 < 0xFE ? treeSeq[i] + 10 : 0xFE;  // (the other lines get a little longer to arrive)
        for (int at = i; treeSeq[at] > 0;) {  // back to the star, the way it came
          int back = kNone;
          for (int q = 0; q < m.deg[at]; q++)
            if (treeSeq[m.nbr[at][q]] == treeSeq[at] - 1) back = m.nbr[at][q];
          if (back == kNone) break;
          at = back;
          if (treeKind[at] == kAir || treeKind[at] == kTrunk) treeKind[at] = kFoliage;
          if (treeShade[at] < 190) treeShade[at] = 190;
        }
        continue;
      }
      for (int q = 0; q < m.deg[i]; q++) {
        int nb = m.nbr[i][q];
        if (treeSeq[nb] != 0xFF || m.v[nb] > sv + 3.f) continue;
        treeSeq[nb] = (uint8_t)(treeSeq[i] + 1);
        treeTodo[tail++] = (uint16_t)nb;
      }
    }
    // Only what hangs together with the top is tree: a few LEDs at a far
    // corner of the outline would look like a mistake.
    int todo = 0;
    for (int i = 0; i < m.n; i++) {
      if (treeKind[i] == kBranch) treeKind[i] = kFoliage;
      if (treeSeq[i] != 0) continue;
      treeKind[i] = kFoliage | kSeen;
      treeShade[i] = 190;
      treeTodo[todo++] = (uint16_t)i;
    }
    while (todo > 0) {
      int i = treeTodo[--todo];
      for (int q = 0; q < m.deg[i]; q++) {
        int nb = m.nbr[i][q];
        if (treeKind[nb] != kFoliage) continue;
        treeKind[nb] |= kSeen;
        treeTodo[todo++] = (uint16_t)nb;
      }
    }
    // ... with a light on every seventh LED of the strips that run through it
    int seq = 0;
    for (int i = 0; i < m.n; i++) {
      treeSeq[i] = 0;
      if (treeKind[i] == kFoliage) treeKind[i] = kAir;
      if (!(treeKind[i] & kSeen)) continue;
      treeKind[i] = kFoliage;
      if (treeShade[i] > 76 && i % 7 == 3) {
        treeKind[i] = kLight;
        treeSeq[i] = (uint8_t)(seq++ % 250);
      }
    }
    for (Flake& f : flakes)
      f = Flake{e.rng.range(0.f, m.uMax), e.rng.range(0.f, m.vMax), e.rng.range(0.3f, 1.f), e.rng.range(0.f, kTau)};
    t = progT = 0.f;
    progLen = kStar + e.rng.range(6.f, 10.f);
    prog = prev = 0;
    shower = 100.f;
    showerIn = kStar + e.rng.range(7.f, 12.f);
  }

  WV_FLASH void render(Engine& e, Show& s, Frame& out, float dt) override {
    const WallMap& m = e.map;
    t += dt;
    progT += dt;
    if (progT > progLen) {
      prev = prog;
      prog = (prog + 1 + e.rng.below(kProgs - 1)) % kProgs;
      progT = 0.f;
      progLen = e.rng.range(9.f, 14.f) * (1.25f - 0.5f * s.drive);
    }
    float blend = smooth01(progT / 1.5f);
    shower += dt;
    showerIn -= dt;
    if (showerIn <= 0.f) {
      shower = 0.f;
      showerIn = e.rng.range(15.f, 24.f);
    }
    const float grown = t / kGrow, strung = (t - kString) / (kStrung - kString);
    const float front = 1.05f - shower / 2.2f;  // the star's shower: from the top down
    const uint32_t tick = (uint32_t)(t * 24.f);

    const RGBf fir = rgbf(0.f, 0.72f, 0.11f), tip = rgbf(0.5f, 1.f, 0.4f), bark = rgbf(0.6f, 0.2f, 0.04f);
    const RGBf snow = rgbf(0.8f, 0.9f, 1.f), gold = rgbf(1.f, 0.64f, 0.15f), white = rgbf(1.f, 0.92f, 0.74f);
    RGBf lights[5];
    for (int k = 0; k < 5; k++) lights[k] = whiten(s.light(k), 0.1f);

    for (int i = 0; i < m.n; i++) {
      uint8_t kind = treeKind[i];
      if (kind == kAir) continue;
      if (kind == kTrunk) {
        out.add(i, bark, 0.2f * smooth01(grown * 8.f));
        continue;
      }
      float h = treeH[i] * (1.f / 255.f), shade = treeShade[i] * (1.f / 255.f);
      float up = smooth01((grown - h * 0.9f) * 9.f);
      if (up <= 0.f) continue;
      float green = shade * up * (0.3f + 0.08f * vnoise1((uint32_t)i, t * 0.5f));
      // the fresh tips where it is still growing
      if (up < 1.f) out.add(i, tip, 1.6f * up * (1.f - up) * shade);
      float past = (h - front) * (1.f / 0.07f);  // > 0: the shower has been here
      if (past > -1.f && past < 1.f)
        out.add(i, white, 0.7f * (1.f - fabsf(past)) * (hash01((uint32_t)i * 40503U + tick) < 0.5f ? 1.f : 0.15f));
      if (kind == kLight) {
        float order = h * 0.88f + 0.12f * hash01((uint32_t)i * 977U);
        if (strung >= order) {
          float side = (m.u[i] - cu) / W;
          float b = level(prog, i, h, side);
          if (blend < 1.f) b = lerpf(level(prev, i, h, side), b, blend);
          float pop = fexp(-(strung - order) * (kStrung - kString) * 4.f);  // it flashes as it comes on
          if (past > 0.f) b += 0.9f * fexp(-past * 0.25f);                  // and flares after the shower
          out.add(i, lights[treeSeq[i] % 5], 0.95f * b);
          out.add(i, white, 0.9f * pop);
          green *= 1.f - 0.85f * minf(b, 1.f);  // a light hides the green behind it
        }
      }
      out.add(i, fir, green);
    }

    // the star: a bright heart, a glow of gold and four long rays
    if (t > kStar) {
      float burst = fexp(-(t - kStar) / 0.6f) + 0.5f * fexp(-shower / 0.5f);
      float pulse = 0.85f + 0.15f * fsin(t * 2.1f);
      float R = 48.f + 30.f * minf(burst, 1.f), rot = 0.02f * fsin(t * 0.45f);
      float rayLen = 1.f / (17.f * pulse + 22.f * burst), shortLen = 1.f / (8.f * pulse + 8.f * burst);
      m.forEachNear(su, sv, R, [&](int i, float d2) {
        float d = sqrtf(d2), a = fatan2t(m.v[i] - sv, m.u[i] - su) + rot;
        float c = fcos(kTau * 2.f * a), x = fcos(kTau * 2.f * (a + 0.125f));
        c *= c;
        x *= x;
        float rays = c * c * c * fexp(-d * rayLen) + 0.5f * x * x * x * fexp(-d * shortLen);
        float halo = 1.f - d / R;
        out.add(i, white, (1.5f + burst) * fexp(-d2 * (1.f / 60.f)) + 0.9f * rays);
        out.add(i, gold, 0.3f * halo * halo * (pulse + burst));
      });
    }

    // snow falls around the tree
    for (Flake& f : flakes) {
      f.v -= (13.f + 20.f * f.z) * dt;
      f.u += 9.f * fsin(t * (0.6f + 0.5f * f.z) + f.ph) * dt;
      if (f.v < -8.f) {
        f.v = m.vMax + 10.f;
        f.u = e.rng.range(0.f, m.uMax);
      }
      float r = 5.f + 5.f * f.z, inv = 1.f / (r * r), amp = 0.06f + 0.22f * f.z;
      m.forEachNear(f.u, f.v, r, [&](int i, float d2) {
        if (treeKind[i] != kAir) return;
        float x = 1.f - d2 * inv;
        out.add(i, snow, amp * x * x);
      });
    }
  }
};

Tree instance;

}  // namespace

Act* actTree() { return &instance; }

}  // namespace wv
