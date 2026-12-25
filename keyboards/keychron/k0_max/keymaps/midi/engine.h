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
#define K0_MAX_NOTES 5  // most notes of a chord in the tables
#define K0_KEY_NOTES 8  // most notes one key can hold down (a chord, its extensions and a bass note)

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
    ACT_CHORD,         // a: enum k0_chord; b: scale degree (diatonic chords) or root note (fixed ones)
    ACT_PROGRAM,       // a: program number
    ACT_LAYOUT,        // a: enum k0_layout, K0_UP or K0_DOWN
    ACT_PROFILE,       // a: 0-7, K0_UP or K0_DOWN
    ACT_SAVE,          // write the live profile to its place in storage
    ACT_ACCENT,        // while held, notes use the accent velocity
    ACT_LATCH,         // toggles latch: notes ring on after release, until the next ones
    ACT_TRANSPORT,     // a: enum k0_transport
    ACT_CHORD_MOD,     // a: enum k0_chord_mod. Shapes the chord pads while held; a tap alone leaves it on
    K0_ACTION_TYPES,
};

#define K0_UP 0x80
#define K0_DOWN 0x81

// Action flags. The low five bits are a channel (1-16) for this action alone; 0 = the profile's.
#define K0_CHANNEL_MASK 0x1F
#define K0_MOMENTARY 0x20 // undo on release: a controller goes back to 0; a scale, root, octave,
                          // channel or layout goes back to what it was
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

// What the pads (ACT_PAD) play.
enum k0_layout {
    LAY_SCALE,     // pad i is scale degree i
    LAY_ISO,       // scale-locked rows of 3: each row starts row_offset degrees above the one below
    LAY_CHROMATIC, // pad i is i semitones above the root
    LAY_CHORD,     // pad i is the profile's chord on scale degree i
    LAY_DRUM,      // pad i is drum_notes[i], on drum_channel
    K0_LAYOUTS,
};

enum k0_chord {
    // Diatonic: built from the current scale on a degree of it.
    CH_TRIAD, CH_SEVENTH, CH_SUS2, CH_SUS4, CH_POWER, CH_ADD9, CH_NINTH,
    // Fixed: the same semitones on any root note.
    CH_MAJOR, CH_MINOR, CH_DIM, CH_AUG, CH_MAJ7, CH_MIN7, CH_DOM7,
    K0_CHORDS,
};

enum k0_transport { TR_START, TR_STOP, TR_CONTINUE };

// What ACT_CHORD_MOD keys do to the pads of the chord layout, as they are struck and while they
// sound. A quality replaces the scale's own chord (the last one pressed counts; sus is sus4, and
// sus2 from the second tap); an extension adds its one note, from the scale or, under a quality,
// from that quality; sub adds the root an octave down; bass makes a pad play that note alone.
enum k0_chord_mod {
    CM_MAJOR, CM_MINOR, CM_SUS, CM_DIM,
    CM_SEVENTH, CM_NINTH, CM_ELEVENTH, CM_THIRTEENTH,
    CM_SUB, CM_BASS,
    K0_CHORD_MODS,
};

// Scales and chords of the user's own, kept beside the profiles and shared by all of them.
// As a scale number they follow the built-in ones (K0_SCALES + n); chords likewise (K0_CHORDS + n).
#define K0_CUSTOM_SCALES 8
#define K0_CUSTOM_CHORDS 8

typedef struct {
    uint8_t scales[K0_CUSTOM_SCALES][2];            // a 12-bit mask as k0_scale_masks, low byte first; 0 = not set
    uint8_t chords[K0_CUSTOM_CHORDS][K0_MAX_NOTES]; // semitones above the chord's root; 0xFF ends the list
} k0_tables_t;

// A press rule: what a key's light does when the key is pressed, with no host involved (lights.c).
enum k0_effect {
    FX_NONE,   // the rule is not used
    FX_FLASH,  // on for the time
    FX_FADE,   // on, fading out over the time
    FX_PULSE,  // up and down once over the time
    FX_BLINK,  // on and off while held; the time is one on and off
    FX_SOLID,  // on while held
    // These light other keys around the pressed one, out to radius keys:
    FX_RIPPLE, // a ring moving outward over the time
    FX_SPLASH, // a ripple that fades as it goes
    FX_CROSS,  // the key's row and column, spreading and fading
    FX_WIDE,   // the neighbours, dimmer further out, fading
    K0_EFFECTS,
};

// A rule's target, or a light command's: a slot, or one of these.
#define K0_T_PADS 0x7D     // every key whose tap is a pad
#define K0_T_CONTROLS 0x7E // every other key
#define K0_T_ALL 0x7F

typedef struct {
    uint8_t target, effect; // target: a slot or K0_T_*
    uint8_t r, g, b;        // 0-255
    uint8_t time_10ms;      // 0 = 150 ms
    uint8_t radius;         // spreading effects, in keys; 0 = 3
    uint8_t reserved;
} k0_rule_t;

#define K0_RULES 8

#define K0_PROFILES 8
#define K0_NAME 16

// Bytes only, so it is stored as it is (no padding).
typedef struct {
    char      name[K0_NAME]; // not always 0-terminated
    uint8_t   channel;       // 1-16
    uint8_t   root;          // 0 = C ... 11 = B
    int8_t    octave;        // pad 0 plays the root in this octave; 4 with root C is note 60
    uint8_t   scale;         // enum k0_scale, or K0_SCALES + n for custom scale n
    uint8_t   layout;        // enum k0_layout
    uint8_t   row_offset;    // LAY_ISO
    uint8_t   chord;         // LAY_CHORD: an enum k0_chord, or K0_CHORDS + n for custom chord n
    uint8_t   drum_channel;  // LAY_DRUM: 1-16, or 0 for the profile's channel
    uint8_t   velocity;      // 1-127
    uint8_t   accent;        // velocity while an ACT_ACCENT key is held
    uint8_t   humanize;      // each note's velocity varies by up to this much either way
    uint8_t   hold_10ms;     // how long a hold is, in 10 ms
    uint8_t   drum_notes[K0_PADS];
    uint8_t   reserved;
    k0_slot_t slots[K0_KEYS];
    k0_knob_t knob[K0_KNOBS];
    k0_rule_t rules[K0_RULES];
} k0_profile_t;

// Storage: a 4-byte header, then for each profile a valid mark, the profile and a checksum, then
// the custom tables the same way.
#define K0_STORAGE_SIZE (4 + K0_PROFILES * (sizeof(k0_profile_t) + 2) + sizeof(k0_tables_t) + 2)
#define K0_PROFILE_FORMAT 2 // changes whenever the stored layout does; older storage is set up anew

enum k0_scale {
    SC_MAJOR, SC_MINOR, SC_HARMONIC_MINOR, SC_MELODIC_MINOR, SC_DORIAN, SC_PHRYGIAN, SC_LYDIAN,
    SC_MIXOLYDIAN, SC_LOCRIAN, SC_MAJOR_PENTATONIC, SC_MINOR_PENTATONIC, SC_BLUES, SC_WHOLE_TONE,
    SC_HIRAJOSHI, SC_IN, SC_KUMOI, SC_PHRYGIAN_DOMINANT, SC_DOUBLE_HARMONIC, SC_BHAIRAV,
    SC_HUNGARIAN_MINOR, SC_CHROMATIC,
    K0_SCALES,
};

// Bit n set = n semitones above the root is in the scale.
extern const uint16_t k0_scale_masks[K0_SCALES];

// Loads the profile last selected from storage (the factory one where storage holds none) and
// forgets every held key.
void k0_init(void);

// Fills p with the factory profile for a place: the five layouts, then spares.
void k0_factory(uint8_t index, k0_profile_t *p);

// Stops what is sounding and switches to another stored profile.
void k0_select_profile(uint8_t index);
uint8_t k0_profile_index(void);

// Writes the live profile to its place in storage.
void k0_save(void);

// For a host that edits profiles (sysex.c). k0_profile_ok says whether a profile is safe to use;
// the functions taking one refuse it (false) when it is not.
bool    k0_profile_ok(const k0_profile_t *p);
uint8_t k0_checksum(const k0_profile_t *p);              // sum = 0x5A, then sum = sum * 31 + byte, for each byte
bool    k0_stored(uint8_t index, k0_profile_t *p);       // false: nothing stored there, p is the factory profile
bool    k0_store(uint8_t index, const k0_profile_t *p);  // also made live when index is the profile in use
bool    k0_set_live(const k0_profile_t *p);              // replaces the live profile, not the stored one
void    k0_forget(uint8_t index);                        // back to the factory profile

// The custom scales and chords. Setting changes what plays at once; k0_save_tables keeps it.
const k0_tables_t *k0_tables(void);
bool               k0_set_scale(uint8_t n, uint16_t mask);                           // the root (bit 0) is always in; 0 clears
bool               k0_set_chord(uint8_t n, const uint8_t *semitones, uint8_t count); // count 0 clears
void               k0_save_tables(void);

bool k0_latch(void); // whether latch is on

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

// Lets go of every held key as if fingers left it (latch keeps its notes; a key waiting to see
// whether it is a tap or a hold does neither); their real releases then do nothing.
void k0_let_go(void);
// Stops everything held keys are sounding; their releases then do nothing.
// For changes of mode or profile.
void k0_release_all(void);

// The notes pad plays in the current layout (more than one for a chord), written to notes, which
// holds K0_KEY_NOTES. Returns how many; notes out of MIDI's range are left out.
uint8_t k0_pad_notes(uint8_t pad, uint8_t *notes);

// The chord modifiers that are on (held or left on): a bit for each of enum k0_chord_mod, and
// K0_MOD_SUS2 beside the bit of CM_SUS where sus is sus2.
#define K0_MOD_SUS2 (1u << K0_CHORD_MODS)
uint16_t k0_chord_mods(void);

// Whether the key at a slot is a chord modifier that is on (held or left on), for its light.
bool k0_key_lit(uint8_t slot);

// The first of them, or -1.
int16_t k0_pad_note(uint8_t pad);

// Provided by the firmware (or the test). Channels are 1-16.
void k0_port_note_on(uint8_t channel, uint8_t note, uint8_t velocity);
void k0_port_note_off(uint8_t channel, uint8_t note);
void k0_port_cc(uint8_t channel, uint8_t controller, uint8_t value);
void k0_port_program(uint8_t channel, uint8_t program);
void k0_port_transport(uint8_t what); // enum k0_transport
void k0_port_numpad(void);
void k0_port_lights(bool on); // all the lights, kept over a power-off
// After it in the storage: the number pad's light effects (lights.c).
#define K0_LIGHTS_STORAGE 16
// Storage of K0_STORAGE_SIZE + K0_LIGHTS_STORAGE bytes that survives power-off.
void k0_port_read(uint16_t offset, void *data, uint16_t size);
void k0_port_write(uint16_t offset, const void *data, uint16_t size);
// Called once when the storage holds nothing of ours, before it is first written.
void k0_port_storage_new(void);
