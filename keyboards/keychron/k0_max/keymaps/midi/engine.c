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

enum phase {
    IDLE,
    DOWN, // the tap action fired on press and is held
    WAIT, // pressed; tap or hold not decided yet
    HELD, // the hold action fired and is held
    DEAD, // pressed, but nothing more will happen until release
};

enum sent { SENT_NONE, SENT_NOTES, SENT_CC };

// What a held key sent, so its release undoes exactly that whatever has changed since.
typedef struct {
    uint8_t  phase;
    uint8_t  toggled;
    uint32_t t0;
    uint8_t  sent, channel, count;
    uint8_t  data[K0_MAX_NOTES]; // notes, or one controller number
} held_t;

static k0_profile_t profile;
static held_t       held[K0_KEYS];
static int16_t      knob_value[K0_KNOBS];

#define ACT(...) ((k0_action_t){__VA_ARGS__})

k0_profile_t *k0_profile(void) {
    return &profile;
}

void k0_init(void) {
    memset(&profile, 0, sizeof profile);
    memset(held, 0, sizeof held);
    knob_value[KNOB_TURN] = knob_value[KNOB_PUSH_TURN] = 64;

    profile.channel  = 1;
    profile.root     = 0;
    profile.octave   = 4;
    profile.scale    = SC_MAJOR;
    profile.velocity = 127;
    profile.hold_ms  = 200;

    k0_slot_t *s = profile.slots;
    for (uint8_t i = 0; i < K0_PADS; i++) s[pad_slots[i]].tap = ACT(ACT_PAD, 0, i);
    s[S_FN].tap     = ACT(ACT_KEYMAP);
    s[S_M1].tap     = ACT(ACT_OCTAVE, 0, K0_UP);
    s[S_M2].tap     = ACT(ACT_OCTAVE, 0, K0_DOWN);
    s[S_M3].tap     = ACT(ACT_CHANNEL, 0, K0_UP);
    s[S_M4].tap     = ACT(ACT_CHANNEL, 0, K0_DOWN);
    s[S_BKSP].tap   = ACT(ACT_ALL_NOTES_OFF);
    s[S_MINUS].tap  = ACT(ACT_ROOT, 0, K0_DOWN);
    s[S_PLUS].tap   = ACT(ACT_ROOT, 0, K0_UP);
    s[S_ENTER].tap  = ACT(ACT_SCALE, 0, K0_UP);
    s[S_ENTER].hold = ACT(ACT_SCALE, 0, K0_DOWN);
    s[S_P0].tap     = ACT(ACT_CC, K0_MOMENTARY, 64, 127); // sustain pedal
    s[S_DOT].hold   = ACT(ACT_NUMPAD);

    profile.knob[KNOB_TURN]      = (k0_knob_t){KNOB_ABSOLUTE, 30, 2};
    profile.knob[KNOB_PUSH_TURN] = (k0_knob_t){KNOB_ABSOLUTE, 31, 2};
}

int16_t k0_pad_note(uint8_t pad) {
    uint16_t mask = k0_scale_masks[profile.scale < K0_SCALES ? profile.scale : SC_CHROMATIC];
    uint8_t  steps[12], n = 0;
    for (uint8_t i = 0; i < 12; i++) {
        if (mask & B(i)) steps[n++] = i;
    }
    int16_t note = 12 * (profile.octave + 1) + profile.root + 12 * (pad / n) + steps[pad % n];
    return note >= 0 && note <= 127 ? note : -1;
}

static bool sounding_elsewhere(const held_t *self, uint8_t channel, uint8_t note) {
    for (const held_t *h = held; h < held + K0_KEYS; h++) {
        if (h == self || h->sent != SENT_NOTES || h->channel != channel) continue;
        for (uint8_t i = 0; i < h->count; i++) {
            if (h->data[i] == note) return true;
        }
    }
    return false;
}

// Sends what releasing the key owes and forgets it.
static void undo(held_t *h) {
    if (h->sent == SENT_NOTES) {
        for (uint8_t i = 0; i < h->count; i++) {
            if (!sounding_elsewhere(h, h->channel, h->data[i])) k0_port_note_off(h->channel, h->data[i]);
        }
    } else if (h->sent == SENT_CC) {
        k0_port_cc(h->channel, h->data[0], 0);
    }
    h->sent  = SENT_NONE;
    h->count = 0;
}

static void play(held_t *h, uint8_t channel, int16_t note) {
    if (note < 0 || note > 127) return;
    k0_port_note_on(channel, note, profile.velocity);
    if (h && h->count < K0_MAX_NOTES) {
        h->sent             = SENT_NOTES;
        h->channel          = channel;
        h->data[h->count++] = note;
    } else {
        k0_port_note_off(channel, note); // nothing would release it later
    }
}

static uint8_t step(uint8_t value, uint8_t arg, uint8_t low, uint8_t high, bool wrap) {
    if (arg == K0_UP) return value < high ? value + 1 : wrap ? low : high;
    if (arg == K0_DOWN) return value > low ? value - 1 : wrap ? high : low;
    return arg >= low && arg <= high ? arg : value;
}

static void panic(void) {
    for (held_t *h = held; h < held + K0_KEYS; h++) {
        if (h->sent == SENT_NOTES) undo(h);
    }
    for (uint8_t channel = 1; channel <= 16; channel++) k0_port_cc(channel, 123, 0);
}

void k0_release_all(void) {
    for (held_t *h = held; h < held + K0_KEYS; h++) {
        undo(h);
        if (h->phase != IDLE) h->phase = DEAD;
    }
}

// The press side of an action. h records what the release must undo; NULL for a press that is
// released at once.
static void fire(k0_action_t a, held_t *h) {
    uint8_t channel = a.flags & K0_CHANNEL_MASK;
    if (channel < 1 || channel > 16) channel = profile.channel;

    switch (a.type) {
        case ACT_PAD:
            play(h, channel, k0_pad_note(a.a));
            break;
        case ACT_NOTE:
            play(h, channel, a.a);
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
            profile.scale = step(profile.scale, a.a, 0, K0_SCALES - 1, true);
            break;
        case ACT_ROOT:
            profile.root = step(profile.root, a.a, 0, 11, true);
            break;
        case ACT_OCTAVE:
            profile.octave = (int8_t)step(profile.octave + 1, a.a, 0, 10, false) - 1;
            break;
        case ACT_CHANNEL:
            profile.channel = step(profile.channel, a.a, 1, 16, true);
            break;
        case ACT_ALL_NOTES_OFF:
            panic();
            break;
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
    const k0_slot_t *s = &profile.slots[slot];
    held_t          *h = &held[slot];

    if (pressed) {
        if (s->tap.type == ACT_KEYMAP) return false;
        if (h->phase != IDLE) return true; // a second press without a release: ignore
        h->t0 = now;
        if (s->hold.type != ACT_NONE && s->tap.type != ACT_PAD) {
            h->phase = WAIT;
        } else {
            h->phase = DOWN;
            fire(s->tap, h);
        }
        return true;
    }

    if (h->phase == IDLE) return false;
    if (h->phase == WAIT) {
        fire(s->tap, h);
    }
    undo(h);
    h->phase = IDLE;
    return true;
}

void k0_tick(uint32_t now) {
    for (uint8_t slot = 0; slot < K0_KEYS; slot++) {
        held_t *h = &held[slot];
        if (h->phase == WAIT && now - h->t0 >= profile.hold_ms) {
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
