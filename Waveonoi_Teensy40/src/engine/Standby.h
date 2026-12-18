// Standby "dream": what the wall does while nobody plays. Four slow
// movements take turns, each for a minute or so, dim but always moving:
//   Currents         bands of light flowing along the lines from two sources
//                    that drift from junction to junction
//   Wandering cells  a soft light stepping from cell to neighbouring cell
//   Fireflies        a few long-tailed comets roaming the network
//   Ghost pianist    sparse silent notes, played through a calm instrument
// The first real key ends the dream with one soft wave through the network.
#pragma once
#include "Colors.h"
#include "Config.h"

namespace wv {

class Engine;
struct Frame;

class Standby {
 public:
  static constexpr int kMovements = 4;
  static const char* movementName(int m);

  void reset(Engine& e);
  void update(Engine& e, float dt, bool idle);
  void render(Engine& e, Frame& f, float dt);
  void wake(Engine& e, float u, float v, int note);

  float level = 0.f;  // 0 awake .. 1 dreaming
  int movement = 0;

 private:
  float weight[kMovements] = {0};
  float movT = 0.f, movLen = 70.f;

  struct Source {
    int16_t slot[2];  // field slots: from, to
    int16_t node;
    float blend;  // 0 = from .. 1 = to
    float hopT;
    float hueOff;
  };
  Source src[2];

  float cellLight[kMaxCells];
  int cell = -1, prevCell = -1;
  float cellT = 0.f;

  struct Ghost {
    float off;
    uint8_t note;
  };
  Ghost ghosts[8];
  int nGhost = 0;
  float nextGhost = 0.f;

  int wakeSlot = -1;
  float wakeT = 0.f;
  RGBf wakeCol{0, 0, 0};

  void hop(Engine& e, Source& s);
  void releaseSources(Engine& e);
  void ghostsOff(Engine& e);
  void scheduleGhosts(Engine& e, float dt);
  void renderCurrents(Engine& e, Frame& f, float k);
  void renderCells(Engine& e, Frame& f, float dt, float k);
  void renderWake(Engine& e, Frame& f, float dt);
};

}  // namespace wv
