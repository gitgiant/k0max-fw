/* K0 Max lights over the numpad's own. See lights.h.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "lights.h"

#include <string.h>

#include "engine.h"

typedef struct {
    uint8_t  on; // the host has a colour here
    uint8_t  r, g, b, effect, rate;
    uint8_t  style, level;
    uint32_t t0;
} host_t;

// A press rule at work.
typedef struct {
    k0_rule_t rule; // a copy: the profile may change while it runs
    uint8_t   on, slot, held;
    uint32_t  t0;
} event_t;

#define EVENTS 12

static host_t   host[K0_LEDS];
static event_t  events[EVENTS];
static uint32_t frame_now;

// Where each key is, in half keys from the top-left one (the tall and wide keys sit between rows
// and columns).
static const uint8_t place[K0_KEYS][2] = {
    [S_KNOB_PRESS] = {0, 0}, [S_ESC] = {2, 0}, [S_DEL] = {4, 0},   [S_TAB] = {6, 0},  [S_BKSP] = {8, 0},
    [S_M1] = {0, 2},         [S_NUM] = {2, 2}, [S_SLASH] = {4, 2}, [S_STAR] = {6, 2}, [S_MINUS] = {8, 2},
    [S_M2] = {0, 4},         [S_P7] = {2, 4},  [S_P8] = {4, 4},    [S_P9] = {6, 4},   [S_PLUS] = {8, 5},
    [S_M3] = {0, 6},         [S_P4] = {2, 6},  [S_P5] = {4, 6},    [S_P6] = {6, 6},
    [S_M4] = {0, 8},         [S_P1] = {2, 8},  [S_P2] = {4, 8},    [S_P3] = {6, 8},
    [S_FN] = {0, 10},        [S_P0] = {3, 10}, [S_DOT] = {6, 10},  [S_ENTER] = {8, 9},
};

static bool is_pad(uint8_t slot) {
    return k0_profile()->slots[slot].tap.type == ACT_PAD;
}

static bool in_target(uint8_t target, uint8_t slot) {
    switch (target) {
        case K0_T_ALL:
            return true;
        case K0_T_PADS:
            return is_pad(slot);
        case K0_T_CONTROLS:
            return !is_pad(slot);
        default:
            return target == slot;
    }
}

static bool target_ok(uint8_t target) {
    return target < K0_KEYS || (target >= K0_T_PADS && target <= K0_T_ALL);
}

void k0_lights_reset(void) {
    memset(host, 0, sizeof host);
    memset(events, 0, sizeof events);
}

bool k0_lights_set(uint8_t slot, uint8_t r, uint8_t g, uint8_t b, uint8_t effect, uint8_t rate, uint32_t now) {
    if (slot >= K0_KEYS || effect >= K0_HOST_EFFECTS) return false;
    if (slot == S_KNOB_PRESS) return true; // no light there
    host_t *h = &host[slot - 1];
    h->on     = 1;
    h->r = r, h->g = g, h->b = b;
    h->effect = effect;
    h->rate   = rate;
    h->t0     = now;
    return true;
}

void k0_lights_frame(const uint8_t *rgb) {
    for (uint8_t i = 0; i < K0_LEDS; i++) {
        host[i].on     = 1;
        host[i].effect = HFX_SOLID;
        host[i].r = rgb[3 * i], host[i].g = rgb[3 * i + 1], host[i].b = rgb[3 * i + 2];
    }
}

bool k0_lights_transparent(uint8_t target) {
    if (!target_ok(target)) return false;
    for (uint8_t i = 0; i < K0_LEDS; i++) {
        if (in_target(target, i + 1)) host[i].on = 0;
    }
    return true;
}

void k0_lights_release(void) {
    memset(host, 0, sizeof host);
}

bool k0_lights_level(uint8_t target, uint8_t value, uint8_t style) {
    if (!target_ok(target) || style >= K0_LEVEL_STYLES || value > 127) return false;
    for (uint8_t i = 0; i < K0_LEDS; i++) {
        if (!in_target(target, i + 1)) continue;
        host[i].style = style;
        host[i].level = value;
    }
    return true;
}

void k0_lights_key(uint8_t slot, bool pressed, uint32_t now) {
    if (slot >= K0_KEYS) return;
    if (!pressed) {
        for (event_t *e = events; e < events + EVENTS; e++) {
            if (e->slot == slot) e->held = 0;
        }
        return;
    }
    const k0_rule_t *rules = k0_profile()->rules;
    for (uint8_t i = 0; i < K0_RULES; i++) {
        if (rules[i].effect == FX_NONE || rules[i].effect >= K0_EFFECTS || !in_target(rules[i].target, slot)) continue;
        // A free place, or else the oldest effect gives way.
        event_t *use = events;
        for (event_t *e = events; e < events + EVENTS; e++) {
            if (!e->on) {
                use = e;
                break;
            }
            if (now - e->t0 > now - use->t0) use = e;
        }
        use->rule = rules[i];
        use->on = use->held = 1;
        use->slot = slot;
        use->t0   = now;
    }
}

static uint32_t rule_ms(const k0_rule_t *r) {
    return r->time_10ms ? r->time_10ms * 10u : 150;
}

static bool while_held(uint8_t effect) {
    return effect == FX_BLINK || effect == FX_SOLID;
}

bool k0_lights_begin(uint32_t now) {
    bool any = false;
    frame_now = now;
    for (event_t *e = events; e < events + EVENTS; e++) {
        if (!e->on) continue;
        if (while_held(e->rule.effect) ? !e->held : now - e->t0 >= rule_ms(&e->rule)) e->on = 0;
        any |= e->on;
    }
    for (host_t *h = host; h < host + K0_LEDS; h++) {
        if (h->on && h->effect == HFX_FADE && now - h->t0 >= (h->rate ? h->rate * 20u : 500)) h->on = 0;
        any |= h->on || h->style != LVL_OFF;
    }
    for (uint8_t slot = 1; slot < K0_KEYS && !any; slot++) any = k0_key_lit(slot);
    return any;
}

static uint8_t isqrt(uint16_t n) {
    uint8_t r = 0;
    while ((uint16_t)(r + 1) * (r + 1) <= n) r++;
    return r;
}

// 0-255: up to the top by the middle of the period, and back down.
static uint32_t triangle(uint32_t t, uint32_t period) {
    t %= period;
    return t * 2 < period ? t * 510 / period : (period - t) * 510 / period;
}

// How bright (0-255) a rule's effect makes a key, dt ms after the press.
static uint32_t event_light(const event_t *e, uint8_t slot, uint32_t dt) {
    uint32_t ms   = rule_ms(&e->rule);
    uint32_t left = 255 - dt * 255 / ms; // fades to nothing over the time
    if (e->rule.effect < FX_RIPPLE) {
        if (slot != e->slot) return 0;
        switch (e->rule.effect) {
            case FX_FADE:
                return left;
            case FX_PULSE:
                return triangle(dt, ms);
            case FX_BLINK:
                return dt % ms * 2 < ms ? 255 : 0;
            default:
                return 255;
        }
    }
    // Distances in quarter keys.
    int16_t  dx     = place[slot][0] - place[e->slot][0], dy = place[slot][1] - place[e->slot][1];
    uint32_t far    = isqrt(4 * (dx * dx + dy * dy));
    uint32_t radius = 4u * (e->rule.radius ? e->rule.radius : 3);
    uint32_t front  = radius * dt / ms;
    switch (e->rule.effect) {
        case FX_RIPPLE:
        case FX_SPLASH:
            if (far > front + 2 || far + 2 < front) return 0;
            return e->rule.effect == FX_SPLASH ? left : 255;
        case FX_CROSS:
            if ((dx < -1 || dx > 1) && (dy < -1 || dy > 1)) return 0;
            return far <= radius && far <= 2 * front ? left : 0; // out to the ends by half time
        default: // FX_WIDE
            return far <= radius ? left * (radius + 4 - far) / (radius + 4) : 0;
    }
}

static void hue(uint8_t level, uint8_t rgb[3]) {
    uint16_t h = 340 - level * 340u / 127; // 340: blue, 170: green, 0: red
    if (h >= 170) {
        rgb[0] = 0, rgb[1] = (340 - h) * 255 / 170, rgb[2] = (h - 170) * 255 / 170;
    } else {
        rgb[0] = (170 - h) * 255 / 170, rgb[1] = h * 255 / 170, rgb[2] = 0;
    }
}

// The host's layer on one LED. False where it is transparent.
static bool host_led(uint8_t led, uint8_t rgb[3]) {
    const host_t *h = &host[led];
    if (!h->on && h->style == LVL_OFF) return false;
    uint32_t light = 255; // 0-255
    rgb[0] = rgb[1] = rgb[2] = 255;
    if (h->on) {
        uint32_t dt = frame_now - h->t0, period = h->rate ? h->rate * 20u : 500;
        rgb[0] = h->r, rgb[1] = h->g, rgb[2] = h->b;
        if (h->effect == HFX_BLINK) light = dt % period * 2 < period ? 255 : 0;
        if (h->effect == HFX_PULSE) light = triangle(dt, period);
        if (h->effect == HFX_FADE) light = 255 - dt * 255 / period;
    }
    switch (h->style) {
        case LVL_HUE:
            hue(h->level, rgb);
            break;
        case LVL_METER:
            if (is_pad(led + 1)) {
                // Five rows of pads share the level: each fills in turn, from the bottom.
                int32_t part = h->level * 5 - 127 * (k0_profile()->slots[led + 1].tap.a / 3 % 5);
                light        = light * (part < 0 ? 0 : part > 127 ? 127 : part) / 127;
                break;
            }
            // fall through
        case LVL_PULSE:
            light = light * h->level / 127;
            break;
    }
    for (uint8_t i = 0; i < 3; i++) rgb[i] = rgb[i] * light / 255;
    return true;
}

bool k0_lights_led(uint8_t led, uint8_t rgb[3]) {
    if (led >= K0_LEDS) return false;
    bool drawn = host_led(led, rgb);
    if (!drawn && k0_key_lit(led + 1)) { // a chord modifier that is on
        rgb[0] = rgb[1] = rgb[2] = 255;
        drawn = true;
    }
    // Press rules over that: where several reach a key, the brightest of each colour.
    bool first = !drawn; // over the host's colour an effect only adds light, so it fades back to it
    for (const event_t *e = events; e < events + EVENTS; e++) {
        if (!e->on) continue;
        uint32_t light = event_light(e, led + 1, frame_now - e->t0);
        if (!light) continue;
        uint8_t c[3] = {e->rule.r * light / 255, e->rule.g * light / 255, e->rule.b * light / 255};
        for (uint8_t i = 0; i < 3; i++) rgb[i] = first || c[i] > rgb[i] ? c[i] : rgb[i];
        first = false;
        drawn = true;
    }
    return drawn;
}
