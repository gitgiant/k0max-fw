# k0max-fw

Custom firmware for the Keychron K0 Max number pad: a general USB MIDI controller that still
works as a number pad. Built from Keychron's QMK tree (branch `wls_2025q1`), which `setup.sh`
clones beside these files; only the keymap lives here.

## What it does

The plan is in [docs/PRD.md](docs/PRD.md). Built so far (milestones M1 to M4), in
`keyboards/keychron/k0_max/keymaps/midi/`: the controller engine (`engine.c`), where every key is a
slot holding a tap and a hold action and 8 profiles are kept in the numpad (the factory profiles are
a table in `k0_factory`); the SysEx protocol a host edits and drives it with (`sysex.c`,
[docs/PROTOCOL.md](docs/PROTOCOL.md)); the lights a host or a press draws over the numpad's own
(`lights.c`); and the address of the editor, which the numpad gives Chrome (`webusb.c`). The editor
itself is the web page in `editor/`.

Three layers (Bluetooth, 2.4 G, RGB and VIA are kept from Keychron's firmware; VIA's keys for the
controller layer are ignored, as the slot table owns it):

| Layer | Keys | Knob |
|---|---|---|
| Controller (at power-on) | See below | Controller 30, value 0 to 127, 2 a click, starting from 64. Pushed in and turned: controller 31 |
| Number pad | The stock keys, M1-M4 as F13-F16; Fn: F17 (tap), F18 (while held, from 0.3 s or the next key on) | Volume; F19 while pressed, mute if not turned |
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
| 4 Chords | A triad built on the scale's next note, on 1 to 9; the keys around shape it (below) |
| 5 Drums | A General MIDI drum, on channel 10 |
| 6 to 8 | Spares, as profile 1 |

A change (octave, root, scale, layout, channel) lasts until another profile is chosen or the power
goes, unless M4 is held to save it. The numpad starts on the profile last chosen.
A key's release always stops exactly the notes its press started, whatever was changed in between.

The chord profile plays chords on 1 to 9 (I to vii, then I and ii an octave up). The keys around
shape them, as a chord is struck and while it sounds; held, one lasts as long as the key, and a tap
alone leaves it on, lit, until the next tap (the editor shows which are on, from firmware 0.7):

| Key | Does |
|---|---|
| Esc / Del / Tab / Backspace | Force major / minor / sus (sus4; a second tap sus2) / diminished |
| Num / `/` / `*` / `-` | Add the 7th / 9th / 11th / 13th; they add up, and follow a forced quality |
| 0 | Sub bass: the root an octave down as well |
| `.` | Bass: a pad plays its root alone, an octave down. Hold that pad and play chords over it |
| `+` | Root: a tap up, a hold down |

There, latch, the sustain pedal and all notes off have no key (all notes off stays on Fn + `+`).

Other actions are on no key of the factory profiles, and are put on one with the editor: a note, a
chord or a controller on any key, program change, start / stop / continue, and any setting held
only while a key is down.

## Editor

A web page that sets what every key and the knob do, the press rules and the custom scales and
chords, for each of the 8 profiles: <https://gitgiant.github.io/k0max-fw/>, in Chrome or Edge on a computer, with the numpad on its cable. Chrome offers the
page when the numpad is plugged in. Connect, and allow MIDI devices when the browser asks.

- The profile on screen is the one the numpad plays, and each follows the other: a change in the
  editor is played at once, and a change made on the keys (scale, root, another profile) shows in
  the editor. Nothing is stored until Save.
- The key chosen in the editor glows on the numpad (its lighting must be on). A click on a key that
  plays notes also presses it on the numpad for as long as the mouse is down, so whatever listens
  to the numpad plays them.
- A button beside the state switches between controller and number pad (on the keys: hold `.` to
  go to the number pad, Fn + `-` to switch either way).
- "Profile as JSON" shows the profile in the form of [docs/CONFIG_SPEC.md](docs/CONFIG_SPEC.md),
  takes one pasted or from a file, and downloads one profile or all 8.
- With no numpad it still edits and writes files.

It is plain files with no build step: `index.html`, `style.css`, `app.js` (the page) and `k0.js`
(the protocol and the profile format, which `./test.sh` checks). To run it from this folder:

```sh
tools/serve.py    # http://localhost:8137/ for the numpad, http://localhost:8137/?sim for one made of memory
```

In number pad mode the lights follow a synth's keys: M1, Num, `/`, `*`, `-`, `+`, Enter and 0 each run
an effect of their own over the numpad while held, and 1-9 one for notes or chords; the colours keep moving and
blend in and out of the numpad's own lighting. Fn + 0 turns all
lights off. On battery they go off 2 minutes after the last key (Keychron: 10) and the numpad sleeps; any key
brings them back. A paired synth can turn them off and on, and choose the effects ([docs/PROTOCOL.md](docs/PROTOCOL.md), "Over Bluetooth").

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
| Knob press | Host mode on / off: the keys and the knob go to the host (a synth, say) instead of playing, and it lights them ([docs/PROTOCOL.md](docs/PROTOCOL.md)). Lighting on / off is still on Fn + `0` |

In number pad mode Fn is one of the synth's keys (F17, F18), and the others go on playing while it is held. The Fn
layer is there with **M1 and M4 held down first, then Fn**: lights, Bluetooth, the bootloader, back to the controller.
In controller mode, as after a start, Fn alone is enough.

Nothing here knows about any one synth: the receiver decides what a note or the controller means.

## Test

```sh
./test.sh         # the engine's, the protocol's and the editor's checks, on this computer (no numpad needed)
```

## Build

```sh
./setup.sh        # once: Keychron's QMK tree, Arm's compiler, the qmk tool (about 2 GB, all git-ignored)
./build.sh        # writes keychron_k0_max_midi.bin
```

## Flash

The first start of a build whose stored profile format changed (M3 did) clears the saved profiles.

1. Put the numpad in DFU mode (from firmware 0.8, `./build.sh flash` does this itself, with `tools/k0.py dfu`). With this firmware: Fn + Enter, or hold Fn while plugging it in (this
   also clears the saved settings and profiles). From stock firmware: unplug it, set the switch to Cable, hold the
   reset button under the `0` keycap (or the top-left key next to the knob, Esc), plug it in.
2. `./build.sh flash` (needs `dfu-util`).

To go back, flash Keychron's stock K0 Max firmware from their site the same way. The DFU bootloader
is in the chip's ROM, so a bad build cannot lock the numpad out.

## Planned

Milestones M5 and M6 of [docs/PRD.md](docs/PRD.md): scale and guide lights, combos, a step
sequencer and a looper.

## Licence

GPL-2.0-or-later, as QMK and Keychron's keymap this is based on.
