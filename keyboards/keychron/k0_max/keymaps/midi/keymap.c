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

extern MidiDevice midi_device;

enum layers {
    MIDI, // every key is a note, the knob is a controller
    NUM,  // the stock number pad
    FN,
};

enum {
    CC_DN = QK_USER_0, // knob left: controller KNOB_CC down
    CC_UP,             // knob right: controller KNOB_CC up
};

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    // 26 notes, rising left to right and bottom to top: C (48 at the default octave) to C#2 (73).
    // The knob's press is the 27th, D2 (74). Fn + keys below move the octave and the channel.
    [MIDI] = LAYOUT_tenkey_27(
        MI_D2,   MI_A1,   MI_As1,  MI_B1,   MI_C2,
        MI_E1,   MI_F1,   MI_Fs1,  MI_G1,   MI_Gs1,
        MI_B,    MI_C1,   MI_Cs1,  MI_D1,   MI_Ds1,
        MI_G,    MI_Gs,   MI_A,    MI_As,
        MI_Ds,   MI_E,    MI_F,    MI_Fs,
        MO(FN),  MI_C,             MI_Cs,   MI_D ),

    [NUM] = LAYOUT_tenkey_27(
        KC_MUTE, KC_ESC,  KC_DEL,  KC_TAB,  KC_BSPC,
        MC_1,    KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        MC_2,    KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        MC_3,    KC_P4,   KC_P5,   KC_P6,
        MC_4,    KC_P1,   KC_P2,   KC_P3,
        MO(FN),  KC_P0,            KC_PDOT, KC_PENT ),

    // Keychron's Fn layer, plus: left column octave up/down and channel up/down,
    // Fn + minus switches between MIDI and number pad, Fn + plus is all notes off,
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
// clang-format on

// Turning sends KNOB_CC; turning while the knob is pushed sends KNOB_PUSH_CC, each with its own value.
static int16_t knob_value[2] = {64, 64};
static bool    knob_held     = false;

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    // The knob's push is matrix position [0,0] on every layer; track it whatever it is mapped to.
    if (record->event.type == KEY_EVENT && record->event.key.row == 0 && record->event.key.col == 0) {
        knob_held = record->event.pressed;
    }
    if (keycode == CC_DN || keycode == CC_UP) {
        if (record->event.pressed) {
            int16_t *v = &knob_value[knob_held ? 1 : 0];
            *v += keycode == CC_UP ? KNOB_STEP : -KNOB_STEP;
            if (*v < 0) *v = 0;
            if (*v > 127) *v = 127;
            midi_send_cc(&midi_device, midi_config.channel, knob_held ? KNOB_PUSH_CC : KNOB_CC, *v);
        }
        return false;
    }
    return true;
}
