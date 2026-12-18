#!/usr/bin/env python3
"""Write test MIDI files for the wall (no dependencies).

    python3 sim/make_test_midi.py          -> sim/midi/keys.mid, sim/midi/playing.mid
    aplaymidi -p "Teensy MIDI" sim/midi/keys.mid

keys.mid          calibration: A0, middle C and C8 held 3 s each, then every
                  white key from bottom to top. Use it with the `cal` console command.
playing.mid       single notes soft/hard, chords with pedal, a cluster, fast runs
                  and pedalled arpeggios: exercises every animation.
neoclassical.mid  3 minutes of repeating arpeggios that slowly build up and fade
                  (the Einaudi kind of piece)
popjazz.mid       2 minutes of seventh chords comped with a melody on top, some
                  swing, a louder chorus
"""
import random
import math
import os
import struct

TPQ = 480  # ticks per quarter note; tempo 120 bpm -> 960 ticks per second


def vlq(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append(0x80 | (n & 0x7F))
        n >>= 7
    return bytes(reversed(out))


def write(path, events):
    """events: list of (seconds, bytes)"""
    events = sorted(events, key=lambda e: (e[0], e[1][0] & 0xF0 != 0x80))
    track, last = b"", 0
    for t, msg in events:
        tick = int(round(t * 960))
        track += vlq(tick - last) + msg
        last = tick
    track += b"\x00\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, TPQ))
        f.write(b"MTrk" + struct.pack(">I", len(track)) + track)


def note(ev, t, n, vel, dur):
    ev.append((t, bytes([0x90, n, vel])))
    ev.append((t + dur, bytes([0x80, n, 0])))


def pedal(ev, t, down):
    ev.append((t, bytes([0xB0, 64, 127 if down else 0])))


def keys():
    ev = []
    for i, n in enumerate((21, 60, 108)):
        note(ev, 0.5 + i * 3.5, n, 100, 3.0)
    white = [n for n in range(21, 109) if n % 12 in (0, 2, 4, 5, 7, 9, 11)]
    t = 11.5
    for n in white:
        note(ev, t, n, 90, 0.4)
        t += 0.25
    for n in (21, 60, 108):
        note(ev, t + 1, n, 100, 3.0)
    return ev


def playing():
    ev = []
    t = 0.5
    for n, v in ((21, 100), (60, 100), (108, 100), (60, 30), (60, 127)):  # single notes
        note(ev, t, n, v, 0.8)
        t += 1.5
    t += 1
    pedal(ev, t, True)  # consonant chord, pedalled
    for n in (48, 52, 55, 60, 64):
        note(ev, t, n, 90, 2.5)
    pedal(ev, t + 3.5, False)
    t += 4.5
    for n in (60, 61, 62):  # dissonant cluster
        note(ev, t, n, 85, 2.0)
    t += 3.5
    scale = [0, 2, 4, 5, 7, 9, 11]  # C major runs up and down
    run = [60 + 12 * (i // 7) + scale[i % 7] for i in range(15)]
    for n in run + run[-2::-1]:
        note(ev, t, n, 80, 0.09)
        t += 0.1
    t += 1.5
    pedal(ev, t, True)  # arpeggios piling up under the pedal
    arp = [45, 52, 57, 60, 64, 69, 72, 76]
    for k in range(48):
        note(ev, t + k * 0.125, arp[k % 8] + (k // 16) * 2, 60 + (k % 8) * 6, 0.12)
    pedal(ev, t + 6.4, False)
    t += 8.5
    for k, chord in enumerate(((57, 60, 64), (53, 57, 60), (48, 52, 55), (55, 59, 62))):  # staccato chords
        for n in chord:
            note(ev, t + k * 0.6, n, 110, 0.15)
    return ev


def neoclassical():
    """i - VI - III - VII in A minor, one bar = 8 eighth notes at 76 bpm.
    Adds layers every 8 bars, peaks around 2:00, then thins out."""
    rnd = random.Random(3)
    ev = []
    chords = [(45, 57, 60, 64), (41, 57, 60, 65), (48, 55, 60, 64), (43, 55, 59, 62)]
    melody = [76, 74, 72, 71, 72, 69, 67, 69]
    eighth = 60 / 76 / 2
    bars = 44
    for b in range(bars):
        t0 = 0.5 + b * 8 * eighth
        bass, *tones = chords[b % 4]
        layer = min(b // 8, 3) if b < 36 else max(0, 3 - (b - 36) // 2)
        swell = 0.5 - 0.5 * math.cos(math.pi * min(b, 40) / 40)  # 0 -> 1 -> ~1
        if b >= 36:
            swell *= max(0.2, 1 - (b - 36) / 8)
        vel = lambda base, spread=8: max(1, min(127, int(base + 55 * swell + rnd.randint(-spread, spread))))
        pedal(ev, t0 - 0.02, False)
        pedal(ev, t0, True)
        note(ev, t0, bass, vel(45), 8 * eighth)
        if layer >= 2:
            note(ev, t0, bass - 12, vel(40), 8 * eighth)
        pattern = [tones[0], tones[1], tones[2], tones[1]] * 2
        for k, n in enumerate(pattern):  # the endless arpeggio
            note(ev, t0 + k * eighth, n, vel(35, 5), eighth * 1.5)
            if layer >= 3 and k % 2 == 1:
                note(ev, t0 + k * eighth + eighth / 2, n + 12, vel(38, 5), eighth)
        if layer >= 1:  # a slow melody on top
            m = melody[(b * 2) % len(melody)]
            note(ev, t0, m, vel(55), 4 * eighth)
            note(ev, t0 + 4 * eighth, melody[(b * 2 + 1) % len(melody)], vel(50), 4 * eighth)
    pedal(ev, 0.5 + bars * 8 * eighth + 2, False)
    return ev


def popjazz():
    """ii-V-I-vi in F with seventh chords: comping left hand, melody right
    hand, swung eighths at 104 bpm; the second half is a louder chorus."""
    rnd = random.Random(7)
    ev = []
    chords = [(43, 58, 62, 65), (36, 58, 62, 64), (41, 57, 60, 64), (38, 57, 60, 65)]  # Gm7 C7 Fmaj7 Dm7
    scale = [65, 67, 69, 70, 72, 74, 76, 77]
    beat = 60 / 104
    t = 0.5
    bars = 52
    for b in range(bars):
        chorus = 24 <= b < 44
        loud = 25 if chorus else 0
        bass, *tones = chords[b % 4]
        note(ev, t, bass, 70 + loud + rnd.randint(-5, 5), beat * 1.8)
        note(ev, t + 2 * beat, bass + 7, 60 + loud + rnd.randint(-5, 5), beat * 1.8)
        for hit in ((0, 1.5), (1.66, 0.3), (2.66, 1.2)) if not chorus else ((0, 0.4), (0.66, 0.3), (1.66, 0.3), (2.66, 0.3), (3.33, 0.5)):
            for n in tones:  # comping, swung
                note(ev, t + hit[0] * beat, n, 52 + loud + rnd.randint(-6, 6), hit[1] * beat)
        k = rnd.randint(0, 4)
        for e8 in range(8):  # melody on swung eighths
            if rnd.random() < (0.75 if chorus else 0.5):
                k = max(0, min(len(scale) - 1, k + rnd.choice((-2, -1, 1, 1, 2))))
                swing = (2 / 3 if e8 % 2 else 0) + (e8 // 2)
                note(ev, t + swing * beat, scale[k] + (12 if chorus and rnd.random() < 0.3 else 0),
                     66 + loud + rnd.randint(-8, 10), beat * 0.45)
        t += 4 * beat
    return ev


if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "midi")
    os.makedirs(out, exist_ok=True)
    write(os.path.join(out, "keys.mid"), keys())
    write(os.path.join(out, "playing.mid"), playing())
    write(os.path.join(out, "neoclassical.mid"), neoclassical())
    write(os.path.join(out, "popjazz.mid"), popjazz())
    print("wrote keys.mid, playing.mid, neoclassical.mid and popjazz.mid in", out)
