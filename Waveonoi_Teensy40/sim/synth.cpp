// Small piano synthesizer, no dependencies.
//
//   synth                          raw MIDI bytes on stdin -> sound (PipeWire pw-cat, or aplay)
//   synth --render in.mid out.wav  render a MIDI file to a WAV file
//
// Modal model: every note is a sum of string partials with piano-like
// inharmonicity, a hammer-position comb, velocity-dependent brightness,
// two-stage decay (prompt sound + aftersound), two slightly detuned strings
// on the lowest partials, a short hammer thump, dampers (none on the top
// octaves, as on a real piano), sustain pedal, and a small stereo reverb.
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Smf.h"

static constexpr int SR = 48000;
static constexpr int BLOCK = 128;
static constexpr int MAXP = 24;
static constexpr int MAXV = 96;
static constexpr float PI = 3.14159265f;

struct Partial {
  float c, s, cw, sw;      // oscillator state and rotation
  float aFast, aSlow;      // two-stage decay amplitudes
  float dFast, dSlow;      // per-sample decay factors
};

struct Voice {
  bool on = false;
  int note = 0;
  bool held = false, sustained = false;
  bool damping = false;
  float env = 1.f, envMul = 1.f;  // damper envelope
  float panL = 0.7f, panR = 0.7f;
  float noise = 0.f, noiseMul = 0.f, lp = 0.f;
  uint32_t rng = 1;
  int np = 0;
  Partial p[MAXP];
};

static Voice voices[MAXV];
static bool pedal = false;

static float frand(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return (s >> 8) * (1.f / 16777216.f) * 2.f - 1.f;
}

static float loudness(const Voice& v) {
  float a = 0.f;
  for (int k = 0; k < v.np; k++) a += v.p[k].aFast + v.p[k].aSlow;
  return a * v.env + v.noise;
}

static void dampVoice(Voice& v, float tau) {
  v.damping = true;
  v.envMul = std::exp(-1.f / (tau * SR));
}

static void noteOn(int n, int velocity) {
  // A re-struck string loses its old vibration quickly.
  for (auto& v : voices)
    if (v.on && v.note == n) dampVoice(v, 0.05f);
  Voice* v = nullptr;
  for (auto& q : voices)
    if (!q.on) {
      v = &q;
      break;
    }
  if (!v) {
    v = &voices[0];
    for (auto& q : voices)
      if (loudness(q) < loudness(*v)) v = &q;
  }
  float vel = velocity / 127.f;
  float f0 = 440.f * std::pow(2.f, (n - 69) / 12.f);
  float x = std::clamp((n - 21) / 87.f, 0.f, 1.f);
  float B = 0.0003f * std::pow(2.f, (n - 60) / 24.f);    // inharmonicity
  float T = 16.f * std::pow(2.f, -(n - 21) / 16.f);      // aftersound decay, s
  float gain = 0.11f * std::pow(vel, 1.6f) + 0.004f;
  float bright = 2.5f + 14.f * vel * vel;                // harder = more partials
  float hammer = 1.f / 8.3f;                             // hammer strikes near 1/8 of the string

  *v = Voice();
  v->on = true;
  v->note = n;
  v->held = true;
  v->rng = 0x9E3779B9u * (n + 1) + velocity;
  float pan = 0.3f + 0.4f * x;  // bass left, treble right
  v->panL = std::sqrt(1.f - pan);
  v->panR = std::sqrt(pan);
  v->noise = 0.03f * vel * vel;
  v->noiseMul = std::exp(-1.f / (0.004f * SR));

  for (int k = 1; k <= 18 && v->np < MAXP; k++) {
    float fk = k * f0 * std::sqrt(1.f + B * k * k);
    if (fk > 16000.f) break;
    float a = gain / std::pow((float)k, 1.1f) * std::exp(-(k - 1) / bright) *
              (0.25f + 0.75f * std::fabs(std::sin(PI * k * hammer)));
    float tau = T / (1.f + 0.3f * (k - 1));
    int strings = k <= 3 ? 2 : 1;
    for (int s = 0; s < strings && v->np < MAXP; s++) {
      float f = strings == 2 ? fk * (s ? 1.0006f : 0.9994f) : fk;
      float w = 2.f * PI * f / SR;
      Partial& p = v->p[v->np++];
      p.c = 1.f;
      p.s = 0.f;
      p.cw = std::cos(w);
      p.sw = std::sin(w);
      float amp = a / strings;
      p.aFast = 0.65f * amp;
      p.aSlow = 0.35f * amp;
      p.dFast = std::exp(-1.f / ((0.08f * tau + 0.04f) * SR));
      p.dSlow = std::exp(-1.f / (tau * SR));
    }
  }
}

static float damperTau(int n) { return 0.06f + 0.25f * std::clamp((60 - n) / 39.f, 0.f, 1.f); }

static void release(Voice& v) {
  if (v.note < 89) dampVoice(v, damperTau(v.note));  // the top octaves have no dampers
}

static void noteOff(int n) {
  for (auto& v : voices)
    if (v.on && v.note == n && v.held && !v.damping) {
      v.held = false;
      if (pedal)
        v.sustained = true;
      else
        release(v);
    }
}

static void sustain(bool down) {
  pedal = down;
  if (down) return;
  for (auto& v : voices)
    if (v.on && v.sustained) {
      v.sustained = false;
      release(v);
    }
}

static void midi(int status, int d1, int d2) {
  int t = status & 0xF0;
  if (t == 0x90 && d2 > 0) noteOn(d1, d2);
  if (t == 0x80 || (t == 0x90 && d2 == 0)) noteOff(d1);
  if (t == 0xB0 && d1 == 64) sustain(d2 >= 64);
  if (t == 0xB0 && (d1 == 120 || d1 == 123)) {
    sustain(false);
    for (auto& v : voices)
      if (v.on) dampVoice(v, d1 == 120 ? 0.01f : 0.1f);
  }
}

// ---------------------------------------------------------------- reverb

struct Comb {
  std::vector<float> buf;
  int i = 0;
  float store = 0.f;
  explicit Comb(int n) : buf(n, 0.f) {}
  float run(float x, float fb, float damp) {
    float y = buf[i];
    store = y * (1.f - damp) + store * damp;
    buf[i] = x + store * fb;
    if (++i == (int)buf.size()) i = 0;
    return y;
  }
};
struct Allpass {
  std::vector<float> buf;
  int i = 0;
  explicit Allpass(int n) : buf(n, 0.f) {}
  float run(float x) {
    float b = buf[i];
    buf[i] = x + b * 0.5f;
    if (++i == (int)buf.size()) i = 0;
    return b - x;
  }
};
struct Reverb {
  Comb cl[4] = {Comb(1695), Comb(1760), Comb(1623), Comb(1548)};
  Comb cr[4] = {Comb(1720), Comb(1785), Comb(1648), Comb(1573)};
  Allpass al[2] = {Allpass(605), Allpass(480)};
  Allpass ar[2] = {Allpass(630), Allpass(505)};
  void run(float in, float& l, float& r) {
    float x = in * 0.015f, yl = 0.f, yr = 0.f;
    for (int k = 0; k < 4; k++) {
      yl += cl[k].run(x, 0.82f, 0.3f);
      yr += cr[k].run(x, 0.82f, 0.3f);
    }
    for (auto& a : al) yl = a.run(yl);
    for (auto& a : ar) yr = a.run(yr);
    l = yl;
    r = yr;
  }
};
static Reverb reverb;

// ---------------------------------------------------------------- render

static void renderBlock(int16_t* out) {
  static float L[BLOCK], R[BLOCK], vb[BLOCK];
  std::fill(L, L + BLOCK, 0.f);
  std::fill(R, R + BLOCK, 0.f);
  for (auto& v : voices) {
    if (!v.on) continue;
    std::fill(vb, vb + BLOCK, 0.f);
    for (int k = 0; k < v.np; k++) {
      Partial& p = v.p[k];
      float c = p.c, s = p.s, af = p.aFast, as = p.aSlow;
      for (int i = 0; i < BLOCK; i++) {
        float c2 = c * p.cw - s * p.sw;
        s = c * p.sw + s * p.cw;
        c = c2;
        vb[i] += s * (af + as);
        af *= p.dFast;
        as *= p.dSlow;
      }
      float g = 1.5f - 0.5f * (c * c + s * s);  // keep the oscillator on the unit circle
      p.c = c * g;
      p.s = s * g;
      p.aFast = af;
      p.aSlow = as;
    }
    for (int i = 0; i < BLOCK; i++) {
      float n = 0.f;
      if (v.noise > 1e-5f) {
        v.lp += 0.25f * (frand(v.rng) - v.lp);  // dull thump, not hiss
        n = v.lp * v.noise;
        v.noise *= v.noiseMul;
      }
      float y = (vb[i] + n) * v.env;
      if (v.damping) v.env *= v.envMul;
      L[i] += y * v.panL;
      R[i] += y * v.panR;
    }
    if (loudness(v) < 2e-5f || v.env < 1e-4f) v.on = false;
  }
  for (int i = 0; i < BLOCK; i++) {
    float rl, rr;
    reverb.run(L[i] + R[i], rl, rr);
    float l = std::tanh((L[i] + rl) * 2.6f), r = std::tanh((R[i] + rr) * 2.6f);
    out[2 * i] = (int16_t)(l * 32000.f);
    out[2 * i + 1] = (int16_t)(r * 32000.f);
  }
}

// ---------------------------------------------------------------- modes

static int renderFile(const char* in, const char* outPath) {
  std::vector<MidiEvent> ev;
  std::string err;
  if (!readSmf(in, ev, err)) {
    fprintf(stderr, "%s\n", err.c_str());
    return 1;
  }
  double len = ev.empty() ? 1.0 : ev.back().t + 4.0;
  long frames = (long)(len * SR / BLOCK + 1) * BLOCK;
  FILE* f = fopen(outPath, "wb");
  if (!f) return 1;
  auto u32 = [&](uint32_t x) { fwrite(&x, 4, 1, f); };
  auto u16 = [&](uint16_t x) { fwrite(&x, 2, 1, f); };
  fwrite("RIFF", 1, 4, f);
  u32(36 + frames * 4);
  fwrite("WAVEfmt ", 1, 8, f);
  u32(16);
  u16(1);
  u16(2);
  u32(SR);
  u32(SR * 4);
  u16(4);
  u16(16);
  fwrite("data", 1, 4, f);
  u32(frames * 4);
  size_t next = 0;
  int16_t buf[BLOCK * 2];
  int peak = 0;
  for (long pos = 0; pos < frames; pos += BLOCK) {
    double t = (double)pos / SR;
    while (next < ev.size() && ev[next].t <= t) {
      midi(ev[next].type, ev[next].a, ev[next].b);
      next++;
    }
    renderBlock(buf);
    for (int i = 0; i < BLOCK * 2; i++) peak = std::max(peak, std::abs((int)buf[i]));
    fwrite(buf, 2, BLOCK * 2, f);
  }
  fclose(f);
  fprintf(stderr, "wrote %s: %.1f s, peak %.0f%%\n", outPath, (double)frames / SR, peak / 327.67);
  return 0;
}

static int realtime() {
  FILE* p = popen("pw-cat --playback --raw --rate 48000 --channels 2 --format s16 --latency 10ms - 2>/dev/null", "w");
  if (!p) p = popen("aplay -q -t raw -f S16_LE -r 48000 -c 2 --buffer-time=20000 - 2>/dev/null", "w");
  if (!p) {
    fprintf(stderr, "synth: no audio output (pw-cat or aplay)\n");
    return 1;
  }
  int out = fileno(p);
#ifdef F_SETPIPE_SZ
  fcntl(out, F_SETPIPE_SZ, 4096);  // keep the queue (and the latency) short
#endif
  fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
  int status = 0, data[2], nd = 0;
  int16_t buf[BLOCK * 2];
  for (;;) {
    unsigned char in[256];
    for (;;) {
      ssize_t n = read(0, in, sizeof in);
      if (n == 0) {  // the piano app closed: finish
        pclose(p);
        return 0;
      }
      if (n < 0) break;
      for (ssize_t k = 0; k < n; k++) {
        int b = in[k];
        if (b >= 0xF8) continue;
        if (b & 0x80) {
          status = b < 0xF0 ? b : 0;
          nd = 0;
          continue;
        }
        if (!status) continue;
        data[nd++] = b;
        int need = ((status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0) ? 1 : 2;
        if (nd == need) {
          midi(status, data[0], need == 2 ? data[1] : 0);
          nd = 0;
        }
      }
    }
    renderBlock(buf);
    const char* q = (const char*)buf;
    size_t left = sizeof buf;
    while (left) {
      ssize_t w = write(out, q, left);
      if (w <= 0) return 1;
      q += w;
      left -= (size_t)w;
    }
  }
}

int main(int argc, char** argv) {
  if (argc == 4 && std::string(argv[1]) == "--render") return renderFile(argv[2], argv[3]);
  if (argc != 1) {
    fprintf(stderr, "usage: synth                          (MIDI on stdin -> speakers)\n"
                    "       synth --render in.mid out.wav\n");
    return 1;
  }
  return realtime();
}
