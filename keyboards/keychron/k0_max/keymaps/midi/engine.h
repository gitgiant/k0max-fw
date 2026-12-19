/* K0 Max controller engine: slots, actions, scales and the knob.
 *
 * Plain C with no QMK in it, so tests/engine_test.c runs it on a computer. keymap.c feeds it key
 * and knob events and provides the k0_port_* functions that send MIDI.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

// The 27 keys, in the order of LAYOUT_tenkey_27 (docs/CONFIG_SPEC.md, "Slots").
enum k0_slot {
    S_KNOB_PRESS, S_ESC, S_DEL,   S_TAB,  S_BKSP,
    S_M1,         S_NUM, S_SLASH, S_STAR, S_MINUS,
    S_M2,         S_P7,  S_P8,    S_P9,   S_PLUS,
    S_M3,         S_P4,  S_P5,    S_P6,
    S_M4,         S_P1,  S_P2,    S_P3,
    S_FN,         S_P0,  S_DOT,   S_ENTER,
    K0_KEYS,
    K0_NO_SLOT = 0xFF,
};

#define K0_PADS 15      // keys a pad layout fills
#define K0_MAX_NOTES 5  // most notes one key can hold down (chords)

enum k0_action_type {
    ACT_NONE,
    ACT_KEYMAP,        // not ours: the key does what the QMK keymap says (Fn)
    ACT_PAD,           // a: pad number; the layout and scale decide the note
    ACT_NOTE,          // a: note
    ACT_CC,            // a: controller, b: value
    ACT_SCALE,         // a: scale number, K0_UP (next) or K0_DOWN (previous)
    ACT_ROOT,          // a: 0-11, K0_UP or K0_DOWN
    ACT_OCTAVE,        // a: K0_UP or K0_DOWN
    ACT_CHANNEL,       // a: 1-16, K0_UP or K0_DOWN
    ACT_ALL_NOTES_OFF, // panic, every channel
    ACT_NUMPAD,        // switch to the plain number pad
    K0_ACTION_TYPES,
};

#define K0_UP 0x80
#define K0_DOWN 0x81

// Action flags. The low five bits are a channel (1-16) for this action alone; 0 = the profile's.
#define K0_CHANNEL_MASK 0x1F
#define K0_MOMENTARY 0x20 // undo on release (a controller goes back to 0)
#define K0_TOGGLE 0x40    // a controller alternates between its value and 0

typedef struct {
    uint8_t type, flags, a, b;
} k0_action_t;

// A slot with both fires tap on release, if released before hold_ms, and hold at hold_ms.
// With tap alone it fires on press. A pad always fires on press.
typedef struct {
    k0_action_t tap, hold;
} k0_slot_t;

enum k0_knob_mode {
    KNOB_ABSOLUTE, // controller value 0-127, starting at 64
    KNOB_RELATIVE, // 65 for a click right, 63 for a click left
    KNOB_ACTIONS,  // run the up or down action
};

typedef struct {
    uint8_t     mode, cc, step;
    k0_action_t up, down;
} k0_knob_t;

enum { KNOB_TURN, KNOB_PUSH_TURN, K0_KNOBS };

typedef struct {
    uint8_t   channel;  // 1-16
    uint8_t   root;     // 0 = C ... 11 = B
    int8_t    octave;   // pad 0 plays the root in this octave; 4 with root C is note 60
    uint8_t   scale;    // enum k0_scale
    uint8_t   velocity; // 1-127
    uint16_t  hold_ms;
    k0_slot_t slots[K0_KEYS];
    k0_knob_t knob[K0_KNOBS];
} k0_profile_t;

enum k0_scale {
    SC_MAJOR, SC_MINOR, SC_HARMONIC_MINOR, SC_MELODIC_MINOR, SC_DORIAN, SC_PHRYGIAN, SC_LYDIAN,
    SC_MIXOLYDIAN, SC_LOCRIAN, SC_MAJOR_PENTATONIC, SC_MINOR_PENTATONIC, SC_BLUES, SC_WHOLE_TONE,
    SC_HIRAJOSHI, SC_IN, SC_KUMOI, SC_PHRYGIAN_DOMINANT, SC_DOUBLE_HARMONIC, SC_BHAIRAV,
    SC_HUNGARIAN_MINOR, SC_CHROMATIC,
    K0_SCALES,
};

// Bit n set = n semitones above the root is in the scale.
extern const uint16_t k0_scale_masks[K0_SCALES];

// Loads the default profile and forgets every held key.
void k0_init(void);

// The live profile: read it for lights and reports, or change it between key events.
k0_profile_t *k0_profile(void);

// A key went down or up at time now (ms). Returns false when the key is not the engine's
// (ACT_KEYMAP, or a release whose press it never saw) and the keymap should handle it.
bool k0_key(uint8_t slot, bool pressed, uint32_t now);

// One click of the knob.
void k0_knob(bool clockwise);

// Call often: fires hold actions when their time comes.
void k0_tick(uint32_t now);

// Runs an action as a short press and release (for keys outside the slot table).
void k0_run(k0_action_t action);

// Stops everything held keys are sounding; their releases then do nothing.
// For changes of mode or profile.
void k0_release_all(void);

// The note pad plays in the current scale, root and octave, or -1 when it is out of MIDI's range.
int16_t k0_pad_note(uint8_t pad);

// Provided by the firmware (or the test). Channels are 1-16.
void k0_port_note_on(uint8_t channel, uint8_t note, uint8_t velocity);
void k0_port_note_off(uint8_t channel, uint8_t note);
void k0_port_cc(uint8_t channel, uint8_t controller, uint8_t value);
void k0_port_numpad(void);
