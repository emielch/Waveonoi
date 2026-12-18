// Colour follows the harmony. The key of the music picks one colour family
// (keys a fifth apart get neighbouring families); every note is a shade
// inside that family's narrow band, placed by its relation to the key. Chord
// changes tilt the band a little, a modulation glides to a new family.
// Melody notes are paler, bass notes deep. One contrasting accent colour is
// kept for accents in tense harmony.
#pragma once
#include "Colors.h"

namespace wv {

class Listener;

class Palette {
 public:
  void reset();
  void update(const Listener& L, float dt);

  RGBf note(int note, int role, bool outOfKey) const;  // colour for a struck note
  RGBf shade(float x, float white) const;  // x in -1..1 across the band
  RGBf accent() const;                     // the contrasting colour
  RGBf deep() const { return shade(0.f, 0.f); }

  float hue = 0.62f;    // family hue (turns)
  float tilt = 0.f;     // chord-driven offset (turns)
  float tension = 0.f;  // copied from the listener
  int tonic = -1;       // relative-major tonic used for note placement
  bool minor = false;

 private:
  float target = 0.62f;
};

}  // namespace wv
