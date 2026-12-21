/* K0 Max controller engine. See engine.h.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "engine.h"

#include <string.h>

#define B(n) (1u << (n))
#define SCALE7(a, b, c, d, e, f, g) (B(a) | B(b) | B(c) | B(d) | B(e) | B(f) | B(g))
#define SCALE6(a, b, c, d, e, f) (B(a) | B(b) | B(c) | B(d) | B(e) | B(f))
#define SCALE5(a, b, c, d, e) (B(a) | B(b) | B(c) | B(d) | B(e))

const uint16_t k0_scale_masks[K0_SCALES] = {
    [SC_MAJOR]             = SCALE7(0, 2, 4, 5, 7, 9, 11),
    [SC_MINOR]             = SCALE7(0, 2, 3, 5, 7, 8, 10),
    [SC_HARMONIC_MINOR]    = SCALE7(0, 2, 3, 5, 7, 8, 11),
    [SC_MELODIC_MINOR]     = SCALE7(0, 2, 3, 5, 7, 9, 11),
    [SC_DORIAN]            = SCALE7(0, 2, 3, 5, 7, 9, 10),
    [SC_PHRYGIAN]          = SCALE7(0, 1, 3, 5, 7, 8, 10),
    [SC_LYDIAN]            = SCALE7(0, 2, 4, 6, 7, 9, 11),
    [SC_MIXOLYDIAN]        = SCALE7(0, 2, 4, 5, 7, 9, 10),
    [SC_LOCRIAN]           = SCALE7(0, 1, 3, 5, 6, 8, 10),
    [SC_MAJOR_PENTATONIC]  = SCALE5(0, 2, 4, 7, 9),
    [SC_MINOR_PENTATONIC]  = SCALE5(0, 3, 5, 7, 10),
    [SC_BLUES]             = SCALE6(0, 3, 5, 6, 7, 10),
    [SC_WHOLE_TONE]        = SCALE6(0, 2, 4, 6, 8, 10),
    [SC_HIRAJOSHI]         = SCALE5(0, 2, 3, 7, 8),
    [SC_IN]                = SCALE5(0, 1, 5, 7, 8),
    [SC_KUMOI]             = SCALE5(0, 2, 3, 7, 9),
    [SC_PHRYGIAN_DOMINANT] = SCALE7(0, 1, 4, 5, 7, 8, 10),
    [SC_DOUBLE_HARMONIC]   = SCALE7(0, 1, 4, 5, 7, 8, 11),
    [SC_BHAIRAV]           = SCALE7(0, 1, 4, 5, 7, 8, 11),
    [SC_HUNGARIAN_MINOR]   = SCALE7(0, 2, 3, 6, 7, 8, 11),
    [SC_CHROMATIC]         = 0x0FFF,
};

// The 15 same-size keys, pad 0 bottom-left, left to right, then up.
static const uint8_t pad_slots[K0_PADS] = {
    S_P1, S_P2, S_P3, S_P4, S_P5, S_P6, S_P7, S_P8, S_P9, S_NUM, S_SLASH, S_STAR, S_ESC, S_DEL, S_TAB,
};

// Scale degrees a diatonic chord stacks, then semitones of the fixed chords. 0xFF ends a list.
static const uint8_t chord_steps[K0_CHORDS][K0_MAX_NOTES] = {
    [CH_TRIAD] = {0, 2, 4, 0xFF},   [CH_SEVENTH] = {0, 2, 4, 6, 0xFF}, [CH_SUS2] = {0, 1, 4, 0xFF},
    [CH_SUS4] = {0, 3, 4, 0xFF},    [CH_POWER] = {0, 4, 0xFF},         [CH_ADD9] = {0, 2, 4, 8, 0xFF},
    [CH_NINTH] = {0, 2, 4, 6, 8},   [CH_MAJOR] = {0, 4, 7, 0xFF},      [CH_MINOR] = {0, 3, 7, 0xFF},
    [CH_DIM] = {0, 3, 6, 0xFF},     [CH_AUG] = {0, 4, 8, 0xFF},        [CH_MAJ7] = {0, 4, 7, 11, 0xFF},
    [CH_MIN7] = {0, 3, 7, 10, 0xFF}, [CH_DOM7] = {0, 4, 7, 10, 0xFF},
};

// A General MIDI kit for the drum layout.
static const uint8_t gm_kit[K0_PADS] = {36, 38, 42, 46, 41, 45, 48, 49, 51, 37, 39, 44, 56, 54, 53};

enum phase {
    IDLE,
    DOWN, // the tap action fired on press and is held
    WAIT, // pressed; tap or hold not decided yet
    HELD, // the hold action fired and is held
    DEAD, // pressed, but nothing more will happen until release
};

enum sent { SENT_NONE, SENT_NOTES, SENT_CC, SENT_STATE, SENT_ACCENT, SENT_MOD };

enum quality { Q_NONE, Q_MAJOR, Q_MINOR, Q_SUS4, Q_SUS2, Q_DIM };

// What a held key sent, so its release undoes exactly that whatever has changed since.
typedef struct {
    uint8_t  phase;
    uint8_t  toggled;
    uint32_t t0;
    uint8_t  sent, channel, count;
    uint8_t  bass;               // the pad was struck as a bass note: chord modifiers leave it be
    // Notes; or a controller number; or an action type and the old value; or a chord modifier,
    // the count of strikes at its press, the quality it holds and the one a tap would leave on.
    uint8_t data[K0_KEY_NOTES];
} held_t;

#define K0_LATCHED 16

static k0_profile_t profile;
static uint8_t      profile_index;
static held_t       held[K0_KEYS];
static int16_t      knob_value[K0_KNOBS];
static uint8_t      accents; // ACT_ACCENT keys held
static bool         latch;
static struct {
    uint8_t channel, note;
} latched[K0_LATCHED];
static uint8_t  latched_count;
static uint32_t noise = 1;
static uint8_t  locked_quality; // chord modifiers left on by a tap: an enum quality,
static uint16_t locked_mods;    // and the bits of the others
static uint8_t  strikes;        // counts notes started, to tell a modifier's tap from its use
static k0_tables_t tables;

#define ACT(...) ((k0_action_t){__VA_ARGS__})

_Static_assert(sizeof(k0_profile_t) == K0_NAME + 12 + K0_PADS + 1 + 8 * K0_KEYS + 11 * K0_KNOBS + 8 * K0_RULES, "k0_profile_t has padding");

k0_profile_t *k0_profile(void) {
    return &profile;
}

uint8_t k0_profile_index(void) {
    return profile_index;
}

void k0_factory(uint8_t index, k0_profile_t *p) {
    static const char *const names[K0_PROFILES] = {"Scale", "Iso", "Chromatic", "Chords", "Drums", "Spare 6", "Spare 7", "Spare 8"};
    memset(p, 0, sizeof *p);
    strncpy(p->name, names[index % K0_PROFILES], K0_NAME);
    p->channel    = 1;
    p->octave     = 4;
    p->scale      = SC_MAJOR;
    p->layout     = index < K0_LAYOUTS ? index : LAY_SCALE;
    p->row_offset = 3;
    p->chord      = CH_TRIAD;
    p->velocity   = 127;
    p->accent     = 127;
    p->hold_10ms  = 20;
    memcpy(p->drum_notes, gm_kit, K0_PADS);

    k0_slot_t *s = p->slots;
    for (uint8_t i = 0; i < K0_PADS; i++) s[pad_slots[i]].tap = ACT(ACT_PAD, 0, i);
    s[S_FN].tap     = ACT(ACT_KEYMAP);
    s[S_M1].tap     = ACT(ACT_OCTAVE, 0, K0_UP);
    s[S_M2].tap     = ACT(ACT_OCTAVE, 0, K0_DOWN);
    s[S_M3].tap     = ACT(ACT_PROFILE, 0, K0_UP);
    s[S_M3].hold    = ACT(ACT_PROFILE, 0, K0_DOWN);
    s[S_M4].tap     = ACT(ACT_LAYOUT, 0, K0_UP);
    s[S_M4].hold    = ACT(ACT_SAVE);
    s[S_BKSP].tap   = ACT(ACT_ALL_NOTES_OFF);
    s[S_MINUS].tap  = ACT(ACT_ROOT, 0, K0_DOWN);
    s[S_PLUS].tap   = ACT(ACT_ROOT, 0, K0_UP);
    s[S_ENTER].tap  = ACT(ACT_SCALE, 0, K0_UP);
    s[S_ENTER].hold = ACT(ACT_SCALE, 0, K0_DOWN);
    s[S_P0].tap     = ACT(ACT_CC, K0_MOMENTARY, 64, 127); // sustain pedal
    s[S_DOT].tap    = ACT(ACT_LATCH);
    s[S_DOT].hold   = ACT(ACT_NUMPAD);

    p->knob[KNOB_TURN]      = (k0_knob_t){KNOB_ABSOLUTE, 30, 2};
    p->knob[KNOB_PUSH_TURN] = (k0_knob_t){KNOB_ABSOLUTE, 31, 2};

    p->rules[0] = (k0_rule_t){K0_T_PADS, FX_FADE, 255, 255, 255, 25}; // a pad lights as it is hit

    if (p->layout == LAY_CHORD) {
        // Chords on 1 to 9; around them the keys that shape them (enum k0_chord_mod, in its order).
        static const uint8_t mods[K0_CHORD_MODS] = {S_ESC, S_DEL, S_TAB, S_BKSP, S_NUM, S_SLASH, S_STAR, S_MINUS, S_P0, S_DOT};
        for (uint8_t i = 0; i < K0_CHORD_MODS; i++) s[mods[i]] = (k0_slot_t){ACT(ACT_CHORD_MOD, 0, i), ACT(ACT_NONE)};
        s[S_PLUS].hold = ACT(ACT_ROOT, 0, K0_DOWN); // the root: a tap up, a hold down
        p->octave      = 3;
    }
    if (p->layout == LAY_DRUM) {
        p->drum_channel = 10;
        p->velocity     = 90;
        s[S_P0].tap     = ACT(ACT_ACCENT); // the 0 key hits harder
    }
}

// ---- storage ----

#define MAGIC0 'K'
#define MAGIC1 '0'
#define FORMAT K0_PROFILE_FORMAT
#define VALID 0xA5
#define RECORD (sizeof(k0_profile_t) + 2)
#define TABLES_AT (4 + K0_PROFILES * RECORD)

static uint8_t sum_of(const void *data, uint16_t size) {
    uint8_t sum = 0x5A;
    for (const uint8_t *b = data; b < (const uint8_t *)data + size; b++) sum = (uint8_t)(sum * 31 + *b);
    return sum;
}

uint8_t k0_checksum(const k0_profile_t *p) {
    return sum_of(p, sizeof *p);
}

// A profile is used only if nothing in it can lead the engine astray.
bool k0_profile_ok(const k0_profile_t *p) {
    if (p->channel < 1 || p->channel > 16 || p->root > 11 || p->octave < -1 || p->octave > 9) return false;
    if (p->scale >= K0_SCALES + K0_CUSTOM_SCALES || p->layout >= K0_LAYOUTS || p->chord >= K0_CHORDS + K0_CUSTOM_CHORDS || p->drum_channel > 16) return false;
    if (p->velocity < 1 || p->velocity > 127 || p->accent < 1 || p->accent > 127) return false;
    for (uint8_t i = 0; i < K0_KEYS; i++) {
        if (p->slots[i].tap.type >= K0_ACTION_TYPES || p->slots[i].hold.type >= K0_ACTION_TYPES) return false;
    }
    for (uint8_t i = 0; i < K0_KNOBS; i++) {
        if (p->knob[i].mode > KNOB_ACTIONS || p->knob[i].up.type >= K0_ACTION_TYPES || p->knob[i].down.type >= K0_ACTION_TYPES) return false;
    }
    for (uint8_t i = 0; i < K0_RULES; i++) {
        if (p->rules[i].effect >= K0_EFFECTS || (p->rules[i].target >= K0_KEYS && p->rules[i].target < K0_T_PADS)) return false;
    }
    return true;
}

bool k0_stored(uint8_t index, k0_profile_t *p) {
    uint8_t mark, sum;
    index %= K0_PROFILES;
    k0_port_read(4 + index * RECORD, &mark, 1);
    k0_port_read(4 + index * RECORD + 1, p, sizeof *p);
    k0_port_read(4 + index * RECORD + 1 + sizeof *p, &sum, 1);
    if (mark == VALID && sum == k0_checksum(p) && k0_profile_ok(p)) return true;
    k0_factory(index, p);
    return false;
}

static void write_profile(uint8_t index, const k0_profile_t *p) {
    uint8_t mark = VALID, sum = k0_checksum(p);
    k0_port_write(4 + index * RECORD, &mark, 1);
    k0_port_write(4 + index * RECORD + 1, p, sizeof *p);
    k0_port_write(4 + index * RECORD + 1 + sizeof *p, &sum, 1);
}

static void load(uint8_t index) {
    k0_stored(index, &profile);
    profile_index = index;
    locked_quality = locked_mods = 0;
    knob_value[KNOB_TURN] = knob_value[KNOB_PUSH_TURN] = 64;
}

void k0_save(void) {
    write_profile(profile_index, &profile);
}

bool k0_set_live(const k0_profile_t *p) {
    if (!k0_profile_ok(p)) return false;
    k0_release_all();
    profile = *p;
    return true;
}

bool k0_store(uint8_t index, const k0_profile_t *p) {
    if (index >= K0_PROFILES || !k0_profile_ok(p)) return false;
    write_profile(index, p);
    if (index == profile_index) k0_set_live(p);
    return true;
}

void k0_forget(uint8_t index) {
    uint8_t none = 0;
    if (index >= K0_PROFILES) return;
    k0_port_write(4 + index * RECORD, &none, 1);
    if (index == profile_index) {
        k0_release_all();
        load(index);
    }
}

static void no_tables(void) {
    memset(tables.scales, 0, sizeof tables.scales);
    memset(tables.chords, 0xFF, sizeof tables.chords);
}

static void load_tables(void) {
    uint8_t mark, sum;
    k0_port_read(TABLES_AT, &mark, 1);
    k0_port_read(TABLES_AT + 1, &tables, sizeof tables);
    k0_port_read(TABLES_AT + 1 + sizeof tables, &sum, 1);
    if (mark != VALID || sum != sum_of(&tables, sizeof tables)) no_tables();
}

void k0_save_tables(void) {
    uint8_t mark = VALID, sum = sum_of(&tables, sizeof tables);
    k0_port_write(TABLES_AT, &mark, 1);
    k0_port_write(TABLES_AT + 1, &tables, sizeof tables);
    k0_port_write(TABLES_AT + 1 + sizeof tables, &sum, 1);
}

const k0_tables_t *k0_tables(void) {
    return &tables;
}

bool k0_set_scale(uint8_t n, uint16_t mask) {
    if (n >= K0_CUSTOM_SCALES || mask > 0x0FFF) return false;
    if (mask) mask |= 1;
    tables.scales[n][0] = mask & 0xFF;
    tables.scales[n][1] = mask >> 8;
    return true;
}

bool k0_set_chord(uint8_t n, const uint8_t *semitones, uint8_t count) {
    if (n >= K0_CUSTOM_CHORDS || count > K0_MAX_NOTES) return false;
    for (uint8_t i = 0; i < count; i++) {
        if (semitones[i] > 127) return false;
    }
    memset(tables.chords[n], 0xFF, K0_MAX_NOTES);
    memcpy(tables.chords[n], semitones, count);
    return true;
}

void k0_init(void) {
    memset(held, 0, sizeof held);
    accents = latched_count = 0;
    latch   = false;

    uint8_t header[4];
    k0_port_read(0, header, 4);
    if (header[0] != MAGIC0 || header[1] != MAGIC1 || header[2] != FORMAT || header[3] >= K0_PROFILES) {
        k0_port_storage_new();
        uint8_t none = 0;
        for (uint8_t i = 0; i < K0_PROFILES; i++) k0_port_write(4 + i * RECORD, &none, 1);
        k0_port_write(TABLES_AT, &none, 1);
        header[0] = MAGIC0, header[1] = MAGIC1, header[2] = FORMAT, header[3] = 0;
        k0_port_write(0, header, 4);
    }
    load_tables();
    load(header[3]);
}

void k0_select_profile(uint8_t index) {
    if (index >= K0_PROFILES) return;
    k0_release_all();
    load(index);
    k0_port_write(3, &index, 1);
}

bool k0_latch(void) {
    return latch;
}

// ---- notes ----

// A scale's mask; 0 for a custom scale that is not set.
static uint16_t scale_mask(uint8_t scale) {
    if (scale < K0_SCALES) return k0_scale_masks[scale];
    if (scale < K0_SCALES + K0_CUSTOM_SCALES) return (tables.scales[scale - K0_SCALES][0] | tables.scales[scale - K0_SCALES][1] << 8) & 0x0FFF;
    return 0;
}

static uint8_t scale_steps(uint8_t *steps) {
    uint16_t mask = scale_mask(profile.scale);
    uint8_t  n    = 0;
    if (!mask) mask = k0_scale_masks[SC_CHROMATIC];
    for (uint8_t i = 0; i < 12; i++) {
        if (mask & B(i)) steps[n++] = i;
    }
    return n;
}

static int16_t base_note(void) {
    return 12 * (profile.octave + 1) + profile.root;
}

// The note a number of scale degrees above the root.
static int16_t degree_note(uint8_t degree) {
    uint8_t steps[12], n = scale_steps(steps);
    return base_note() + 12 * (degree / n) + steps[degree % n];
}

static uint8_t add_note(uint8_t *notes, uint8_t count, int16_t note) {
    if (note >= 0 && note <= 127 && count < K0_KEY_NOTES) notes[count++] = note;
    return count;
}

// A chord's notes: diatonic ones on scale degree at, fixed and custom ones on root note at.
// A custom chord that is not set plays as a triad.
static const uint8_t *steps_of(uint8_t *chord) {
    if (*chord < K0_CHORDS) return chord_steps[*chord];
    if (*chord < K0_CHORDS + K0_CUSTOM_CHORDS && tables.chords[*chord - K0_CHORDS][0] != 0xFF) return tables.chords[*chord - K0_CHORDS];
    *chord = CH_TRIAD;
    return chord_steps[CH_TRIAD];
}

static uint8_t chord_notes(uint8_t chord, uint8_t at, uint8_t *notes) {
    uint8_t        count = 0;
    const uint8_t *steps = steps_of(&chord);
    for (uint8_t i = 0; i < K0_MAX_NOTES && steps[i] != 0xFF; i++) {
        count = add_note(notes, count, chord < CH_MAJOR ? degree_note(at + steps[i]) : at + steps[i]);
    }
    return count;
}

// Whether a chord number plays as a diatonic chord.
static bool diatonic(uint8_t chord) {
    return chord < CH_MAJOR || chord >= K0_CHORDS + K0_CUSTOM_CHORDS || (chord >= K0_CHORDS && tables.chords[chord - K0_CHORDS][0] == 0xFF);
}

// ---- chord modifiers ----

#define EXTENSIONS (B(CM_SEVENTH) | B(CM_NINTH) | B(CM_ELEVENTH) | B(CM_THIRTEENTH))

// Semitones of a forced quality: its triad, then its seventh, ninth, eleventh and thirteenth.
static const uint8_t quality_steps[][7] = {
    [Q_MAJOR] = {0, 4, 7, 11, 14, 17, 21}, [Q_MINOR] = {0, 3, 7, 10, 14, 17, 21}, [Q_SUS4] = {0, 5, 7, 10, 14, 17, 21},
    [Q_SUS2] = {0, 2, 7, 10, 14, 17, 21},  [Q_DIM] = {0, 3, 6, 9, 14, 17, 20},
};

// The modifiers in force: returns the quality (Q_NONE: the scale's own) and sets the bits of the
// others. Held keys add to those left on; of two qualities held, the later press counts.
static uint8_t mods_now(uint16_t *bits) {
    uint8_t  quality = locked_quality;
    uint32_t latest  = 0;
    bool     any     = false;
    *bits            = locked_mods;
    for (const held_t *h = held; h < held + K0_KEYS; h++) {
        if (h->sent != SENT_MOD) continue;
        if (h->data[0] >= CM_SEVENTH) {
            *bits |= B(h->data[0]);
        } else if (!any || h->t0 - latest < 0x80000000u) {
            quality = h->data[2];
            latest  = h->t0;
            any     = true;
        }
    }
    return quality;
}

static bool among(const uint8_t *list, uint8_t count, uint8_t value) {
    for (uint8_t i = 0; i < count; i++) {
        if (list[i] == value) return true;
    }
    return false;
}

// What a pad of the chord layout plays under the given modifiers.
static uint8_t pad_chord(uint8_t pad, uint8_t quality, uint16_t bits, uint8_t *notes) {
    int16_t root  = degree_note(pad);
    uint8_t chord = profile.chord, count = 0;
    if (bits & B(CM_BASS)) return add_note(notes, 0, root - 12);
    if (!quality && !(bits & (EXTENSIONS | B(CM_SUB)))) {
        // A fixed or custom chord sits on the scale note the pad would play.
        if (diatonic(chord)) return chord_notes(chord, pad, notes);
        return root >= 0 && root <= 127 ? chord_notes(chord, root, notes) : 0;
    }
    if (bits & B(CM_SUB)) count = add_note(notes, count, root - 12);
    if (quality) {
        for (uint8_t i = 0; i < 7; i++) {
            if (i >= 3 && !(bits & B(CM_SEVENTH + i - 3))) continue;
            if (i == 1 && quality == Q_MAJOR && (bits & B(CM_ELEVENTH))) continue; // an eleventh over a major chord does without its third
            count = add_note(notes, count, root + quality_steps[quality][i]);
        }
        return count;
    }
    const uint8_t *steps = steps_of(&chord);
    uint8_t        size  = 0;
    while (size < K0_MAX_NOTES && steps[size] != 0xFF) size++;
    if (chord < CH_MAJOR) {
        // The scale's own chord: extensions stack more of its thirds.
        for (uint8_t i = 0; i < size; i++) {
            if (steps[i] == 2 && (bits & B(CM_ELEVENTH)) && degree_note(pad + 2) - root == 4) continue;
            count = add_note(notes, count, degree_note(pad + steps[i]));
        }
        for (uint8_t i = 0; i < 4; i++) {
            if ((bits & B(CM_SEVENTH + i)) && !among(steps, size, 6 + 2 * i)) count = add_note(notes, count, degree_note(pad + 6 + 2 * i));
        }
    } else {
        // A fixed chord: extensions as its third and fifth suggest.
        uint8_t like = among(steps, size, 3) ? (among(steps, size, 6) ? Q_DIM : Q_MINOR) : Q_MAJOR;
        for (uint8_t i = 0; i < size; i++) count = add_note(notes, count, root + steps[i]);
        for (uint8_t i = 0; i < 4; i++) {
            uint8_t step = quality_steps[like][3 + i];
            if (!(bits & B(CM_SEVENTH + i)) || among(steps, size, step)) continue;
            if (i == 0 && (among(steps, size, 9) || among(steps, size, 10) || among(steps, size, 11))) continue; // it has a seventh
            count = add_note(notes, count, root + step);
        }
    }
    return count;
}

uint16_t k0_chord_mods(void) {
    static const uint16_t qualities[] = {
        [Q_NONE] = 0, [Q_MAJOR] = B(CM_MAJOR), [Q_MINOR] = B(CM_MINOR), [Q_SUS4] = B(CM_SUS), [Q_SUS2] = B(CM_SUS) | K0_MOD_SUS2, [Q_DIM] = B(CM_DIM),
    };
    uint16_t bits;
    uint8_t  quality = mods_now(&bits);
    return bits | qualities[quality];
}

bool k0_key_lit(uint8_t slot) {
    if (slot >= K0_KEYS || profile.slots[slot].tap.type != ACT_CHORD_MOD) return false;
    uint8_t mod = profile.slots[slot].tap.a;
    return mod < K0_CHORD_MODS && (k0_chord_mods() & B(mod));
}

uint8_t k0_pad_notes(uint8_t pad, uint8_t *notes) {
    switch (profile.layout) {
        case LAY_ISO:
            return add_note(notes, 0, degree_note(pad / 3 * profile.row_offset + pad % 3));
        case LAY_CHROMATIC:
            return add_note(notes, 0, base_note() + pad);
        case LAY_CHORD: {
            uint16_t bits;
            uint8_t  quality = mods_now(&bits);
            return pad_chord(pad, quality, bits, notes);
        }
        case LAY_DRUM:
            return add_note(notes, 0, pad < K0_PADS ? profile.drum_notes[pad] : -1);
        default:
            return add_note(notes, 0, degree_note(pad));
    }
}

int16_t k0_pad_note(uint8_t pad) {
    uint8_t notes[K0_KEY_NOTES];
    return k0_pad_notes(pad, notes) ? notes[0] : -1;
}

static bool is_latched(uint8_t channel, uint8_t note) {
    for (uint8_t i = 0; i < latched_count; i++) {
        if (latched[i].channel == channel && latched[i].note == note) return true;
    }
    return false;
}

static bool held_by_a_key(const held_t *except, uint8_t channel, uint8_t note) {
    for (const held_t *h = held; h < held + K0_KEYS; h++) {
        if (h == except || h->sent != SENT_NOTES || h->channel != channel) continue;
        for (uint8_t i = 0; i < h->count; i++) {
            if (h->data[i] == note) return true;
        }
    }
    return false;
}

static bool any_notes_held(void) {
    for (const held_t *h = held; h < held + K0_KEYS; h++) {
        if (h->sent == SENT_NOTES) return true;
    }
    return false;
}

static void unlatch(void) {
    for (uint8_t i = 0; i < latched_count; i++) {
        if (!held_by_a_key(NULL, latched[i].channel, latched[i].note)) k0_port_note_off(latched[i].channel, latched[i].note);
    }
    latched_count = 0;
}

static void set_state(uint8_t type, uint8_t value);
static void revoice(void);

// Sends what releasing the key owes and forgets it. With stop, notes end even if latch is on.
static void undo(held_t *h, bool stop) {
    bool mod = h->sent == SENT_MOD;
    switch (h->sent) {
        case SENT_NOTES:
            for (uint8_t i = 0; i < h->count; i++) {
                uint8_t note = h->data[i];
                if (held_by_a_key(h, h->channel, note) || is_latched(h->channel, note)) continue;
                if (latch && !stop && latched_count < K0_LATCHED) {
                    latched[latched_count].channel = h->channel;
                    latched[latched_count++].note  = note;
                } else {
                    k0_port_note_off(h->channel, note);
                }
            }
            break;
        case SENT_CC:
            k0_port_cc(h->channel, h->data[0], 0);
            break;
        case SENT_STATE:
            set_state(h->data[0], h->data[1]);
            break;
        case SENT_ACCENT:
            if (accents) accents--;
            break;
    }
    h->sent  = SENT_NONE;
    h->count = 0;
    if (mod && !stop) revoice();
}

static uint8_t velocity(void) {
    int16_t v = accents ? profile.accent : profile.velocity;
    if (profile.humanize) {
        noise = noise * 1664525u + 1013904223u;
        v += (int16_t)((noise >> 16) % (2u * profile.humanize + 1)) - profile.humanize;
    }
    return v < 1 ? 1 : v > 127 ? 127 : v;
}

// Starts notes for a key. h records them for the release; NULL for a press released at once.
static void play(held_t *h, uint8_t channel, const uint8_t *notes, uint8_t count) {
    if (!count) return;
    if (latch && !any_notes_held()) unlatch(); // new notes after a pause replace the ringing ones
    strikes++;
    for (uint8_t i = 0; i < count; i++) k0_port_note_on(channel, notes[i], velocity());
    if (h) {
        h->sent    = SENT_NOTES;
        h->channel = channel;
        h->count   = count;
        memcpy(h->data, notes, count);
    } else {
        for (uint8_t i = 0; i < count; i++) k0_port_note_off(channel, notes[i]);
    }
}

// The chord modifiers changed: the chord pads that are down change to what they would play now,
// by the notes that differ.
static void revoice(void) {
    uint16_t bits;
    uint8_t  quality = mods_now(&bits);
    if (profile.layout != LAY_CHORD) return;
    bits &= ~B(CM_BASS);
    for (uint8_t slot = 0; slot < K0_KEYS; slot++) {
        held_t     *h   = &held[slot];
        k0_action_t tap = profile.slots[slot].tap;
        if (h->phase != DOWN || h->sent != SENT_NOTES || h->bass || tap.type != ACT_PAD) continue;
        uint8_t notes[K0_KEY_NOTES], old[K0_KEY_NOTES], old_count = h->count;
        uint8_t count = pad_chord(tap.a, quality, bits, notes);
        if (!count) continue;
        memcpy(old, h->data, old_count);
        memcpy(h->data, notes, count);
        h->count = count;
        for (uint8_t i = 0; i < old_count; i++) {
            if (!among(notes, count, old[i]) && !held_by_a_key(h, h->channel, old[i]) && !is_latched(h->channel, old[i])) k0_port_note_off(h->channel, old[i]);
        }
        for (uint8_t i = 0; i < count; i++) {
            if (!among(old, old_count, notes[i])) k0_port_note_on(h->channel, notes[i], velocity());
        }
    }
}

// What a tap of a chord modifier leaves on or takes off.
static void mod_tap(uint8_t mod, uint8_t quality) {
    if (mod >= CM_SEVENTH) {
        locked_mods ^= B(mod);
    } else {
        locked_quality = quality;
    }
}

static uint8_t step(uint8_t value, uint8_t arg, uint8_t low, uint8_t high, bool wrap) {
    if (arg == K0_UP) return value < high ? value + 1 : wrap ? low : high;
    if (arg == K0_DOWN) return value > low ? value - 1 : wrap ? high : low;
    return arg >= low && arg <= high ? arg : value;
}

// The settings an action can move and a momentary one puts back. Octave is kept as octave + 1.
static uint8_t get_state(uint8_t type) {
    switch (type) {
        case ACT_SCALE:
            return profile.scale;
        case ACT_ROOT:
            return profile.root;
        case ACT_OCTAVE:
            return profile.octave + 1;
        case ACT_CHANNEL:
            return profile.channel;
        default:
            return profile.layout;
    }
}

static void set_state(uint8_t type, uint8_t value) {
    switch (type) {
        case ACT_SCALE:
            profile.scale = step(profile.scale, value, 0, K0_SCALES + K0_CUSTOM_SCALES - 1, true);
            // Next and previous pass over the custom scales that are not set.
            for (uint8_t i = 0; i < K0_CUSTOM_SCALES && value >= K0_UP && !scale_mask(profile.scale); i++) {
                profile.scale = step(profile.scale, value, 0, K0_SCALES + K0_CUSTOM_SCALES - 1, true);
            }
            break;
        case ACT_ROOT:
            profile.root = step(profile.root, value, 0, 11, true);
            break;
        case ACT_OCTAVE:
            profile.octave = (int8_t)step(profile.octave + 1, value, 0, 10, false) - 1;
            break;
        case ACT_CHANNEL:
            profile.channel = step(profile.channel, value, 1, 16, true);
            break;
        case ACT_LAYOUT:
            profile.layout = step(profile.layout, value, 0, K0_LAYOUTS - 1, true);
            break;
    }
}

static void stop_notes(void) {
    for (held_t *h = held; h < held + K0_KEYS; h++) {
        if (h->sent == SENT_NOTES) undo(h, true);
    }
    unlatch();
}

void k0_let_go(void) {
    for (held_t *h = held; h < held + K0_KEYS; h++) {
        if (h->phase == IDLE) continue;
        undo(h, false);
        h->phase = DEAD;
    }
}

void k0_release_all(void) {
    for (held_t *h = held; h < held + K0_KEYS; h++) {
        undo(h, true);
        if (h->phase != IDLE) h->phase = DEAD;
    }
    unlatch();
}

// The press side of an action. h records what the release must undo; NULL for a press that is
// released at once.
static void fire(k0_action_t a, held_t *h) {
    uint8_t notes[K0_KEY_NOTES];
    uint8_t channel = a.flags & K0_CHANNEL_MASK;
    bool    own     = channel >= 1 && channel <= 16;
    if (!own) channel = profile.channel;

    switch (a.type) {
        case ACT_PAD:
            if (!own && profile.layout == LAY_DRUM && profile.drum_channel) channel = profile.drum_channel;
            play(h, channel, notes, k0_pad_notes(a.a, notes));
            if (h) {
                uint16_t bits;
                mods_now(&bits);
                h->bass = profile.layout == LAY_CHORD && (bits & B(CM_BASS));
            }
            break;
        case ACT_NOTE:
            play(h, channel, notes, add_note(notes, 0, a.a));
            break;
        case ACT_CHORD:
            play(h, channel, notes, chord_notes(a.a, a.b, notes));
            break;
        case ACT_CC: {
            uint8_t value = a.b;
            if ((a.flags & K0_TOGGLE) && h) {
                h->toggled = !h->toggled;
                if (!h->toggled) value = 0;
            }
            k0_port_cc(channel, a.a, value);
            if (a.flags & K0_MOMENTARY) {
                if (h) {
                    h->sent    = SENT_CC;
                    h->channel = channel;
                    h->data[0] = a.a;
                } else {
                    k0_port_cc(channel, a.a, 0);
                }
            }
            break;
        }
        case ACT_SCALE:
        case ACT_ROOT:
        case ACT_OCTAVE:
        case ACT_CHANNEL:
        case ACT_LAYOUT:
            if ((a.flags & K0_MOMENTARY) && h) {
                h->sent    = SENT_STATE;
                h->data[0] = a.type;
                h->data[1] = get_state(a.type);
            }
            set_state(a.type, a.a);
            break;
        case ACT_PROGRAM:
            k0_port_program(channel, a.a & 0x7F);
            break;
        case ACT_TRANSPORT:
            if (a.a <= TR_CONTINUE) k0_port_transport(a.a);
            break;
        case ACT_ACCENT:
            if (h) {
                h->sent = SENT_ACCENT;
                accents++;
            }
            break;
        case ACT_LATCH:
            latch = !latch;
            if (!latch) unlatch();
            break;
        case ACT_PROFILE:
            k0_select_profile(step(profile_index, a.a, 0, K0_PROFILES - 1, true));
            break;
        case ACT_SAVE:
            k0_save();
            break;
        case ACT_ALL_NOTES_OFF:
            stop_notes();
            for (channel = 1; channel <= 16; channel++) k0_port_cc(channel, 123, 0);
            break;
        case ACT_CHORD_MOD: {
            static const uint8_t qualities[] = {Q_MAJOR, Q_MINOR, Q_SUS4, Q_DIM};
            uint8_t              holds = Q_NONE, leaves = Q_NONE;
            if (a.a >= K0_CHORD_MODS) break;
            if (a.a == CM_SUS) {
                // sus4, then sus2 from the second tap, then off.
                bool on = locked_quality == Q_SUS4 || locked_quality == Q_SUS2;
                holds   = on ? Q_SUS2 : Q_SUS4;
                leaves  = locked_quality == Q_SUS2 ? Q_NONE : holds;
            } else if (a.a < CM_SEVENTH) {
                holds  = qualities[a.a];
                leaves = locked_quality == holds ? Q_NONE : holds;
            }
            if (h) {
                h->sent    = SENT_MOD;
                h->data[0] = a.a;
                h->data[1] = strikes;
                h->data[2] = holds;
                h->data[3] = leaves;
            } else {
                mod_tap(a.a, leaves);
            }
            revoice();
            break;
        }
        case ACT_NUMPAD:
            k0_release_all();
            k0_port_numpad();
            break;
    }
}

void k0_run(k0_action_t action) {
    fire(action, NULL);
}

bool k0_key(uint8_t slot, bool pressed, uint32_t now) {
    if (slot >= K0_KEYS) return false;
    k0_slot_t s = profile.slots[slot]; // a copy: the action may load another profile
    held_t   *h = &held[slot];
    noise += now;

    if (pressed) {
        if (s.tap.type == ACT_KEYMAP) return false;
        if (h->phase != IDLE) return true; // a second press without a release: ignore
        h->t0 = now;
        if (s.hold.type != ACT_NONE && s.tap.type != ACT_PAD) {
            h->phase = WAIT;
        } else {
            h->phase = DOWN;
            fire(s.tap, h);
        }
        return true;
    }

    if (h->phase == IDLE) return false;
    if (h->phase == WAIT) {
        h->phase = DOWN;
        fire(s.tap, h);
    }
    // A chord modifier let go soon, with nothing struck under it, was a tap.
    if (h->sent == SENT_MOD && now - h->t0 < profile.hold_10ms * 10u && h->data[1] == strikes) mod_tap(h->data[0], h->data[3]);
    undo(h, false);
    h->phase = IDLE;
    return true;
}

void k0_tick(uint32_t now) {
    for (uint8_t slot = 0; slot < K0_KEYS; slot++) {
        held_t *h = &held[slot];
        if (h->phase == WAIT && now - h->t0 >= profile.hold_10ms * 10u) {
            h->phase = HELD;
            fire(profile.slots[slot].hold, h);
        }
    }
}

void k0_knob(bool clockwise) {
    held_t *press  = &held[S_KNOB_PRESS];
    uint8_t which = press->phase != IDLE ? KNOB_PUSH_TURN : KNOB_TURN;
    if (press->phase == WAIT) press->phase = DEAD; // a push-and-turn is not a tap or a hold

    const k0_knob_t *k = &profile.knob[which];
    switch (k->mode) {
        case KNOB_ABSOLUTE: {
            int16_t v = knob_value[which] + (clockwise ? k->step : -k->step);
            v         = v < 0 ? 0 : v > 127 ? 127 : v;
            knob_value[which] = v;
            k0_port_cc(profile.channel, k->cc, v);
            break;
        }
        case KNOB_RELATIVE:
            k0_port_cc(profile.channel, k->cc, clockwise ? 65 : 63);
            break;
        case KNOB_ACTIONS:
            fire(clockwise ? k->up : k->down, NULL);
            break;
    }
}
