# k0max-fw

Custom firmware for the Keychron K0 Max number pad: a general USB MIDI controller that still
works as a number pad. Built from Keychron's QMK tree (branch `wls_2025q1`), which `setup.sh`
clones beside these files; only the keymap lives here.

## What it does

Three layers (Bluetooth, 2.4 G, RGB and VIA are kept from Keychron's firmware):

| Layer | Keys | Knob |
|---|---|---|
| MIDI (at power-on) | 26 notes, rising left to right and bottom to top from the `0` key: 48 (C) to 73. Knob press is 74. | Controller 30, value 0 to 127, 2 a click, starting from 64. Turned while pushed in: controller 31, its own value |
| Number pad | The stock keys | Volume |
| Fn (hold the bottom-left key) | See below | RGB brightness |

Fn layer, added to Keychron's (its Bluetooth, 2.4 G, RGB and media keys are unchanged):

| Fn + | Does |
|---|---|
| M1 / M2 (left column, rows 2 and 3) | Octave up / down |
| M3 / M4 | MIDI channel up / down (starts on channel 1) |
| `-` | Switch between MIDI and number pad |
| `+` | All notes off |
| Enter | Restart into the bootloader (for flashing) |

Nothing here knows about any one synth: the receiver decides what a note or the controller means.
Keys can be reassigned in VIA (load `qmk_firmware/keyboards/keychron/k0_max/via_json/`'s file) without
a rebuild; the knob's two custom keycodes are `CUSTOM(0)` (down) and `CUSTOM(1)` (up).

Settings storage is 8 KB (stock: 2 KB), so the first flash of this build resets saved settings once.

## Build

```sh
./setup.sh        # once: Keychron's QMK tree, Arm's compiler, the qmk tool (about 2 GB, all git-ignored)
./build.sh        # writes keychron_k0_max_midi.bin
```

## Flash

1. Put the numpad in DFU mode. With this firmware: Fn + Enter. From stock firmware: unplug it, set
   the switch to Cable, hold the reset button under the `0` keycap (or the top-left key next to the
   knob, Esc), plug it in.
2. `./build.sh flash` (needs `dfu-util`).

To go back, flash Keychron's stock K0 Max firmware from their site the same way. The DFU bootloader
is in the chip's ROM, so a bad build cannot lock the numpad out.

## Planned

A two-way raw HID channel beside MIDI (raw HID is already on in this build), so a host can light
keys and the numpad can send more than MIDI holds.

## Licence

GPL-2.0-or-later, as QMK and Keychron's keymap this is based on.
