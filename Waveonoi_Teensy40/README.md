# Waveonoi: piano-reactive LED wall

Teensy 4.0 firmware for the Voronoi LED wall (1761 WS2811 LEDs on 8 OctoWS2811
outputs). The wall listens to the piano through MIDI and plays along: every key
lights the wall right behind it, and the whole wall follows the piece, from
quiet and sparse to intense and full. When nobody plays, the wall puts on a
show of its own (party mode), or its Christmas programme (Christmas mode).

## Party mode: the show

Switch the wall on and it plays by itself: no piano, computer or button
needed. Nineteen animations ("acts") take turns, about a minute each, in a new
shuffled order every round, and hand over to each other with a wipe, a flood
through the network, a dissolve or a cascade of cells. Colour comes from
twelve palettes (Sunset, Lagoon, Neon, Ember, Aurora, Tropic, Ultraviolet,
Jungle, Fire and ice, Candy, Royal, Prism) that change on their own clock, so
an act looks different every time it comes round. Every power-up starts with a
different act and palette.

Across the whole wall:

| Act | |
|---|---|
| Orbs | big soft balls of colour drift, bounce off the edges and mix (after the wall's first animation) |
| Lava | blobs rise and sink like in a lava lamp, melting together and pulling apart |
| Aurora | curtains of light fold and fade like northern lights |
| Plasma | broad waves of colour roll over the wall from slowly turning directions |
| Mandala | a wheel of spiral arms turns around a wandering centre |
| Pond | drops send wide rings of colour across the wall |
| Flames | a fireplace in the colours of the palette, with sparks flying up |
| Comets | bright heads race in wide orbits and draw fading tails |
| Stripes | sharp-edged bands of colour march across, swaying and turning |
| Fireworks | rockets climb and burst into showers of sparks |
| Swarm | a flock of little lights flies around together like starlings |

Along the lines and cells of the network:

| Act | |
|---|---|
| Mosaic | cells light up as outlines, each in its own colour, and jump in ripples |
| Flow | bands of colour stream along every line from two wandering springs |
| Painters | bright heads run along the lines and paint over each other |
| Ink | drops soak through the network until their colours meet |
| Rain | drops run down the lines, fork where the lines fork, and splash |
| Snakes | snakes hunt for glowing fruit and grow until they burst |
| Neon | the lines strike like neon tubes, drawing figures line by line |
| Synapses | pulses race between junctions and set off chain reactions |

Playing the piano interrupts the show at once and the wall follows the music
as usual; when it has been silent for the idle time (20 s) the show returns
with another act.

Console commands (stored, except `act`, `next` and `pal`):
- `party`: party mode off or on. Off, the standby dream plays instead.
- `act`: list the acts. `act 4`: stay on act 4. `act auto`: take turns again.
- `skip 4`: leave act 4 out of the show (again: put it back).
- `next`: move on to another act now.
- `pal`, `pal 3`, `pal auto`: the same for the palettes.
- `bri 60`: brightness, if the show is too bright for the room.

On the piano: hold **A0 + B0** and tap **B7** to switch party mode off or on
(the show then starts after the idle time). During the show the **soft or
sostenuto pedal** moves on to another act.

## Christmas mode

The same show with a programme of its own for December: eight acts and five
palettes that only play in Christmas mode, while the party acts and palettes
stay away. Everything else works as in party mode: it starts by itself, the
acts take turns and hand over the same way, the piano interrupts it, and
`act`, `skip`, `next`, `pal` and the pedal do what they do there.

| Act | |
|---|---|
| Tree | a Christmas tree as tall as the wall grows from the ground up, its lights come on, the star is lit; then the lights run through their programmes while snow falls around it |
| Snow | flakes drift down the lines, settle on the level ones and on the ground, and slide off when a line carries too much; now and then a gust |
| Baubles | four big glass balls hang on threads and swing in the draught, each with a band and a gleam |
| Stars | a winter night: every junction a twinkling star, one great star that sends out rings of gold, shooting stars, and now and then a sleigh with a red nose in front |
| Garland | the whole network is a string of coloured bulbs on a fir-green wire, with a controller box: chase, one colour at a time, waves, twinkle, fill |
| Candles | every cell is a lantern; the flame is passed from one to the next, candles burn down and are lit again, a draught blows a few out |
| Holly | green boughs with red berries at every junction; here and there a cluster opens into a red flower with a heart of gold |
| Embers | the fire has burned down: the lines glow like coals, a breath of air makes them flare, a coal pops and a spark flies up |

The palettes are sets of five lights: Classic (red, gold, green, blue, warm
white), Holly (red, deep red, warm white, green), Candlelight (ambers and
warm whites), Frost (blues and icy whites) and Tinsel (red, gold, crimson and
silver white). Tree, Baubles and Garland take their colours from them; the other
acts have colours of their own (snow is white, coals are red).

Switching it on and off:
- console: `xmas` (or `christmas`). It is stored, so the wall comes back in
  Christmas mode after a power cut.
- piano: hold **A0 + B0** and tap **G7**.
- Christmas mode goes before party mode. `party` (or **B7**) while Christmas
  mode is on switches back to the party show; `xmas` again goes back to
  whatever was on before (the party show or the standby dream).

## How it follows the music

- **Calm, medium, intense.** The wall estimates how intense the playing is from
  loudness (relative to your own soft and loud), how many notes per second, and
  how much is ringing. Calm music stays low and near the piano; intense music
  reaches the top and fills the wall. An automatic brightness limiter keeps
  dense passages from washing out, so dark stays dark.
- **Colour follows the harmony.** The key of the music picks one colour family
  (keys a fifth apart get neighbouring families: C red, G orange, D yellow,
  A lime, E green, B cyan, F# sky, Db blue, Ab violet, Eb purple, Bb pink,
  F rose; minor keys sit with their relative major, a little further on).
  Notes are shades inside that family, chord changes tilt it slightly, a
  modulation glides to a new family. Melody notes are paler, bass notes deep.
  A contrasting accent colour appears only on accents in dramatic, tense
  moments.
- **Roles.** Each note is heard as bass, inner voice (accompaniment) or
  melody, and accents are noticed. Melody gets the most light, accompaniment
  the least, and when the music gets busy every single note counts for less.
- **Scenes.** A scene says which effect plays the melody, the bass, the inner
  voices and the accents. The wall picks a scene that fits the energy and moves
  on at a musical moment (end of a phrase, an accent, a key change): never
  within 12 s, and after about 75 s it looks for a moment to change.
- **Held keys keep going**: lightning keeps striking, veins keep pulsing,
  fireflies multiply, sparks become a fountain, cells breathe, strings are
  plucked again.
- **Standby "dream"** after 20 s of silence, when party mode is off: four slow movements take turns
  (Currents flowing along the lines, Wandering cells, Fireflies, a Ghost
  pianist playing silent notes). The first key ends it with one soft wave
  through the whole network.

| Tier | Scene | Melody | Bass | Inner voices | Accents |
|---|---|---|---|---|---|
| calm | Lanterns | Fireflies | one glowing cell | (keys only) | |
| calm | Dew | small ripples, twinkling junctions | wide slow ripples | tiny ripples | |
| calm | Garden | Coral grows from the keys | Coral | Coral | |
| medium | Veins | pulses through the lines | Honeycomb | Veins | cell cascade |
| medium | Strings | Resonance: lines ring like strings | atmosphere swell | Resonance | shock ring |
| medium | Ascent | Rising columns | Honeycomb | short columns | shock ring |
| intense | Storm | Lightning | wall-wide ripples | Sparks | accent flash |
| intense | Surge | Veins, full reach | Interference waves | Veins | cell cascade |
| intense | Fountain | Sparks and bursting shells | ripples | Rising | shock ring |

### On the piano

Hold **A0 + B0** (the two lowest white keys) and tap:
- **C4**: automatic scenes (the default).
- **D4, E4, F4, ...**: always scene 1, 2, 3, ... (energy still shapes it).
- **C8** (the very top key): start or stop the built-in demo pianist.
- **B7** (the white key below it): party mode off or on.
- **A7** (the white key below that): rainbow LED check on or off (see below).
- **G7** (the next white key down): Christmas mode off or on.

The wall flashes to confirm. A **soft or sostenuto pedal** (if connected) moves
on to another scene right away.

## Hardware: MIDI in

The RD-150 has a 5-pin DIN **MIDI OUT**. Connect it to Teensy pin 16 (Serial4 RX)
through an optocoupler. This is PJRC's circuit from
https://www.pjrc.com/teensy/td_libs_MIDI.html, using pin 16 instead of pin 0,
because Serial1 carries the ESP32 link:

```
 MIDI socket (female)            6N138                  Teensy 4.0
                               +-------+
 DIN pin 4 --[220R]--+---------|2     8|---+----------- VIN (5V)
                     |         |       |  [100nF]
                   1N4148      |       |   |
                (band at top)  |      6|---)---+------- pin 16 (RX4)
                     |         |       |   |   +-[470R]- 3.3V  (not 5V!)
 DIN pin 5 ----------+---------|3     5|---+----------- GND
                               +-------+

 DIN pin 2 (shield) and 6N138 pins 1, 4, 7: not connected
```

The 6N138 runs on 5V, but its output only ever pulls pin 16 up to 3.3V. The
Teensy 4.0's pins can't take 5V.

### MIDI out (optional): let the piano play the notes

A second socket wired to Teensy pin 17 (Serial4 TX) lets the piano sound notes
that don't come from its own keys. Connect a MIDI cable to the RD-150's
**MIDI IN**.

```
 Teensy 4.0                        MIDI socket (female) -> piano MIDI IN
 3.3V ---------[47R]-------------- DIN pin 4
 pin 17 (TX4) -[47R]-------------- DIN pin 5
 GND ----------------------------- DIN pin 2
```

What goes out:
- Notes from USB (`sim/piano.py`, `aplaymidi`) and from the built-in demo pianist.
  Turn **Sound** off in `sim/piano.py` if you only want to hear the piano.
- Notes you play on the piano are not sent back. If the piano echoes received
  notes on its MIDI OUT, the Teensy ignores the echo.
- Channel: follows the channel the piano transmits on (1 by default).
- Not sent: channel-10 drums and program changes, so a MIDI file can't change
  the piano's tone.
- `midiout` in the console switches this off.

You can test everything before the circuit is built. With `-D USB_MIDI_SERIAL`
the Teensy is also a USB MIDI device:

```
python3 sim/piano.py                        # virtual piano with sound; plays songs too
aplaymidi -l                                # find the Teensy's port, e.g. 24:0
python3 sim/make_test_midi.py               # writes sim/midi/keys.mid and playing.mid
aplaymidi -p 24:0 sim/midi/keys.mid         # calibration sweep (use with `cal`)
aplaymidi -p 24:0 sim/midi/playing.mid      # notes, chords, runs, pedal
```

## First-time setup

Upload with `pio run -t upload`, then open the console with `pio device monitor`
and type `help`. Outside VS Code, `pio` lives at `~/.platformio/penv/bin/pio`;
`ln -s ~/.platformio/penv/bin/pio ~/.local/bin/pio` puts it on the PATH.

1. **Orientation:** type `test`. You should see red along the bottom, green on
   the left, blue at the top, and a white bar sweeping left to right. If not,
   use `flipu` or `flipv`. Type `test` again to leave.
2. **Key positions:** type `cal`. The red line marks where the wall thinks A0 is,
   green marks middle C, blue marks C8, and white marks any key you hold down.
   Adjust with `a0 <u>` and `c8 <u>` (wall units: 0 = left edge, 400 =
   right edge) until the lines sit behind the real keys. `keyv <v>` sets the
   height the light starts from.
3. Settings are stored in EEPROM. `defaults` restores the defaults.

Other commands:
- `scene [n|auto]`: list scenes, always play scene n, or follow the music.
- `solo [n|off]`: send every note to one effect (for tuning), or list them.
- `demo`: start or stop the demo pianist.
- `stat`: frame rate, render time per effect, and what the wall hears (energy,
  key, tension, scene, the velocity range it learned).
- `bri`: brightness.
- `idle`: seconds of silence before the show (or the standby dream) starts.
- `party`, `act`, `skip`, `next`, `pal`: the show, see Party mode.
- `xmas`: Christmas mode off or on, see Christmas mode.
- `pc`: let MIDI program changes select the scene.
- `mon`: MIDI monitor.

### Checking the LEDs: rainbow mode

Hold **A0 + B0** and tap **A7** (or type `rainbow`). Every LED then shows the
same colour, which slowly cycles red → yellow → green → cyan → blue → magenta
(12 s round). Anything that doesn't match its neighbours is faulty:
- **stays dark**: a dead LED, or a broken data or power connection before it
  (everything after it on the strip goes dark too).
- **dark only on red, green or blue**: that colour channel is dead. The cycle
  pauses 1.5 s on each pure primary so this is easy to catch.
- **wrong colour** (green where the rest is red): that segment has its colour
  channels in a different order.
- **flickering or random colours**: a bad data connection, usually at the
  start of where the trouble begins.

The same key combination (or `rainbow` again) switches it off. Rainbow mode
isn't saved: after a power cut the wall starts as normal. It follows `bri`,
and runs at about the brightness the show peaks at.

Notes played on the piano are also passed on to USB, so a performance can be
recorded on the computer (`arecordmidi -p <teensy port> take.mid`) and replayed
in the simulator.

The ESP32 link gets three new messages: `4,<n>` selects scene n (0 =
automatic), `5,<0|1>` switches party mode off or on and `6,<0|1>` does the
same for Christmas mode.

## Simulator

The animation engine (`src/engine`) is plain C++, so it also runs on a PC.
Everything can be developed and previewed without the wall:

```
make -C sim                                          # builds sim/sim and sim/synth
sim/sim map out.png                                  # network, junctions, cells
sim/sim video auto song.mid out/song.mp4             # MP4 preview with a small HUD
sim/sim video storm demo out/storm.mp4 60 clean      # one scene, 60 s, no HUD
sim/sim storyboard auto song.mid out/board.png 12    # 12 stills spread over the piece
sim/sim sheet solo:lightning hold out/l.png 1,3,5    # stills at given seconds
sim/sim analyze auto song.mid 1                      # timeline: energy, key, scene, light
sim/sim bench auto song.mid                          # render time per effect
sim/sim export demo sim/midi/demo.mid 150            # the demo pianist's song as MIDI
sim/synth --render sim/midi/demo.mid out.wav         # piano sound for a MIDI file
sim/preview.sh auto song.mid out/song.mp4            # video with piano sound
sim/sim video party idle out/party.mp4 300 clean     # five minutes of the show
sim/sim video tour idle out/tour.mp4 266 clean       # every act of the show, 14 s each
sim/sim sheet act:mosaic@neon idle out/m.png 5,10,15 # one act in one palette
sim/sim soak party 4                                 # 4 hours of show: statistics per act
sim/sim video xmas idle out/xmas.mp4 300 clean       # five minutes of the Christmas programme
sim/sim video xmastour idle out/xt.mp4 112 clean     # every Christmas act, 14 s each
sim/sim sheet act:tree@frost idle out/t.png 5,10,15  # a Christmas act in one palette
sim/sim soak xmas 4                                  # the same statistics for Christmas mode
```

Targets: `auto`, a scene name (`lanterns`, `storm`, ...), `solo:<effect>`
(`solo:veins`), or for the show `party`, `xmas`, `act:<name>`, `tour` and
`xmastour`, each with an optional `@<palette>`. Scripts: `single`, `chord`, `run`, `pedal`, `hold` (held
keys), `standby` (five idle minutes, then a key), `idle` (nobody plays),
`visit` (a few notes in the middle of the show), `demo`, or a path to any
`.mid` file. The simulator keeps party mode off unless the target asks for it.

`sim/make_test_midi.py` writes test files to `sim/midi/`: a calibration sweep,
a feature tour, a slowly building neo-classical piece and a pop/jazz piece.
For real performances the analysis was tuned on recordings from the MAESTRO
dataset (CC BY-NC-SA 4.0, https://magenta.tensorflow.org/datasets/maestro);
put any `.mid` files in `sim/midi/corpus/` (not in git) to try your own.

`sim/piano.py` is a virtual piano for the wall. Notes from the mouse or
laptop keyboard go to the Teensy and to `sim/synth`, a small modelled piano
that plays through PipeWire. **Play song** plays `sim/midi/demo.mid`, the
showreel's music; **Open MIDI...** plays any other file. Songs drive the wall,
the speakers and the on-screen keys together.

## Code layout

- `src/Waveonoi.ino`: setup and main loop, LED output, settings.
- `src/Midi.ino`: DIN and USB MIDI in and out.
- `src/Console.ino`: USB serial commands.
- `src/Serial.ino`, `src/Time.ino`: ESP32 link and clock.
- `src/wallLayout.h`: the wall, generated by `tools/gen_wall.py` from the layout
  tool's mesh (`../ALF_Config_Tool/data/mesh.json`, panel 1): every LED at its
  exact position, the 117 points where segments meet and the 147 straight
  segments. 1 unit = 7.5 mm; x = height (0 = bottom), y = width (0 = left).
- `src/engine/`:
  - `WallMap`: builds the network from the layout: neighbours along the
    strips and across junctions, lines between junctions, cells.
  - `Listener`: energy, key, chord, tension, phrases; role and accent per note.
  - `Palette`: colour from the harmony.
  - `Director`: the scenes and when to change them.
  - `Standby`: the dream.
  - `Show`: party and Christmas mode: the acts' turns and hand-overs, the
    palettes, and which of them belong to which programme.
  - `acts/`: one file per act of the show; `ActKit` has what they share.
  - `Config.h`: sizes, and where things live on the Teensy. Both RAM banks
    are nearly full: large buffers go to the second one (`WV_BIG`, not zeroed
    at power-up, so every act fills its own in `start()`), and the Christmas
    acts' code stays in flash (`WV_FLASH`) instead of being copied to RAM.
    `pio run` prints what is left; keep some 30 KB free in each bank.
  - `Engine`: notes and envelopes, routing, held-key pulses, keys glow,
    atmosphere, brightness limiter, test patterns, output.
  - `instruments/`: one file per effect.
- `sim/`: desktop simulator, synthesizer, virtual piano, test MIDI.
- `tools/gen_wall.py`: regenerates `src/wallLayout.h`.
