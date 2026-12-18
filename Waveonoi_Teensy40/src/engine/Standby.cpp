#include "Standby.h"

#include <string.h>

#include "Engine.h"
#include "FastMath.h"

namespace wv {

static const char* const kNames[Standby::kMovements] = {"Currents", "Wandering cells", "Fireflies", "Ghost pianist"};
static constexpr int kFieldKeyBase = 1000;  // field cache keys for junction sources
static const int8_t kPentatonic[5] = {0, 2, 4, 7, 9};

const char* Standby::movementName(int m) { return m >= 0 && m < kMovements ? kNames[m] : "?"; }

void Standby::reset(Engine& e) {
  level = 0.f;
  movement = 0;
  movT = 0.f;
  for (float& w : weight) w = 0.f;
  for (Source& s : src) s = Source{{-1, -1}, -1, 1.f, 0.f, 0.f};
  src[0].hueOff = -0.035f;
  src[1].hueOff = 0.045f;
  memset(cellLight, 0, sizeof(cellLight));
  cell = prevCell = -1;
  nGhost = 0;
  wakeSlot = -1;
}

// ---------------------------------------------------------------- control

void Standby::releaseSources(Engine& e) {
  for (Source& s : src) {
    for (int k = 0; k < 2; k++) {
      e.fields.release(s.slot[k]);
      s.slot[k] = -1;
    }
    s.node = -1;
  }
}

void Standby::ghostsOff(Engine& e) {
  for (int k = 0; k < nGhost; k++) e.ghostOff(ghosts[k].note);
  nGhost = 0;
}

void Standby::wake(Engine& e, float u, float v, int note) {
  if ((level > 0.05f || e.show.level > 0.05f) && wakeSlot < 0) {
    wakeSlot = (int16_t)e.fields.acquire(note / 3, e.map, e.keyU(note / 3 * 3 + 1), v, 4);
    wakeT = 0.f;
    wakeCol = e.palette.shade(0.f, 0.35f);
  }
  level = 0.f;  // the dream ends at once; its light fades in render()
  ghostsOff(e);
  releaseSources(e);
}

// A source moves to a nearby junction; its distance field is blended over.
void Standby::hop(Engine& e, Source& s) {
  const WallMap& m = e.map;
  int cand[24], n = 0;
  float cu = s.node >= 0 ? m.nodes[s.node].u : m.uMax * e.rng.uni();
  float cv = s.node >= 0 ? m.nodes[s.node].v : m.vMax * e.rng.uni();
  for (int k = 0; k < m.nodeCount && n < 24; k++) {
    if (m.nodes[k].degree < 3 || k == s.node) continue;
    float du = m.nodes[k].u - cu, dv = m.nodes[k].v - cv;
    float d2 = du * du + dv * dv;
    if (d2 > 30.f * 30.f && d2 < 110.f * 110.f) cand[n++] = k;
  }
  if (!n) cand[n++] = e.rng.below(m.nodeCount);
  int node = cand[e.rng.below(n)];
  int slot = e.fields.acquire(kFieldKeyBase + node, m, m.nodes[node].u, m.nodes[node].v);
  if (slot < 0) return;
  e.fields.release(s.slot[0]);  // the old "from" field is no longer needed
  s.slot[0] = s.slot[1];        // may be -1 on the first hop: then only "to" is drawn
  s.slot[1] = (int16_t)slot;
  s.node = (int16_t)node;
  s.blend = 0.f;
  s.hopT = e.rng.range(7.f, 11.f);
}

void Standby::scheduleGhosts(Engine& e, float dt) {
  for (int k = 0; k < nGhost;) {
    ghosts[k].off -= dt;
    if (ghosts[k].off <= 0.f) {
      e.ghostOff(ghosts[k].note);
      ghosts[k] = ghosts[--nGhost];
    } else {
      k++;
    }
  }
  if (movement != 2 && movement != 3) return;
  if (movT > movLen - 6.f) return;  // let the movement end quietly
  nextGhost -= dt;
  if (nextGhost > 0.f || nGhost >= 8) return;
  int tonic = e.palette.tonic >= 0 ? e.palette.tonic : 0;
  int note;
  float power, dur;
  uint8_t inst;
  if (movement == 2) {  // fireflies: long notes, each releases a comet
    if (nGhost >= 4) return;
    note = 60 + tonic % 12 + kPentatonic[e.rng.below(5)] + 12 * e.rng.below(2);
    power = e.rng.range(0.25f, 0.4f);
    dur = e.rng.range(10.f, 16.f);
    inst = kFireflies;
    nextGhost = e.rng.range(3.f, 6.f);
  } else {  // ghost pianist: sparse soft notes, now and then a low one
    bool low = e.rng.chance(0.2f);
    note = (low ? 36 : 60 + 12 * e.rng.below(2)) + tonic % 12 + kPentatonic[e.rng.below(5)];
    power = low ? 0.4f : e.rng.range(0.25f, 0.45f);
    dur = e.rng.range(0.6f, 2.f);
    inst = low ? kHoneycomb : kRipples;
    nextGhost = e.rng.range(0.8f, 2.6f);
  }
  for (int k = 0; k < nGhost; k++)
    if (ghosts[k].note == note) return;
  if (e.ghostOn(note, power, inst) >= 0) ghosts[nGhost++] = Ghost{dur, (uint8_t)note};
}

void Standby::update(Engine& e, float dt, bool idle) {
  float target = idle ? 1.f : 0.f;
  level += (target - level) * (1.f - fexp(-dt / (idle ? 4.f : 0.25f)));
  if (!idle) {
    // the dream is over (a key, the demo, a test pattern): let go of everything
    if (nGhost) ghostsOff(e);
    if (src[0].node >= 0 || src[1].node >= 0) releaseSources(e);
    if (level < 0.002f) {
      level = 0.f;
      return;
    }
  }
  movT += dt;
  if (movT > movLen) {
    movT = 0.f;
    movLen = e.rng.range(60.f, 90.f);
    int next = (movement + 1 + e.rng.below(kMovements - 1)) % kMovements;
    if (movement == 2 || movement == 3) ghostsOff(e);
    movement = next;
  }
  for (int m = 0; m < kMovements; m++) {
    float t = m == movement ? 1.f : 0.f;
    weight[m] += (t - weight[m]) * (1.f - fexp(-dt / 3.f));
  }
  if (weight[0] > 0.01f) {
    for (Source& s : src) {
      s.hopT -= dt;
      if (s.node < 0 || s.hopT <= 0.f) hop(e, s);
      s.blend = minf(1.f, s.blend + dt / 4.f);
    }
  } else if (src[0].node >= 0) {
    releaseSources(e);
  }
  scheduleGhosts(e, dt);
}

// ---------------------------------------------------------------- drawing

void Standby::renderCurrents(Engine& e, Frame& f, float k) {
  const WallMap& m = e.map;
  const float inv = 1.f / FieldCache::kScale;
  const float wk = kTau / 55.f, wt = wk * 11.f;  // 55 units apart, 11 units/s
  for (const Source& s : src) {
    if (s.slot[1] < 0) continue;
    const uint16_t* A = e.fields.field(s.slot[0] >= 0 ? s.slot[0] : s.slot[1]);
    const uint16_t* B = e.fields.field(s.slot[1]);
    float b = smooth01(s.blend);
    RGBf c = e.palette.shade(s.hueOff * 12.f, 0.1f);
    float amp = 0.075f * k;
    for (int i = 0; i < m.n; i++) {
      float g = (A[i] + (B[i] - (float)A[i]) * b) * inv;
      float crest = 0.5f + 0.5f * fcos(wk * g - wt * e.time);
      crest *= crest;
      f.add(i, c, amp * crest * crest * fexp(-g * (1.f / 260.f)));
    }
  }
}

void Standby::renderCells(Engine& e, Frame& f, float dt, float k) {
  const WallMap& m = e.map;
  if (m.cellCount == 0) return;
  cellT -= dt;
  if (cell < 0 || cellT <= 0.f) {
    int cand[16], n = 0;
    for (int c = 0; c < m.cellCount && n < 16; c++)
      if (cell >= 0 && m.cellHop[cell][c] == 1 && c != prevCell && !m.cells[c].outside) cand[n++] = c;
    prevCell = cell;
    if (n) {
      cell = cand[e.rng.below(n)];
    } else {
      do cell = e.rng.below(m.cellCount);
      while (m.cells[cell].outside);
    }
    cellT = 2.4f;
  }
  float d = fexp(-dt / 2.5f);
  for (int c = 0; c < m.cellCount; c++) cellLight[c] *= d;
  cellLight[cell] += (1.f - cellLight[cell]) * (1.f - fexp(-dt / 0.6f));
  RGBf c0 = e.palette.shade(-0.5f, 0.15f), c1 = e.palette.shade(0.6f, 0.3f);
  float tw = e.time * 0.7f;
  for (int i = 0; i < m.n; i++) {
    float best = 0.f;
    for (int q = 0; q < 2; q++) {
      int c = m.cellOf[i][q];
      if (c != 0xFF && cellLight[c] > best) best = cellLight[c];
    }
    if (best < 0.003f) continue;
    float shimmer = 0.75f + 0.25f * vnoise1((uint32_t)i, tw);
    f.add(i, mix(c0, c1, best), k * 0.09f * best * shimmer);
  }
}

void Standby::renderWake(Engine& e, Frame& f, float dt) {
  if (wakeSlot < 0) return;
  wakeT += dt;
  float front = 300.f * wakeT;
  if (front > 750.f) {
    e.fields.release(wakeSlot);
    wakeSlot = -1;
    return;
  }
  const uint16_t* F = e.fields.field(wakeSlot);
  const float inv = 1.f / FieldCache::kScale;
  float amp = 0.16f * (1.f - front / 750.f);
  for (int i = 0; i < e.map.n; i++) {
    float x = (F[i] * inv - front) * (1.f / 14.f);
    if (x > 3.f || x < -6.f) continue;
    f.add(i, wakeCol, amp * fexp(-x * x) + (x < 0.f ? amp * 0.2f * fexp(x * 0.5f) : 0.f));
  }
}

void Standby::render(Engine& e, Frame& f, float dt) {
  renderWake(e, f, dt);
  if (level < 0.002f) return;
  // a faint base so the wall never looks switched off
  RGBf base = e.palette.deep();
  for (int i = 0; i < e.map.n; i++) f.add(i, base, 0.0025f * level);
  if (weight[0] > 0.01f) renderCurrents(e, f, level * weight[0]);
  if (weight[1] > 0.01f) renderCells(e, f, dt, level * weight[1]);
}

}  // namespace wv
