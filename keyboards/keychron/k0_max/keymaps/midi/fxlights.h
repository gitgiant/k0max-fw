/* K0 Max lights for a synth's live effects: in its FX mode the number pad's keys are effects, and the lights do what
 * the effects do to the sound, on the same beat. The numpad draws from its own keys, so a light starts with the press;
 * the synth sends what else it takes (docs/PROTOCOL.md, "Over Bluetooth").
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

// In the synth's order (LiveFx::Fx).
enum k0_fx {
    KFX_CHOP, KFX_REPEAT, KFX_REVERSE, KFX_FILTER, KFX_TREMOLO, KFX_CRUSH, KFX_REVERB, KFX_ECHO,
    KFX_TAPE, KFX_DROP, KFX_BUILD, KFX_PHASER, KFX_FLANGER, KFX_UP, KFX_DOWN, KFX_HALF,
    K0_FXS,
};

// What the synth sends; each value is 6 bits.
enum k0_fx_set {
    FXS_MODE = 18,                      // FX mode is on (1) or off (0)
    FXS_CHARACTER,                      // of each effect: how fast, how far (the synth's own steps)
    FXS_TEMPO = FXS_CHARACTER + K0_FXS, // in 0.1 bpm: the high 6 bits, then the low 6, which count from then on
    FXS_BEAT = FXS_TEMPO + 2,           // it is now this 1/16 of four bars (0 to 63)
    FXS_QUANTIZE,                       // effects start and stop on: 0 at once, 1/32, 1/16, 1/8, 1/4, a bar
    FXS_GLIDE,                          // the filter takes: 0 no time, 1/16, 1/8, 1/4, 1/2, a bar
    FXS_DJ,                             // the filter with nothing held: 0 dark, 20 off, 40 thin
    FXS_KEPT,                           // the effects that stay on with no key held: 3 x 6 bits, the lowest first
    FXS_COMBO = FXS_KEPT + 3,           // what M1, M2, M3 play: 3 x 6 bits each
    FXS_END = FXS_COMBO + 9,
};

void k0_fx_reset(void);
bool k0_fx_set(uint8_t what, uint8_t value, uint32_t now); // false: not one of these, or out of range
bool k0_fx_on(void);
void k0_fx_key(uint8_t slot, bool pressed, uint32_t now);
bool k0_fx_begin(uint32_t now); // once a frame, before k0_fx_led; false: nothing to draw
bool k0_fx_shows(void);         // what k0_fx_begin said
bool k0_fx_led(uint8_t slot, uint8_t rgb[3]);
