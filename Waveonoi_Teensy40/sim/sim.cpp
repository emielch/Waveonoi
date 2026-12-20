// Desktop simulator for the Waveonoi piano animations.
//
// Runs the firmware's engine (../src/engine) on the real LED layout and draws
// the wall as it looks through the curtain. Usage:
//
//   sim map        <out.png>                                    network / cells debug image
//   sim video      <target> <script> <out.mp4> [seconds] [clean] MP4 preview (clean = no HUD)
//   sim sheet      <target> <script> <out.png> <t1,t2,...>      stills at given seconds
//   sim storyboard <target> <script> <out.png> [frames]         stills spread over the script
//   sim analyze    <target> <script> [every]                    timeline: energy, key, scene, light
//   sim bench      <target> <script>                            engine timing only
//   sim export     <script> <out.mid> [seconds]                 save a script (or the demo) as MIDI
//   sim soak       <target> <hours> [fps]                       run the show for hours, statistics per act
//
// <target> auto | a scene name (lanterns, storm, ...) | solo:<instrument> (solo:veins)
//          | party[@palette] (the show) | xmas[@palette] (the Christmas show)
//          | act:<name>[@palette] (one act of either)
//          | tour[:seconds] | xmastour[:seconds] (every act of the show in turn, 14 s each)
// <script> single | chord | run | pedal | hold | standby | idle | visit | demo | path/to/file.mid
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/engine/Engine.h"
#include "../src/wallLayout.h"
#include "Smf.h"

using namespace wv;

static Engine engine;
static constexpr float S = 2.f;  // image pixels per wall unit
static constexpr int M = 24;     // margin
static constexpr int KB = 40;    // keyboard strip
static constexpr int HUD = 30;   // info strip above the wall
static bool hud = true;

// ------------------------------------------------------------------ images

struct Image {
  int w = 0, h = 0;
  std::vector<float> px;  // linear RGB
  Image() {}
  Image(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 3, 0.f) {}
  void add(int x, int y, float r, float g, float b) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    float* p = &px[((size_t)y * w + x) * 3];
    p[0] += r;
    p[1] += g;
    p[2] += b;
  }
  void set(int x, int y, float r, float g, float b) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    float* p = &px[((size_t)y * w + x) * 3];
    p[0] = r;
    p[1] = g;
    p[2] = b;
  }
  void rect(int x0, int y0, int x1, int y1, float r, float g, float b) {
    for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++) set(x, y, r, g, b);
  }
  void line(float x0, float y0, float x1, float y1, float r, float g, float b) {
    int n = (int)(std::max(fabsf(x1 - x0), fabsf(y1 - y0))) + 1;
    for (int k = 0; k <= n; k++) {
      float t = (float)k / n;
      set((int)(x0 + (x1 - x0) * t), (int)(y0 + (y1 - y0) * t), r, g, b);
    }
  }
  void dot(float cx, float cy, int rad, float r, float g, float b) {
    for (int y = -rad; y <= rad; y++)
      for (int x = -rad; x <= rad; x++)
        if (x * x + y * y <= rad * rad) set((int)cx + x, (int)cy + y, r, g, b);
  }
  std::vector<unsigned char> srgb() const {
    std::vector<unsigned char> out((size_t)w * h * 3);
    for (size_t k = 0; k < out.size(); k++) {
      float y = std::min(1.f, std::max(0.f, px[k]));
      float s = y <= 0.0031308f ? 12.92f * y : 1.055f * powf(y, 1.f / 2.4f) - 0.055f;
      out[k] = (unsigned char)(s * 255.f + 0.5f);
    }
    return out;
  }
};

static bool writePng(const Image& img, const std::string& path, float scale = 1.f) {
  std::string ppm = path + ".ppm";
  FILE* f = fopen(ppm.c_str(), "wb");
  if (!f) return false;
  fprintf(f, "P6\n%d %d\n255\n", img.w, img.h);
  auto b = img.srgb();
  fwrite(b.data(), 1, b.size(), f);
  fclose(f);
  char cmd[1024];
  snprintf(cmd, sizeof cmd, "ffmpeg -y -loglevel error -i '%s' -vf scale=iw*%.3f:-1:flags=area '%s'",
           ppm.c_str(), scale, path.c_str());
  int rc = system(cmd);
  remove(ppm.c_str());
  return rc == 0;
}

static float wallX(float u) { return M + u * S; }
static float wallY(float v) { return M + HUD + (engine.map.vMax - v) * S; }
static int imgW() { return (int)(engine.map.uMax * S) + 2 * M; }
static int imgH() { return (int)(engine.map.vMax * S) + 2 * M + KB + HUD; }

static float byteToLinear(uint8_t b) {
  float L = b / 2.55f;
  return L > 8.f ? powf((L + 16.f) / 116.f, 3.f) : L / 903.3f;
}

// The wall as seen through the curtain: a sharp LED core plus a soft glow.
static void drawWall(Image& img) {
  const WallMap& m = engine.map;
  Image halo(img.w / 2 + 1, img.h / 2 + 1);
  std::fill(img.px.begin(), img.px.end(), 0.0025f);
  for (int i = 0; i < m.n; i++) {
    uint8_t r8, g8, b8;
    engine.pixel(i, r8, g8, b8);
    float r = byteToLinear(r8), g = byteToLinear(g8), b = byteToLinear(b8);
    float cx = wallX(m.u[i]), cy = wallY(m.v[i]);
    if (r + g + b < 1e-5f) {
      img.add((int)cx, (int)cy, 0.006f, 0.006f, 0.006f);
      continue;
    }
    for (int y = -5; y <= 5; y++)
      for (int x = -5; x <= 5; x++) {
        float k = expf(-(x * x + y * y) / (2.f * 2.4f * 2.4f)) * 0.9f;
        img.add((int)cx + x, (int)cy + y, r * k, g * k, b * k);
      }
    float hx = cx * 0.5f, hy = cy * 0.5f;
    for (int y = -16; y <= 16; y++)
      for (int x = -16; x <= 16; x++) {
        float k = expf(-(x * x + y * y) / (2.f * 6.5f * 6.5f)) * 0.075f;
        halo.add((int)hx + x, (int)hy + y, r * k, g * k, b * k);
      }
  }
  for (int y = 0; y < img.h; y++)
    for (int x = 0; x < img.w; x++) {
      float fx = x * 0.5f, fy = y * 0.5f;
      int x0 = (int)fx, y0 = (int)fy;
      float tx = fx - x0, ty = fy - y0;
      for (int c = 0; c < 3; c++) {
        auto H = [&](int xx, int yy) {
          xx = std::min(xx, halo.w - 1);
          yy = std::min(yy, halo.h - 1);
          return halo.px[((size_t)yy * halo.w + xx) * 3 + c];
        };
        float v = (H(x0, y0) * (1 - tx) + H(x0 + 1, y0) * tx) * (1 - ty) +
                  (H(x0, y0 + 1) * (1 - tx) + H(x0 + 1, y0 + 1) * tx) * ty;
        img.px[((size_t)y * img.w + x) * 3 + c] += v;
      }
    }
}

// The piano under the wall, at the calibrated key positions.
static void drawKeyboard(Image& img) {
  static const bool black[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
  int y0 = img.h - KB + 10, y1 = img.h - 6;
  float kw = (engine.keyU(108) - engine.keyU(21)) / 51.f * S;
  img.rect((int)(wallX(engine.keyU(21)) - kw), y0 - 3, (int)(wallX(engine.keyU(108)) + kw), y1 + 3,
           0.01f, 0.01f, 0.01f);
  for (int pass = 0; pass < 2; pass++)
    for (int n = 21; n <= 108; n++) {
      if (black[n % 12] != (pass == 1)) continue;
      RGBf c = pass ? RGBf{0.004f, 0.004f, 0.004f} : RGBf{0.5f, 0.5f, 0.5f};
      for (int k = 0; k < kMaxVoices; k++) {
        const Voice& v = engine.voices[k];
        if (v.alive() && v.held && v.note == n) c = whiten(v.color, 0.2f);
      }
      float x = wallX(engine.keyU(n));
      float w = pass ? kw * 0.32f : kw * 0.45f;
      img.rect((int)(x - w), y0, (int)(x + w), pass ? (y0 + y1) / 2 : y1, c.r, c.g, c.b);
    }
  if (engine.pedalDown) img.dot(M + 10, (y0 + y1) / 2, 4, 0.6f, 0.6f, 0.6f);
}


// ------------------------------------------------------------------ HUD

// 3x5 pixel font: 15 bits per glyph, rows top to bottom.
static uint16_t glyph(char c) {
  static const struct {
    char c;
    const char* bits;
  } kFont[] = {
      {'0', "111101101101111"}, {'1', "010110010010111"}, {'2', "111001111100111"}, {'3', "111001111001111"},
      {'4', "101101111001001"}, {'5', "111100111001111"}, {'6', "111100111101111"}, {'7', "111001010010010"},
      {'8', "111101111101111"}, {'9', "111101111001111"}, {'A', "010101111101101"}, {'B', "110101110101110"},
      {'C', "011100100100011"}, {'D', "110101101101110"}, {'E', "111100110100111"}, {'F', "111100110100100"},
      {'G', "011100101101011"}, {'H', "101101111101101"}, {'I', "111010010010111"}, {'J', "001001001101010"},
      {'K', "101101110101101"}, {'L', "100100100100111"}, {'M', "101111111101101"}, {'N', "110101101101101"},
      {'O', "010101101101010"}, {'P', "110101110100100"}, {'Q', "010101101110011"}, {'R', "110101110101101"},
      {'S', "011100010001110"}, {'T', "111010010010010"}, {'U', "101101101101111"}, {'V', "101101101101010"},
      {'W', "101101111111101"}, {'X', "101101010101101"}, {'Y', "101101010010010"}, {'Z', "111001010100111"},
      {'.', "000000000000010"}, {':', "000010000010000"}, {'-', "000000111000000"}, {'/', "001001010100100"},
      {'%', "101001010100101"}, {'(', "010100100100010"}, {')', "010001001001010"}, {',', "000000000010100"},
      {'>', "100010001010100"}, {'+', "000010111010000"}, {'#', "101111101111101"},
  };
  if (c >= 'a' && c <= 'z') c = (char)(c - 32);
  for (const auto& g : kFont)
    if (g.c == c) {
      uint16_t v = 0;
      for (int k = 0; k < 15; k++) v = (uint16_t)(v << 1 | (g.bits[k] == '1'));
      return v;
    }
  return 0;
}

static int text(Image& img, int x, int y, const char* s, float r = 0.55f, float g = 0.55f, float b = 0.55f) {
  for (; *s; s++, x += 8) {
    uint16_t v = glyph(*s);
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if (v & (1 << (14 - row * 3 - col))) img.rect(x + col * 2, y + row * 2, x + col * 2 + 2, y + row * 2 + 2, r, g, b);
  }
  return x;
}

static void bar(Image& img, int x, int y, const char* label, float v, RGBf c) {
  x = text(img, x, y, label) + 4;
  img.rect(x, y + 2, x + 60, y + 8, 0.02f, 0.02f, 0.02f);
  img.rect(x, y + 2, x + (int)(60 * std::min(1.f, std::max(0.f, v))), y + 8, c.r, c.g, c.b);
}

static const char* kPcNames[12] = {"C", "C#", "D", "EB", "E", "F", "F#", "G", "AB", "A", "BB", "B"};

static std::string keyName() {
  const Listener& L = engine.listener;
  if (L.key < 0) return "KEY ?";
  return std::string(kPcNames[L.key]) + (L.minor ? " MINOR" : " MAJOR");
}

static std::string sceneLabel() {
  if (engine.show.level > 0.5f)
    return std::string("SHOW: ") + Show::actName(engine.show.act()) + " / " + Show::paletteName(engine.show.palette());
  if (engine.standby.level > 0.5f) return std::string("DREAM: ") + Standby::movementName(engine.standby.movement);
  int solo = engine.director.soloInst();
  if (solo >= 0) return std::string("SOLO ") + engine.instrumentName(solo);
  std::string s = engine.sceneName(engine.director.current());
  return s + (engine.director.locked() >= 0 ? " (LOCKED)" : "");
}

static void drawHud(Image& img, double t) {
  const Listener& L = engine.listener;
  char buf[64];
  int x = text(img, 8, 6, sceneLabel().c_str(), 0.8f, 0.8f, 0.8f) + 16;
  RGBf fam = engine.palette.shade(0.f, 0.f);
  img.rect(x, 6, x + 10, 16, fam.r, fam.g, fam.b);
  x = text(img, x + 16, 6, keyName().c_str()) + 16;
  snprintf(buf, sizeof buf, "%d:%04.1f", (int)(t / 60), fmod(t, 60.0));
  text(img, img.w - 8 - 8 * (int)strlen(buf), 6, buf);
  bar(img, 8, 18, "ENERGY", L.energy, RGBf{0.8f, 0.5f, 0.1f});
  bar(img, 150, 18, "TENSION", L.tension, RGBf{0.7f, 0.1f, 0.3f});
  bar(img, 300, 18, "EXPOSURE", engine.exposure, RGBf{0.3f, 0.3f, 0.3f});
  snprintf(buf, sizeof buf, "%.1f NOTES/S", L.density);
  text(img, 460, 18, buf);
}

static void drawFrame(Image& img, double t) {
  drawWall(img);
  drawKeyboard(img);
  if (hud) drawHud(img, t);
}

// ------------------------------------------------------------------ scripts

static std::vector<MidiEvent> events;
static double scriptLen = 6;
static bool scriptDemo = false;
static bool scriptIdle = false;  // start in standby

static void note(double t, int n, int vel, double dur) {
  events.push_back({t, 0x90, n, vel});
  events.push_back({t + dur, 0x80, n, 0});
}
static void pedal(double t, bool down) { events.push_back({t, 0xB0, 64, down ? 127 : 0}); }

static bool loadScript(const std::string& s) {
  events.clear();
  scriptDemo = false;
  scriptIdle = false;
  if (s == "single") {  // the extremes and the middle, then soft vs hard
    note(0.2, 21, 100, 0.8);
    note(1.6, 60, 100, 0.8);
    note(3.0, 108, 100, 0.8);
    note(4.4, 60, 30, 0.5);
    note(5.6, 60, 127, 0.5);
    scriptLen = 8;
  } else if (s == "chord") {  // consonant chord with pedal, then a cluster
    pedal(0.0, true);
    for (int n : {48, 52, 55, 60, 64}) note(0.2, n, 90, 2.5);
    pedal(3.0, false);
    for (int n : {60, 61, 62}) note(3.5, n, 85, 1.5);
    scriptLen = 6;
  } else if (s == "run") {  // two octaves of C major up and down
    const int sc[] = {0, 2, 4, 5, 7, 9, 11};
    int k = 0;
    for (int i = 0; i <= 14; i++, k++) note(0.2 + k * 0.1, 60 + 12 * (i / 7) + sc[i % 7], 80, 0.09);
    for (int i = 13; i >= 0; i--, k++) note(0.2 + k * 0.1, 60 + 12 * (i / 7) + sc[i % 7], 80, 0.09);
    scriptLen = 5;
  } else if (s == "pedal") {  // arpeggios piling up under the pedal, then release
    pedal(0.0, true);
    const int arp[] = {45, 52, 57, 60, 64, 69, 72, 76};
    for (int k = 0; k < 48; k++) note(0.2 + k * 0.125, arp[k % 8] + (k / 16) * 2, 60 + (k % 8) * 6, 0.12);
    pedal(6.6, false);
    scriptLen = 9;
  } else if (s == "hold") {  // held keys: one per register, then a held chord
    note(0.2, 76, 100, 3.0);
    note(4.0, 40, 100, 3.0);
    pedal(7.5, true);
    for (int n : {57, 60, 64, 69}) note(7.6, n, 90, 3.5);
    pedal(11.5, false);
    scriptLen = 14;
  } else if (s == "standby") {  // nobody plays for five minutes, then one key
    note(300.0, 60, 70, 0.5);
    scriptLen = 304;
    scriptIdle = true;
  } else if (s == "idle") {  // nobody plays at all
    scriptLen = 600;
    scriptIdle = true;
  } else if (s == "visit") {  // nobody plays, then someone tries a few notes and walks off again
    const int tune[] = {60, 64, 67, 72, 67, 64, 60};
    for (int k = 0; k < 7; k++) note(10.0 + k * 0.45, tune[k], 60 + 6 * k, 0.4);
    for (int n : {48, 55, 64}) note(13.4, n, 80, 1.6);
    scriptLen = 60;
    scriptIdle = true;
  } else if (s == "demo") {
    scriptDemo = true;
    scriptLen = 180;
  } else {
    std::string err;
    if (!readSmf(s, events, err)) {
      fprintf(stderr, "%s\n", err.c_str());
      return false;
    }
    scriptLen = events.empty() ? 1 : events.back().t + 3;
  }
  std::stable_sort(events.begin(), events.end(),
                   [](const MidiEvent& a, const MidiEvent& b) { return a.t < b.t; });
  return true;
}

static void dispatch(const MidiEvent& e) {
  if (e.type == 0x90) engine.noteOn(e.a, e.b);
  if (e.type == 0x80) engine.noteOff(e.a);
  if (e.type == 0xB0 && e.a == 64) engine.sustain(e.b >= 64);
  // (soft/sostenuto pedal in recordings is the pianist's, not a scene switch)
  if (e.type == 0xC0) engine.programChange(e.a);
}

// ------------------------------------------------------------------ export

static double gNow = 0;  // simulation time of the step being rendered
static std::vector<MidiEvent> recorded;
static void recordTap(void*, uint8_t s, uint8_t a, uint8_t b) { recorded.push_back({gNow, s, a, b}); }

static bool writeSmf(const std::string& path, std::vector<MidiEvent> ev) {
  std::stable_sort(ev.begin(), ev.end(), [](const MidiEvent& a, const MidiEvent& b) { return a.t < b.t; });
  std::vector<unsigned char> trk = {0x00, 0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20};  // 120 bpm
  long last = 0;
  for (const MidiEvent& e : ev) {
    long tick = std::lround(e.t * 960.0), d = tick - last;  // 480 ticks per beat at 120 bpm
    last = tick;
    unsigned char v[4];
    int n = 0;
    v[n++] = d & 0x7F;
    while (d >>= 7) v[n++] = 0x80 | (d & 0x7F);
    while (n) trk.push_back(v[--n]);
    trk.push_back((unsigned char)e.type);
    trk.push_back((unsigned char)e.a);
    trk.push_back((unsigned char)e.b);
  }
  for (unsigned char c : {0x00, 0xFF, 0x2F, 0x00}) trk.push_back(c);
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const unsigned char hdr[] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0, 'M', 'T', 'r', 'k'};
  fwrite(hdr, 1, sizeof hdr, f);
  size_t len = trk.size();
  const unsigned char l[] = {(unsigned char)(len >> 24), (unsigned char)(len >> 16), (unsigned char)(len >> 8),
                             (unsigned char)len};
  fwrite(l, 1, 4, f);
  fwrite(trk.data(), 1, len, f);
  fclose(f);
  return true;
}

// ------------------------------------------------------------------ running

static uint32_t hostMicros() {
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// Visual activity, measured on every engine frame while analyzing: how much
// the perceived brightness changes (L* units per second, averaged over LEDs)
// and how many LEDs are visibly lit.
static bool measureMotion = false;
static std::vector<float> prevL;
static double motionSum = 0, litSum = 0;
static long motionFrames = 0;
static void motionStep(double dt) {
  const WallMap& m = engine.map;
  if (prevL.size() != (size_t)m.n) prevL.assign(m.n, 0.f);
  double d = 0;
  int lit = 0;
  for (int i = 0; i < m.n; i++) {
    uint8_t r, g, b;
    engine.pixel(i, r, g, b);
    float L = std::max(r, std::max(g, b)) / 2.55f;  // the LED library's L* scale
    d += fabsf(L - prevL[i]);
    prevL[i] = L;
    lit += L > 15.f;
  }
  motionSum += d / m.n / dt;
  litSum += (double)lit / m.n;
  motionFrames++;
}

static double tourSeconds = 0;  // > 0: the show's acts in order, this long each, each with another palette
static bool tourXmas = false;   // the Christmas acts and palettes instead of the party's

// Step k of the tour: every act of the programme in turn, and a palette of that programme.
static void tourStep(int k) {
  std::vector<int> acts, pals;
  for (int a = 0; a < Show::actCount(); a++)
    if (Show::actXmas(a) == tourXmas) acts.push_back(a);
  for (int p = 0; p < Show::paletteCount(); p++)
    if (Show::paletteXmas(p) == tourXmas) pals.push_back(p);
  int a = acts[k % acts.size()];
  if (engine.show.locked() == a) return;
  engine.show.lock(engine, a);
  engine.show.lockPalette(pals[k * (pals.size() % 5 ? 5 : 2) % pals.size()]);
}

struct Runner {
  double t = 0;
  size_t next = 0;
  double sumMs = 0, maxMs = 0, maxAt = 0;
  long steps = 0;
  uint32_t worst[kTimers] = {0};  // per-part microseconds in the slowest frame
  uint32_t total[kTimers] = {0};
  static constexpr double kStep = 1.0 / 120.0;  // engine runs at 120 fps
  void advanceTo(double target) {
    while (t + kStep <= target + 1e-9) {
      while (next < events.size() && events[next].t <= t) dispatch(events[next++]);
      if (tourSeconds > 0) tourStep((int)(t / tourSeconds));
      gNow = t;
      uint32_t before[kTimers];
      memcpy(before, engine.timers, sizeof before);
      auto a = std::chrono::steady_clock::now();
      engine.render((float)kStep);
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
      sumMs += ms;
      for (int k = 0; k < kTimers; k++) total[k] += engine.timers[k] - before[k];
      if (measureMotion) motionStep(kStep);
      if (ms > maxMs) {
        maxMs = ms;
        maxAt = t;
        for (int k = 0; k < kTimers; k++) worst[k] = engine.timers[k] - before[k];
      }
      steps++;
      t += kStep;
    }
  }
  void report() const {
    fprintf(stderr, "engine: %ld frames, avg %.3f ms, max %.3f ms at %.1f s (host)\n", steps,
            sumMs / std::max(1L, steps), maxMs, maxAt);
    fprintf(stderr, "  part          avg us  worst-frame us\n");
    for (int k = 0; k < kTimers; k++)
      if (total[k] || worst[k])
        fprintf(stderr, "  %-13s %6.1f  %6u\n", engine.timerName(k), (double)total[k] / std::max(1L, steps), worst[k]);
  }
};

static std::string lower(std::string n) {
  std::transform(n.begin(), n.end(), n.begin(), ::tolower);
  return n;
}

static std::string squash(std::string n) {  // lower case, letters and digits only
  n = lower(n);
  n.erase(std::remove_if(n.begin(), n.end(), [](char c) { return !isalnum((unsigned char)c); }), n.end());
  return n;
}

// party[@palette] | xmas[@palette] | act:<name>[@palette] | tour[:seconds] | xmastour[:seconds]:
// the show or its Christmas programme, one act, or all acts of a programme in order
static bool applyShowTarget(std::string t) {
  if (t.rfind("tour", 0) == 0 || t.rfind("xmastour", 0) == 0) {
    size_t colon = t.find(':');
    tourSeconds = colon != std::string::npos ? atof(t.c_str() + colon + 1) : 14.0;
    tourXmas = t[0] == 'x';
    engine.settings.party = 1;
    engine.settings.xmas = tourXmas;
    return tourSeconds > 0;
  }
  size_t at = t.find('@');
  if (at != std::string::npos) {
    std::string pal = squash(t.substr(at + 1));
    int found = -1;
    for (int p = 0; p < Show::paletteCount(); p++)
      if (squash(Show::paletteName(p)).rfind(pal, 0) == 0) found = p;
    if (found < 0) return false;
    engine.show.lockPalette(found);
    t = t.substr(0, at);
  }
  if (t.rfind("act:", 0) == 0) {
    std::string n = squash(t.substr(4));
    int found = -1;
    for (int a = 0; a < Show::actCount(); a++)
      if (squash(Show::actName(a)).rfind(n, 0) == 0) found = a;
    if (found < 0) return false;
    engine.show.lock(engine, found);
    engine.settings.xmas = Show::actXmas(found);
  } else if (t == "xmas") {
    engine.settings.xmas = 1;
  } else if (t != "party") {
    return false;
  }
  engine.settings.party = 1;
  return true;
}

// auto | <scene> | solo:<instrument> | party | xmas | act:<name> | tour | xmastour; returns false if unknown
static bool applyTarget(const std::string& t) {
  for (const char* show : {"party", "xmas", "act:", "tour"})
    if (t.rfind(show, 0) == 0) return applyShowTarget(t);
  if (t == "auto") {
    engine.setScene(0);
    engine.setSolo(-1);
    return true;
  }
  if (t.rfind("solo:", 0) == 0) {
    std::string n = t.substr(5);
    for (int i = 0; i < kInstrumentCount; i++)
      if (lower(engine.instrumentName(i)).rfind(n, 0) == 0) {
        engine.setSolo(i);
        return true;
      }
    return false;
  }
  for (int s = 0; s < engine.sceneCount(); s++)
    if (lower(engine.sceneName(s)).rfind(t, 0) == 0) {
      engine.setScene(s + 1);
      return true;
    }
  return false;
}

static void startRun() {
  for (int k = 0; k < 20; k++) engine.render(0.05f);  // let the confirmation flash pass
  engine.sinceNote = scriptIdle ? 1e6f : 0.f;          // standby only when the script asks for it
  if (scriptDemo) engine.demo.start(7);
}

// ------------------------------------------------------------------ map view

static void hueRgb(float h, float& r, float& g, float& b) {
  RGBf c = hueColor(h);
  r = c.r;
  g = c.g;
  b = c.b;
}

static int cmdMap(const std::string& out) {
  const WallMap& m = engine.map;
  Image img(imgW(), imgH());
  // cells, tinted (outside regions darkest)
  const float res = 1.f;
  for (float v = res / 2; v < m.vMax; v += res)
    for (float u = res / 2; u < m.uMax; u += res) {
      int c = m.cellAt(u, v);
      if (c < 0) continue;
      float r, g, b;
      hueRgb((c + 1) * 0.618034f, r, g, b);
      float k = m.cells[c].outside ? 0.01f : (m.cells[c].border ? 0.03f : 0.06f);
      for (int dy = 0; dy < (int)(res * S); dy++)
        for (int dx = 0; dx < (int)(res * S); dx++)
          img.set((int)(wallX(u - res / 2) + dx), (int)(wallY(v + res / 2) + dy), r * k, g * k, b * k);
    }
  // links: strip links grey, junction joins yellow
  int joins = 0, links = 0;
  for (int a = 0; a < m.n; a++)
    for (int k = 0; k < m.deg[a]; k++) {
      int b = m.nbr[a][k];
      if (b < a) continue;
      links++;
      bool chain = m.deg[a] < 3 || m.deg[b] < 3;
      if (!chain) joins++;
      float c = chain ? 0.05f : 1.f;
      img.line(wallX(m.u[a]), wallY(m.v[a]), wallX(m.u[b]), wallY(m.v[b]), c, chain ? c : 0.8f, chain ? c : 0.f);
    }
  // edges coloured by id, junctions white, dead ends red
  for (int i = 0; i < m.n; i++) {
    float r = 1, g = 1, b = 1;
    int rad = 1;
    if (m.deg[i] >= 3) {
      rad = 3;
    } else if (m.deg[i] <= 1) {
      r = 1, g = 0.1f, b = 0.1f;
      rad = 3;
    } else if (m.edgeOf[i] >= 0) {
      hueRgb(m.edgeOf[i] * 0.381966f, r, g, b);
    }
    img.dot(wallX(m.u[i]), wallY(m.v[i]), rad, r, g, b);
  }
  // cell centroids
  for (int c = 0; c < m.cellCount; c++) img.dot(wallX(m.cells[c].cu), wallY(m.cells[c].cv), 2, 0.3f, 0.3f, 0.3f);
  drawKeyboard(img);

  int degs[6] = {0};
  for (int i = 0; i < m.n; i++) degs[std::min<int>(m.deg[i], 5)]++;
  int border = 0, outside = 0;
  for (int c = 0; c < m.cellCount; c++) {
    border += m.cells[c].border;
    outside += m.cells[c].outside;
  }
  float minLen = 1e9f, maxLen = 0, sumLen = 0;
  for (int e = 0; e < m.edgeCount; e++) {
    minLen = std::min(minLen, m.edges[e].len);
    maxLen = std::max(maxLen, m.edges[e].len);
    sumLen += m.edges[e].len;
  }
  printf("leds %d  size %.0f x %.0f  links %d (junction joins %d)\n", m.n, m.uMax, m.vMax, links, joins);
  printf("degree: 0:%d 1:%d 2:%d 3:%d 4+:%d\n", degs[0], degs[1], degs[2], degs[3], degs[4] + degs[5]);
  printf("edges %d  len min %.1f avg %.1f max %.1f\n", m.edgeCount, minLen, sumLen / std::max(1, m.edgeCount), maxLen);
  printf("cells %d (border %d, outside %d)\n", m.cellCount, border, outside);
  return writePng(img, out) ? 0 : 1;
}

// ------------------------------------------------------------------ analysis

struct Sample {
  double t;
  float energy, density, tension, exposure, light, spread, motion, lit;
  int scene, tier, key;
};

// Average light (max channel, linear, after exposure) and the spread of
// hues over the lit LEDs (circular standard deviation, degrees).
static void measure(float& light, float& spread) {
  const WallMap& m = engine.map;
  double sum = 0, sx = 0, sy = 0, sw = 0;
  for (int i = 0; i < m.n; i++) {
    uint8_t r8, g8, b8;
    engine.pixel(i, r8, g8, b8);
    float r = byteToLinear(r8), g = byteToLinear(g8), b = byteToLinear(b8);
    float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    sum += mx;
    if (mx < 0.02f || mx - mn < 0.15f * mx) continue;  // dark or nearly white: no hue
    float h;
    float d = mx - mn;
    if (mx == r)
      h = fmodf((g - b) / d, 6.f);
    else if (mx == g)
      h = (b - r) / d + 2.f;
    else
      h = (r - g) / d + 4.f;
    h *= 3.14159265f / 3.f;
    sx += mx * cos(h);
    sy += mx * sin(h);
    sw += mx;
  }
  light = (float)(sum / m.n);
  double R = sw > 0 ? sqrt(sx * sx + sy * sy) / sw : 1.0;
  spread = (float)(sqrt(-2.0 * log(std::max(R, 1e-6))) * 180.0 / 3.14159265);
}

static int cmdAnalyze(double every) {
  Runner run;
  std::vector<Sample> samples;
  uint32_t lastChanges = engine.sceneChanges;
  int lastScene = engine.director.current();
  printf("    time  notes/s energy tier  scene         key       tension expo  light  hue-spread  loud  vel-range  motion lit%%\n");
  measureMotion = true;
  for (double t = every; t <= scriptLen; t += every) {
    motionSum = litSum = 0;
    motionFrames = 0;
    run.advanceTo(t);
    Sample s;
    s.t = t;
    s.energy = engine.listener.energy;
    s.density = engine.listener.density;
    s.tension = engine.listener.tension;
    s.exposure = engine.exposure;
    s.scene = engine.director.current();
    s.tier = engine.director.tier();
    s.key = engine.listener.key;
    measure(s.light, s.spread);
    s.motion = motionFrames ? (float)(motionSum / motionFrames) : 0.f;
    s.lit = motionFrames ? (float)(100.0 * litSum / motionFrames) : 0.f;
    samples.push_back(s);
    static const char* tiers[] = {"calm", "med ", "int "};
    printf("%4d:%04.1f  %5.1f   %5.2f  %s  %-12s  %-9s  %5.2f  %4.2f  %5.3f  %5.1f       %4.2f  %3.0f-%3.0f   %5.1f  %4.1f\n",
           (int)(t / 60), fmod(t, 60.0), s.density, s.energy, tiers[s.tier], sceneLabel().substr(0, 12).c_str(),
           keyName().c_str(), s.tension, s.exposure, s.light, s.spread, engine.listener.loudness,
           engine.listener.vLo, engine.listener.vHi, s.motion, s.lit);
    if (engine.sceneChanges != lastChanges || s.scene != lastScene) {
      printf("          >> scene %s (%s)\n", engine.sceneName(s.scene), engine.director.lastReason());
      lastChanges = engine.sceneChanges;
      lastScene = s.scene;
    }
  }
  // Summary: does the light follow the music, and does colour stay coherent?
  double n = (double)samples.size(), me = 0, ml = 0;
  for (auto& s : samples) {
    me += s.energy;
    ml += s.light;
  }
  me /= n;
  ml /= n;
  double cov = 0, ve = 0, vl = 0, spread = 0, ns = 0, tierT[3] = {0, 0, 0}, tierL[3] = {0, 0, 0};
  for (auto& s : samples) {
    cov += (s.energy - me) * (s.light - ml);
    ve += (s.energy - me) * (s.energy - me);
    vl += (s.light - ml) * (s.light - ml);
    if (s.light > 0.005f) {
      spread += s.spread;
      ns++;
    }
    tierT[s.tier] += every;
    tierL[s.tier] += s.light;
  }
  printf("\nscene changes: %u   energy/light correlation: %.2f   mean hue spread: %.1f deg\n",
         engine.sceneChanges, cov / sqrt(std::max(ve * vl, 1e-12)), ns ? spread / ns : 0.0);
  double tierM[3] = {0, 0, 0}, tierLit[3] = {0, 0, 0};
  for (auto& s : samples) {
    tierM[s.tier] += s.motion;
    tierLit[s.tier] += s.lit;
  }
  const char* tn[] = {"calm", "medium", "intense"};
  for (int k = 0; k < 3; k++)
    if (tierT[k] > 0) {
      double n = tierT[k] / every;
      printf("  %-8s %5.0f s   mean light %.3f   motion %5.1f   lit %4.1f%%\n", tn[k], tierT[k], tierL[k] / n,
             tierM[k] / n, tierLit[k] / n);
    }
  run.report();
  return 0;
}

// ------------------------------------------------------------------ soak

// Runs the show for hours of wall time and reports, per act: how long it
// played, how bright and how lively it was, and anything that went wrong
// (a dark wall, a frozen picture, numbers that are not numbers).
static int cmdSoak(double hours, double fps) {
  struct Stat {
    double secs = 0, light = 0, lit = 0, motion = 0, expo = 0, spread = 0, minLight = 1e9, maxLight = 0, us = 0, maxUs = 0;
    long dark = 0, still = 0, limited = 0, frames = 0, plays = 0;
  };
  std::vector<Stat> stat(Show::actCount());
  std::vector<double> palSecs(Show::paletteCount(), 0.0);
  const WallMap& m = engine.map;
  std::vector<float> prev(m.n, 0.f);
  loadScript("idle");
  startRun();
  const double dt = 1.0 / fps;
  long total = (long)(hours * 3600.0 * fps), bad = 0, handovers = 0;
  int lastAct = -1;
  uint32_t rs = 12345;
  for (long f = 0; f < total; f++) {
    // a frame time that wobbles like the real thing
    rs = rs * 1664525u + 1013904223u;
    float step = (float)(dt * (0.7 + 0.6 * ((rs >> 8) & 0xFFFF) / 65535.0));
    uint32_t before = engine.timers[kTimeShow];
    engine.render(step);
    double us = engine.timers[kTimeShow] - before;
    int a = engine.show.act();
    if (a < 0) continue;
    Stat& st = stat[a];
    if (a != lastAct) {
      st.plays++;
      handovers++;
      lastAct = a;
    }
    double sum = 0, change = 0;
    int lit = 0;
    bool nan = false;
    for (int i = 0; i < m.n; i++) {
      const RGBf& c = engine.frame.px[i];
      if (!std::isfinite(c.r) || !std::isfinite(c.g) || !std::isfinite(c.b) || c.r < -1e-4f || c.g < -1e-4f || c.b < -1e-4f) nan = true;
      uint8_t r, g, b;
      engine.pixel(i, r, g, b);
      float L = std::max(r, std::max(g, b)) / 2.55f;
      change += fabsf(L - prev[i]);
      prev[i] = L;
      lit += L > 15.f;
      sum += std::max(c.r, std::max(c.g, c.b));
    }
    if (nan && bad++ < 5) fprintf(stderr, "bad numbers at %.1f s in %s\n", f * dt, Show::actName(a));
    double light = sum / m.n, motion = change / m.n / step;
    st.secs += step;
    st.frames++;
    st.light += light;
    st.lit += (double)lit / m.n;
    st.motion += motion;
    st.expo += engine.exposure;
    st.minLight = std::min(st.minLight, light);
    st.maxLight = std::max(st.maxLight, light);
    st.us += us;
    st.maxUs = std::max(st.maxUs, us);
    st.dark += light < 0.01;
    st.still += motion < 1.0;
    st.limited += engine.exposure < 0.9f;
    palSecs[engine.show.palette()] += step;
    if (f % (long)(fps * 20) == 0) {  // hue spread, now and then
      float l, sp;
      measure(l, sp);
      st.spread += sp;
    }
  }
  printf("%.1f hours at ~%.0f fps: %ld act changes, %ld frames with bad numbers\n\n", hours, fps, handovers, bad);
  printf("act        plays   min   light  (min   max)   lit%%  motion  hue-spread  expo  limited%%  dark%%  still%%   us/frame (max)\n");
  for (int a = 0; a < Show::actCount(); a++) {
    const Stat& st = stat[a];
    if (!st.frames) {  // (the other programme's acts are not expected to)
      if (Show::actXmas(a) == (engine.settings.xmas != 0)) printf("%-10s never played\n", Show::actName(a));
      continue;
    }
    double n = (double)st.frames, spreadN = std::max(1.0, st.secs / 20.0);
    printf("%-10s %4ld  %5.1f   %5.3f  (%5.3f %5.3f)  %4.0f  %6.1f    %5.0f      %4.2f   %5.1f    %5.1f   %5.1f    %6.0f (%.0f)\n",
           Show::actName(a), st.plays, st.secs / 60, st.light / n, st.minLight, st.maxLight, 100 * st.lit / n, st.motion / n,
           st.spread / spreadN, st.expo / n, 100.0 * st.limited / n, 100.0 * st.dark / n, 100.0 * st.still / n, st.us / n, st.maxUs);
  }
  printf("\npalettes (minutes):");
  for (int p = 0; p < Show::paletteCount(); p++) printf("  %s %.0f", Show::paletteName(p), palSecs[p] / 60);
  printf("\n");
  return bad ? 1 : 0;
}

// ------------------------------------------------------------------ main

int main(int argc, char** argv) {
  if (argc < 3) {
    fprintf(stderr,
            "usage:\n  sim map <out.png>\n  sim video <target> <script> <out.mp4> [seconds] [clean]\n"
            "  sim sheet <target> <script> <out.png> <t1,t2,...>\n  sim storyboard <target> <script> <out.png> [frames]\n"
            "  sim analyze <target> <script> [every]\n  sim bench <target> <script>\n  sim export <script> <out.mid> [seconds]\n"
            "  sim soak <target> <hours> [fps]\n"
            "targets: auto | solo:<instrument> | party[@palette] | xmas[@palette] | act:<name>[@palette]\n"
            "         | tour[:seconds] | xmastour[:seconds] | scene:");
    for (int k = 0; k < Director::sceneCount(); k++) fprintf(stderr, " %s", Director::scene(k).name);
    for (int x = 0; x < 2; x++) {
      fprintf(stderr, x ? "\nChristmas acts:" : "\nacts:");
      for (int k = 0; k < Show::actCount(); k++)
        if (Show::actXmas(k) == (x != 0)) fprintf(stderr, " %s", Show::actName(k));
      fprintf(stderr, x ? "\nChristmas palettes:" : "\npalettes:");
      for (int k = 0; k < Show::paletteCount(); k++)
        if (Show::paletteXmas(k) == (x != 0)) fprintf(stderr, " %s", Show::paletteName(k));
    }
    fprintf(stderr, "\nscripts: single | chord | run | pedal | hold | standby | idle | visit | demo | file.mid\n");
    return 1;
  }
  Settings s;
  s.setDefaults();
  s.party = 0;  // the show only for the party, xmas, act: and tour targets
  if (const char* seed = getenv("WV_SEED")) engine.rng.s = (uint32_t)strtoul(seed, nullptr, 0) | 1;
  engine.begin(wallData, s);
  engine.clock = hostMicros;
  std::string cmd = argv[1];
  if (cmd == "map") return cmdMap(argv[2]);
  if (argc < 4) return 1;
  if (cmd == "export") {  // sim export <script> <out.mid> [seconds]
    if (!loadScript(argv[2])) return 1;
    if (scriptDemo) {  // record what the demo pianist plays
      double len = argc >= 5 ? atof(argv[4]) : scriptLen;
      engine.demo.setTap(recordTap, nullptr);
      startRun();
      Runner run;
      run.advanceTo(len);
      engine.demo.stop(engine);
      events = recorded;
    }
    if (!writeSmf(argv[3], events)) return 1;
    fprintf(stderr, "wrote %s: %zu events\n", argv[3], events.size());
    return 0;
  }

  if (!applyTarget(lower(argv[2]))) {
    fprintf(stderr, "unknown target %s\n", argv[2]);
    return 1;
  }
  if (cmd == "soak") return cmdSoak(atof(argv[3]), argc >= 5 ? atof(argv[4]) : 120.0);
  if (!loadScript(argv[3])) return 1;
  startRun();
  Runner run;

  if (cmd == "bench") {
    run.advanceTo(scriptLen);
    run.report();
    return 0;
  }
  if (cmd == "analyze") return cmdAnalyze(argc >= 5 ? atof(argv[4]) : 1.0);
  if (cmd == "video" && argc >= 5) {
    double len = argc >= 6 && isdigit((unsigned char)argv[5][0]) ? atof(argv[5]) : scriptLen;
    for (int k = 5; k < argc; k++) hud = hud && std::string(argv[k]) != "clean";
    const int fps = 60;
    Image img(imgW(), imgH());
    char c[1024];
    snprintf(c, sizeof c,
             "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - "
             "-c:v libx264 -pix_fmt yuv420p -crf 18 -preset medium '%s'",
             img.w, img.h, fps, argv[4]);
    FILE* p = popen(c, "w");
    if (!p) return 1;
    for (int f = 0; f < (int)(len * fps); f++) {
      run.advanceTo((double)f / fps);
      drawFrame(img, (double)f / fps);
      auto b = img.srgb();
      fwrite(b.data(), 1, b.size(), p);
    }
    pclose(p);
    run.report();
    return 0;
  }
  if ((cmd == "sheet" && argc >= 6) || cmd == "storyboard") {
    std::vector<double> times;
    if (cmd == "sheet") {
      for (char* tok = strtok(argv[5], ","); tok; tok = strtok(nullptr, ",")) times.push_back(atof(tok));
    } else {
      int n = argc >= 6 ? atoi(argv[5]) : 12;
      for (int k = 0; k < n; k++) times.push_back(scriptLen * (k + 0.5) / n);
    }
    std::sort(times.begin(), times.end());
    int cols = std::min<int>(3, (int)times.size());
    int rows = ((int)times.size() + cols - 1) / cols;
    Image frame(imgW(), imgH());
    Image sheet(frame.w * cols + 4 * (cols - 1), frame.h * rows + 4 * (rows - 1));
    std::fill(sheet.px.begin(), sheet.px.end(), 0.15f);
    for (size_t k = 0; k < times.size(); k++) {
      run.advanceTo(times[k]);
      drawFrame(frame, times[k]);
      int ox = (int)(k % cols) * (frame.w + 4), oy = (int)(k / cols) * (frame.h + 4);
      for (int y = 0; y < frame.h; y++)
        for (int x = 0; x < frame.w; x++) {
          const float* p = &frame.px[((size_t)y * frame.w + x) * 3];
          sheet.set(ox + x, oy + y, p[0], p[1], p[2]);
        }
    }
    run.report();
    return writePng(sheet, argv[4], 0.5f) ? 0 : 1;
  }
  fprintf(stderr, "bad arguments\n");
  return 1;
}
