#!/usr/bin/env python3
"""Virtual piano for the Waveonoi wall: play it with the mouse or the laptop
keyboard, or let it play a song. Notes go to the Teensy over USB (the wall)
and to a small piano synthesizer on the laptop (sound). No extra packages.

    python3 sim/piano.py [/dev/snd/midiCxD0]

Mouse        click or drag over the keys; lower on a key = harder
Keyboard     Z S X D C V G B H N J M , L . ; /   lower octave (Z = C)
             Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P [ = ]   upper octave (Q = C)
Space        sustain pedal (hold)
Left/Right   octave down/up        Up/Down   velocity
Buttons      Auto (the wall follows the music) or always one scene, next
             scene, demo pianist on the wall, all notes off, play the
             showreel song or any MIDI file, sound on/off
"""
import glob
import os
import subprocess
import sys
import time
import tkinter as tk
from tkinter import filedialog

SIM_DIR = os.path.dirname(os.path.abspath(__file__))
SONG = os.path.join(SIM_DIR, "midi", "demo.mid")  # the song from the simulator showreel

LOW, HIGH = 21, 108
BLACK = {1, 3, 6, 8, 10}
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
# Same colours as the wall: pitch classes around the circle of fifths.
FIFTHS_COL = ["#ff2a1a", "#ff6e00", "#ffc200", "#b4ff1a", "#1aff75", "#00eded",
              "#2ba0ff", "#4d3dff", "#a81aff", "#ee00ff", "#ff1ab4", "#ff0a6b"]
# Scenes on the wall: C4 = automatic, D4 = always the first scene, ... (hold A0 + B0)
SCENES = ["Auto", "Lanterns", "Dew", "Garden", "Veins", "Strings", "Ascent",
          "Storm", "Surge", "Fountain"]
SCENE_KEYS = [60, 62, 64, 65, 67, 69, 71, 72, 74, 76]

LOWER = ["z", "s", "x", "d", "c", "v", "g", "b", "h", "n", "j", "m",
         "comma", "l", "period", "semicolon", "slash"]
UPPER = ["q", "2", "w", "3", "e", "r", "5", "t", "6", "y", "7", "u",
         "i", "9", "o", "0", "p", "bracketleft", "equal", "bracketright"]
LABEL = {"comma": ",", "period": ".", "semicolon": ";", "slash": "/",
         "bracketleft": "[", "equal": "=", "bracketright": "]"}


def note_color(n):
    return FIFTHS_COL[(n % 12) * 7 % 12]


def find_teensy():
    for card in sorted(glob.glob("/proc/asound/card[0-9]*")):
        try:
            name = open(os.path.join(card, "id")).read().strip()
            desc = open(os.path.join(card, "midi0")).readline()
        except OSError:
            continue
        if "Teensy" in desc or "Teensy" in name:
            dev = "/dev/snd/midiC%sD0" % card.rsplit("card", 1)[1]
            if os.path.exists(dev):
                return dev
    return None


def read_midi(path):
    """Standard MIDI file -> sorted [(seconds, status, data1, data2)]."""
    d = open(path, "rb").read()
    if d[:4] != b"MThd":
        raise ValueError("not a MIDI file")
    hlen = int.from_bytes(d[4:8], "big")
    ntracks = int.from_bytes(d[10:12], "big")
    division = int.from_bytes(d[12:14], "big")
    if division & 0x8000:
        raise ValueError("SMPTE time division not supported")
    raw, order, p = [], 0, 8 + hlen
    for _ in range(ntracks):
        if p + 8 > len(d):
            break
        tid, length = d[p:p + 4], int.from_bytes(d[p + 4:p + 8], "big")
        p += 8
        end = min(len(d), p + length)
        if tid != b"MTrk":
            p = end
            continue
        q, tick, running = p, 0, 0

        def vlq(q):
            v = 0
            while q < end:
                c = d[q]
                q += 1
                v = (v << 7) | (c & 0x7F)
                if not c & 0x80:
                    break
            return v, q

        while q < end:
            delta, q = vlq(q)
            tick += delta
            st = d[q]
            q += 1
            if st == 0xFF:
                kind = d[q]
                length, q = vlq(q + 1)
                if kind == 0x51 and length == 3:
                    raw.append((tick, order, "tempo", int.from_bytes(d[q:q + 3], "big"), 0))
                    order += 1
                q += length
                if kind == 0x2F:
                    break
                continue
            if st in (0xF0, 0xF7):
                length, q = vlq(q)
                q += length
                continue
            if st & 0x80:
                running = st
                a = d[q]
                q += 1
            else:
                a, st = st, running
            kind = st & 0xF0
            b = 0
            if kind not in (0xC0, 0xD0):
                b = d[q]
                q += 1
            if kind in (0x80, 0x90, 0xB0):
                raw.append((tick, order, kind, a, b))
                order += 1
        p = end
    raw.sort(key=lambda e: (e[0], e[1]))
    out, t, last, spt = [], 0.0, 0, 0.5 / division
    for tick, _, kind, a, b in raw:
        t += (tick - last) * spt
        last = tick
        if kind == "tempo":
            spt = a / 1e6 / division
        else:
            out.append((t, kind, a, b))
    return out


class Synth:
    """The laptop's piano sound: sim/synth reads MIDI on stdin and plays it."""

    def __init__(self):
        self.proc = None
        path = os.path.join(SIM_DIR, "synth")
        if not os.path.exists(path):
            subprocess.run(["make", "-s", "-C", SIM_DIR, "synth"], stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        try:
            self.proc = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                                         stderr=subprocess.DEVNULL)
        except OSError:
            self.proc = None

    def send(self, msg):
        if self.proc is None:
            return
        try:
            self.proc.stdin.write(bytes(msg))
            self.proc.stdin.flush()
        except (BrokenPipeError, OSError):
            self.proc = None

    def close(self):
        if self.proc is not None:
            try:
                self.proc.stdin.close()
                self.proc.wait(timeout=1)
            except Exception:
                self.proc.kill()
            self.proc = None


class Piano:
    def __init__(self, root, device):
        self.root = root
        self.device_arg = device
        self.fd = None
        self.dev = None
        self.base = 48  # lower keyboard row starts at C3
        self.vel = 90
        self.sustain = False
        self.sounding = {}     # note -> number of sources holding it
        self.keys_down = {}    # keysym -> note
        self.release_jobs = {}
        self.mouse_note = None
        self.rects = {}
        self.scene_name = "Auto"
        self.song = None
        self.song_job = None
        self.song_held = {}
        self.synth = Synth()
        self.sound = self.synth.proc is not None

        root.title("Waveonoi piano")
        root.configure(bg="#111")
        bar = tk.Frame(root, bg="#111")
        bar.pack(fill="x", padx=8, pady=(6, 2))
        for i, name in enumerate(SCENES):
            self.button(bar, name if i == 0 else "%d %s" % (i, name), lambda i=i: self.pick_scene(i),
                        "#232" if i == 0 else "#222")
        self.button(bar, "Next scene", self.next_scene, "#223", (12, 2))
        self.button(bar, "Demo on wall", lambda: self.gesture(108), "#223")
        self.button(bar, "All off", self.panic, "#322")

        bar2 = tk.Frame(root, bg="#111")
        bar2.pack(fill="x", padx=8, pady=(2, 6))
        self.button(bar2, "Play song", lambda: self.play_song(SONG), "#232")
        self.button(bar2, "Open MIDI...", self.open_song, "#232")
        self.button(bar2, "Stop", self.stop_song, "#322")
        self.sound_btn = self.button(bar2, "", self.toggle_sound, "#222", (12, 2))
        self.update_sound_btn()

        self.canvas = tk.Canvas(root, height=220, bg="#111", highlightthickness=0)
        self.canvas.pack(fill="both", expand=True, padx=8)
        self.status = tk.Label(root, anchor="w", bg="#111", fg="#aaa", font=("TkFixedFont", 10))
        self.status.pack(fill="x", padx=8, pady=6)

        self.canvas.bind("<Configure>", lambda e: self.draw())
        self.canvas.bind("<ButtonPress-1>", self.mouse_down)
        self.canvas.bind("<B1-Motion>", self.mouse_drag)
        self.canvas.bind("<ButtonRelease-1>", self.mouse_up)
        root.bind("<KeyPress>", self.key_down)
        root.bind("<KeyRelease>", self.key_up)
        root.protocol("WM_DELETE_WINDOW", self.quit)
        root.geometry("1500x370")
        self.connect()
        self.update_status()

    def button(self, parent, text, cmd, bg="#222", padx=2):
        b = tk.Button(parent, text=text, command=cmd, bg=bg, fg="#ddd", activebackground="#444",
                      relief="flat", padx=6)
        b.pack(side="left", padx=padx)
        return b

    def quit(self):
        self.stop_song()
        self.panic()
        self.synth.close()
        self.root.destroy()

    # ------------------------------------------------------------- MIDI out
    def connect(self):
        if self.fd is None:
            dev = self.device_arg or find_teensy()
            if dev:
                try:
                    self.fd = os.open(dev, os.O_WRONLY | os.O_NONBLOCK)
                    self.dev = dev
                except OSError:
                    self.fd = None
        self.update_status()
        self.root.after(2000, self.connect)

    def send(self, *msg, sound=True):
        if sound and self.sound:
            self.synth.send(msg)
        if self.fd is None:
            return
        try:
            os.write(self.fd, bytes(msg))
        except OSError:
            os.close(self.fd)
            self.fd = None
            self.update_status()

    def on(self, n, vel=None):
        if n < LOW or n > HIGH:
            return
        self.sounding[n] = self.sounding.get(n, 0) + 1
        self.send(0x90, n, vel or self.vel)  # a second source re-strikes the key
        self.paint(n)

    def off(self, n):
        if n not in self.sounding:
            return
        self.sounding[n] -= 1
        if self.sounding[n] <= 0:
            del self.sounding[n]
            self.send(0x80, n, 0)
        self.paint(n)

    def set_sustain(self, down):
        if down != self.sustain:
            self.sustain = down
            self.send(0xB0, 64, 127 if down else 0)
            self.update_status()

    def panic(self):
        for n in list(self.sounding):
            self.send(0x80, n, 0)
        self.sounding.clear()
        self.keys_down.clear()
        self.song_held.clear()
        self.set_sustain(False)
        self.send(0xB0, 123, 0)
        self.draw()

    def gesture(self, key):
        """Hold A0 + B0 (very softly) and tap `key`: the wall's own shortcut.
        Only sent to the wall, so the laptop stays quiet."""
        for n in (21, 23):
            self.send(0x90, n, 1, sound=False)
        self.send(0x90, key, 64, sound=False)

        def release():
            for n in (key, 23, 21):
                self.send(0x80, n, 0, sound=False)
        self.root.after(80, release)

    def pick_scene(self, i):
        self.gesture(SCENE_KEYS[i])
        self.scene_name = SCENES[i]
        self.update_status()

    def next_scene(self):
        """Like pressing the soft pedal: the wall moves on to another scene."""
        self.send(0xB0, 67, 127, sound=False)
        self.root.after(80, lambda: self.send(0xB0, 67, 0, sound=False))

    def toggle_sound(self):
        if self.sound:
            self.synth.send((0xB0, 120, 0))  # silence immediately
            self.sound = False
        elif self.synth.proc is not None:
            self.sound = True
        self.update_sound_btn()

    def update_sound_btn(self):
        if self.synth.proc is None:
            self.sound_btn.configure(text="Sound: unavailable", state="disabled")
        else:
            self.sound_btn.configure(text="Sound: on" if self.sound else "Sound: off")

    # ------------------------------------------------------------- songs
    def open_song(self):
        path = filedialog.askopenfilename(title="Play a MIDI file", initialdir=os.path.join(SIM_DIR, "midi"),
                                          filetypes=[("MIDI files", "*.mid *.midi"), ("All files", "*")])
        if path:
            self.play_song(path)

    def play_song(self, path):
        self.stop_song()
        try:
            self.song = read_midi(path)
        except (OSError, ValueError, IndexError) as e:
            self.song = None
            self.status.configure(text="Cannot play %s: %s" % (os.path.basename(path), e))
            return
        if not self.song:
            self.song = None
            return
        self.song_name = os.path.basename(path)
        self.song_len = self.song[-1][0]
        self.song_i = 0
        self.song_t0 = time.monotonic()
        self.song_shown = -1
        self.song_tick()

    def song_tick(self):
        if self.song is None:
            return
        now = time.monotonic() - self.song_t0
        while self.song_i < len(self.song) and self.song[self.song_i][0] <= now:
            _, kind, a, b = self.song[self.song_i]
            self.song_i += 1
            if kind == 0x90 and b > 0:
                self.song_held[a] = self.song_held.get(a, 0) + 1
                self.on(a, b)
            elif kind in (0x80, 0x90):
                if self.song_held.get(a):
                    self.song_held[a] -= 1
                    self.off(a)
            elif kind == 0xB0 and a == 64:
                self.set_sustain(b >= 64)
        if int(now) != self.song_shown:
            self.song_shown = int(now)
            self.update_status()
        if self.song_i >= len(self.song):
            self.song = None
            self.set_sustain(False)
            self.update_status()
            return
        self.song_job = self.root.after(3, self.song_tick)

    def stop_song(self):
        if self.song_job:
            self.root.after_cancel(self.song_job)
            self.song_job = None
        was_playing = self.song is not None
        self.song = None
        for n, c in list(self.song_held.items()):
            for _ in range(c):
                self.off(n)
        self.song_held.clear()
        if was_playing:
            self.set_sustain(False)
        self.update_status()

    # ------------------------------------------------------------- drawing
    def layout(self):
        w = max(self.canvas.winfo_width(), 400)
        h = max(self.canvas.winfo_height(), 100)
        whites = [n for n in range(LOW, HIGH + 1) if n % 12 not in BLACK]
        kw = w / len(whites)
        rects, x = {}, 0.0
        for n in range(LOW, HIGH + 1):
            if n % 12 in BLACK:
                rects[n] = (x - kw * 0.32, 0, x + kw * 0.32, h * 0.62, True)
            else:
                rects[n] = (x, 0, x + kw, h, False)
                x += kw
        return rects, h

    def draw(self):
        c = self.canvas
        c.delete("all")
        self.rects, self.h = self.layout()
        for black in (False, True):
            for n, (x0, y0, x1, y1, b) in self.rects.items():
                if b != black:
                    continue
                fill = note_color(n) if n in self.sounding else ("#151515" if b else "#e8e8e8")
                c.create_rectangle(x0, y0, x1, y1, fill=fill, outline="#333", tags="k%d" % n)
                if n % 12 == 0 and not b:
                    c.create_text((x0 + x1) / 2, y1 - 12, text="C%d" % (n // 12 - 1), fill="#777",
                                  font=("TkDefaultFont", 8))
        for row, start in ((LOWER, self.base), (UPPER, self.base + 12)):
            for i, ks in enumerate(row):
                n = start + i
                if n not in self.rects:
                    continue
                x0, y0, x1, y1, b = self.rects[n]
                c.create_text((x0 + x1) / 2, y1 - (8 if b else 28), text=LABEL.get(ks, ks).upper(),
                              fill="#aaa" if b else "#555", font=("TkDefaultFont", 8, "bold"))
        for n in SCENE_KEYS:
            x0, y0, x1, y1, b = self.rects[n]
            c.create_line(x0 + 3, y1 - 3, x1 - 3, y1 - 3, fill="#58a")

    def paint(self, n):
        b = n % 12 in BLACK
        fill = note_color(n) if n in self.sounding else ("#151515" if b else "#e8e8e8")
        self.canvas.itemconfigure("k%d" % n, fill=fill)

    def update_status(self):
        conn = ("Teensy on %s" % self.dev) if self.fd is not None else "Teensy not found (retrying)"
        lo = self.base
        parts = [conn, "keys %s%d-%s%d" % (NAMES[lo % 12], lo // 12 - 1, NAMES[(lo + 31) % 12], (lo + 31) // 12 - 1),
                 "velocity %d (Up/Down)" % self.vel, "sustain %s (Space)" % ("DOWN" if self.sustain else "up")]
        parts.append("scene: %s" % self.scene_name)
        if self.song is not None:
            now = min(time.monotonic() - self.song_t0, self.song_len)
            parts.append("playing %s %d:%02d / %d:%02d" % (self.song_name, now // 60, now % 60,
                                                           self.song_len // 60, self.song_len % 60))
        self.status.configure(text="  |  ".join(parts))

    # ------------------------------------------------------------- mouse
    def note_at(self, x, y):
        for black in (True, False):
            for n, (x0, y0, x1, y1, b) in self.rects.items():
                if b == black and x0 <= x < x1 and y0 <= y < y1:
                    return n, (y - y0) / (y1 - y0)
        return None, 0

    def mouse_down(self, e):
        n, depth = self.note_at(e.x, e.y)
        if n is not None:
            self.mouse_note = n
            self.on(n, max(1, min(127, int(25 + 102 * depth))))

    def mouse_drag(self, e):
        n, depth = self.note_at(e.x, e.y)
        if n != self.mouse_note:
            if self.mouse_note is not None:
                self.off(self.mouse_note)
            self.mouse_note = n
            if n is not None:
                self.on(n, max(1, min(127, int(25 + 102 * depth))))

    def mouse_up(self, e):
        if self.mouse_note is not None:
            self.off(self.mouse_note)
            self.mouse_note = None

    # ------------------------------------------------------------- keyboard
    def key_note(self, ks):
        if ks in LOWER:
            return self.base + LOWER.index(ks)
        if ks in UPPER:
            return self.base + 12 + UPPER.index(ks)
        return None

    def key_down(self, e):
        ks = e.keysym.lower()
        job = self.release_jobs.pop(ks, None)
        if job:  # auto-repeat: the key never really went up
            self.root.after_cancel(job)
            return
        if ks in self.keys_down:
            return
        if ks == "space":
            self.keys_down[ks] = None
            self.set_sustain(True)
            return
        if ks in ("left", "right"):
            self.base = max(LOW - 9, min(HIGH - 31, self.base + (-12 if ks == "left" else 12)))
            self.draw()
        elif ks in ("up", "down"):
            self.vel = max(10, min(127, self.vel + (10 if ks == "up" else -10)))
        n = self.key_note(ks)
        if n is not None:
            self.keys_down[ks] = n
            self.on(n)
        self.update_status()

    def key_up(self, e):
        ks = e.keysym.lower()
        if ks in self.keys_down and ks not in self.release_jobs:
            self.release_jobs[ks] = self.root.after(30, lambda: self.really_up(ks))

    def really_up(self, ks):
        self.release_jobs.pop(ks, None)
        n = self.keys_down.pop(ks, None)
        if ks == "space":
            self.set_sustain(False)
        elif n is not None:
            self.off(n)


if __name__ == "__main__":
    root = tk.Tk()
    Piano(root, sys.argv[1] if len(sys.argv) > 1 else None)
    root.mainloop()
