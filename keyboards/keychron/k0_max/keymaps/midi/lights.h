/* K0 Max lights drawn over the numpad's own: the host's layer and the press rules.
 *
 * Plain C with no QMK in it, as engine.c. keymap.c asks it for each LED's colour once a frame, so
 * nothing here runs when a key is pressed beyond noting the press.
 *
 * From the bottom up: the numpad's own lighting, the host's layer, the press rules.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define K0_LEDS 26 // one under every key but the knob: LED n is slot n + 1

// How the host's colour on a key behaves.
enum k0_host_effect {
    HFX_SOLID,
    HFX_BLINK, // on and off; rate is one on and off, in 20 ms (0 = half a second)
    HFX_PULSE, // up and down, likewise
    HFX_FADE,  // fades out over rate, then the key is transparent again
    K0_HOST_EFFECTS,
};

// What a level (0-127, sent often by a host that follows the sound) does to its target.
enum k0_level_style {
    LVL_OFF,
    LVL_METER, // a bar up the rows of pads; other keys as LVL_PULSE
    LVL_PULSE, // brightness
    LVL_HUE,   // colour, from blue (0) through green to red (127)
    K0_LEVEL_STYLES,
};

// Forgets the host's layer and every running effect.
void k0_lights_reset(void);

// The host's layer. Colours are 0-255. A target is a slot or K0_T_PADS, K0_T_CONTROLS, K0_T_ALL
// (engine.h). They return false for a value out of range.
bool k0_lights_set(uint8_t slot, uint8_t r, uint8_t g, uint8_t b, uint8_t effect, uint8_t rate, uint32_t now);
void k0_lights_frame(const uint8_t *rgb); // K0_LEDS colours of 3 bytes, all solid
bool k0_lights_transparent(uint8_t target); // shows the numpad's own light there again
void k0_lights_release(void);               // the whole layer transparent, levels off
// Draws with the colour the host set on the key, or white where it set none.
bool k0_lights_level(uint8_t target, uint8_t value, uint8_t style);

// A key went down or up: starts and ends the live profile's press rules for it.
void k0_lights_key(uint8_t slot, bool pressed, uint32_t now);

// Once a frame: k0_lights_begin, which returns false when there is nothing to draw, then
// k0_lights_led for each LED, which returns false where the numpad's own light shows.
bool k0_lights_begin(uint32_t now);
bool k0_lights_led(uint8_t led, uint8_t rgb[3]);
