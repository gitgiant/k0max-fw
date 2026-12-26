// K0 Max as a general MIDI controller.
#pragma once

// Note, octave, channel and velocity keycodes (MI_C ... MI_B5, MI_OCTU, MI_CHNU, ...).
#define MIDI_ADVANCED

// Layers: 0 MIDI, 1 numpad, 2 Fn.
#define DYNAMIC_KEYMAP_LAYER_COUNT 3

// Keychron's factory-test key combinations look for the Fn key by its keycode; Fn is layer 2 here.
#undef FN_KEY_1
#define FN_KEY_1 MO(2)

// The knob: one controller, sent as an absolute value 0-127.
#define KNOB_CC 30
#define KNOB_STEP 2
// Turning while the knob is pushed in sends this controller instead.
#define KNOB_PUSH_CC 31

// Settings storage enlarged from 2 KB to 4 KB for profiles (a new size resets saved settings once). It takes the flash's
// last 8 KB, from SETTINGS_AT in build.sh, and the firmware has to end before that: with 16 KB (to 2026-12-25) the firmware
// grew into it, and the first erase of the settings took part of the firmware with it.
#undef WEAR_LEVELING_LOGICAL_SIZE
#undef WEAR_LEVELING_BACKING_SIZE
#define WEAR_LEVELING_LOGICAL_SIZE 4096
#define WEAR_LEVELING_BACKING_SIZE 8192

// Recovery: holding Fn (bottom-left) while plugging in clears the saved settings and starts the
// bootloader. Keychron's firmware has this on Esc, which is a pad here.
#undef BOOTMAGIC_LITE_ROW
#undef BOOTMAGIC_LITE_COLUMN
#define BOOTMAGIC_LITE_ROW 5
#define BOOTMAGIC_LITE_COLUMN 0

// On battery and paired, the lights go off this many seconds after the last key or click (Keychron: 600). The chip
// sleeps from then on; any key brings both back.
#undef CONNECTED_BACKLIGHT_DISABLE_TIMEOUT
#define CONNECTED_BACKLIGHT_DISABLE_TIMEOUT 120

// Room for the 8 profiles and the custom scales and chords (engine.h, K0_STORAGE_SIZE), and some
// to grow into.
#define EECONFIG_USER_DATA_SIZE 3072
