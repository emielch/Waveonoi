#pragma once
#include "Colors.h"
#include "Config.h"

namespace wv {

// What a note does in the music, decided by the Listener when it is struck.
enum Role : uint8_t { kBass = 0, kInner = 1, kLead = 2 };

constexpr uint8_t kNoInst = 255;

// One struck note. The envelope follows a piano: instant attack, slow decay
// while the string rings (bass longer than treble), quick fade once released.
struct Voice {
  uint32_t id = 0;         // 0 = free slot; unique per strike otherwise
  uint8_t note = 0;
  float vel = 0.f;         // velocity / 127
  float vn = 0.f;          // velocity within the player's recent range, 0..~1.2
  float age = 0.f;         // seconds since the strike
  float relAge = -1.f;     // seconds since the sound was released, <0 while sounding
  bool held = false;       // key is down
  bool sustained = false;  // key is up but the sustain pedal holds the note
  bool ghost = false;      // played by the standby dream, not by a person
  float env = 0.f;         // envelope shape, 1 at the strike
  float level = 0.f;       // env * power: how bright the note is now
  float u = 0.f, v = 0.f;  // origin on the wall (behind the key)
  RGBf color{0, 0, 0};     // palette colour at the strike

  // Set at the strike
  uint8_t role = kInner;
  bool accent = false;     // clearly louder than its surroundings
  float power = 0.f;       // visual weight: velocity, role, how busy the music is
  float reach = 0.f;       // how far its light travels: grows with the music's energy
  uint8_t inst[2] = {kNoInst, kNoInst};  // instruments playing it

  // Held-key pulses
  float pulseT = 0.f;
  uint8_t pulses = 0;

  bool alive() const { return id != 0; }
  bool sounding() const { return held || sustained; }
  bool routedTo(uint8_t i) const { return inst[0] == i || inst[1] == i; }
};

}  // namespace wv
