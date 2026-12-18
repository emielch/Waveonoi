#include "Listener.h"

#include <string.h>

#include "FastMath.h"

namespace wv {

// Krumhansl-Kessler key profiles (tonic first).
static const float kMajor[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
static const float kMinor[12] = {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f};

// Roughness of an interval (semitones mod 12).
static const float kRough[12] = {0.f, 1.f, 0.55f, 0.15f, 0.1f, 0.05f, 0.85f, 0.f, 0.15f, 0.1f, 0.45f, 0.9f};
static const bool kMajorScale[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1};

void Listener::reset() {
  float l = vLo, h = vHi;
  *this = Listener();
  vLo = l;  // the player's range survives a pause
  vHi = h;
  memset(hist, 0, sizeof(hist));
  memset(chordHist, 0, sizeof(chordHist));
  memset(keyScore, 0, sizeof(keyScore));
}

bool Listener::inKey(int pc) const {
  int t = majorTonic();
  if (t < 0) return true;
  int r = ((pc - t) % 12 + 12) % 12;
  if (kMajorScale[r]) return true;
  // harmonic minor: the raised seventh belongs to the key too
  return minor && ((pc - key + 12) % 12) == 11;
}

float Listener::normVel(int velocity) const {
  float rel = (velocity - vLo) / maxf(vHi - vLo, 30.f);
  // absolute scale: mp (~55) 0.3, f (~90) 0.75, ff (110) 1
  float abs = (velocity - 30.f) / 80.f;
  // half relative to the player's range, half absolute: a soft piece stays soft
  return clampf(0.5f * rel + 0.5f * abs, 0.f, 1.25f);
}

NoteInfo Listener::noteOn(int note, int velocity, const Voice* voices) {
  NoteInfo ni;
  ni.vn = normVel(velocity);

  // Track the player's velocity range (10th and 90th percentile).
  const float eta = 0.6f;
  vLo += velocity < vLo ? -eta * 0.9f : eta * 0.1f;
  vHi += velocity > vHi ? eta * 0.9f : -eta * 0.1f;
  vLo = clampf(vLo, 8.f, 90.f);
  vHi = clampf(vHi, vLo + 30.f, 127.f);

  // Notes struck together (a chord) count as one onset for timing.
  int group = 0;
  float groupVn = ni.vn;
  for (int k = 0; k < nRecent; k++)
    if (time - recent[k].t < 0.07f) {
      group++;
      groupVn += recent[k].vn;
    }
  if (group == 0 && sinceOnset < 3.f) ioi += (clampf(sinceOnset, 0.05f, 2.f) - ioi) * 0.15f;

  // Role. Compare with the keys held now and the notes of this strike.
  int lo = 128, hi = -1;
  for (int i = 0; i < kMaxVoices; i++) {
    const Voice& v = voices[i];
    if (!v.alive() || v.ghost || !v.held || v.note == note) continue;
    if (v.note < lo) lo = v.note;
    if (v.note > hi) hi = v.note;
  }
  for (int k = 0; k < nRecent; k++)
    if (time - recent[k].t < 0.07f) {
      if (recent[k].note < lo) lo = recent[k].note;
      if (recent[k].note > hi) hi = recent[k].note;
    }
  bool top = note >= hi;
  if (top) topAvg += (note - topAvg) * 0.2f;
  if (note < 40 || (note < 55 && note <= lo))
    ni.role = kBass;
  else if (top && note >= 55 && note >= topAvg - 5.f)
    ni.role = kLead;
  else
    ni.role = kInner;

  // Accent: clearly louder than the recent playing, or a big loud chord.
  ni.accent = false;
  if (time - lastAccent > 0.35f) {
    if (ni.vn > loudness + 0.22f && ni.vn > 0.55f) ni.accent = true;
    if (group + 1 >= 4 && groupVn / (group + 1) > 0.6f) ni.accent = true;
    if (ni.accent) {
      lastAccent = time;
      accent = true;
    }
  }
  // all notes count: a singing melody over soft accompaniment is voicing, not forte
  loudness += (ni.vn - loudness) * 0.08f;
  ni.outOfKey = !inKey(note % 12);

  // soft notes and accompaniment add little to the activity
  act += (0.1f + 0.9f * ni.vn * ni.vn) * (ni.role == kInner ? 0.5f : 1.f);
  onsets += 1.f;
  float w = 0.4f + 0.6f * ni.vn;
  hist[note % 12] += w * (ni.role == kBass ? 1.6f : 1.f);
  chordHist[note % 12] += w * (ni.role == kBass ? 1.8f : 1.f);
  runNotes++;
  sinceOnset = 0.f;

  if (nRecent == 12) {
    for (int k = 1; k < 12; k++) recent[k - 1] = recent[k];
    nRecent--;
  }
  recent[nRecent++] = Recent{time, (uint8_t)note, ni.vn};
  return ni;
}

void Listener::pedal(bool down) {
  if (down) {
    // Re-pedalling after a held harmony usually marks a new bar or chord.
    if (pedalHeld > 1.5f && time - pedalUpAt < 0.6f) softPhrase = true;
    pedalDownAt = time;
  } else {
    pedalHeld = time - pedalDownAt;
    pedalUpAt = time;
  }
}

void Listener::evalKey() {
  float sum = 0.f;
  for (int k = 0; k < 12; k++) sum += hist[k];
  if (sum < 4.f) return;  // not enough music yet
  float mean = sum / 12.f, var = 0.f;
  for (int k = 0; k < 12; k++) var += (hist[k] - mean) * (hist[k] - mean);
  if (var < 1e-6f) return;
  float best = -2.f;
  int bk = 0;
  bool bm = false;
  for (int m = 0; m < 2; m++) {
    const float* prof = m ? kMinor : kMajor;
    float pm = 0.f;
    for (int k = 0; k < 12; k++) pm += prof[k];
    pm /= 12.f;
    float pv = 0.f;
    for (int k = 0; k < 12; k++) pv += (prof[k] - pm) * (prof[k] - pm);
    for (int t = 0; t < 12; t++) {
      float c = 0.f;
      for (int k = 0; k < 12; k++) c += (hist[(t + k) % 12] - mean) * (prof[k] - pm);
      c /= sqrtf(var * pv);
      keyScore[m * 12 + t] = c;
      if (c > best) {
        best = c;
        bk = t;
        bm = m;
      }
    }
  }
  if (key < 0) {
    key = bk;
    minor = bm;
    keyConf = best;
    keyChange = true;
    return;
  }
  float curScore = keyScore[(minor ? 12 : 0) + key];
  keyConf = curScore;
  if (bk == key && bm == minor) {
    candKey = -1;
    return;
  }
  // Relative major/minor share their notes: switch only on clear evidence.
  float margin = ((bk + (bm ? 3 : 0)) % 12 == (key + (minor ? 3 : 0)) % 12) ? 0.15f : 0.08f;
  if (best - curScore < margin) {
    candKey = -1;
    return;
  }
  if (candKey != bk || candMinor != bm) {
    candKey = bk;
    candMinor = bm;
    candTime = 0.f;
    return;
  }
  candTime += 0.25f;
  if (candTime >= 4.f) {
    key = bk;
    minor = bm;
    keyConf = best;
    keyChange = true;
    candKey = -1;
  }
}

void Listener::evalChord(const Voice* voices) {
  // Strongest triad in the last moments, the bass counting extra.
  int lowest = 128;
  for (int i = 0; i < kMaxVoices; i++) {
    const Voice& v = voices[i];
    if (v.alive() && !v.ghost && v.relAge < 0.f && v.note < lowest) lowest = v.note;
  }
  float h[12];
  float total = 0.f;
  for (int k = 0; k < 12; k++) {
    h[k] = chordHist[k];
    total += h[k];
  }
  if (lowest < 128) h[lowest % 12] += 0.5f;
  if (total < 0.3f) return;
  float best = 0.f;
  int root = -1;
  bool mnr = false;
  for (int r = 0; r < 12; r++)
    for (int m = 0; m < 2; m++) {
      float s = h[r] + h[(r + (m ? 3 : 4)) % 12] + 0.8f * h[(r + 7) % 12];
      if (s > best) {
        best = s;
        root = r;
        mnr = m;
      }
    }
  chordRoot = root;
  chordMinor = mnr;
}

void Listener::update(float dt, const Voice* voices) {
  time += dt;
  sinceOnset += dt;
  act *= fexp(-dt / 1.2f);
  onsets *= fexp(-dt / 2.f);
  density = onsets / 2.f;
  if (sinceOnset > 1.5f) loudness *= fexp(-dt / 5.f);

  // Energy: how much is happening, how loud, how much sound is ringing.
  float sus = 0.f;
  for (int i = 0; i < kMaxVoices; i++) {
    const Voice& v = voices[i];
    if (!v.alive() || v.ghost) continue;
    sus += v.env * (0.3f + 0.7f * v.vn);
    // pitch classes that keep sounding count for the key and chord too
    if (v.relAge < 0.f) {
      hist[v.note % 12] += v.env * dt * 0.5f;
      chordHist[v.note % 12] += v.env * dt * 0.8f;
    }
  }
  float activity = clampf(log2f(1.f + act) / log2f(17.f), 0.f, 1.f);
  float loud = clampf(loudness, 0.f, 1.f);
  rawEnergy = clampf(0.47f * activity + 0.47f * loud * sqrtf(loud) + 0.06f * minf(1.f, sus / 4.f), 0.f, 1.f);
  float tau = rawEnergy > energy ? 2.f : 6.f;
  energy += (rawEnergy - energy) * (1.f - fexp(-dt / tau));

  float kd = fexp(-dt / 18.f), cd = fexp(-dt / 0.7f);
  for (int k = 0; k < 12; k++) {
    hist[k] *= kd;
    chordHist[k] *= cd;
  }
  keyEval += dt;
  if (keyEval >= 0.25f) {
    keyEval = 0.f;
    evalKey();
  }
  chordEval += dt;
  if (chordEval >= 0.1f) {
    chordEval = 0.f;
    evalChord(voices);
  }

  // Harmony: chord root on the circle of fifths, relative to the key
  // (minor chords sit with their relative major).
  float target = 0.f;
  int t = majorTonic();
  if (t >= 0 && chordRoot >= 0) {
    int r = chordMinor ? (chordRoot + 3) % 12 : chordRoot;
    int f = (((r - t) % 12 + 12) % 12) * 7 % 12;
    target = (float)(f > 6 ? f - 12 : f);
  }
  harmony += (target - harmony) * (1.f - fexp(-dt / 0.5f));

  // Tension: rough intervals between sounding notes, notes outside the key.
  float rough = 0.f, rw = 0.f, out = 0.f, ow = 0.f;
  for (int a = 0; a < kMaxVoices; a++) {
    const Voice& va = voices[a];
    if (!va.alive() || va.ghost || va.env < 0.05f) continue;
    ow += va.env;
    if (!inKey(va.note % 12)) out += va.env;
    for (int b = a + 1; b < kMaxVoices; b++) {
      const Voice& vb = voices[b];
      if (!vb.alive() || vb.ghost || vb.env < 0.05f) continue;
      int iv = va.note > vb.note ? va.note - vb.note : vb.note - va.note;
      float w = va.env * vb.env * (iv < 12 ? 1.f : 0.5f);  // close intervals rub more
      rough += w * kRough[iv % 12];
      rw += w;
    }
  }
  float tr = 0.6f * (rw > 0.f ? rough / rw : 0.f) + 0.4f * (ow > 0.f ? out / ow : 0.f);
  tension += (tr - tension) * (1.f - fexp(-dt / 0.4f));

  // A pause after a passage ends a phrase.
  if (runNotes >= 5 && sinceOnset > maxf(0.6f, 2.8f * ioi)) {
    phrase = true;
    runNotes = 0;
  }
}

}  // namespace wv
