# k0max-fw

Custom firmware for the Keychron K0 Max number pad: a general USB MIDI controller that still
works as a number pad. Built from Keychron's QMK tree (branch `wls_2025q1`), which `setup.sh`
clones beside these files; only the keymap lives here.

## What it does

The plan is in [docs/PRD.md](docs/PRD.md). Built so far (milestone M1): the controller engine,
`keyboards/keychron/k0_max/keymaps/midi/engine.c`. Every key is a slot holding a tap and a hold
action; the default profile below is only a table in `k0_init`.

Three layers (Bluetooth, 2.4 G, RGB and VIA are kept from Keychron's firmware; VIA's keys for the
controller layer are ignored, as the slot table owns it):

| Layer | Keys | Knob |
|---|---|---|
| Controller (at power-on) | See below | Controller 30, value 0 to 127, 2 a click, starting from 64. Pushed in and turned: controller 31 |
| Number pad | The stock keys | Volume |
| Fn (hold the bottom-left key) | See below | RGB brightness |

Controller layer, default profile (C major, pad 0 is note 60, channel 1, velocity 127):

| Key | Does |
|---|---|
| The 15 same-size keys (1 2 3 up to Esc Del Tab) | Pads: the scale's notes, rising left to right and bottom to top from `1`. They sound on key-down |
| M1 / M2 | Octave up / down |
| M3 / M4 | MIDI channel up / down |
| `-` / `+` | Root down / up a semitone |
| Enter | Tap: next scale. Hold: previous scale (21 built in) |
| `0` | Sustain pedal (controller 64) while held |
| Backspace | All notes off, on every channel |
| `.` held | Switch to the number pad (Fn + `-` comes back) |
| Knob press | Nothing of its own: push and turn is the second knob |

A key's release always stops exactly the notes its press started, whatever was changed in between.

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
./test.sh         # the engine's checks, on this computer (no numpad needed)
```

## Build

```sh
./setup.sh        # once: Keychron's QMK tree, Arm's compiler, the qmk tool (about 2 GB, all git-ignored)
./build.sh        # writes keychron_k0_max_midi.bin
```

## Flash

1. Put the numpad in DFU mode. With this firmware: Fn + Enter, or hold Fn while plugging it in (this
   also clears the saved settings). From stock firmware: unplug it, set the switch to Cable, hold the
   reset button under the `0` keycap (or the top-left key next to the knob, Esc), plug it in.
2. `./build.sh flash` (needs `dfu-util`).

To go back, flash Keychron's stock K0 Max firmware from their site the same way. The DFU bootloader
is in the chip's ROM, so a bad build cannot lock the numpad out.

## Planned

Milestones M2 to M6 of [docs/PRD.md](docs/PRD.md): the other pad layouts and chords, profiles kept
in the numpad, a SysEx protocol, the web editor, lights.

## Licence

GPL-2.0-or-later, as QMK and Keychron's keymap this is based on.
