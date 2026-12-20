#include "Engine.h"

#include <string.h>

#include "FastMath.h"

namespace wv {

// Distance-field cache; doubles as scratch memory while the map is built.
static uint16_t fieldMemory[kFieldSlots * kMaxLeds] WV_BIG;

static constexpr int kLowKey = 21;    // A0
static constexpr int kHighKey = 108;  // C8
static constexpr float kShowLight = 0.28f;  // average light the show may reach before the limiter steps in

void Settings::setDefaults() {
  magic = kMagic;
  // Calibrated on the wall with the RD-150 in front of it.
  keyA0U = 117.f;
  keyC8U = 287.f;
  keyV = 20.f;
  flipU = 0;
  flipV = 0;
  scene = 0;
  pcSwitch = 0;
  brightness = 1.f;
  idleSeconds = 20.f;
  party = 1;
  xmas = 0;
  spare[0] = spare[1] = 0;
  actsOff = 0;
}

bool Settings::upgrade() {
  if (magic == kMagic) return true;
  if (magic != kMagicV1 && magic != kMagicV2) return false;
  if (magic == kMagicV1) {
    // v1 measured u from the first LED, v2 from the panel edge (7 units left of it);
    // v1's "mode" byte becomes "automatic scenes".
    keyA0U += 7.f;
    keyC8U += 7.f;
    scene = 0;
  }
  // v3 added party mode, on by default (and later Christmas mode, in a
  // byte that was zero until then: off)
  party = 1;
  xmas = 0;
  spare[0] = spare[1] = 0;
  actsOff = 0;
  magic = kMagic;
  return true;
}

void Engine::begin(const WallData& w, const Settings& s) {
  settings = s;
  wall = &w;

  // Output curve: linear light -> CIE L* bytes (the LED library undoes L*).
  for (int k = 0; k < 4096; k++) {
    float y = k / 4095.f;
    float L = y > 0.008856f ? 116.f * cbrtf(y) - 16.f : 903.3f * y;
    int b = (int)(L * 2.55f + 0.5f);
    lut[k] = (uint8_t)(b > 255 ? 255 : b);
  }

  Instrument* (*const factories[kInstrumentCount])() = {
      instRipples, instVeins,     instRising,    instSparks,       instLightning,
      instFireflies, instCoral, instHoneycomb, instInterference, instResonance};
  for (int i = 0; i < kInstrumentCount; i++) {
    inst[i] = factories[i]();
    inst[i]->index = (uint8_t)i;
    pres[i] = 0.f;
  }
  memset(timers, 0, sizeof(timers));
  director.lock(settings.scene > 0 ? settings.scene - 1 : -1);
  rebuildMap();
}

void Engine::rebuildMap() {
  for (int i = 0; i < kMaxVoices; i++) voices[i] = Voice();
  memset(keyDown, 0, sizeof(keyDown));
  memset(swallowed, 0, sizeof(swallowed));
  pedalDown = false;
  map.build(*wall, settings.flipU, settings.flipV, fieldMemory, FieldCache::bytes());
  fields.begin(fieldMemory);  // after build: the scratch contents are now garbage
  frame.n = map.n;
  frame.clear();
  listener.reset();
  palette.reset();
  director.reset();
  standby.reset(*this);
  show.reset(*this);
  for (int i = 0; i < kInstrumentCount; i++) inst[i]->reset(*this);
}

void Engine::keysChanged() {
  fields.invalidate();
  for (int i = 0; i < kMaxVoices; i++) {
    voices[i].u = keyU(voices[i].note);
    voices[i].v = settings.keyV;
  }
}

float Engine::keyU(int note) const {
  float t = (note - kLowKey) / (float)(kHighKey - kLowKey);
  return clampf(settings.keyA0U + t * (settings.keyC8U - settings.keyA0U), 0.f, map.uMax);
}

const char* Engine::instrumentName(int i) const {
  return i >= 0 && i < kInstrumentCount ? inst[i]->name() : "?";
}

void Engine::setScene(int s) {
  if (s < 0 || s > sceneCount()) return;
  settings.scene = (uint8_t)s;
  director.lock(s - 1);
  flashT = 0.f;
}

void Engine::setSolo(int i) {
  director.solo(i);
  flashT = 0.f;
}

void Engine::sceneChanged() { sceneChanges++; }

void Engine::setParty(bool on) {
  settings.party = on ? 1 : 0;
  if (on) settings.xmas = 0;  // the party show, not the Christmas one
  flashT = 0.f;
}

void Engine::setXmas(bool on) {
  settings.xmas = on ? 1 : 0;
  flashT = 0.f;
}

void Engine::toggleParty() { setParty(!settings.party || settings.xmas); }

const char* Engine::timerName(int k) const {
  if (k < kInstrumentCount) return instrumentName(k);
  return k == kTimeLayers ? "layers" : (k == kTimeStandby ? "standby" : (k == kTimeShow ? "show" : "exposure"));
}

// ---------------------------------------------------------------- input

static int whiteIndex(int note) {
  static const int8_t k[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};
  int w = k[note % 12];
  return w < 0 ? -1 : (note / 12) * 7 + w;
}

// Hold A0 + B0 and tap a white key: C4 = automatic scenes, D4 = always the
// first scene, E4 the second, ... C8 starts or stops the demo pianist, B7
// switches party mode on or off, A7 the rainbow LED check, G7 Christmas mode.
bool Engine::gesture(int note) {
  if (!keyDown[kLowKey] || !keyDown[kLowKey + 2] || note == kLowKey || note == kLowKey + 2)
    return false;
  if (note == kHighKey) {
    if (demo.active())
      demo.stop(*this);
    else
      demo.start(nextId);
    flashT = 0.f;
    return true;
  }
  if (note == kHighKey - 1) {  // B7
    toggleParty();
    settingsDirty = true;
    return true;
  }
  if (note == kHighKey - 3) {  // A7
    test = test == kTestRainbow ? kTestOff : kTestRainbow;
    return true;
  }
  if (note == kHighKey - 5) {  // G7
    setXmas(!settings.xmas);
    settingsDirty = true;
    return true;
  }
  int w = whiteIndex(note);
  int idx = w - whiteIndex(60);
  if (w < 0 || idx < 0 || idx > sceneCount()) return false;
  setScene(idx);
  settingsDirty = true;
  return true;
}

int Engine::allocVoice() {
  int best = -1;
  float bl = 1e9f;
  for (int i = 0; i < kMaxVoices; i++)
    if (!voices[i].alive()) return i;
  for (int pass = 0; pass < 3 && best < 0; pass++)
    for (int i = 0; i < kMaxVoices; i++) {
      const Voice& v = voices[i];
      bool ok = pass == 0 ? v.ghost : (pass == 1 ? !v.held : true);
      if (ok && v.level < bl) {
        bl = v.level;
        best = i;
      }
    }
  return best;
}

void Engine::strike(int vi) {
  Voice& v = voices[vi];
  for (int k = 0; k < 2; k++) {
    uint8_t id = v.inst[k];
    if (id == kSwell) swell = minf(1.5f, swell + 0.7f * v.power);
    if (id == kFlash && v.power > sky) {
      sky = v.power;
      skyCol = palette.accent();
    }
  }
  forRouted(v, [&](Instrument* in) { in->noteOn(*this, vi); });
}

void Engine::noteOn(int note, int velocity) {
  if (note < 0 || note > 127) return;
  if (velocity <= 0) {
    noteOff(note);
    return;
  }
  // A key that is already down can't be struck again. Pianos with two layered
  // sounds (the RD-150's Dual mode) send every note on two channels: that
  // second copy is ignored here.
  if (keyDown[note] || swallowed[note]) return;
  if (standby.level > 0.02f || show.level > 0.02f) standby.wake(*this, keyU(note), settings.keyV, note);
  if (gesture(note)) {
    swallowed[note] = true;
    sinceNote = 0.f;
    return;
  }
  keyDown[note] = true;
  NoteInfo ni = listener.noteOn(note, velocity, voices);
  director.onNote(*this);
  sinceNote = 0.f;

  // Re-striking a note that still rings: the old voice fades out.
  for (int i = 0; i < kMaxVoices; i++) {
    Voice& v = voices[i];
    if (v.alive() && !v.ghost && v.note == note && v.relAge < 0.f) {
      if (v.held) forRouted(v, [&](Instrument* in) { in->keyUp(*this, i); });
      v.held = v.sustained = false;
      releaseVoice(i);
    }
  }

  int slot = allocVoice();
  Voice& v = voices[slot];
  v = Voice();
  v.id = nextId++;
  if (nextId == 0) nextId = 1;
  v.note = (uint8_t)note;
  v.vel = velocity / 127.f;
  v.vn = ni.vn;
  v.role = ni.role;
  v.accent = ni.accent;
  v.held = true;
  v.u = keyU(note);
  v.v = settings.keyV;

  // Visual weight: louder and more melodic notes count more; when the music
  // gets busy every single note counts less, so a fast passage stays clear.
  float roleGain = v.role == kLead ? 1.f : (v.role == kBass ? 0.85f : 0.55f);
  float busy = 1.f / sqrtf(1.f + listener.density / 5.f);
  float vn = minf(v.vn, 1.2f);
  // ~0.1 for the softest touch, ~0.5 mf, ~0.9 f
  v.power = roleGain * (0.08f + 0.92f * powf(vn, 1.2f)) * (0.45f + 0.55f * busy) * (v.accent ? 1.35f : 1.f);
  // Reach: calm music stays near the piano, intense music fills the wall,
  // and a note that stands out travels further than its neighbours.
  float roleReach = v.role == kInner ? -0.12f : (v.role == kBass ? 0.05f : 0.f);
  v.reach = clampf(0.2f + 0.7f * listener.energy + 0.3f * (v.vn - listener.loudness) + roleReach +
                       (v.accent ? 0.35f : 0.f),
                   0.12f, 1.2f);
  // the contrasting accent colour is kept for dramatic moments
  bool dramatic = v.accent && listener.tension > 0.35f && listener.energy > 0.5f;
  v.color = dramatic ? palette.accent() : palette.note(note, v.role, ni.outOfKey);
  v.env = 1.f;
  v.level = v.power;
  v.pulseT = 0.5f;
  director.route(*this, v);
  strike(slot);
}

void Engine::noteOff(int note) {
  if (note < 0 || note > 127) return;
  if (swallowed[note]) {
    swallowed[note] = false;
    return;
  }
  keyDown[note] = false;
  sinceNote = 0.f;
  for (int i = 0; i < kMaxVoices; i++) {
    Voice& v = voices[i];
    if (!v.alive() || v.ghost || v.note != note || !v.held) continue;
    v.held = false;
    forRouted(v, [&](Instrument* in) { in->keyUp(*this, i); });
    if (pedalDown)
      v.sustained = true;
    else
      releaseVoice(i);
  }
}

void Engine::releaseVoice(int i) {
  voices[i].relAge = 0.f;
  forRouted(voices[i], [&](Instrument* in) { in->release(*this, i); });
}

void Engine::sustain(bool down) {
  if (down == pedalDown) return;
  pedalDown = down;
  sinceNote = 0.f;
  listener.pedal(down);
  for (int i = 0; i < kInstrumentCount; i++) inst[i]->pedal(*this, down);
  if (down) return;
  for (int i = 0; i < kMaxVoices; i++)
    if (voices[i].alive() && voices[i].sustained) {
      voices[i].sustained = false;
      releaseVoice(i);
    }
}

void Engine::control(int cc, int value) {
  if (cc != 66 && cc != 67) return;
  bool d = value >= 64;
  bool& was = ccDown[cc - 66];
  bool pressed = d && !was;
  was = d;
  if (show.level > 0.5f) {  // during the show the pedal moves on to another act
    if (pressed) show.next(*this);
    return;
  }
  if (pressed) {
    director.next(*this);
    flashT = 0.15f;  // a small confirmation flash
  }
  sinceNote = 0.f;
}

void Engine::programChange(int program) {
  if (!settings.pcSwitch) return;
  setScene(program % (sceneCount() + 1));
  settingsDirty = true;
}

void Engine::allNotesOff() {
  for (int n = 0; n < 128; n++)
    if (keyDown[n]) noteOff(n);
  sustain(false);
}

int Engine::ghostOn(int note, float power, uint8_t id) {
  int slot = -1;
  for (int i = 0; i < kMaxVoices && slot < 0; i++)
    if (!voices[i].alive()) slot = i;
  if (slot < 0) return -1;  // never take a voice from a real note
  Voice& v = voices[slot];
  v = Voice();
  v.id = nextId++;
  if (nextId == 0) nextId = 1;
  v.note = (uint8_t)note;
  v.ghost = true;
  v.held = true;
  v.vel = v.vn = power;
  v.role = note < 48 ? kBass : kLead;
  v.power = power;
  v.reach = 0.25f + 0.3f * power;
  v.u = keyU(note);
  v.v = settings.keyV;
  v.color = palette.note(note, v.role, false);
  v.env = 1.f;
  v.level = power;
  v.pulseT = 0.8f;
  v.inst[0] = id;
  strike(slot);
  return slot;
}

void Engine::ghostOff(int note) {
  for (int i = 0; i < kMaxVoices; i++) {
    Voice& v = voices[i];
    if (!v.alive() || !v.ghost || v.note != note || !v.held) continue;
    v.held = false;
    forRouted(v, [&](Instrument* in) { in->keyUp(*this, i); });
    releaseVoice(i);
  }
}

bool Engine::anySounding() const {
  for (int i = 0; i < kMaxVoices; i++)
    if (voices[i].alive() && !voices[i].ghost && voices[i].sounding()) return true;
  return false;
}

// Bass strings ring for many seconds, the top octave for well under one.
float Engine::decayTime(int note) const { return 9.f * fexp2(-(note - kLowKey) / 22.f); }

void Engine::updateVoices(float dt) {
  for (int i = 0; i < kMaxVoices; i++) {
    Voice& v = voices[i];
    if (!v.alive()) continue;
    v.age += dt;
    if (v.relAge >= 0.f) v.relAge += dt;
    float env = fexp(-v.age / decayTime(v.note));
    if (v.relAge >= 0.f) env *= fexp(-v.relAge / 0.15f);
    v.env = env;
    v.level = env * v.power;
    if (v.relAge >= 0.f && (env < 0.004f || v.relAge > 3.f)) {
      v.id = 0;
      continue;
    }
    // A held key keeps the instrument going: pulses, slower in the bass,
    // fading with the string.
    if (v.held) {
      v.pulseT -= dt;
      if (v.pulseT <= 0.f) {
        // calm music: slow, faint pulses; intense music: quick, strong ones
        float E = listener.energy;
        v.pulseT = lerpf(0.8f, 0.35f, clampf((v.note - 30) / 60.f, 0.f, 1.f)) * (2.2f - 1.2f * E);
        if (v.pulses < 255) v.pulses++;
        float k = env * (0.3f + 0.7f * E);
        if (k > 0.03f) forRouted(v, [&](Instrument* in) { in->notePulse(*this, i, k); });
      }
    }
  }
}

// ---------------------------------------------------------------- frame

void Engine::render(float dt) {
  dt = clampf(dt, 0.f, 0.05f);
  time += dt;
  sinceNote += dt;
  flashT += dt;
  fields.newFrame();
  demo.update(*this, dt);
  updateVoices(dt);
  listener.update(dt, voices);
  palette.update(listener, dt);
  director.update(*this, dt);
  for (int i = 0; i < kInstrumentCount; i++) {
    float t = director.uses(i) ? 1.f : 0.f;
    pres[i] += (t - pres[i]) * (1.f - fexp(-dt / (t > pres[i] ? 0.5f : 3.f)));
  }
  bool idle = sinceNote > settings.idleSeconds && !anySounding() && !demo.active() && test == kTestOff;
  bool showTime = settings.party || settings.xmas;
  standby.update(*this, dt, idle && !showTime);
  show.update(*this, dt, idle && showTime, settings.xmas);

  frame.clear();
  if (test != kTestOff) {
    renderTest();
    return;
  }
  uint32_t t0 = clock ? clock() : 0;
  auto lap = [&](int slot) {
    if (!clock) return;
    uint32_t t = clock();
    timers[slot] += t - t0;
    t0 = t;
  };
  renderLayers(dt);
  lap(kTimeLayers);
  for (int i = 0; i < kInstrumentCount; i++) {
    inst[i]->render(*this, frame, dt);
    lap(i);
  }
  standby.render(*this, frame, dt);
  lap(kTimeStandby);
  show.render(*this, frame, dt);
  lap(kTimeShow);
  applyExposure(dt);
  if (flashT < 0.8f) {
    float k = 0.25f * fexp(-flashT / 0.12f);
    for (int i = 0; i < map.n; i++) frame.add(i, RGBf{1.f, 1.f, 1.f}, k);
  }
  lap(kTimeOutput);
}

// Light that belongs to the music as a whole rather than to one note.
void Engine::renderLayers(float dt) {
  pedalGlow += ((pedalDown ? 1.f : 0.f) - pedalGlow) * (1.f - fexp(-dt / 0.8f));
  swell *= fexp(-dt / 2.2f);
  sky *= fexp(-dt / 0.11f);

  // Atmosphere: a very dim wash in the key's colour, rising with the energy
  // and the pedal, strongest near the piano.
  float E = listener.energy;
  float a = (0.0012f + 0.011f * E * E + 0.0015f * pedalGlow) * (1.f - standby.level) * (1.f - show.level) + 0.03f * swell;
  if (a > 0.0005f) {
    RGBf deep = palette.deep();
    float inv = 1.f / map.vMax;
    for (int i = 0; i < map.n; i++) {
      float h = 1.f - map.v[i] * inv;
      float wob = 0.8f + 0.2f * fsin(time * 0.4f + (float)i * 3.883f);
      frame.add(i, deep, a * (0.35f + 0.65f * h * h) * wob);
    }
  }
  // Accent flash over the whole wall.
  if (sky > 0.004f)
    for (int i = 0; i < map.n; i++) frame.add(i, skyCol, sky * 0.09f);

  // Keys: every sounding key glows on the wall right behind it.
  for (int k = 0; k < kMaxVoices; k++) {
    const Voice& v = voices[k];
    if (!v.alive()) continue;
    float I = v.level * (v.held ? 0.5f : 0.3f) * (v.ghost ? 0.5f : 1.f);
    if (I < 0.003f) continue;
    float r = 14.f + 8.f * v.power;
    map.forEachNear(v.u, settings.keyV, r, [&](int i, float d2) {
      float t = 1.f - sqrtf(d2) / r;
      frame.add(i, v.color, I * t * t);
    });
  }
}

// Soft limiter on the wall's overall brightness: dense passages don't wash
// the wall out and dark stays dark. Quiet music may be brighter per note than
// loud music, but never brighter overall.
void Engine::applyExposure(float dt) {
  float sum = 0.f;
  for (int i = 0; i < map.n; i++) {
    const RGBf& c = frame.px[i];
    sum += maxf(c.r, maxf(c.g, c.b));
  }
  meanLight = sum / map.n;
  // The show may be as bright as the loudest music.
  float target = lerpf(0.02f + 0.13f * listener.energy, kShowLight, show.level);
  float want = 1.f;
  if (meanLight > target) want = (target + (meanLight - target) * 0.3f) / meanLight;
  float tau = want < exposure ? 0.06f : 1.2f;
  exposure += (want - exposure) * (1.f - fexp(-dt / tau));
  if (exposure < 0.999f)
    for (int i = 0; i < map.n; i++) frame.px[i] = frame.px[i] * exposure;
}

void Engine::renderTest() {
  const RGBf red{1, 0, 0}, green{0, 1, 0}, blue{0, 0, 1}, white{1, 1, 1};
  if (test == kTestRainbow) {
    // LED check: every LED in the same colour, cycling red -> green -> blue.
    // An LED or segment that doesn't match its neighbours is faulty. Each
    // primary is held 1.5 s, where a dead colour channel shows up dark and
    // swapped channels show the wrong colour; the 2.5 s blends in between
    // pass through yellow, cyan and magenta. 12 s for the whole cycle.
    const RGBf primary[3] = {red, green, blue};
    float p = fmodf(time, 12.f) / 4.f;
    int k = (int)p;
    if (k > 2) k = 2;
    float f = clampf(((p - k) * 4.f - 1.5f) / 2.5f, 0.f, 1.f);
    f = f * f * (3.f - 2.f * f);
    // Same total power all the way round: about what the show peaks at.
    RGBf c = (primary[k] * (1.f - f) + primary[(k + 1) % 3] * f) * 0.4f;
    for (int i = 0; i < map.n; i++) frame.px[i] = c;
    return;
  }
  if (test == kTestOrientation) {
    // red = bottom, green = left, blue = top, white bar sweeps left -> right
    float bar = fractf(time / 3.f) * map.uMax;
    for (int i = 0; i < map.n; i++) {
      float u = map.u[i], v = map.v[i];
      if (v < 18.f) frame.add(i, red, 0.6f);
      if (u < 25.f) frame.add(i, green, 0.6f);
      if (v > map.vMax - 18.f) frame.add(i, blue, 0.6f);
      if (fabsf(u - bar) < 4.f) frame.add(i, white, 0.8f);
    }
    return;
  }
  // Calibration: red = A0, green = middle C, blue = C8, white = keys held now.
  float a0 = keyU(21), c4 = keyU(60), c8 = keyU(108);
  for (int i = 0; i < map.n; i++) {
    float u = map.u[i], v = map.v[i];
    if (fabsf(u - a0) < 2.5f) frame.add(i, red, 0.7f);
    if (fabsf(u - c4) < 2.5f) frame.add(i, green, 0.7f);
    if (fabsf(u - c8) < 2.5f) frame.add(i, blue, 0.7f);
    if (fabsf(v - settings.keyV) < 3.f) frame.add(i, white, 0.12f);
    for (int k = 0; k < kMaxVoices; k++)
      if (voices[k].alive() && !voices[k].ghost && voices[k].held && fabsf(u - voices[k].u) < 2.5f)
        frame.add(i, white, 0.7f);
  }
}

void Engine::pixel(int i, uint8_t& r, uint8_t& g, uint8_t& b) const {
  RGBf c = frame.px[i];
  c.r = maxf(c.r, 0.f);
  c.g = maxf(c.g, 0.f);
  c.b = maxf(c.b, 0.f);
  // Over-bright light keeps its hue and spills towards white.
  float m = maxf(c.r, maxf(c.g, c.b));
  if (m > 1.f) {
    c = c * (1.f / m);
    float w = minf(1.f, (m - 1.f) * 0.35f);
    c.r += (1.f - c.r) * w;
    c.g += (1.f - c.g) * w;
    c.b += (1.f - c.b) * w;
  }
  float k = master * settings.brightness * 4095.f;
  auto q = [&](float x) {
    int idx = (int)(x * k + 0.5f);
    return lut[idx > 4095 ? 4095 : idx];
  };
  r = q(c.r);
  g = q(c.g);
  b = q(c.b);
}

}  // namespace wv
