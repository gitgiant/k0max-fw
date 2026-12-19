/* K0 Max as a general MIDI controller.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * Based on Keychron's default K0 Max keymap, Copyright 2025 @ Keychron (https://www.keychron.com).
 */

#include QMK_KEYBOARD_H
#include "keychron_common.h"
#include "engine.h"

extern MidiDevice midi_device;

enum layers {
    MIDI, // the controller: every key is a slot of engine.c's table, whatever this layer holds
    NUM,  // the stock number pad
    FN,
};

enum {
    CC_DN = QK_USER_0, // knob left
    CC_UP,             // knob right
    SLOT,              // placeholder for a key the slot table owns
};

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    // What these keys do is in the profile (engine.c), not here: process_record_user takes them
    // by position. Only a slot set to "keymap" (Fn by default) uses the key below.
    [MIDI] = LAYOUT_tenkey_27(
        SLOT,    SLOT,    SLOT,    SLOT,    SLOT,
        SLOT,    SLOT,    SLOT,    SLOT,    SLOT,
        SLOT,    SLOT,    SLOT,    SLOT,    SLOT,
        SLOT,    SLOT,    SLOT,    SLOT,
        SLOT,    SLOT,    SLOT,    SLOT,
        MO(FN),  SLOT,             SLOT,    SLOT ),

    [NUM] = LAYOUT_tenkey_27(
        KC_MUTE, KC_ESC,  KC_DEL,  KC_TAB,  KC_BSPC,
        MC_1,    KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        MC_2,    KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        MC_3,    KC_P4,   KC_P5,   KC_P6,
        MC_4,    KC_P1,   KC_P2,   KC_P3,
        MO(FN),  KC_P0,            KC_PDOT, KC_PENT ),

    // Keychron's Fn layer, plus: left column octave up/down and channel up/down,
    // Fn + minus switches between controller and number pad, Fn + plus is all notes off,
    // Fn + Enter restarts into the bootloader for flashing.
    [FN] = LAYOUT_tenkey_27(
        UG_TOGG, BT_HST1, BT_HST2, BT_HST3, P2P4G,
        MI_OCTU, UG_NEXT, UG_VALU, UG_HUEU, TG(NUM),
        MI_OCTD, UG_PREV, UG_VALD, UG_HUED, MI_AOFF,
        MI_CHNU, UG_SATU, UG_SPDU, KC_MPRV,
        MI_CHND, UG_SATD, UG_SPDD, KC_MPLY,
        _______, UG_TOGG,          KC_MNXT, QK_BOOT),
};

#if defined(ENCODER_MAP_ENABLE)
const uint16_t PROGMEM encoder_map[][NUM_ENCODERS][2] = {
    [MIDI] = {ENCODER_CCW_CW(CC_DN, CC_UP)},
    [NUM]  = {ENCODER_CCW_CW(KC_VOLD, KC_VOLU)},
    [FN]   = {ENCODER_CCW_CW(UG_VALD, UG_VALU)},
};
#endif // ENCODER_MAP_ENABLE

// Matrix position to slot.
static const uint8_t slot_at[MATRIX_ROWS][MATRIX_COLS] = {
    {S_KNOB_PRESS, S_ESC, S_DEL,      S_TAB,  S_BKSP},
    {S_M1,         S_NUM, S_SLASH,    S_STAR, S_MINUS},
    {S_M2,         S_P7,  S_P8,       S_P9,   S_PLUS},
    {S_M3,         S_P4,  S_P5,       S_P6,   K0_NO_SLOT},
    {S_M4,         S_P1,  S_P2,       S_P3,   K0_NO_SLOT},
    {S_FN,         S_P0,  K0_NO_SLOT, S_DOT,  S_ENTER},
};
// clang-format on

void k0_port_note_on(uint8_t channel, uint8_t note, uint8_t velocity) {
    midi_send_noteon(&midi_device, channel - 1, note, velocity);
}

void k0_port_note_off(uint8_t channel, uint8_t note) {
    midi_send_noteoff(&midi_device, channel - 1, note, 0);
}

void k0_port_cc(uint8_t channel, uint8_t controller, uint8_t value) {
    midi_send_cc(&midi_device, channel - 1, controller, value);
}

void k0_port_numpad(void) {
    layer_on(NUM);
}

void keyboard_post_init_user(void) {
    k0_init();
}

void housekeeping_task_user(void) {
    k0_tick(timer_read32());
}

// Leaving the controller by any route (Fn + minus too) stops what is sounding.
layer_state_t layer_state_set_user(layer_state_t state) {
    if (layer_state_cmp(state, NUM) && !layer_state_is(NUM)) k0_release_all();
    return state;
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.type == KEY_EVENT) {
        uint8_t slot = slot_at[record->event.key.row][record->event.key.col];
        // A press is the engine's while the controller layer is on top; a release is the
        // engine's whenever it took the press, whatever the layers are by then.
        if (record->event.pressed ? get_highest_layer(layer_state) == MIDI && k0_key(slot, true, timer_read32()) : k0_key(slot, false, timer_read32())) {
            return false;
        }
    }
    if (!record->event.pressed) return true;
    switch (keycode) {
        case CC_DN:
        case CC_UP:
            k0_knob(keycode == CC_UP);
            return false;
        // The Fn layer's MIDI keys act on the engine's state, not on QMK's own.
        case MI_OCTU:
            k0_run((k0_action_t){ACT_OCTAVE, 0, K0_UP});
            return false;
        case MI_OCTD:
            k0_run((k0_action_t){ACT_OCTAVE, 0, K0_DOWN});
            return false;
        case MI_CHNU:
            k0_run((k0_action_t){ACT_CHANNEL, 0, K0_UP});
            return false;
        case MI_CHND:
            k0_run((k0_action_t){ACT_CHANNEL, 0, K0_DOWN});
            return false;
        case MI_AOFF:
            k0_run((k0_action_t){ACT_ALL_NOTES_OFF});
            return false;
    }
    return true;
}
