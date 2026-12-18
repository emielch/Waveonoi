#pragma once
#include <stdint.h>

namespace wv {

class Engine;
struct Frame;

// One visual effect (ripples, veins, lightning, ...). The Director routes
// notes to instruments; every instrument renders every frame so its light
// can ring out after the scene has moved on. Read the note's colour, power,
// reach and role from e.voices[voice].
class Instrument {
 public:
  virtual const char* name() const = 0;
  virtual void reset(Engine&) {}                             // drop all state
  virtual void noteOn(Engine&, int voice) {}                 // key struck
  virtual void notePulse(Engine&, int voice, float k) {}     // key still held (k: strength 0..1)
  virtual void keyUp(Engine&, int voice) {}                  // key released (may still sustain)
  virtual void release(Engine&, int voice) {}                // sound stops (key and pedal up)
  virtual void pedal(Engine&, bool down) {}
  virtual void render(Engine&, Frame&, float dt) = 0;        // advance by dt and add light
  uint8_t index = 0;                                         // set by the engine
};

enum InstrumentId : uint8_t {
  kRipples,
  kVeins,
  kRising,
  kSparks,
  kLightning,
  kFireflies,
  kCoral,
  kHoneycomb,
  kInterference,
  kResonance,
  kInstrumentCount,
  // Effects the engine draws itself, usable in scenes like instruments:
  kSwell = 250,  // the atmosphere swells with the note
  kFlash = 251,  // a brief wash of the accent colour over the whole wall
};

Instrument* instRipples();
Instrument* instVeins();
Instrument* instRising();
Instrument* instSparks();
Instrument* instLightning();
Instrument* instFireflies();
Instrument* instCoral();
Instrument* instHoneycomb();
Instrument* instInterference();
Instrument* instResonance();

}  // namespace wv
