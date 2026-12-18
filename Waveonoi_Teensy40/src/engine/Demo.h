#pragma once
#include "FastMath.h"

namespace wv {

class Engine;

// A small generative pianist playing one long arc (quiet, flowing, building,
// climax, release, whisper) with chords, arpeggios, melody, runs and pedal.
// Used by the `demo` console command and by the simulator.
class Demo {
 public:
  // Optional listener for every MIDI-style event the demo plays (used to
  // record the demo as a MIDI file).
  typedef void (*Tap)(void* ctx, uint8_t status, uint8_t d1, uint8_t d2);
  void setTap(Tap t, void* ctx) {
    tap = t;
    tapCtx = ctx;
  }

  bool active() const { return on; }
  void start(uint32_t seed = 1);
  void stop(Engine& e);
  void update(Engine& e, float dt);

 private:
  Tap tap = nullptr;
  void* tapCtx = nullptr;
  void keyOn(Engine& e, int note, int vel);
  void keyOff(Engine& e, int note);
  void pedal(Engine& e, bool down);
  struct Off {
    float t;
    uint8_t note;
  };
  bool on = false;
  float t = 0.f, next = 0.f;
  int step = 0;
  Off offs[64];
  int nOff = 0;
  Rng rng;
  void play(Engine& e, int note, int vel, float dur);
};

}  // namespace wv
