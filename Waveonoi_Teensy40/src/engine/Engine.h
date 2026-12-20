// Piano-reactive animation engine for the Waveonoi wall.
//
// Feed it MIDI-style events (noteOn/noteOff/sustain), call render(dt) once
// per frame, then read every LED with pixel(). No Arduino dependencies: the
// simulator in ../../sim runs the exact same code on a PC.
//
// How a note becomes light:
//   Listener  hears the music: energy, key, chords, tension, phrases, and
//             gives each note a role (bass, inner voice, melody) and accent
//   Palette   turns the harmony into colour
//   Director  picks a scene: which instrument plays which role
//   Instruments (instruments/*.cpp) draw the notes routed to them
//   Layers    keys glow, atmosphere, accent flash, exposure control
//   Standby   the dream while nobody plays
//   Show      party mode and Christmas mode: animations that play by
//             themselves instead
#pragma once
#include "Colors.h"
#include "Config.h"
#include "Demo.h"
#include "Director.h"
#include "FieldCache.h"
#include "Frame.h"
#include "Instrument.h"
#include "Listener.h"
#include "Palette.h"
#include "Show.h"
#include "Standby.h"
#include "Voices.h"
#include "WallMap.h"
#include "WallTypes.h"

namespace wv {

struct Settings {
  uint32_t magic;     // marks valid settings in EEPROM
  float keyA0U;       // wall position (u) of the lowest key, A0
  float keyC8U;       // wall position (u) of the highest key, C8
  float keyV;         // height the keys emit from (0 = bottom edge)
  uint8_t flipU;      // mirror left/right
  uint8_t flipV;      // mirror top/bottom
  uint8_t scene;      // 0 = automatic, n = always scene n
  uint8_t pcSwitch;   // MIDI program change selects the scene
  float brightness;   // 0..1 master
  float idleSeconds;  // silence before the standby dream (or the show) starts
  uint8_t party;      // 1 = party mode: the show plays while nobody plays the piano
  uint8_t xmas;       // 1 = Christmas mode: the show plays its Christmas programme (party or not)
  uint8_t spare[2];
  uint32_t actsOff;   // show acts left out of the rotation, one bit per act

  static constexpr uint32_t kMagic = 0x57564E33;    // "WVN3"
  static constexpr uint32_t kMagicV2 = 0x57564E32;  // before party mode
  static constexpr uint32_t kMagicV1 = 0x57564E31;  // first version: u was 7 units less
  void setDefaults();
  bool upgrade();  // accept older settings; false if not settings at all
};

// Profiling slots (Engine::timers), next to one per instrument.
enum Timer : uint8_t { kTimeLayers = kInstrumentCount, kTimeStandby, kTimeShow, kTimeOutput, kTimers };

class Engine {
 public:
  enum Test : uint8_t { kTestOff = 0, kTestOrientation, kTestCalibration, kTestRainbow };

  void begin(const WallData& wall, const Settings& s);
  void rebuildMap();   // after changing flipU / flipV
  void keysChanged();  // after changing keyA0U / keyC8U / keyV

  // Input
  void noteOn(int note, int velocity);
  void noteOff(int note);
  void sustain(bool down);
  void control(int cc, int value);  // soft (67) or sostenuto (66) pedal: next scene
  void programChange(int program);
  void allNotesOff();

  // Notes played by the standby dream: light only, no listening.
  int ghostOn(int note, float power, uint8_t inst);
  void ghostOff(int note);

  // Scenes and instruments
  void setScene(int s);  // 0 = automatic, 1..sceneCount() = always that scene
  int sceneCount() const { return Director::sceneCount(); }
  const char* sceneName(int s) const { return Director::scene(s).name; }  // 0-based
  void setSolo(int inst);  // every note to one instrument (for tuning), -1 = off
  const char* instrumentName(int i) const;
  void sceneChanged();  // called by the Director
  void setParty(bool on);  // party mode: the show instead of the standby dream
  void setXmas(bool on);   // Christmas mode: the show's Christmas programme
  void toggleParty();      // the party show on or off; it also takes over from Christmas
  const char* timerName(int k) const;  // instrument names, then the Timer slots
  uint32_t sceneChanges = 0;

  // Frame
  void render(float dt);
  void pixel(int i, uint8_t& r, uint8_t& g, uint8_t& b) const;
  float keyU(int note) const;
  bool anySounding() const;  // real notes only
  float presence(int inst) const { return pres[inst]; }  // 1 while its scene plays

  Settings settings;
  WallMap map;
  Voice voices[kMaxVoices];
  bool pedalDown = false;
  FieldCache fields;
  Frame frame;
  Rng rng;
  Demo demo;
  Listener listener;
  Palette palette;
  Director director;
  Standby standby;
  Show show;
  uint8_t test = kTestOff;
  float time = 0.f;
  float sinceNote = 1e6f;      // seconds since a key or pedal was touched
  float master = 1.f;          // extra brightness factor (firmware on/off fade)
  bool settingsDirty = false;  // settings changed from the piano; firmware saves them
  float exposure = 1.f;        // automatic brightness control, 0..1
  float meanLight = 0.f;       // average LED level before exposure

  // Optional profiling: give it a microsecond clock; timers[] accumulate.
  uint32_t (*clock)() = nullptr;
  uint32_t timers[kTimers];

 private:
  Instrument* inst[kInstrumentCount];
  float pres[kInstrumentCount];
  float flashT = 10.f;
  float swell = 0.f, sky = 0.f;
  RGBf skyCol{0, 0, 0};
  float pedalGlow = 0.f;
  bool ccDown[2] = {false, false};
  uint32_t nextId = 1;
  bool keyDown[128];
  bool swallowed[128];
  const WallData* wall = nullptr;
  uint8_t lut[4096];

  int allocVoice();
  float decayTime(int note) const;
  void updateVoices(float dt);
  void releaseVoice(int vi);
  void strike(int vi);
  bool gesture(int note);
  void renderLayers(float dt);
  void renderTest();
  void applyExposure(float dt);
  template <class F>
  void forRouted(const Voice& v, F&& f) {
    for (int k = 0; k < 2; k++)
      if (v.inst[k] < kInstrumentCount && (k == 0 || v.inst[1] != v.inst[0])) f(inst[v.inst[k]]);
  }
};

}  // namespace wv
