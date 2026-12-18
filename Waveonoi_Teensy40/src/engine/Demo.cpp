#include "Demo.h"

#include "Engine.h"

namespace wv {

static constexpr float kStep = 0.15f;  // one 16th note
static constexpr int kStepsPerBar = 16;

// Chords: bass, then three chord tones.
static const int8_t kChords[][4] = {
    {45, 57, 60, 64},  // 0 Am
    {41, 57, 60, 65},  // 1 F
    {48, 55, 60, 64},  // 2 C
    {43, 55, 59, 62},  // 3 G
    {38, 57, 62, 65},  // 4 Dm
    {40, 56, 59, 64},  // 5 E
    {46, 58, 62, 65},  // 6 Bb
    {41, 60, 65, 69},  // 7 F (high)
};

// One arc of about 2.5 minutes: quiet start, flowing, building up, climax
// (in F major), release, and a whispering end. Then it starts over.
struct Part {
  int bars;
  int8_t prog[4];
  int8_t scale[7];   // melody scale (pitch classes)
  float density;     // chance of a melody note per 8th
  int velLo, velHi;  // velocity at the start and end of the part
  int arp;           // left hand: 0 block chords, 1 8ths, 2 16ths
  bool climax;       // runs, octave bass, accented chords
};
static const Part kParts[] = {
    {8, {0, 1, 2, 3}, {9, 11, 0, 2, 4, 5, 7}, 0.25f, 35, 50, 0, false},   // intro
    {12, {0, 1, 4, 5}, {9, 11, 0, 2, 4, 5, 8}, 0.45f, 45, 65, 1, false},  // flowing
    {8, {2, 0, 1, 3}, {0, 2, 4, 5, 7, 9, 11}, 0.6f, 60, 95, 2, false},    // building (C major)
    {12, {7, 4, 6, 2}, {5, 7, 9, 10, 0, 2, 4}, 0.8f, 95, 122, 2, true},   // climax (F major)
    {10, {0, 1, 4, 5}, {9, 11, 0, 2, 4, 5, 8}, 0.45f, 72, 42, 1, false},  // release
    {8, {0, 1, 2, 0}, {9, 11, 0, 2, 4, 5, 7}, 0.18f, 32, 25, 0, false},   // whisper
};
static constexpr int kPartCount = sizeof(kParts) / sizeof(kParts[0]);

void Demo::keyOn(Engine& e, int note, int vel) {
  e.noteOn(note, vel);
  if (tap) tap(tapCtx, 0x90, (uint8_t)note, (uint8_t)vel);
}

void Demo::keyOff(Engine& e, int note) {
  e.noteOff(note);
  if (tap) tap(tapCtx, 0x80, (uint8_t)note, 0);
}

void Demo::pedal(Engine& e, bool down) {
  e.sustain(down);
  if (tap) tap(tapCtx, 0xB0, 64, down ? 127 : 0);
}

void Demo::start(uint32_t seed) {
  on = true;
  t = 0.f;
  next = 0.f;
  step = 0;
  nOff = 0;
  rng.s = seed * 2654435761U + 1;
}

void Demo::stop(Engine& e) {
  if (!on) return;
  on = false;
  for (int k = 0; k < nOff; k++) keyOff(e, offs[k].note);
  nOff = 0;
  pedal(e, false);
}

void Demo::play(Engine& e, int note, int vel, float dur) {
  if (note < 21 || note > 108) return;
  for (int k = 0; k < nOff; k++)
    if (offs[k].note == note) {  // re-strike: release the old one first
      keyOff(e, note);
      offs[k] = offs[--nOff];
      break;
    }
  if (nOff >= 64) return;
  keyOn(e, note, vel < 1 ? 1 : (vel > 127 ? 127 : vel));
  offs[nOff++] = Off{t + dur, (uint8_t)note};
}

void Demo::update(Engine& e, float dt) {
  if (!on) return;
  t += dt;
  for (int k = 0; k < nOff;) {
    if (offs[k].t <= t) {
      keyOff(e, offs[k].note);
      offs[k] = offs[--nOff];
    } else {
      k++;
    }
  }
  int arcBars = 0;
  for (const Part& p : kParts) arcBars += p.bars;
  while (t >= next) {
    int bar = (step / kStepsPerBar) % arcBars;
    int s = step % kStepsPerBar;
    int pi = 0, start = 0;
    while (bar >= start + kParts[pi].bars) start += kParts[pi++].bars;
    const Part& P = kParts[pi];
    float prog = (bar - start + s / 16.f) / P.bars;  // 0..1 through the part
    int vel = (int)(P.velLo + (P.velHi - P.velLo) * prog);
    const int8_t* ch = kChords[P.prog[(bar - start) % 4]];

    if (s == 0) {  // new bar: re-pedal, bass, chord
      pedal(e, false);
      pedal(e, true);
      play(e, ch[0], vel + 5 + rng.below(10), kStep * 15);
      if (P.climax) play(e, ch[0] - 12, vel + rng.below(8), kStep * 15);
      if (P.arp == 0 || P.climax)
        for (int k = 1; k < 4; k++) play(e, ch[k], vel - 8 + rng.below(8) + (P.climax ? 10 : 0), kStep * 14);
    }
    if (P.climax && s == 8 && rng.chance(0.6f))  // accented off-beat chord
      for (int k = 1; k < 4; k++) play(e, ch[k] + 12, 118 + rng.below(9), kStep * 4);

    // Left hand arpeggio over the chord.
    if (P.arp == 1 && s % 2 == 0) {
      static const int8_t up[8] = {0, 1, 2, 3, 2, 1, 2, 3};
      int k = up[(s / 2) % 8];
      play(e, k == 0 ? ch[0] + 12 : ch[k], vel - 12 + rng.below(8), kStep * 2);
    } else if (P.arp == 2 && !P.climax) {
      int k = s % 8;
      int tone = k < 4 ? k : 8 - k;  // up and down
      play(e, (tone == 0 ? ch[0] + 12 : ch[tone]) + (s >= 8 ? 12 : 0), vel - 10 + rng.below(8), kStep);
    }

    // Right hand: a run in the climax, otherwise a melody over the chord.
    bool run = P.climax && (bar - start) % 2 == 1 && s >= 8;
    if (run) {
      for (int h = 0; h < 2; h++) {
        int idx = (s - 8) * 2 + h;
        int note = 65 + 12 * (idx / 7) + (P.scale[idx % 7] - P.scale[0] + 12) % 12;
        play(e, note, vel - 10 + idx * 2, 0.1f);
      }
    } else if (s % 2 == 0 && rng.chance(P.density)) {
      int note;
      if (rng.chance(0.6f)) {
        note = ch[1 + rng.below(3)] + 12;  // chord tone
      } else {
        note = 72 + P.scale[rng.below(7)];  // scale tone
        if (note > 84) note -= 12;
      }
      if (pi == kPartCount - 1) note += 12;  // the whisper sits high
      play(e, note, vel + 5 + rng.below(12), kStep * (2 + rng.below(P.arp ? 3 : 6)));
    }
    step++;
    next += kStep;
  }
}

}  // namespace wv
