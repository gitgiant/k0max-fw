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
#include "lights.h"
#include "sysex.h"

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
    HOST_TG,           // Fn + knob press: host mode on / off (sysex.h)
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

    // M1-M4 are F13-F16: ordinary keys no computer uses, for a synth that is paired over Bluetooth.
    // Fn is one too: F17 for a tap, F18 for as long as it is held (fn_watch).
    [NUM] = LAYOUT_tenkey_27(
        KC_MUTE, KC_ESC,  KC_DEL,  KC_TAB,  KC_BSPC,
        KC_F13,  KC_NUM,  KC_PSLS, KC_PAST, KC_PMNS,
        KC_F14,  KC_P7,   KC_P8,   KC_P9,   KC_PPLS,
        KC_F15,  KC_P4,   KC_P5,   KC_P6,
        KC_F16,  KC_P1,   KC_P2,   KC_P3,
        MO(FN),  KC_P0,            KC_PDOT, KC_PENT ),

    // Keychron's Fn layer, plus: left column octave up/down and channel up/down,
    // Fn + minus switches between controller and number pad, Fn + plus is all notes off,
    // Fn + Enter restarts into the bootloader for flashing, Fn + knob press toggles host mode
    // (lighting on / off stays on Fn + 0). From number pad mode: M1 and M4 held, then Fn (fn_watch).
    [FN] = LAYOUT_tenkey_27(
        HOST_TG, BT_HST1, BT_HST2, BT_HST3, P2P4G,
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

void k0_port_lights(bool on) {
    if (on) rgb_matrix_enable();
    else rgb_matrix_disable();
}

void k0_port_program(uint8_t channel, uint8_t program) {
    midi_send_programchange(&midi_device, channel - 1, program);
}

void k0_port_transport(uint8_t what) {
    if (what == TR_START) midi_send_start(&midi_device);
    if (what == TR_STOP) midi_send_stop(&midi_device);
    if (what == TR_CONTINUE) midi_send_continue(&midi_device);
}

void k0_port_sysex(const uint8_t *message, uint16_t size) {
    midi_send_array(&midi_device, size, (uint8_t *)message);
}

void k0_port_controller(void) {
    layer_off(NUM);
}

uint8_t k0_port_mode(void) {
    return layer_state_is(NUM);
}

// QMK hands over an incoming SysEx message three bytes at a time.
static void sysex_in(MidiDevice *device, uint16_t start, uint8_t length, uint8_t *data) {
    uint32_t now = timer_read32();
    for (uint8_t i = 0; i < length && i < 3; i++) k0_sysex_byte(data[i], now);
}

// Profiles live in the keymap's own block of the settings storage (EECONFIG_USER_DATA_SIZE).
_Static_assert(K0_STORAGE_SIZE + K0_LIGHTS_STORAGE <= EECONFIG_USER_DATA_SIZE, "profiles do not fit their storage");

void k0_port_read(uint16_t offset, void *data, uint16_t size) {
    eeprom_read_block(data, EECONFIG_USER_DATABLOCK + offset, size);
}

void k0_port_write(uint16_t offset, const void *data, uint16_t size) {
    eeprom_update_block(data, EECONFIG_USER_DATABLOCK + offset, size);
}

// The first start after this block was added or resized: VIA's saved keys sit after it and have
// moved, so they are reset too.
void eeconfig_init_via(void);
void k0_port_storage_new(void) {
    eeconfig_init_via();
}

// A settings reset (Fn held while plugging in, or Keychron's factory reset) forgets the profiles:
// the engine sets them up again at the next start.
void eeconfig_init_user_datablock(void) {
    uint8_t none[4] = {0};
    k0_port_write(0, none, sizeof none);
}

void keyboard_post_init_user(void) {
    k0_init();
    k0_lights_reset();
    k0_sysex_init();
    midi_register_sysex_callback(&midi_device, sysex_in);
}

// A host asked for the bootloader: its answer goes out first.
static uint32_t boot_at;

void k0_port_bootloader(void) {
    boot_at = timer_read32() | 1;
}

static void fn_tick(void);

void housekeeping_task_user(void) {
    fn_tick();
    k0_tick(timer_read32());
    k0_sysex_tick();
    if (boot_at && timer_elapsed32(boot_at) > 200) {
        k0_release_all();
        reset_keyboard();
    }
}

// The numpad's own lighting, as it was sent to the LEDs (rules.mk): what ours blends with. Some of its effects send
// only the LEDs that change, so it is also what has to be put back.
static uint8_t own_light[RGB_MATRIX_LED_COUNT][3];
static bool    drawing;

void __real_snled27351_set_color(int index, uint8_t red, uint8_t green, uint8_t blue);
void __real_snled27351_set_color_all(uint8_t red, uint8_t green, uint8_t blue);

void __wrap_snled27351_set_color(int index, uint8_t red, uint8_t green, uint8_t blue) {
    if (!drawing && index >= 0 && index < RGB_MATRIX_LED_COUNT) {
        own_light[index][0] = red, own_light[index][1] = green, own_light[index][2] = blue;
    }
    __real_snled27351_set_color(index, red, green, blue);
}

void __wrap_snled27351_set_color_all(uint8_t red, uint8_t green, uint8_t blue) {
    for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        own_light[i][0] = red, own_light[i][1] = green, own_light[i][2] = blue;
    }
    __real_snled27351_set_color_all(red, green, blue);
}

// The host's lights, the press rules and the number pad's effects, over whatever the numpad's own lighting drew.
// They follow its brightness setting, and so its power limit.
bool rgb_matrix_indicators_user(void) {
    static bool drew;
    uint8_t     val = rgb_matrix_get_val();
    bool        any = val && k0_lights_begin(timer_read32());
    if (!any && !drew) return true;
    drawing = true;
    for (uint8_t i = 0; i < K0_LEDS; i++) {
        uint8_t rgb[3];
        for (uint8_t j = 0; j < 3; j++) { // at full brightness, rounded so that it comes back the same
            uint32_t full = (own_light[i][j] * 255u + val - 1) / (val ? val : 1);
            rgb[j]        = full > 255 ? 255 : full;
        }
        if (any && k0_lights_led(i, rgb)) {
            rgb_matrix_set_color(i, rgb[0] * val / 255, rgb[1] * val / 255, rgb[2] * val / 255);
        } else {
            rgb_matrix_set_color(i, own_light[i][0], own_light[i][1], own_light[i][2]);
        }
    }
    drawing = false;
    drew    = any;
    return true;
}

// Leaving the controller by any route (Fn + minus too) stops what is sounding, and leaves host mode.
layer_state_t layer_state_set_user(layer_state_t state) {
    if (layer_state_cmp(state, NUM) && !layer_state_is(NUM)) {
        k0_set_host(false);
        k0_release_all();
    }
    return state;
}

// The lock lights a host sets: a paired synth sends its light settings with them. Num Lock stays a lock light.
bool led_update_user(led_t leds) {
    return !k0_lights_link(leds.raw, timer_read32());
}

// Fn in number pad mode is a key of the synth's: a tap is F17, sent as it is let go. Held it is F18 until it is let
// go, from FN_HOLD on or from the first key that plays, so that a synth can record what is played meanwhile: the other
// keys stay the number pad's. The Fn layer (lights, Bluetooth, the bootloader, back to the controller) is there only if
// M1 and M4 are both down when Fn is pressed: nobody does that while playing. In controller mode Fn is as ever.
#define FN_HOLD 300
static bool     fn_down, fn_alone, fn_held, m1_down, m4_down;
static uint32_t fn_at;

static void fn_record(void) {
    if (fn_held) return;
    fn_held = true;
    register_code(KC_F18);
}

// True if it took the key.
static bool fn_watch(uint16_t keycode, keyrecord_t *record) {
    const bool pressed = record->event.pressed;
    if (keycode != MO(FN)) {
        if (record->event.type == KEY_EVENT) {
            uint8_t slot = slot_at[record->event.key.row][record->event.key.col];
            if (slot == S_M1) m1_down = pressed;
            if (slot == S_M4) m4_down = pressed;
            if (pressed && fn_down && record->event.key.row > 0 && record->event.key.col > 0) fn_record(); // before the key's own report
        }
        if (pressed) fn_alone = false;
        return false;
    }
    if (pressed) {
        if (get_highest_layer(layer_state) != NUM || (m1_down && m4_down)) return false;
        fn_down = fn_alone = true;
        fn_at   = timer_read32();
        return true;
    }
    if (!fn_down) return false;
    if (fn_held) unregister_code(KC_F18);
    else if (fn_alone) tap_code_delay(KC_F17, 20);
    fn_down = fn_alone = fn_held = false;
    return true;
}

static void fn_tick(void) {
    if (fn_down && timer_elapsed32(fn_at) >= FN_HOLD) fn_record();
}

// The knob held down in number pad mode is F19 for as long as it is held, so that a host can tell pressed and turned
// from turned: the volume keys share one report with mute, and would hide it. Mute comes as it is let go, if it was
// not turned.
static bool knob_down, knob_turned;

static bool knob_watch(uint16_t keycode, keyrecord_t *record) {
    if (record->event.type != KEY_EVENT) {
        if (record->event.pressed) knob_turned = true;
        return false;
    }
    if (keycode != KC_MUTE || (record->event.pressed ? get_highest_layer(layer_state) != NUM : !knob_down)) return false;
    knob_down = record->event.pressed;
    if (knob_down) {
        knob_turned = false;
        register_code(KC_F19);
    } else {
        unregister_code(KC_F19);
        if (!knob_turned) tap_code_delay(KC_MUTE, 20);
    }
    return true;
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (fn_watch(keycode, record)) return false;
    if (record->event.type == KEY_EVENT && (!record->event.pressed || get_highest_layer(layer_state) == NUM)) {
        k0_lights_pad_key(slot_at[record->event.key.row][record->event.key.col], record->event.pressed, timer_read32());
    }
    if (knob_watch(keycode, record)) return false;
    // Host mode: the controller layer's keys and knob go to the host, Fn stays Fn. A key held
    // since before host mode came on is still the engine's when it is let go.
    if (k0_host() && get_highest_layer(layer_state) == MIDI && !IS_QK_MOMENTARY(keycode)) {
        if (record->event.type == KEY_EVENT) {
            uint8_t slot = slot_at[record->event.key.row][record->event.key.col];
            if (!record->event.pressed && k0_key(slot, false, timer_read32())) return false;
            if (slot < K0_KEYS) k0_host_key(slot, record->event.pressed);
            return false;
        }
        if (keycode == CC_DN || keycode == CC_UP) {
            if (record->event.pressed) k0_host_knob(keycode == CC_UP);
            return false;
        }
    }
    if (keycode == HOST_TG) {
        if (record->event.pressed) k0_set_host(!k0_host());
        return false;
    }
    if (record->event.type == KEY_EVENT) {
        uint8_t slot = slot_at[record->event.key.row][record->event.key.col];
        // A press is the engine's while the controller layer is on top; a release is the
        // engine's whenever it took the press, whatever the layers are by then.
        uint32_t now = timer_read32();
        if (record->event.pressed ? get_highest_layer(layer_state) == MIDI && k0_key(slot, true, now) : k0_key(slot, false, now)) {
            k0_lights_key(slot, record->event.pressed, now); // after the notes are out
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

// The C library's rand() brings its printf and malloc along, 3.6 KB for the one effect that uses it (Digital Rain).
// Like the library's, this one runs from 0 to RAND_MAX (31 bits).
_Static_assert(RAND_MAX == 0x7FFFFFFF, "rand() below gives 31 bits");
int rand(void) {
    static uint32_t seed = 1;
    seed = seed * 1664525 + 1013904223;
    return seed >> 1;
}
