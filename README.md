# k0max-fw

Custom firmware for the Keychron K0 Max number pad: a general USB MIDI controller that still
works as a number pad. Built from Keychron's QMK tree (branch `wls_2025q1`), which `setup.sh`
clones beside these files; only the keymap lives here.

## What it does

The plan is in [docs/PRD.md](docs/PRD.md). Built so far (milestones M1 to M3), in
`keyboards/keychron/k0_max/keymaps/midi/`: the controller engine (`engine.c`), where every key is a
slot holding a tap and a hold action and 8 profiles are kept in the numpad (the factory profiles are
a table in `k0_factory`); the SysEx protocol a host edits and drives it with (`sysex.c`,
[docs/PROTOCOL.md](docs/PROTOCOL.md)); and the lights a host or a press draws over the numpad's own
(`lights.c`).

Three layers (Bluetooth, 2.4 G, RGB and VIA are kept from Keychron's firmware; VIA's keys for the
controller layer are ignored, as the slot table owns it):

| Layer | Keys | Knob |
|---|---|---|
| Controller (at power-on) | See below | Controller 30, value 0 to 127, 2 a click, starting from 64. Pushed in and turned: controller 31 |
| Number pad | The stock keys | Volume |
| Fn (hold the bottom-left key) | See below | RGB brightness |

Controller layer, factory profiles (C major, pad 0 is note 60, channel 1, velocity 127):

| Key | Does |
|---|---|
| The 15 same-size keys (1 2 3 up to Esc Del Tab) | Pads, numbered from `1` left to right and bottom to top. They sound on key-down; what they play is the layout |
| M1 / M2 | Octave up / down |
| M3 | Tap: next profile. Hold: previous profile |
| M4 | Tap: next layout. Hold: save this profile as it is now |
| `-` / `+` | Root down / up a semitone |
| Enter | Tap: next scale. Hold: previous scale (21 built in) |
| `0` | Sustain pedal (controller 64) while held. In Drums: accent (harder hits) while held |
| Backspace | All notes off, on every channel |
| `.` | Tap: latch on / off (notes ring on until the next ones). Hold: switch to the number pad (Fn + `-` comes back) |
| Knob press | Nothing of its own: push and turn is the second knob |

| Profile | Layout: a pad plays |
|---|---|
| 1 Scale | The scale's next note |
| 2 Iso | The scale in rows of three, each row starting three notes above the one below |
| 3 Chromatic | The next semitone |
| 4 Chords | A triad built on the scale's next note |
| 5 Drums | A General MIDI drum, on channel 10 |
| 6 to 8 | Spares, as profile 1 |

A change (octave, root, scale, layout, channel) lasts until another profile is chosen or the power
goes, unless M4 is held to save it. The numpad starts on the profile last chosen.
A key's release always stops exactly the notes its press started, whatever was changed in between.

Other actions exist for the editor to come (M4) and are not on a key yet: a note, a chord or a
controller on any key, program change, start / stop / continue, and any setting held only while
a key is down.

A pad lights white as it is hit and fades (a press rule of the factory profiles; the numpad's
lighting must be on). Over SysEx a host can read and write profiles, add 8 scales and 8 chords of
its own, select what the keys select, run any action, colour every key, and send a level for the
numpad to draw as a meter. `tools/k0.py` does all of that from a computer:

```sh
/usr/bin/python3 -m venv .venv-tools && .venv-tools/bin/pip install python-rtmidi   # once
.venv-tools/bin/python tools/k0.py identify   # or: state, watch
.venv-tools/bin/python tools/k0.py check      # sends every command and checks every answer
```

(python-rtmidi has no build for Python 3.15 yet, which is what `.venv` uses; macOS's own Python 3.9 works.)

Fn layer, added to Keychron's (its Bluetooth, 2.4 G, RGB and media keys are unchanged):

| Fn + | Does |
|---|---|
| M1 / M2 | Octave up / down |
| M3 / M4 | MIDI channel up / down |
| `-` | Switch between controller and number pad |
| `+` | All notes off |
| Enter | Restart into the bootloader (for flashing) |

Nothing here knows about any one synth: the receiver decides what a note or the controller means.

## Test

```sh
./test.sh         # the engine's and the protocol's checks, on this computer (no numpad needed)
```

## Build

```sh
./setup.sh        # once: Keychron's QMK tree, Arm's compiler, the qmk tool (about 2 GB, all git-ignored)
./build.sh        # writes keychron_k0_max_midi.bin
```

## Flash

The first start of a build whose stored profile format changed (M3 did) clears the saved profiles.

1. Put the numpad in DFU mode. With this firmware: Fn + Enter, or hold Fn while plugging it in (this
   also clears the saved settings and profiles). From stock firmware: unplug it, set the switch to Cable, hold the
   reset button under the `0` keycap (or the top-left key next to the knob, Esc), plug it in.
2. `./build.sh flash` (needs `dfu-util`).

To go back, flash Keychron's stock K0 Max firmware from their site the same way. The DFU bootloader
is in the chip's ROM, so a bad build cannot lock the numpad out.

## Planned

Milestones M4 to M6 of [docs/PRD.md](docs/PRD.md): the web editor, scale and guide lights,
combos, a step sequencer and a looper.

## Licence

GPL-2.0-or-later, as QMK and Keychron's keymap this is based on.
