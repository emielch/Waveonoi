// The show: animations that play by themselves, for when the wall is on and
// nobody is at the piano (party mode, `party` in the console).
//
// Acts take turns, about a minute each, and hand over with a wipe, a flood
// through the network, a dissolve, ... Colour comes from a set of hand-picked
// palettes that change on their own clock, so an act looks different every
// time it comes round. Playing the piano interrupts the show; it returns
// after the idle time.
//
// The show has two programmes, each with its own acts and palettes: the party
// and Christmas (Christmas mode, `xmas` in the console).
#pragma once
#include "Colors.h"
#include "Config.h"

namespace wv {

class Engine;
class Show;
struct Frame;

// One animation of the show (acts/*.cpp). An act draws the whole wall and
// takes its colours from the show's palette.
class Act {
 public:
  virtual const char* name() const = 0;
  virtual void start(Engine&, Show&) = 0;                         // coming on: start afresh
  virtual void stop(Engine&, Show&) {}                            // gone: release field slots
  virtual void render(Engine&, Show&, Frame& out, float dt) = 0;  // advance by dt, add light to out
};

class Show {
 public:
  // Acts and palettes of both programmes: the party's first, then Christmas.
  static int actCount();
  static const char* actName(int a);
  static bool actXmas(int a);
  static int paletteCount();
  static const char* paletteName(int p);
  static bool paletteXmas(int p);

  void reset(Engine& e);
  void update(Engine& e, float dt, bool on, bool christmas);
  void render(Engine& e, Frame& f, float dt);

  void next(Engine& e);         // move on to another act now
  void lock(Engine& e, int a);  // always act a, -1 = acts take turns
  void lockPalette(int p);      // always palette p, -1 = palettes take turns
  int locked() const { return lockedAct; }
  int lockedPalette() const { return lockedPal; }
  int act() const { return cur; }
  int palette() const { return palTo; }
  float timeInAct() const { return actT; }

  float level = 0.f;   // 0 hidden .. 1 fully on
  float time = 0.f;    // seconds of show so far
  float drive = 0.5f;  // a slow tide, 0 calm .. 1 lively, for the acts to follow

  // The palette, for the acts.
  RGBf color(float t) const;  // from one end to the other, t clamped to 0..1
  RGBf wrap(float t) const;   // as a seamless loop: there and back once per unit of t
  // A Christmas palette is a set of five lights, like the bulbs on a string.
  RGBf light(int k) const { return color((k % 5) * 0.25f); }

 private:
  static constexpr int kLut = 64;
  static constexpr int kMaxActs = 32;  // one bit each in Settings::actsOff
  RGBf lut[kLut + 2];

  bool running = false;
  int cur = -1, prev = -1;  // act playing (or coming in), act going out
  bool xmas = false;  // the programme: Christmas instead of the party
  int lockedAct = -1;
  float actT = 0.f, actLen = 60.f;
  uint8_t bag[kMaxActs];
  int bagPos = 0, bagN = 0;

  // hand-over from prev to cur: every LED switches at its own moment
  float fadeP = 1.f, fadeDur = 4.f, fadeSoft = 1.f, fadeEdge = 0.f;

  int palFrom = 0, palTo = 0, lockedPal = -1;
  float palBlend = 1.f, palT = 0.f, palLen = 50.f;

  int pick(Engine& e);
  int pickPalette(Engine& e, bool christmas);
  void go(Engine& e, int a);
  void halt(Engine& e);
  void setupHandOver(Engine& e);
  void buildLut();
};

Act* actOrbs();
Act* actLava();
Act* actAurora();
Act* actPlasma();
Act* actMandala();
Act* actPond();
Act* actFlames();
Act* actComets();
Act* actStripes();
Act* actFireworks();
Act* actSwarm();
Act* actMosaic();
Act* actFlow();
Act* actPainters();
Act* actInk();
Act* actRain();
Act* actSnakes();
Act* actNeon();
Act* actSynapses();

Act* actTree();
Act* actSnow();
Act* actBaubles();
Act* actStars();
Act* actGarland();
Act* actCandles();
Act* actHolly();
Act* actEmbers();

}  // namespace wv
