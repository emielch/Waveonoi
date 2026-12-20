#include "Show.h"

#include "Engine.h"
#include "FastMath.h"

namespace wv {

namespace {

// ---------------------------------------------------------------- palettes

struct Stop {
  float hue;    // twelfths of the wheel: 0 red, 1 orange, 2 yellow, 3 lime, 4 green,
                // 5 cyan, 6 sky, 7 blue, 8 violet, 9 purple, 10 pink, 11 rose
  float white;  // 0 pure .. 1 white
};

struct Gradient {
  const char* name;
  int n;
  Stop stop[8];
};

const Gradient kPalettes[] = {
    {"Sunset", 6, {{7.3f, 0}, {8.7f, 0}, {10.f, 0}, {11.5f, 0}, {1.f, 0}, {2.f, 0.15f}}},
    {"Lagoon", 5, {{7.2f, 0}, {6.2f, 0}, {5.2f, 0}, {4.3f, 0}, {4.7f, 0.3f}}},
    {"Neon", 5, {{10.f, 0}, {9.f, 0}, {7.4f, 0}, {5.6f, 0}, {5.f, 0.25f}}},
    {"Ember", 5, {{11.6f, 0}, {0.2f, 0}, {0.9f, 0}, {1.7f, 0}, {2.1f, 0.25f}}},
    {"Aurora", 5, {{4.2f, 0}, {5.f, 0}, {6.5f, 0}, {8.3f, 0}, {10.f, 0}}},
    {"Tropic", 5, {{10.6f, 0}, {0.6f, 0}, {1.8f, 0}, {3.f, 0}, {4.8f, 0}}},
    {"Ultraviolet", 5, {{7.f, 0}, {8.f, 0}, {9.f, 0}, {10.f, 0}, {10.6f, 0.3f}}},
    {"Jungle", 5, {{5.f, 0}, {4.f, 0}, {3.f, 0}, {2.2f, 0}, {1.2f, 0}}},
    {"Fire and ice", 5, {{0.3f, 0}, {1.2f, 0}, {1.9f, 0.45f}, {5.4f, 0.1f}, {7.f, 0}}},
    {"Candy", 5, {{10.f, 0}, {11.3f, 0.15f}, {1.6f, 0.2f}, {5.2f, 0.2f}, {8.5f, 0}}},
    {"Royal", 5, {{1.f, 0}, {1.8f, 0}, {2.f, 0.25f}, {9.5f, 0}, {8.f, 0}}},
    {"Prism", 8, {{0, 0}, {1.7f, 0}, {3.4f, 0}, {5.1f, 0}, {6.9f, 0}, {8.6f, 0}, {10.3f, 0}, {12.f, 0}}},
    // Christmas: five stops each, the five lights of a string (Show::light)
    {"Classic", 5, {{0.f, 0}, {1.8f, 0}, {4.f, 0}, {6.7f, 0}, {1.7f, 0.4f}}},
    {"Holly", 5, {{0.f, 0}, {11.7f, 0}, {1.7f, 0.45f}, {4.f, 0}, {4.4f, 0}}},
    {"Candlelight", 5, {{0.9f, 0}, {1.5f, 0.1f}, {1.8f, 0.4f}, {1.6f, 0.6f}, {1.2f, 0.05f}}},
    {"Frost", 5, {{7.f, 0}, {6.3f, 0.25f}, {5.5f, 0.6f}, {6.f, 1.f}, {6.6f, 0.1f}}},
    {"Tinsel", 5, {{0.f, 0}, {1.8f, 0.1f}, {6.f, 0.9f}, {1.9f, 0.15f}, {11.5f, 0}}},
};
constexpr int kPaletteCount = sizeof(kPalettes) / sizeof(kPalettes[0]);
constexpr int kPartyPalettes = 12;  // the rest are the Christmas palettes

RGBf sample(const Gradient& g, float t) {
  float x = clampf(t, 0.f, 1.f) * (g.n - 1);
  int i = (int)x;
  if (i > g.n - 2) i = g.n - 2;
  RGBf a = whiten(hueColor(g.stop[i].hue / 12.f), g.stop[i].white);
  RGBf b = whiten(hueColor(g.stop[i + 1].hue / 12.f), g.stop[i + 1].white);
  return mix(a, b, x - i);
}

// ---------------------------------------------------------------- acts

Act* (*const kFactories[])() = {
    // the party, across the whole wall
    actOrbs, actLava, actAurora, actPlasma, actMandala, actPond, actFlames, actComets, actStripes, actFireworks, actSwarm,
    // the party, along the lines and cells of the network
    actMosaic, actFlow, actPainters, actInk, actRain, actSnakes, actNeon, actSynapses,
    // Christmas, across the whole wall
    actTree, actSnow, actBaubles, actStars,
    // Christmas, along the lines and cells of the network
    actGarland, actCandles, actHolly, actEmbers,
};
constexpr int kActs = sizeof(kFactories) / sizeof(kFactories[0]);
constexpr int kPartyActs = 19;  // the rest are the Christmas acts
Act* acts[kActs];

Frame scratch WV_BIG;            // an act draws here, the show blends it into the wall
float delay[kMaxLeds] WV_BIG;    // hand-over: when each LED switches, 0..1
constexpr int kFieldKey = 2000;  // field cache keys for distances from a junction (as in acts/ActKit.h)

bool enabled(const Engine& e, int a) { return !(e.settings.actsOff >> a & 1); }

}  // namespace

int Show::actCount() { return kActs; }
const char* Show::actName(int a) { return a >= 0 && a < kActs ? kFactories[a]()->name() : "?"; }
bool Show::actXmas(int a) { return a >= kPartyActs; }
int Show::paletteCount() { return kPaletteCount; }
const char* Show::paletteName(int p) { return p >= 0 && p < kPaletteCount ? kPalettes[p].name : "?"; }
bool Show::paletteXmas(int p) { return p >= kPartyPalettes; }

RGBf Show::color(float t) const {
  float x = clampf(t, 0.f, 1.f) * kLut;
  int i = (int)x;
  return mix(lut[i], lut[i + 1], x - i);
}

RGBf Show::wrap(float t) const {
  t = fractf(t) * 2.f;
  return color(t > 1.f ? 2.f - t : t);
}

void Show::buildLut() {
  float b = smooth01(palBlend);
  for (int k = 0; k <= kLut; k++) {
    float t = (float)k / kLut;
    RGBf c = sample(kPalettes[palTo], t);
    lut[k] = b < 1.f ? mix(sample(kPalettes[palFrom], t), c, b) : c;
  }
  lut[kLut + 1] = lut[kLut];
}

// ---------------------------------------------------------------- sequence

void Show::reset(Engine& e) {
  static_assert(kActs <= kMaxActs, "raise Show::kMaxActs");
  static_assert(kPartyActs < kActs && kPartyPalettes < kPaletteCount, "both programmes need acts and palettes");
  for (int k = 0; k < kActs; k++) acts[k] = kFactories[k]();
  // (the field cache was reset too: acts drop their slots in start())
  running = false;
  cur = prev = -1;
  level = 0.f;
  time = actT = 0.f;
  fadeP = 1.f;
  bagPos = bagN = 0;
  palTo = -1;
  scratch.n = e.map.n;
}

// Acts come out of a shuffled bag, so each one plays once per round. The bag
// holds the acts of the programme that is on.
int Show::pick(Engine& e) {
  const int first = xmas ? kPartyActs : 0, count = xmas ? kActs - kPartyActs : kPartyActs;
  for (int tries = 0; tries < 2; tries++) {
    for (; bagPos < bagN; bagPos++)
      if (enabled(e, bag[bagPos])) return bag[bagPos++];
    bagN = count;
    for (int k = 0; k < count; k++) bag[k] = (uint8_t)(first + k);
    for (int k = count - 1; k > 0; k--) {
      int j = e.rng.below(k + 1);
      uint8_t t = bag[k];
      bag[k] = bag[j];
      bag[j] = t;
    }
    // not the same act twice in a row
    for (int k = 1; k < count && bag[0] == cur; k++)
      if (enabled(e, bag[k])) {
        bag[0] = bag[k];
        bag[k] = (uint8_t)cur;
      }
    bagPos = 0;
  }
  // every act of the programme is switched off: keep going with what there is
  return cur >= 0 && actXmas(cur) == xmas ? cur : first;
}

// Another palette of the same programme.
int Show::pickPalette(Engine& e, bool christmas) {
  const int first = christmas ? kPartyPalettes : 0, count = christmas ? kPaletteCount - kPartyPalettes : kPartyPalettes;
  if (palTo < first || palTo >= first + count) return first + e.rng.below(count);
  int p = first + e.rng.below(count - 1);
  return p >= palTo ? p + 1 : p;
}

void Show::go(Engine& e, int a) {
  actT = 0.f;
  actLen = e.rng.range(55.f, 85.f);
  if (a == cur) return;
  if (prev >= 0) acts[prev]->stop(e, *this);  // a hand-over was still going: cut it short
  prev = cur;
  cur = a;
  acts[cur]->start(e, *this);
  if (prev >= 0) setupHandOver(e);
}

void Show::halt(Engine& e) {
  if (prev >= 0) acts[prev]->stop(e, *this);
  if (cur >= 0) acts[cur]->stop(e, *this);
  cur = prev = -1;
  running = false;
}

void Show::next(Engine& e) {
  if (running) go(e, pick(e));
}

void Show::lock(Engine& e, int a) {
  lockedAct = a >= 0 && a < kActs ? a : -1;
  if (running && lockedAct >= 0) go(e, lockedAct);
}

void Show::lockPalette(int p) { lockedPal = p >= 0 && p < kPaletteCount ? p : -1; }

// Every LED gets its own moment (0..1) to switch from the old act to the new.
void Show::setupHandOver(Engine& e) {
  const WallMap& m = e.map;
  fadeP = 0.f;
  fadeDur = e.rng.range(3.5f, 5.f);
  fadeEdge = 0.3f;
  enum { kFade, kWipe, kIris, kFlood, kDissolve, kCells };
  static const uint8_t kKinds[] = {kFade, kWipe, kWipe, kIris, kIris, kFlood, kFlood, kDissolve, kDissolve, kCells, kCells};
  int kind = kKinds[e.rng.below(sizeof(kKinds))];

  if (kind == kFlood) {  // through the network, from a junction
    int node = e.rng.below(m.nodeCount);
    int slot = e.fields.acquire(kFieldKey + node, m, m.nodes[node].u, m.nodes[node].v);
    if (slot < 0) {
      kind = kIris;
    } else {
      const uint16_t* F = e.fields.field(slot);
      float far = 1.f;
      for (int i = 0; i < m.n; i++)
        if (F[i] != 65535 && F[i] > far) far = F[i];
      for (int i = 0; i < m.n; i++) delay[i] = minf(1.f, F[i] / far);
      e.fields.release(slot);
      fadeSoft = 0.1f;
    }
  }
  int start = -1;
  if (kind == kCells) {  // cell by cell, like dominoes
    for (int tries = 0; tries < 20 && start < 0; tries++) {
      int c = e.rng.below(m.cellCount > 0 ? m.cellCount : 1);
      if (c < m.cellCount && !m.cells[c].outside) start = c;
    }
    if (start < 0) kind = kIris;
  }
  switch (kind) {
    case kFade:
      for (int i = 0; i < m.n; i++) delay[i] = 0.f;
      fadeSoft = 1000.f;
      fadeEdge = 0.f;
      fadeDur = 3.f;
      break;
    case kWipe: {
      float a = e.rng.range(0.f, kTau), cu = fcos(a), cv = fsin(a);
      float lo = 1e9f, hi = -1e9f;
      for (int i = 0; i < m.n; i++) {
        delay[i] = m.u[i] * cu + m.v[i] * cv;
        lo = minf(lo, delay[i]);
        hi = maxf(hi, delay[i]);
      }
      for (int i = 0; i < m.n; i++) delay[i] = (delay[i] - lo) / (hi - lo + 1e-3f);
      fadeSoft = 0.25f;
      break;
    }
    case kIris: {
      float cu = e.rng.range(0.2f, 0.8f) * m.uMax, cv = e.rng.range(0.2f, 0.8f) * m.vMax, far = 1.f;
      for (int i = 0; i < m.n; i++) {
        float du = m.u[i] - cu, dv = m.v[i] - cv;
        delay[i] = sqrtf(du * du + dv * dv);
        far = maxf(far, delay[i]);
      }
      for (int i = 0; i < m.n; i++) delay[i] /= far;
      fadeSoft = 0.2f;
      break;
    }
    case kDissolve: {
      uint32_t seed = e.rng.next();
      for (int i = 0; i < m.n; i++) delay[i] = hash01((uint32_t)i * 2654435761U + seed);
      fadeSoft = 0.3f;
      fadeEdge = 0.6f;
      break;
    }
    case kCells: {
      int far = 1;
      for (int c = 0; c < m.cellCount; c++)
        if (m.cellHop[start][c] != 0xFF && m.cellHop[start][c] > far) far = m.cellHop[start][c];
      for (int i = 0; i < m.n; i++) {
        int h = 0xFF;
        for (int q = 0; q < 2; q++) {
          int c = m.cellOf[i][q];
          if (c != 0xFF && m.cellHop[start][c] < h) h = m.cellHop[start][c];
        }
        delay[i] = h == 0xFF ? 1.f : (float)h / far;
      }
      fadeSoft = 0.08f;
      break;
    }
    default:
      break;
  }
}

void Show::update(Engine& e, float dt, bool on, bool christmas) {
  if (christmas != xmas) {  // the other programme: its acts take over
    xmas = christmas;
    bagPos = bagN = 0;
    if (running && lockedAct < 0) go(e, pick(e));
  }
  float target = on ? 1.f : 0.f;
  level += (target - level) * (1.f - fexp(-dt / (on ? 1.5f : 0.45f)));
  if (!on && level < 0.003f) {
    level = 0.f;
    if (running) halt(e);
    return;
  }
  if (!running) {
    running = true;
    int a = lockedAct >= 0 ? lockedAct : pick(e);
    if (palTo < 0 || (lockedPal < 0 && paletteXmas(palTo) != actXmas(a))) {
      palTo = lockedPal >= 0 ? lockedPal : pickPalette(e, actXmas(a));
      palFrom = palTo;
      palBlend = 1.f;
      palT = 0.f;
      palLen = e.rng.range(40.f, 70.f);
    }
    buildLut();
    go(e, a);
  }
  time += dt;
  actT += dt;
  palT += dt;
  drive = clampf(0.5f + 0.36f * fsin(time * (kTau / 170.f)) + 0.28f * (vnoise1(977U, time / 19.f) - 0.5f), 0.f, 1.f);

  if (prev >= 0) {
    fadeP += dt / fadeDur;
    if (fadeP >= 1.f) {
      acts[prev]->stop(e, *this);
      prev = -1;
    }
  } else if (lockedAct >= 0) {
    if (cur != lockedAct) go(e, lockedAct);
  } else if (actT > actLen) {
    go(e, pick(e));
  }

  // The palette changes on its own clock, but not while acts hand over. An
  // act of the other programme brings one of its own palettes along.
  int want = -1;
  if (palBlend < 1.f) {
    palBlend = minf(1.f, palBlend + dt / 7.f);
    buildLut();
  } else if (lockedPal >= 0) {
    if (palTo != lockedPal) want = lockedPal;
  } else if (paletteXmas(palTo) != actXmas(cur) ||
             (palT > palLen && prev < 0 && actT > 6.f && (lockedAct >= 0 || actT < actLen - 10.f))) {
    want = pickPalette(e, actXmas(cur));
  }
  if (want >= 0) {
    palFrom = palTo;
    palTo = want;
    palBlend = 0.f;
    palT = 0.f;
    palLen = e.rng.range(40.f, 70.f);
  }
}

void Show::render(Engine& e, Frame& f, float dt) {
  if (!running || level < 0.002f) return;
  const int n = e.map.n;
  scratch.n = n;
  scratch.clear();
  if (prev < 0) {
    acts[cur]->render(e, *this, scratch, dt);
    for (int i = 0; i < n; i++) f.add(i, scratch.px[i], level);
    return;
  }
  // Hand-over: the old act where the front has not been yet, the new one
  // behind it, and a glint of light on the front itself.
  float x = fadeP * (1.f + fadeSoft), inv = 1.f / fadeSoft;
  acts[prev]->render(e, *this, scratch, dt);
  for (int i = 0; i < n; i++) {
    float k = 1.f - smooth01((x - delay[i]) * inv);
    if (k > 0.f) f.add(i, scratch.px[i], k * level);
  }
  scratch.clear();
  acts[cur]->render(e, *this, scratch, dt);
  RGBf glint = whiten(color(0.5f), 0.5f);
  for (int i = 0; i < n; i++) {
    float k = smooth01((x - delay[i]) * inv);
    if (k <= 0.f) continue;
    f.add(i, scratch.px[i], k * level);
    float g = 4.f * k * (1.f - k);
    f.add(i, glint, g * g * fadeEdge * level);
  }
}

}  // namespace wv
