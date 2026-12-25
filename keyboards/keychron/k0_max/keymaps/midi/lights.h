/* K0 Max lights drawn over the numpad's own: the host's layer and the press rules.
 *
 * Plain C with no QMK in it, as engine.c. keymap.c asks it for each LED's colour once a frame, so
 * nothing here runs when a key is pressed beyond noting the press.
 *
 * From the bottom up: the numpad's own lighting, the host's layer, the press rules, the number pad's
 * keys as a synth uses them.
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

// Forgets the host's layer and every running effect, and reads the stored effects.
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

// Number pad mode, for a synth that is paired: what a key is to it, each with an effect of its own.
enum k0_pad_thing {
    PAD_NOTES,  // 1-9 as single notes
    PAD_CHORDS, // and as chords
    PAD_M1,     // from here on the modifiers, while they are held
    PAD_NUM,
    PAD_SLASH,
    PAD_STAR,
    PAD_MINUS,
    PAD_PLUS,
    PAD_ENTER,
    PAD_ZERO,
    K0_PAD_THINGS,
    PAD_SET_CHORDS = 16, // k0_lights_pad_set: 1-9 play notes (0) or chords (1)
    PAD_SET_TONE,        // and how dark (0) or bright (K0_TONE_MAX) the scale or chord is
    PAD_SET_LIGHTS = 53, // every light on the numpad on (1) or off (0); up to 52 are fxlights.h's
};
#define K0_TONE_MAX 14

enum k0_pad_effect {
    PFX_OFF,
    PFX_GLOW,    // the key alone, fading as it is let go
    PFX_RIPPLE,  // one ring from the key
    PFX_BLOOM,   // light opens from the key and stays while it is held
    PFX_RAINBOW, // colours drift across
    PFX_SPIN,    // a beam turns round the 5
    PFX_BREATHE, // all keys swell together
    PFX_SPARKLE, // keys flash at random and fade
    PFX_SCAN,    // a line runs down and up
    PFX_RINGS,   // rings keep spreading from the key
    PFX_FLIP,    // a chequerboard swaps over
    PFX_RISE,    // waves roll up from the bottom
    PFX_PUMP,    // a beat jumps up from the bottom row and sinks back
    PFX_BOUNCE,  // a ball of light bounces about, over the other modifiers' effects
    PFX_SWELL,   // one thick, slow ring after another from the key
    PFX_DROPS,   // thin quick rings open here and there, over the other modifiers' effects
    K0_PAD_EFFECTS,
};

void k0_lights_pad_key(uint8_t slot, bool pressed, uint32_t now);
// The effect of a thing (stored: it survives power-off), or a PAD_SET_ value. False for one out of range.
bool k0_lights_pad_set(uint8_t what, uint8_t value);
// The same from a synth over Bluetooth, where a keyboard's lock lights are all a host can send
// (docs/PROTOCOL.md, "Over Bluetooth"). True if the change was part of a message.
bool k0_lights_link(uint8_t leds, uint32_t now);

// Once a frame: k0_lights_begin, which returns false when there is nothing to draw, then
// k0_lights_led for each LED: rgb holds the numpad's own light and is drawn over, so that effects come in and go
// out over it. False where nothing is drawn.
bool k0_lights_begin(uint32_t now);
bool k0_lights_led(uint8_t led, uint8_t rgb[3]);
