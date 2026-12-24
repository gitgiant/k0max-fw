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

// Number pad mode, for a synth that is paired. The keys that are held, oldest first; one that was let go
// stays while it fades.
typedef struct {
    uint8_t  slot, what, held;
    uint32_t t0, t1; // pressed, let go
} pad_t;

#define PADS 8
#define PAD_STORED 0xA1
_Static_assert(1 + K0_PAD_THINGS <= K0_LIGHTS_STORAGE, "the effects do not fit their storage");
#define PAD_FADE 400

static pad_t   pads[PADS];
static uint8_t pads_on;
static uint8_t pad_effect[K0_PAD_THINGS], pad_chords, pad_tone;

static const uint8_t pad_effect_first[K0_PAD_THINGS] = {
    [PAD_NOTES] = PFX_RIPPLE, [PAD_CHORDS] = PFX_BLOOM,  [PAD_M1] = PFX_RAINBOW, [PAD_NUM] = PFX_SPIN,
    [PAD_SLASH] = PFX_BREATHE, [PAD_STAR] = PFX_SPARKLE, [PAD_MINUS] = PFX_SCAN, [PAD_PLUS] = PFX_RINGS,
    [PAD_ENTER] = PFX_FLIP,    [PAD_ZERO] = PFX_RISE,
};
static const uint8_t mod_rgb[K0_PAD_THINGS][3] = {
    [PAD_M1] = {255, 255, 255},   [PAD_NUM] = {255, 90, 0}, [PAD_SLASH] = {0, 255, 255},  [PAD_STAR] = {255, 200, 0},
    [PAD_MINUS] = {255, 0, 0},    [PAD_PLUS] = {0, 255, 0}, [PAD_ENTER] = {255, 0, 140}, [PAD_ZERO] = {0, 0, 255},
};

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
    // The chosen effects, behind a version; the ones to start with where none are stored.
    uint8_t stored[1 + K0_PAD_THINGS];
    k0_port_read(K0_STORAGE_SIZE, stored, sizeof stored);
    bool ok = stored[0] == PAD_STORED;
    for (uint8_t i = 1; i < sizeof stored; i++) ok &= stored[i] < K0_PAD_EFFECTS;
    memcpy(pad_effect, ok ? stored + 1 : pad_effect_first, sizeof pad_effect);
    pads_on = pad_chords = 0;
    pad_tone = K0_TONE_MAX / 2;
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

static bool is_digit(uint8_t slot) {
    return (slot >= S_P7 && slot <= S_P9) || (slot >= S_P4 && slot <= S_P6) || (slot >= S_P1 && slot <= S_P3);
}

// What a key is to the synth, or K0_PAD_THINGS for one that has no lights of its own.
static uint8_t pad_what(uint8_t slot) {
    switch (slot) {
        case S_M1:
            return PAD_M1;
        case S_NUM:
            return PAD_NUM;
        case S_SLASH:
            return PAD_SLASH;
        case S_STAR:
            return PAD_STAR;
        case S_MINUS:
            return PAD_MINUS;
        case S_PLUS:
            return PAD_PLUS;
        case S_ENTER:
            return PAD_ENTER;
        case S_P0:
            return PAD_ZERO;
        default:
            return !is_digit(slot) ? K0_PAD_THINGS : pad_chords ? PAD_CHORDS : PAD_NOTES;
    }
}

static void pad_drop(uint8_t i) {
    memmove(&pads[i], &pads[i + 1], (--pads_on - i) * sizeof pads[0]);
}

void k0_lights_pad_key(uint8_t slot, bool pressed, uint32_t now) {
    if (!pressed) {
        for (pad_t *p = pads; p < pads + pads_on; p++) {
            if (p->slot == slot && p->held) p->held = 0, p->t1 = now;
        }
        return;
    }
    uint8_t what = pad_what(slot);
    if (what == K0_PAD_THINGS) return;
    for (uint8_t i = 0; i < pads_on; i++) {
        if (pads[i].slot == slot) pad_drop(i--);
    }
    if (pads_on == PADS) pad_drop(0);
    pads[pads_on++] = (pad_t){.slot = slot, .what = what, .held = 1, .t0 = now};
}

bool k0_lights_pad_set(uint8_t what, uint8_t value) {
    if (what < K0_PAD_THINGS && value < K0_PAD_EFFECTS) {
        if (pad_effect[what] == value) return true;
        pad_effect[what] = value;
        uint8_t stored[1 + K0_PAD_THINGS] = {PAD_STORED};
        memcpy(stored + 1, pad_effect, sizeof pad_effect);
        k0_port_write(K0_STORAGE_SIZE, stored, sizeof stored);
    } else if (what == PAD_SET_CHORDS && value < 2) {
        pad_chords = value;
    } else if (what == PAD_SET_TONE && value <= K0_TONE_MAX) {
        pad_tone = value;
    } else {
        return false;
    }
    return true;
}

bool k0_lights_link(uint8_t leds, uint32_t now) {
    static uint8_t  got[6], n, last;
    static uint32_t at;
    uint8_t changed = leds ^ last;
    last = leds;
    if (!(changed & 2)) return false; // Caps Lock is the clock
    if (now - at > 100) n = 0;
    at = now;
    if (!n && !(leds & 2)) return false; // a message starts with the clock on
    got[n++] = leds >> 2 & 7;
    if (n < 6) return n > 1;
    n = 0;
    uint8_t what = got[0] << 3 | got[1], value = got[2] << 3 | got[3];
    if ((got[4] << 3 | got[5]) == ((what * 5 + value * 3 + 42) & 63)) k0_lights_pad_set(what, value);
    return true;
}

static uint32_t rule_ms(const k0_rule_t *r) {
    return r->time_10ms ? r->time_10ms * 10u : 150;
}

static bool while_held(uint8_t effect) {
    return effect == FX_BLINK || effect == FX_SOLID;
}

bool k0_lights_begin(uint32_t now) {
    for (uint8_t i = 0; i < pads_on; i++) {
        if (!pads[i].held && now - pads[i].t1 >= PAD_FADE) pad_drop(i--);
    }
    bool any = pads_on;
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

// A colour of the rainbow, 0-255 round the circle.
static void rainbow(uint8_t h, uint8_t rgb[3]) {
    uint8_t part = h / 86, up = h % 86 * 255 / 85;
    rgb[part]           = 255 - up;
    rgb[(part + 1) % 3] = up;
    rgb[(part + 2) % 3] = 0;
}

// Which way a key lies from the 5, 0-255 clockwise round it.
static uint8_t direction(int8_t dx, int8_t dy) {
    uint8_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (!ax && !ay) return 0;
    if (dx >= 0) return dy < 0 ? 64 * ax / (ax + ay) : 64 + 64 * ay / (ax + ay);
    return dy >= 0 ? 128 + 64 * ax / (ax + ay) : 192 + 64 * ay / (ax + ay);
}

// Dark to bright: blue and dim, violet, pink, orange, yellow and full. Returns the brightness.
static uint32_t tone(uint8_t rgb[3]) {
    static const uint8_t stops[5][3] = {{0, 40, 255}, {120, 0, 255}, {255, 0, 120}, {255, 90, 0}, {255, 210, 40}};
    uint8_t at = pad_tone * 4 / K0_TONE_MAX, part = pad_tone * 4 % K0_TONE_MAX;
    for (uint8_t i = 0; i < 3; i++) {
        uint8_t to = stops[at < 4 ? at + 1 : 4][i];
        rgb[i]     = (stops[at][i] * (K0_TONE_MAX - part) + to * part) / K0_TONE_MAX;
    }
    return 90 + pad_tone * 165 / K0_TONE_MAX;
}

// How bright (0-255) a held key's effect makes a key; the rainbow sets the colour too.
static uint32_t pad_light(uint8_t effect, const pad_t *p, uint8_t slot, uint8_t rgb[3]) {
    uint8_t  x = place[slot][0], y = place[slot][1];
    int16_t  dx = x - place[p->slot][0], dy = y - place[p->slot][1];
    uint32_t far = isqrt(4 * (dx * dx + dy * dy)), t = frame_now - p->t0; // quarter keys
    uint32_t fade = p->held ? 255 : 255 - (frame_now - p->t1) * 255 / PAD_FADE;
    switch (effect) {
        case PFX_GLOW:
            return slot == p->slot ? fade : 0;
        case PFX_RIPPLE: { // one ring, and the key itself while it is held
            if (slot == p->slot) return fade;
            uint32_t front = t / 18, off = far > front ? far - front : front - far;
            return t < 600 && off < 6 ? (255 - off * 42) * (600 - t) / 600 : 0;
        }
        case PFX_BLOOM: // opens over the numpad and stays, fainter with the distance
            return far * 10 > t ? 0 : fade * (far < 24 ? 32 - far : 8) / 32;
        case PFX_RAINBOW:
            rainbow((x + y) * 12 - t * 256 / 1800, rgb);
            return fade;
        case PFX_SPIN:
            return slot == S_P5 ? fade : (255 - (uint8_t)(t * 256 / 900 - direction(x - 4, y - 6))) * fade / 255;
        case PFX_BREATHE:
            return triangle(t + 900, 1800) * fade / 255;
        case PFX_SPARKLE: {
            uint32_t at = t + slot * 97u, h = (at / 240 + 1) * 2654435761u ^ slot * 40503u;
            h ^= h >> 15, h *= 2246822519u, h ^= h >> 13;
            return h % 3 ? 0 : (255 - at % 240 * 255 / 240) * fade / 255;
        }
        case PFX_SCAN: {
            int32_t off = (int32_t)(triangle(t, 1200) * 10) - y * 255; // from the line to the key, 255 a half key
            if (off < 0) off = -off;
            return off < 510 ? (255 - off / 2) * fade / 255 : 0;
        }
        case PFX_RINGS: // plus whole periods, so that it never runs below zero
            return triangle(t + 7200 - 40 * far, 720) * fade / 255;
        case PFX_FLIP:
            return ((x / 2 + y / 2 + t / 300) & 1) ? fade : 0;
        case PFX_RISE:
            return triangle(t + 9000 - 90 * (10 - y), 900) * fade / 255;
        default:
            return 0;
    }
}

// While a modifier is held its effect moves over the numpad (the last one pressed wins) and each one held is
// white; what is played then lights only its own key. Without one, what is played has its own effect.
static bool pad_led(uint8_t slot, uint8_t rgb[3]) {
    const pad_t *mod = NULL;
    bool         drawn = false;
    uint8_t      colour[3];
    uint32_t     bright = tone(colour);
    for (const pad_t *p = pads; p < pads + pads_on; p++) {
        if (p->what >= PAD_M1 && p->held && pad_effect[p->what] != PFX_OFF) mod = p;
    }
    rgb[0] = rgb[1] = rgb[2] = 0;
    for (const pad_t *p = pads; p < pads + pads_on; p++) {
        uint8_t effect = pad_effect[p->what], c[3];
        if (effect == PFX_OFF) continue;
        const uint8_t *base = p->what >= PAD_M1 ? mod_rgb[p->what] : colour;
        if (p->what >= PAD_M1) {
            if (!p->held) continue;
            if (p->slot == slot) {
                rgb[0] = rgb[1] = rgb[2] = 255;
                return true;
            }
            if (p != mod) continue;
        } else {
            if (mod) effect = PFX_GLOW;
        }
        memcpy(c, base, 3);
        uint32_t light = pad_light(effect, p, slot, c);
        if (mod && p != mod && light) { // over the modifier's effect
            memcpy(c, (uint8_t[]){255, 255, 255}, 3);
        }
        light = light * light / 255 * bright / 255; // the eye sees dim light as brighter than it is
        for (uint8_t i = 0; i < 3; i++) {
            uint8_t v = c[i] * light / 255;
            if (v > rgb[i]) rgb[i] = v;
        }
        drawn |= light != 0;
    }
    return drawn || mod;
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
    if (pads_on && pad_led(led + 1, rgb)) return true;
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
