// Scenes: which instrument plays the melody, the bass, the inner voices and
// the accents. The Director picks a scene that fits the music's energy and
// moves on at musical moments (end of a phrase, an accent, a key change),
// never too often and never staying too long.
#pragma once
#include <stdint.h>

namespace wv {

class Engine;
struct Voice;

enum Tier : uint8_t { kCalm = 0, kMedium = 1, kIntense = 2 };

struct Scene {
  const char* name;
  uint8_t tier;
  uint8_t lead, bass, inner, accent;  // InstrumentId, kSwell, kFlash or kNoInst
};

class Director {
 public:
  static int sceneCount();
  static const Scene& scene(int s);

  void reset();
  void update(Engine& e, float dt);
  void onNote(Engine& e);  // before a real note is routed
  void route(const Engine& e, Voice& v) const;

  void lock(int s);  // -1 = automatic
  void solo(int inst);  // every note to one instrument, -1 = off
  void next(Engine& e);  // move on now (soft pedal)
  int locked() const { return lockedScene; }
  int soloInst() const { return soloI; }
  int current() const { return cur; }
  int tier() const { return curTier; }
  float timeInScene() const { return inScene; }
  const char* lastReason() const { return reason; }
  bool uses(int inst) const;  // the current scene plays this instrument

 private:
  int cur = 0;
  int lockedScene = -1;
  int soloI = -1;
  int history[2] = {-1, -1};
  int curTier = kCalm;
  float inScene = 0.f;
  float mismatch = 0.f;
  bool pending = false;
  const char* reason = "start";

  int tierFor(float energy) const;
  void switchTo(Engine& e, int tier, const char* why);
};

}  // namespace wv
