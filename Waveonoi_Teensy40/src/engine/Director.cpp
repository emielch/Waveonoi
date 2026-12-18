#include "Director.h"

#include "Engine.h"
#include "FastMath.h"

namespace wv {

static constexpr uint8_t N = kNoInst;

// clang-format off
static const Scene kScenes[] = {
  //  name        tier      lead           bass           inner          accent
  {"Lanterns",  kCalm,    kFireflies,    kHoneycomb,    N,             N},
  {"Dew",       kCalm,    kRipples,      kRipples,      kRipples,      N},
  {"Garden",    kCalm,    kCoral,        kCoral,        kCoral,        N},
  {"Veins",     kMedium,  kVeins,        kHoneycomb,    kVeins,        kHoneycomb},
  {"Strings",   kMedium,  kResonance,    kSwell,        kResonance,    kRipples},
  {"Ascent",    kMedium,  kRising,       kHoneycomb,    kRising,       kRipples},
  {"Storm",     kIntense, kLightning,    kRipples,      kSparks,       kFlash},
  {"Surge",     kIntense, kVeins,        kInterference, kVeins,        kHoneycomb},
  {"Fountain",  kIntense, kSparks,       kRipples,      kRising,       kRipples},
};
// clang-format on

static constexpr int kSceneCount = sizeof(kScenes) / sizeof(kScenes[0]);
static constexpr float kMinScene = 12.f;   // never switch sooner
static constexpr float kLongScene = 75.f;  // look for a moment to move on
static constexpr float kMaxScene = 100.f;  // move on at the next note

int Director::sceneCount() { return kSceneCount; }
const Scene& Director::scene(int s) { return kScenes[s < 0 || s >= kSceneCount ? 0 : s]; }

void Director::reset() {
  history[0] = history[1] = -1;
  inScene = 0.f;
  mismatch = 0.f;
  pending = false;
  curTier = kCalm;
  if (lockedScene >= 0) cur = lockedScene;
}

int Director::tierFor(float energy) const {
  // a little hysteresis around the boundaries
  float up = 0.04f, lo1 = 0.36f, lo2 = 0.64f;
  if (curTier == kCalm) return energy > lo2 + up ? kIntense : (energy > lo1 + up ? kMedium : kCalm);
  if (curTier == kMedium) return energy > lo2 + up ? kIntense : (energy < lo1 - up ? kCalm : kMedium);
  return energy < lo1 - up ? kCalm : (energy < lo2 - up ? kMedium : kIntense);
}

void Director::switchTo(Engine& e, int tier, const char* why) {
  int cand[kSceneCount], n = 0;
  for (int s = 0; s < kSceneCount; s++)
    if (kScenes[s].tier == tier && s != cur && s != history[0] && s != history[1]) cand[n++] = s;
  if (!n)
    for (int s = 0; s < kSceneCount; s++)
      if (kScenes[s].tier == tier && s != cur) cand[n++] = s;
  if (!n) return;
  history[1] = history[0];
  history[0] = cur;
  cur = cand[e.rng.below(n)];
  curTier = tier;
  inScene = 0.f;
  mismatch = 0.f;
  pending = false;
  reason = why;
  e.sceneChanged();
}

void Director::update(Engine& e, float dt) {
  Listener& L = e.listener;
  inScene += dt;
  bool phrase = L.phrase, soft = L.softPhrase, accent = L.accent, keyChange = L.keyChange;
  L.phrase = L.softPhrase = L.accent = L.keyChange = false;
  if (lockedScene >= 0 || soloI >= 0) {
    curTier = tierFor(L.energy);
    return;
  }
  int want = tierFor(L.energy);
  mismatch = want != curTier ? mismatch + dt : 0.f;
  if (inScene < kMinScene) return;
  if (mismatch > 5.f && (phrase || accent || soft)) {
    switchTo(e, want, phrase ? "energy, phrase" : (accent ? "energy, accent" : "energy, pedal"));
  } else if (mismatch > 14.f) {
    pending = true;
    reason = "energy";
  } else if (keyChange && inScene > 40.f) {
    switchTo(e, curTier, "key change");
  } else if (inScene > kLongScene && (phrase || soft)) {
    switchTo(e, curTier, "time, phrase");
  } else if (inScene > kMaxScene) {
    pending = true;
    reason = "time";
  }
}

void Director::onNote(Engine& e) {
  // After a long silence the music starts afresh.
  if (e.sinceNote > 8.f && lockedScene < 0 && soloI < 0) {
    curTier = tierFor(e.listener.energy);
    if (kScenes[cur].tier != curTier || e.sinceNote > 30.f) switchTo(e, curTier, "new piece");
    return;
  }
  if (pending) switchTo(e, tierFor(e.listener.energy), reason);
}

void Director::route(const Engine& e, Voice& v) const {
  if (soloI >= 0) {
    v.inst[0] = (uint8_t)soloI;
    v.inst[1] = kNoInst;
    return;
  }
  const Scene& s = kScenes[cur];
  v.inst[0] = v.role == kLead ? s.lead : (v.role == kBass ? s.bass : s.inner);
  v.inst[1] = v.accent && s.accent != v.inst[0] ? s.accent : kNoInst;
}

bool Director::uses(int inst) const {
  if (soloI >= 0) return inst == soloI;
  const Scene& s = kScenes[cur];
  return s.lead == inst || s.bass == inst || s.inner == inst || s.accent == inst;
}

void Director::lock(int s) {
  lockedScene = s >= 0 && s < kSceneCount ? s : -1;
  if (lockedScene >= 0) {
    if (cur != lockedScene) {
      history[1] = history[0];
      history[0] = cur;
    }
    cur = lockedScene;
    inScene = 0.f;
    reason = "locked";
  } else {
    reason = "auto";
  }
}

void Director::solo(int inst) { soloI = inst >= 0 && inst < kInstrumentCount ? inst : -1; }

void Director::next(Engine& e) {
  if (lockedScene >= 0) {
    lock((lockedScene + 1) % kSceneCount);
    e.sceneChanged();
  } else {
    switchTo(e, tierFor(e.listener.energy), "pedal");
  }
}

}  // namespace wv
