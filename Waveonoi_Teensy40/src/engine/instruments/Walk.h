// Helpers for effects that travel along the strips.
#pragma once
#include "../Engine.h"
#include "../FastMath.h"

namespace wv {

// Can a walker that came from prev step on from cur to nb? Not back, and not
// to an LED that prev links to directly: at a junction (a triangle of end
// LEDs) that would be a detour through the first LED of another branch.
inline bool canStep(const WallMap& m, int prev, int nb) {
  return nb != prev && (prev == kNone || !m.linked(prev, nb));
}

// The only way on from at when coming from prev, or kNone at a dead end or
// a choice between branches.
inline int onlyStep(const WallMap& m, int prev, int at) {
  int next = kNone;
  for (int q = 0; q < m.deg[at]; q++) {
    int nb = m.nbr[at][q];
    if (!canStep(m, prev, nb)) continue;
    if (next != kNone) return kNone;
    next = nb;
  }
  return next;
}

// Rough direction of the branch that starts with the link cur -> nb: looks a
// few LEDs ahead (across the junction triangle too) so junction choices see
// where a branch actually goes.
inline float branchRise(const WallMap& m, int cur, int nb) {
  int prev = cur, at = nb;
  for (int s = 0; s < 5; s++) {
    int next = onlyStep(m, prev, at);
    if (next == kNone) break;
    prev = at;
    at = next;
  }
  float du = m.u[at] - m.u[cur], dv = m.v[at] - m.v[cur];
  float d = sqrtf(du * du + dv * dv);
  return d > 0.01f ? dv / d : 0.f;  // -1 down .. +1 up
}

// Random next LED from cur, not back to prev (see canStep). upBias > 0 favours rising
// branches, < 0 falling ones. skip(i) can veto candidates. Returns kNone at
// a dead end.
template <class Skip>
inline int randomStep(const WallMap& m, Rng& rng, int prev, int cur, float upBias, Skip&& skip) {
  float w[kMaxNbr];
  int c[kMaxNbr];
  int k = 0;
  float sum = 0.f;
  for (int q = 0; q < m.deg[cur]; q++) {
    int nb = m.nbr[cur][q];
    if (!canStep(m, prev, nb) || skip(nb)) continue;
    float wt = upBias != 0.f && m.deg[cur] > 2 ? fexp(upBias * branchRise(m, cur, nb)) : 1.f;
    c[k] = nb;
    w[k++] = wt;
    sum += wt;
  }
  if (!k) return kNone;
  float r = rng.uni() * sum;
  for (int q = 0; q < k; q++) {
    r -= w[q];
    if (r <= 0.f) return c[q];
  }
  return c[k - 1];
}

inline int randomStep(const WallMap& m, Rng& rng, int prev, int cur, float upBias) {
  return randomStep(m, rng, prev, cur, upBias, [](int) { return false; });
}

inline bool voiceValid(const Engine& e, int vi, uint32_t vid) {
  return vi >= 0 && vi < kMaxVoices && e.voices[vi].id == vid;
}

}  // namespace wv
