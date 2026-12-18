// Listens to the playing as a whole: how intense it is, which key it is in,
// the current chord, how tense the harmony is, where phrases end, and what
// role each new note plays (bass, inner voice or melody).
#pragma once
#include "Config.h"
#include "Voices.h"

namespace wv {

struct NoteInfo {
  float vn;       // velocity within the player's range
  uint8_t role;   // Role
  bool accent;    // clearly louder than its surroundings
  bool outOfKey;  // not in the current key's scale
};

class Listener {
 public:
  void reset();
  NoteInfo noteOn(int note, int velocity, const Voice* voices);
  void pedal(bool down);
  void update(float dt, const Voice* voices);

  // Continuous features
  float energy = 0.f;     // 0 calm .. 1 intense, smoothed over seconds
  float rawEnergy = 0.f;  // unsmoothed
  float density = 0.f;    // notes per second
  float loudness = 0.f;   // recent velocity within the player's range
  float tension = 0.f;    // 0..1: rough intervals and notes outside the key
  int key = -1;           // tonic pitch class (0 = C), -1 until known
  bool minor = false;
  float keyConf = 0.f;    // 0..1
  int chordRoot = -1;
  bool chordMinor = false;
  float harmony = 0.f;    // chord's position from the key on the circle of fifths, smoothed
  float sinceOnset = 1e6f;
  float vLo = 35.f, vHi = 95.f;  // the player's soft and loud velocities

  // Events: set when they happen, cleared by whoever reacts (the Director)
  bool phrase = false;      // a pause after a passage
  bool softPhrase = false;  // a pedal change after a held harmony
  bool accent = false;      // an accented note or chord
  bool keyChange = false;   // the key changed

  // The scale of the current key (relative major tonic for minor keys).
  int majorTonic() const { return key < 0 ? -1 : (minor ? (key + 3) % 12 : key); }
  bool inKey(int pc) const;

 private:
  float time = 0.f;
  float act = 0.f;  // onset accumulator, weighted by velocity
  float onsets = 0.f;
  float hist[12];   // pitch classes over the last ~20 s (key)
  float chordHist[12];  // the last ~0.7 s (chord)
  float keyEval = 0.f, chordEval = 0.f;
  float keyScore[24];
  int candKey = -1;
  bool candMinor = false;
  float candTime = 0.f;
  float ioi = 0.4f;  // typical time between onsets
  int runNotes = 0;
  float lastAccent = -10.f;
  float topAvg = 72.f;  // register of the melody
  float pedalDownAt = -10.f, pedalHeld = 0.f, pedalUpAt = -10.f;
  struct Recent {
    float t;
    uint8_t note;
    float vn;
  };
  Recent recent[12];
  int nRecent = 0;

  float normVel(int velocity) const;
  void evalKey();
  void evalChord(const Voice* voices);
};

}  // namespace wv
