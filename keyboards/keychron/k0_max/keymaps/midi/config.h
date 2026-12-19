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
