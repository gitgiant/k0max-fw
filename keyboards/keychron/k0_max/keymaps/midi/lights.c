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
    uint8_t  slot, what, held, from; // from: how far in it was (0-255) at `at`
    uint32_t t0, at;                 // its effect began; pressed or let go
} pad_t;

#define PADS 12
#define PAD_IN 150
#define PAD_STORED 0xA1
_Static_assert(1 + K0_PAD_THINGS <= K0_LIGHTS_STORAGE, "the effects do not fit their storage");
#define PAD_FADE 500

static pad_t   pads[PADS];
static uint8_t pads_on;
static uint8_t pad_effect[K0_PAD_THINGS], pad_chords, pad_tone;

static const uint8_t pad_effect_first[K0_PAD_THINGS] = {
    [PAD_NOTES] = PFX_RIPPLE, [PAD_CHORDS] = PFX_RINGS,  [PAD_M1] = PFX_RAINBOW, [PAD_NUM] = PFX_SPIN,
    [PAD_SLASH] = PFX_BREATHE, [PAD_STAR] = PFX_SPARKLE, [PAD_MINUS] = PFX_DROPS, [PAD_PLUS] = PFX_RINGS,
    [PAD_ENTER] = PFX_FLIP,    [PAD_ZERO] = PFX_SWELL,
};
// The colour each modifier starts in (rainbow()): it goes round the circle from there while it is held.
static const uint8_t mod_hue[K0_PAD_THINGS] = {
    [PAD_M1] = 0,    [PAD_NUM] = 22,  [PAD_SLASH] = 129,  [PAD_STAR] = 37,
    [PAD_MINUS] = 0, [PAD_PLUS] = 86, [PAD_ENTER] = 226, [PAD_ZERO] = 172,
};
#define HUE_ROUND 3000 // ms for once round
#define TONE_SWAY 2400 // ms for the colour of what is played to go up, down and back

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
    pads_on    = 0;
    pad_chords = 1; // until a synth says otherwise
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

// How far in (0-255) a key's light is: it comes in, and goes out as the key is let go.
static uint32_t pad_in(const pad_t *p, uint32_t now) {
    uint32_t dt = now - p->at;
    if (p->held) return dt >= PAD_IN ? 255 : p->from + (255 - p->from) * dt / PAD_IN;
    return dt >= PAD_FADE ? 0 : p->from * (PAD_FADE - dt) / PAD_FADE;
}

// Rings from a key that is played: they are sent for as long as it is held, a tap sends one, and each runs on to the
// edge after that.
#define RING_MS 720 // from one to the next
#define RING_STEP 40 // for a quarter key
#define RING_OUT 300 // for the numpad's own light to come back behind the last one
#define RING_FAR 27  // quarter keys: further than any key is from another

static bool sends_rings(const pad_t *p) {
    return p->what < PAD_M1 && pad_effect[p->what] == PFX_RINGS;
}

// When the last ring has left the key, from its press.
static uint32_t rings_end(const pad_t *p, uint32_t now) {
    return (((p->held ? now : p->at) - p->t0) / RING_MS + 1) * RING_MS;
}

// Let go, and nothing of it is left.
static bool pad_over(const pad_t *p, uint32_t now) {
    if (p->held || now - p->at < PAD_FADE) return false;
    return !sends_rings(p) || now - p->t0 >= rings_end(p, now) + RING_STEP * RING_FAR + RING_OUT;
}

void k0_lights_pad_key(uint8_t slot, bool pressed, uint32_t now) {
    if (!pressed) {
        for (pad_t *p = pads; p < pads + pads_on; p++) {
            if (p->slot != slot || !p->held) continue;
            p->from = pad_in(p, now);
            p->held = 0;
            p->at   = now;
        }
        return;
    }
    uint8_t what = pad_what(slot);
    if (what == K0_PAD_THINGS) return;
    pad_t p = {.slot = slot, .what = what, .held = 1, .t0 = now, .at = now};
    for (uint8_t i = 0; i < pads_on; i++) {
        if (pads[i].slot != slot || (sends_rings(&pads[i]) && !pads[i].held)) continue;
        p.from = pad_in(&pads[i], now); // still fading: on from there, a modifier's effect without a jump
        if (what >= PAD_M1 && p.from) p.t0 = pads[i].t0;
        pad_drop(i--);
    }
    if (what < PAD_M1 && pad_effect[what] <= PFX_BLOOM) p.from = 255; // a hit is there at once
    if (pads_on == PADS) pad_drop(0);
    pads[pads_on++] = p;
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
        if (pad_over(&pads[i], now)) pad_drop(i--);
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

// A colour of the rainbow, 0-255 round the circle: 0 red, 86 green, 172 blue.
static void rainbow(uint8_t h, uint8_t rgb[3]) {
    uint8_t part = h / 86, up = h % 86 * 255 / 85, most = up > 127 ? up : 255 - up;
    rgb[part]           = (255 - up) * 255 / most;
    rgb[(part + 1) % 3] = up * 255 / most;
    rgb[(part + 2) % 3] = 0;
}

// Which way a key lies from the 5, 0-255 clockwise round it.
static uint8_t direction(int8_t dx, int8_t dy) {
    uint8_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (!ax && !ay) return 0;
    if (dx >= 0) return dy < 0 ? 64 * ax / (ax + ay) : 64 + 64 * ay / (ax + ay);
    return dy >= 0 ? 128 + 64 * ax / (ax + ay) : 192 + 64 * ay / (ax + ay);
}

// How far a key is from the one pressed, in quarter keys.
static uint32_t pad_far(const pad_t *p, uint8_t slot) {
    int16_t dx = place[slot][0] - place[p->slot][0], dy = place[slot][1] - place[p->slot][1];
    return isqrt(4 * (dx * dx + dy * dy));
}

// The colour of what is played. Dark to bright: blue, violet, pink, orange, yellow. While it is held the colour
// sways a stop to either side (teal and lime beyond the ends), in waves that run outwards from the key.
static void tone(const pad_t *p, uint8_t slot, uint8_t rgb[3]) {
    static const uint8_t stops[7][3] = {{0, 200, 170}, {0, 40, 255}, {120, 0, 255}, {255, 0, 120}, {255, 90, 0}, {255, 210, 40}, {150, 255, 30}};
    // In 1/256 of a stop. The wave starts in the middle, at the tone itself.
    uint32_t wave = triangle(frame_now - p->t0 + TONE_SWAY * 5 / 4 - pad_far(p, slot) * 25, TONE_SWAY);
    uint32_t to   = pad_tone * 4 * 256 / K0_TONE_MAX + 2 * wave;
    if (to > 6 * 256 - 1) to = 6 * 256 - 1;
    for (uint8_t i = 0; i < 3; i++) rgb[i] = (stops[to >> 8][i] * (256 - (to & 255)) + stops[(to >> 8) + 1][i] * (to & 255)) >> 8;
}

// Any number to one that looks random.
static uint32_t scatter(uint32_t h) {
    h *= 2654435761u, h ^= h >> 15, h *= 2246822519u;
    return h ^ h >> 13;
}

// Drops: every 0.3 s a thin ring opens from another key, the first from the key pressed.
static uint32_t drops(uint32_t t, uint8_t from, uint8_t slot) {
    uint32_t most = 0;
    for (uint8_t i = 0; i < 3 && i <= t / 300; i++) {
        uint32_t n = t / 300 - i, dt = t - n * 300;
        pad_t    drop = {.slot = n ? 1 + scatter(n) % K0_LEDS : from};
        uint32_t far = pad_far(&drop, slot), front = dt / 70, off = far > front ? far - front : front - far;
        uint32_t light = off < 4 ? (off < 2 ? 255 : 255 - (off - 1) * 80) * (1100 - dt) / 1100 : 0;
        if (light > most) most = light;
    }
    return most;
}

// A ball of light with a tail, that starts at the - key and bounces off the edges.
static uint32_t bounce(uint32_t t, uint8_t x, uint8_t y) {
    uint32_t most = 0;
    for (uint8_t i = 0; i < 4; i++) { // where it is, and was 70, 140 and 210 ms ago; in 1/16 of a half key
        uint32_t at = t + 5 * 1700 * 1100 - i * 70;
        int32_t  dx = (int32_t)(triangle(at + 550, 1100) * 8 * 16 / 255) - x * 16;
        int32_t  dy = (int32_t)(triangle(at + 170, 1700) * 10 * 16 / 255) - y * 16;
        if (i * 70 > t || dx > 40 || dx < -40 || dy > 40 || dy < -40) continue;
        uint32_t off = isqrt(dx * dx + dy * dy), light = off < 40 ? (255 - off * 6) * (4 - i) / 4 : 0;
        if (light > most) most = light;
    }
    return most;
}

// How bright (0-255) a key's effect makes a key, all the way in; the rainbow sets the colour too.
static uint32_t pad_light(uint8_t effect, const pad_t *p, uint8_t slot, uint8_t rgb[3]) {
    uint8_t  x = place[slot][0], y = place[slot][1];
    uint32_t far = pad_far(p, slot), t = frame_now - p->t0;
    switch (effect) {
        case PFX_GLOW:
            return slot == p->slot ? 255 : 0;
        case PFX_RIPPLE: { // one ring, and the key itself while it is held
            if (slot == p->slot) return 255;
            uint32_t front = t / 18, off = far > front ? far - front : front - far;
            return t < 500 && off < 6 ? (255 - off * 42) * (500 - t) / 500 : 0;
        }
        case PFX_BLOOM: // opens over the numpad and stays, fainter with the distance
            if (far * 10 >= t && far) return 0;
            return (t - far * 10 < 100 && far ? (t - far * 10) * 255 / 100 : 255) * (far < 24 ? 32 - far : 8) / 32;
        case PFX_RAINBOW:
            rainbow((x + y) * 12 - t * 256 / 1800, rgb);
            return 255;
        case PFX_SPIN:
            return slot == S_P5 ? 255 : 255 - (uint8_t)(t * 256 / 900 - direction(x - 4, y - 6));
        case PFX_BREATHE:
            return triangle(t + 900, 1800);
        case PFX_SPARKLE: {
            uint32_t at = t + slot * 97u;
            return scatter((at / 240 + 1) * 64 + slot) % 3 ? 0 : 255 - at % 240 * 255 / 240;
        }
        case PFX_SCAN: {
            int32_t off = (int32_t)(triangle(t, 1200) * 10) - y * 255; // from the line to the key, 255 a half key
            if (off < 0) off = -off;
            return off < 510 ? 255 - off / 2 : 0;
        }
        case PFX_RINGS: // plus whole periods, so that it never runs below zero
            return triangle(t + 10 * RING_MS - RING_STEP * far, RING_MS);
        case PFX_FLIP:
            return ((x / 2 + y / 2 + t / 300) & 1) ? 255 : 0;
        case PFX_RISE:
            return triangle(t + 9000 - 90 * (10 - y), 900);
        case PFX_PUMP: { // up in a tenth of a second, then down
            uint32_t beat = t % 700, level = beat < 100 ? beat * 255 / 100 : (700 - beat) * 255 / 600;
            int32_t  light = level * 12 - (10 - y) * 255;
            return light > 255 ? 255 : light > 70 ? light : y == 10 ? 70 : light > 0 ? light : 0;
        }
        case PFX_BOUNCE:
            return bounce(t, x, y);
        case PFX_SWELL: { // one thick ring, all the way out before the next
            uint32_t beat = t % 1400, front = beat / 50, off = far > front ? far - front : front - far;
            return off < 4 ? 255 : off < 12 ? 255 - (off - 3) * 28 : 0;
        }
        case PFX_DROPS:
            return drops(t, p->slot, slot);
        default:
            return 0;
    }
}

// Lays a colour over what is there: by = 255 hides that.
static void mix(uint8_t rgb[3], const uint8_t over[3], uint32_t by) {
    for (uint8_t i = 0; i < 3; i++) rgb[i] = (rgb[i] * (255 - by) + over[i] * by) / 255;
}

// The rings of a key that is played. How bright they make a key, and how dark (0-255) it is around them: that comes
// in as the key is pressed, and goes behind the last ring.
static uint32_t rings_light(const pad_t *p, uint8_t slot, uint32_t *dark) {
    uint32_t t = frame_now - p->t0, late = RING_STEP * pad_far(p, slot), end = late + rings_end(p, frame_now), light = 0;
    *dark = t < PAD_IN ? t * 255 / PAD_IN : t < end ? 255 : t < end + RING_OUT ? 255 - (t - end) * 255 / RING_OUT : 0;
    if (t >= late && t < end) {
        light = triangle(t - late, RING_MS);
        light = light * light / 255;
    }
    if (p->slot == slot) { // the key itself: at once, and out as it is let go
        uint32_t dt = frame_now - p->at, own = p->held ? 255 : dt < PAD_FADE ? 255 - dt * 255 / PAD_FADE : 0;
        if (own > light) light = own;
    }
    return light;
}

static bool rings_lay(uint8_t slot, uint8_t rgb[3], uint32_t by) {
    static const uint8_t black[3] = {0};
    uint32_t dark, most = 0;
    bool     drawn = false;
    for (const pad_t *p = pads; p < pads + pads_on; p++) {
        if (!sends_rings(p)) continue;
        rings_light(p, slot, &dark);
        if (dark > most) most = dark;
    }
    if (most && by) mix(rgb, black, most * by / 255), drawn = true;
    for (const pad_t *p = pads; p < pads + pads_on; p++) {
        uint32_t light = sends_rings(p) ? rings_light(p, slot, &dark) * by / 255 : 0;
        uint8_t  c[3];
        if (!light) continue;
        tone(p, slot, c);
        for (uint8_t i = 0; i < 3; i++) c[i] = c[i] * (90 + pad_tone * 165 / K0_TONE_MAX) / 255;
        mix(rgb, c, light);
        drawn = true;
    }
    return drawn;
}

// Small lights on the move, that leave room for another modifier's effect under them.
static bool see_through(uint8_t effect) {
    return effect == PFX_BOUNCE || effect == PFX_DROPS;
}

// One key's effect over what is there, `by` (0-255) as far in as it may be. The ones that start at the key let
// what is there show where they give no light; the ones that move over the whole numpad hide it. others: how far
// other modifiers' effects cover it already.
static bool pad_lay(const pad_t *p, uint8_t effect, uint8_t slot, uint8_t rgb[3], uint32_t by, uint32_t others) {
    uint8_t  c[3];
    uint32_t bright = 90 + pad_tone * 165 / K0_TONE_MAX; // dimmer in a dark scale
    if (p->what < PAD_M1) {
        tone(p, slot, c);
    } else {
        rainbow(mod_hue[p->what] + (frame_now - p->t0) * 256 / HUE_ROUND - pad_far(p, slot) * 2, c);
    }
    uint32_t light = effect == PFX_OFF ? 0 : pad_light(effect, p, slot, c);
    if (p->what < PAD_M1 && p->slot == slot && effect != PFX_OFF) light = 255; // the key played stays lit
    light = light * light / 255; // the eye sees dim light as brighter than it is
    if (see_through(effect)) { // the dark around it lets the other modifiers' effects through
        static const uint8_t black[3] = {0};
        mix(rgb, black, by * (255 - others) / 255);
        for (uint8_t i = 0; i < 3; i++) c[i] = c[i] * bright / 255;
        mix(rgb, c, by * light / 255);
        return by != 0;
    }
    if (effect > PFX_BLOOM) {
        bright = bright * light / 255;
    } else {
        by = by * light / 255;
    }
    if (effect == PFX_OFF || !by) return false;
    for (uint8_t i = 0; i < 3; i++) c[i] = c[i] * bright / 255;
    mix(rgb, c, by);
    return true;
}

// What is played has its own effect. A modifier's goes over that, the last one pressed on top, with each modifier
// white; what is played then lights only its own key. All of it comes in and goes out over what is there.
static bool pad_led(uint8_t slot, uint8_t rgb[3]) {
    static const uint8_t white[3] = {255, 255, 255};
    const pad_t         *end      = pads + pads_on;
    bool                 drawn    = false;
    uint32_t             covered  = 0; // by the modifiers' effects
    for (const pad_t *p = pads; p < end; p++) {
        uint32_t in = pad_in(p, frame_now);
        if (p->what >= PAD_M1 && pad_effect[p->what] != PFX_OFF && in > covered) covered = in;
    }
    for (const pad_t *p = pads; p < end; p++) {
        if (p->what >= PAD_M1) continue;
        if (sends_rings(p)) continue;
        uint32_t in = pad_in(p, frame_now), dt = frame_now - p->at;
        if (p->slot == slot) in = p->held ? 255 : dt < PAD_FADE ? 255 - dt * 255 / PAD_FADE : 0; // the key itself: at once
        drawn |= pad_lay(p, pad_effect[p->what], slot, rgb, in * (255 - covered) / 255, 0);
    }
    drawn |= rings_lay(slot, rgb, 255 - covered);
    uint32_t others = 0;
    for (uint8_t top = 0; top < 2; top++) { // the small lights over the rest, so that a bass and a lead show together
        for (const pad_t *p = pads; p < end; p++) {
            if (p->what < PAD_M1 || see_through(pad_effect[p->what]) != top) continue;
            uint32_t in = pad_in(p, frame_now);
            drawn |= pad_lay(p, pad_effect[p->what], slot, rgb, in, others);
            if (pad_effect[p->what] != PFX_OFF && in > others) others = in;
        }
    }
    for (const pad_t *p = pads; p < end; p++) {
        if (p->slot != slot || pad_effect[p->what] == PFX_OFF) continue;
        uint32_t in = pad_in(p, frame_now);
        if (p->what < PAD_M1) in = in * covered / 255;
        mix(rgb, white, in);
        drawn |= in != 0;
    }
    return drawn;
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
    if (pads_on) return pad_led(led + 1, rgb);
    uint8_t under[3];
    memcpy(under, rgb, 3);
    bool drawn = host_led(led, rgb);
    if (!drawn) memcpy(rgb, under, 3);
    if (!drawn && k0_key_lit(led + 1)) { // a chord modifier that is on
        rgb[0] = rgb[1] = rgb[2] = 255;
        drawn = true;
    }
    // Press rules over that: where several reach a key, the brightest of each colour.
    // Over the host's colour an effect only adds light; the numpad's own light gives way to it. So both come back
    // as it fades.
    bool     own = !drawn;
    uint8_t  sum[3] = {0};
    uint32_t most   = 0;
    for (const event_t *e = events; e < events + EVENTS; e++) {
        if (!e->on) continue;
        uint32_t light = event_light(e, led + 1, frame_now - e->t0);
        if (!light) continue;
        uint8_t c[3] = {e->rule.r * light / 255, e->rule.g * light / 255, e->rule.b * light / 255};
        for (uint8_t i = 0; i < 3; i++) {
            if (c[i] > sum[i]) sum[i] = c[i];
        }
        if (light > most) most = light;
        drawn = true;
    }
    for (uint8_t i = 0; i < 3 && most; i++) {
        uint32_t to = own ? rgb[i] * (255 - most) / 255 + sum[i] : sum[i] > rgb[i] ? sum[i] : rgb[i];
        rgb[i]      = to > 255 ? 255 : to;
    }
    return drawn;
}
