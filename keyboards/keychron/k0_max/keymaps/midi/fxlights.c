/* K0 Max lights for a synth's live effects. See fxlights.h.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "fxlights.h"

#include <string.h>

#include "draw.h"
#include "engine.h"

// Times are the synth's: a beat is 96 ticks, a tick 256 here.
#define T(ticks) ((uint32_t)(ticks) << 8)
#define ROUND T(1536) // four bars: what the beat is sent within

// The synth's steps (livefx.cpp, fxpad.cpp).
static const uint16_t chops[] = {96, 64, 48, 32, 24, 16, 12}, repeats[] = {192, 96, 64, 48, 32, 24, 16, 12, 6},
                      backs[] = {48, 96, 192}, tremolos[] = {96, 64, 48, 32, 24, 16}, echoes[] = {24, 32, 48, 64, 72, 96, 144},
                      stops[] = {48, 96, 192, 384}, builds[] = {384, 768, 1536, 3072}, sweeps[] = {1536, 768, 384, 192, 96},
                      halves[] = {96, 192, 384}, grids[] = {0, 12, 24, 48, 96, 384}, glides[] = {0, 24, 48, 96, 192, 384};
static const uint8_t most[K0_FXS]  = {6, 8, 2, 40, 5, 10, 10, 6, 3, 2, 3, 4, 4, 11, 11, 2};
static const uint8_t first[K0_FXS] = {4, 3, 1, 8, 2, 5, 5, 4, 1, 0, 2, 2, 1, 11, 11, 1};
static const uint8_t slots[K0_FXS] = {S_P1, S_P2, S_P3, S_P4, S_P5, S_P6, S_P7, S_P8, S_P9, S_P0, S_PLUS, S_NUM, S_SLASH, S_STAR, S_MINUS, S_DOT};
static const uint8_t hues[K0_FXS]  = {0, 24, 200, 128, 43, 86, 160, 225, 14, 0, 30, 185, 108, 66, 240, 145};

typedef struct {
    bool     on, ending;  // ending: from `stop` on it fades
    uint32_t start, stop; // on the grid, as the sound
} run_t;

static run_t    run[K0_FXS];
static bool     mode, shows;
static uint8_t  character[K0_FXS], quantize, glide, dj;
static uint16_t down, kept, combos[3], want;
static uint8_t  combo_down, tempo_high;
static uint16_t tempo;   // 0.1 bpm
static uint32_t base, base_at; // the beat was at `base` at `base_at`
static uint32_t mode_at, frame_ms, pos;

static uint32_t ticks_in(uint32_t ms) {
    return (uint64_t)ms * tempo * 4096 / 100000;
}

static uint32_t pos_at(uint32_t now) {
    return base + ticks_in(now - base_at);
}

void k0_fx_reset(void) {
    memset(run, 0, sizeof run);
    memcpy(character, first, sizeof character);
    memset(combos, 0, sizeof combos);
    mode = shows = false;
    down = kept = want = combo_down = 0;
    quantize = glide = 2;
    dj    = 20;
    tempo = 1200;
    base = base_at = 0;
    mode_at = (uint32_t)-1000; // long over
}

bool k0_fx_on(void) {
    return mode;
}

bool k0_fx_shows(void) {
    return shows;
}

// An effect starts and stops on the next line of the grid; a hair after a line, as if it had been on it.
static uint32_t on_grid(uint32_t at) {
    uint32_t q = T(grids[quantize]);
    if (!q) return at;
    uint32_t since = at % q, late = q / 4 < T(6) ? q / 4 : T(6);
    return since < late ? at - since : at - since + q;
}

static void follow(uint32_t now) {
    uint16_t is = down | kept;
    uint32_t at = pos_at(now);
    for (uint8_t i = 0; i < 3; i++) {
        if (combo_down >> i & 1) is |= combos[i];
    }
    for (uint8_t i = 0; i < K0_FXS; i++) {
        run_t *r   = &run[i];
        bool   was = want >> i & 1, wants = is >> i & 1;
        if (wants && !was) {
            if (r->on && (!r->ending || (int32_t)(at - r->stop) < 0)) {
                r->ending = false; // again, before it had stopped
            } else {
                *r = (run_t){.on = true, .start = on_grid(at)};
            }
        } else if (was && !wants) {
            r->ending = true;
            r->stop   = on_grid(at);
            if ((int32_t)(r->stop - r->start) <= 0) r->stop = r->start + T(grids[quantize]);
        }
    }
    want = is;
}

bool k0_fx_set(uint8_t what, uint8_t value, uint32_t now) {
    if (what == FXS_MODE && value < 2) {
        if (mode == value) return true;
        uint32_t since = now - mode_at;
        mode_at        = since < 300 ? now - (300 - since) : now; // from as far in as it was
        mode           = value;
        if (!mode) down = combo_down = kept = 0;
    } else if (what >= FXS_CHARACTER && what < FXS_TEMPO && value <= most[what - FXS_CHARACTER]) {
        character[what - FXS_CHARACTER] = value;
    } else if (what == FXS_TEMPO && value < 64) {
        tempo_high = value;
    } else if (what == FXS_TEMPO + 1 && value < 64) {
        uint16_t to = tempo_high << 6 | value;
        if (to < 100) return false;
        base = pos_at(now), base_at = now;
        tempo = to;
    } else if (what == FXS_BEAT && value < 64) {
        // To the nearest place that is this 1/16, so that what runs goes on.
        uint32_t at = pos_at(now), off = (T(value * 24u) + ROUND - at % ROUND) % ROUND;
        base        = off < ROUND / 2 ? at + off : at + off - ROUND;
        base_at     = now;
        if (at < ROUND) base += ROUND; // never below zero
        if (at < ROUND) {
            for (uint8_t i = 0; i < K0_FXS; i++) run[i].start += ROUND, run[i].stop += ROUND;
        }
    } else if (what == FXS_QUANTIZE && value < 6) {
        quantize = value;
    } else if (what == FXS_GLIDE && value < 6) {
        glide = value;
    } else if (what == FXS_DJ && value <= 40) {
        dj = value;
    } else if (what >= FXS_KEPT && what < FXS_END && value < 64) {
        uint16_t *to    = what < FXS_COMBO ? &kept : &combos[(what - FXS_COMBO) / 3];
        uint8_t   shift = (what - FXS_KEPT) % 3 * 6;
        *to = (*to & ~(63u << shift)) | value << shift;
    } else {
        return false;
    }
    follow(now);
    return true;
}

void k0_fx_key(uint8_t slot, bool pressed, uint32_t now) {
    if (pressed && !mode) return;
    for (uint8_t i = 0; i < K0_FXS; i++) {
        if (slots[i] != slot) continue;
        if (pressed) down |= 1u << i, kept &= ~(1u << i); // one that is kept ends with its own key
        else down &= ~(1u << i);
    }
    for (uint8_t i = 0; i < 3; i++) {
        if (slot != (const uint8_t[]){S_M1, S_M2, S_M3}[i]) continue;
        if (pressed && down) combos[i] = want; // saves what is held
        else if (pressed) combo_down |= 1u << i;
        else combo_down &= ~(1u << i);
    }
    if (slot == S_ENTER && pressed) kept = down || combo_down ? want : 0;
    follow(now);
}

// 0-255 through a length of time.
static uint8_t through(uint32_t at, uint32_t ticks) {
    return at % T(ticks) / ticks;
}

// A smooth wave: 255 at 0, 0 half way.
static uint32_t wave(uint8_t phase) {
    uint32_t c = phase < 128 ? 255 - 2 * phase : 2 * phase - 255;
    return c * c * (765 - 2 * c) / 65025;
}

// 255 on a line, less with the distance; `wide` is where it ends. Both in 1/16 of a half key.
static uint32_t line(int32_t off, int32_t wide) {
    if (off < 0) off = -off;
    return off < wide ? 255 - off * 255 / wide : 0;
}

// What a filter at -20 (dark) to 20 (thin) lets through of a row: high notes at the top. Its edge moves in 1/16.
static uint32_t filtered(int32_t at16, uint8_t y) {
    if (!at16) return 255;
    int32_t height = (10 - y) * 16, edge = at16 < 0 ? (320 + at16) / 2 : at16 / 2; // 0-160
    int32_t in     = at16 < 0 ? edge - height : height - edge;
    return in >= 16 ? 255 : in <= -16 ? 0 : (in + 16) * 255 / 32;
}

// How long after its last beat an effect is gone from the lights.
static uint32_t tail(uint8_t fx) {
    if (fx == KFX_REVERB) return ticks_in(1000 + 400 * character[fx]);
    if (fx == KFX_ECHO) return T(echoes[character[fx]]) * 4;
    if (fx == KFX_FILTER) return T(glides[glide]) + 1;
    return T(12);
}

static uint32_t distance(uint8_t a, uint8_t b) {
    int16_t dx = place[a][0] - place[b][0], dy = place[a][1] - place[b][1];
    return isqrt(4 * (dx * dx + dy * dy)); // quarter keys, 0-26
}

// Where the filter of the 4 key is (1/16 steps): it glides to its place, and back.
static int32_t filter_at(void) {
    const run_t *r = &run[KFX_FILTER];
    int32_t      to = (character[KFX_FILTER] - 20) * 16;
    if (!r->on || (int32_t)(pos - r->start) < 0) return 0;
    uint32_t whole = T(glides[glide]);
    if (!whole) return r->ending && (int32_t)(pos - r->stop) >= 0 ? 0 : to;
    int32_t size = to < 0 ? -to : to, went = pos - r->start < whole ? (int64_t)(pos - r->start) * 320 / whole : 320;
    if (went > size) went = size;
    if (r->ending && (int32_t)(pos - r->stop) >= 0) {
        uint32_t back = pos - r->stop < whole ? (int64_t)(pos - r->stop) * 320 / whole : 320;
        went          = back < (uint32_t)went ? went - back : 0;
    }
    return to < 0 ? -went : went;
}

// How the effects that draw light a key, t after their start; they may change the colour.
static uint32_t painted(uint8_t fx, uint8_t slot, uint32_t t, uint8_t c[3]) {
    uint8_t  x = place[slot][0], y = place[slot][1], how = character[fx], ph;
    uint32_t far = distance(slot, slots[fx]);
    switch (fx) {
        case KFX_REPEAT: // the same short run across, over and over
            ph = through(t, repeats[how]);
            return line(x * 16 - ph * 160 / 255, 56);
        case KFX_REVERSE: // rings close in on the key
            ph = through(t, backs[how]);
            return line(far * 16 - (255 - ph) * 26 * 16 / 255, 80);
        case KFX_FILTER: { // what is let through, brightest at the edge
            int32_t  at = filter_at(), edge = at < 0 ? (320 + at) / 2 : at / 2;
            uint32_t edged = at ? line((10 - y) * 16 - edge, 40) : 0, through_ = filtered(at, y) * 110 / 255;
            return edged > through_ ? edged : through_;
        }
        case KFX_CRUSH: { // bits: keys on or off in hard colours, coarser and slower with more grit
            uint32_t step = t / T(6 + 2 * how), bits = scatter(step * 64 + slot);
            c[0] = bits & 1 ? 255 : 0, c[1] = bits & 2 ? 255 : 0, c[2] = bits & 4 ? 255 : 0;
            if (!(bits & 7)) c[1] = 255;
            return bits & 8 ? 255 : 0;
        }
        case KFX_REVERB: { // a haze that opens from the key, with slow glints in it
            uint32_t open = t / T(1), haze = far > open ? 0 : 90, glint = wave(t / 40 + scatter(slot) % 256);
            return haze + haze * glint * 165 / (90 * 255);
        }
        case KFX_ECHO: { // a ring from the key for each echo, fainter each time
            uint32_t len = T(echoes[how]), sum = 0;
            for (uint8_t n = 0; n < 4; n++) {
                if (t < n * len) break;
                uint32_t since = t % len + n * len, front = since * 14 / len; // quarter keys, 14 an echo
                sum += line((int32_t)(far * 16) - (int32_t)front * 16, 64) >> n;
            }
            return sum > 255 ? 255 : sum;
        }
        case KFX_TAPE: { // a reel that turns slower and slower, and goes dark
            uint32_t len = stops[how], s = t < T(len) ? t / len : 255; // 0-255
            uint32_t turned = (2 * s - s * s / 255) * len / 48;       // quarter turns at a full pace of a beat a turn
            int32_t  dx = x - 4, dy = y - 6;
            uint32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, sum = ax + ay ? ax + ay : 1;
            uint8_t  way = dx >= 0 ? (dy < 0 ? 64 * ax / sum : 64 + 64 * ay / sum) : dy >= 0 ? 128 + 64 * ax / sum : 192 + 64 * ay / sum;
            uint8_t  spoke = (uint8_t)(way - turned / 2) * 2; // two spokes
            return (255 - s) * (40 + (255 - spoke) * 215 / 255) / 255;
        }
        case KFX_PHASER: // bands of colour that slide up and down with the sweep
            ph = 255 - wave(through(pos, sweeps[how]));
            rainbow(hues[fx] + (uint8_t)(x * 10 + y * 14 - ph), c);
            return 90 + wave(x * 16 + y * 24 - ph * 2) * 165 / 255;
        case KFX_FLANGER: { // two lines that part and meet
            ph            = wave(through(pos, sweeps[how]));
            int32_t apart = ph * 80 / 255;
            uint32_t a = line(y * 16 - 80 - apart, 48), b = line(y * 16 - 80 + apart, 48);
            return a > b ? a : b;
        }
        case KFX_UP: // waves up, or down; more keys, faster
        case KFX_DOWN:
            ph = (uint8_t)(t / (64 - 3 * how));
            return wave((uint8_t)(fx == KFX_UP ? (10 - y) * 20 - ph : y * 20 - ph));
        case KFX_HALF: // a line that takes twice its time to cross
            ph = through(t, halves[how]);
            return line(y * 16 - ph * 160 / 255, 72);
        default: // chop, tremolo, drop, build-up: their light is the whole pad
            return 255;
    }
}

// What the effects that turn the sound up and down leave of a key's light (0-255).
static uint32_t gated(uint8_t fx, uint8_t slot, uint32_t t) {
    uint8_t y = place[slot][1], how = character[fx];
    switch (fx) {
        case KFX_CHOP:
            return through(pos, chops[how]) < 128 ? 255 : 0;
        case KFX_TREMOLO:
            return wave(through(pos, tremolos[how]));
        case KFX_DROP: // the bass or the top may stay
            return how == 1 ? (y >= 8 ? 255 : 0) : how == 2 ? (y <= 2 ? 255 : 0) : 0;
        case KFX_BUILD: { // fills from the bottom, and flashes with the repeats as they get shorter
            uint32_t len = builds[how], s = t < T(len) ? t / len : 255; // 0-255
            if ((10u - y) * 255 / 11 > s) return 0;
            static const uint8_t each[] = {96, 48, 24, 12};
            if (s < 64) return 255;
            return 255 - through(t, each[s < 128 ? 0 : s < 192 ? 1 : s < 224 ? 2 : 3]) * 200 / 255;
        }
        default:
            return 255;
    }
}

static bool gates(uint8_t fx) {
    return fx == KFX_CHOP || fx == KFX_TREMOLO || fx == KFX_DROP || fx == KFX_BUILD;
}

// How far in (0-255) an effect's light is now.
static uint32_t run_in(uint8_t fx) {
    const run_t *r = &run[fx];
    if (!r->on || (int32_t)(pos - r->start) < 0) return 0;
    if (!r->ending || (int32_t)(pos - r->stop) < 0) return 255;
    uint32_t out = pos - r->stop, len = tail(fx);
    if (out >= len) return 0;
    if (gates(fx)) return 0; // the sound is back at once
    return fx == KFX_FILTER ? 255 : 255 - (uint64_t)out * 255 / len;
}

static void colour(uint8_t fx, uint8_t c[3]) {
    if (fx == KFX_DROP) c[0] = c[1] = c[2] = 255;
    else rainbow(hues[fx], c);
}

// With nothing held each key shows in small what it does, on the beat.
static uint32_t small(uint8_t fx) {
    uint8_t  how = character[fx];
    uint32_t bar = through(pos, 384);
    switch (fx) {
        case KFX_REPEAT:
            return 255 - through(pos, repeats[how]);
        case KFX_REVERSE:
            return through(pos, backs[how]);
        case KFX_FILTER:
            return triangle(pos, T(768));
        case KFX_CRUSH:
            return scatter(pos / T(6 + 2 * how)) & 1 ? 255 : 0;
        case KFX_REVERB:
            return (255 - bar) * (255 - bar) / 255;
        case KFX_ECHO:
            return (255 - through(pos, echoes[how])) * (255 - bar) / 255;
        case KFX_TAPE:
            return 255 - through(pos, stops[how]);
        case KFX_DROP:
            return bar < 192 ? 255 : 0;
        case KFX_PHASER:
        case KFX_FLANGER:
            return 255 - wave(through(pos, sweeps[how]));
        case KFX_UP:
            return through(pos, 96);
        case KFX_DOWN:
            return 255 - through(pos, 96);
        case KFX_HALF:
            return wave(through(pos, halves[how] * 2));
        case KFX_BUILD:
            return bar;
        default:
            return gated(fx, slots[fx], pos);
    }
}

bool k0_fx_begin(uint32_t now) {
    frame_ms = now;
    pos      = pos_at(now);
    if (now - base_at > 60000) base = pos, base_at = now;
    for (uint8_t i = 0; i < K0_FXS; i++) {
        run_t *r = &run[i];
        if (r->on && r->ending && (int32_t)(pos - r->stop) >= (int32_t)tail(i)) r->on = false;
    }
    if (!mode && now - mode_at > 1000) mode_at = now - 1000; // the clock may go round
    return shows = mode || now - mode_at < 300;
}

bool k0_fx_led(uint8_t slot, uint8_t rgb[3]) {
    static const uint8_t black[3] = {0}, white[3] = {255, 255, 255};
    uint8_t  out[3] = {0}, c[3];
    uint32_t since = frame_ms - mode_at, in = since < 300 ? since * 255 / 300 : 255;
    uint32_t light = 255, inside[K0_FXS];
    bool     any = false, paints = false;
    int8_t   last = -1; // the one that started last
    for (uint8_t i = 0; i < K0_FXS; i++) {
        inside[i] = run_in(i);
        if (!inside[i]) continue;
        any = true;
        if (!gates(i)) paints = true;
        else light = light * gated(i, slot, pos - run[i].start) / 255;
        if (last < 0 || (int32_t)(run[i].start - run[last].start) >= 0) last = i;
    }
    uint8_t own = K0_FXS; // the effect of this key
    for (uint8_t i = 0; i < K0_FXS; i++) {
        if (slots[i] == slot) own = i;
    }
    if (any) {
        if (!paints) colour(last, out);
        for (uint8_t i = 0; i < K0_FXS && paints; i++) {
            if (!inside[i] || gates(i)) continue;
            colour(i, c);
            uint32_t by = painted(i, slot, pos - run[i].start, c) * inside[i] / 255;
            mix(out, c, by * by / 255); // the eye sees dim light as brighter than it is
        }
        mix(out, black, 255 - light);
        if (own < K0_FXS && inside[own] && (want >> own & 1)) { // its own key stays in sight
            colour(own, c);
            for (uint8_t i = 0; i < 3; i++) {
                if (out[i] < c[i] / 2) out[i] = c[i] / 2;
            }
        }
    } else if (own < K0_FXS) {
        colour(own, c);
        uint32_t s = small(own);
        mix(out, c, 36 + s * s / 255 * 130 / 255);
    }
    if (dj != 20) mix(out, black, 255 - filtered((dj - 20) * 16, place[slot][1]));
    // The keys that are not effects: M4 the mode, Enter what is kept, M1-M3 what is saved.
    uint32_t level = slot == S_M4 ? 160 : slot == S_ENTER ? (kept ? 255 : 30) : 0;
    for (uint8_t i = 0; i < 3; i++) {
        if (slot == (const uint8_t[]){S_M1, S_M2, S_M3}[i]) level = combo_down >> i & 1 ? 255 : combos[i] ? 90 : 0;
    }
    if (level && !(any && level < 100)) mix(out, white, level);
    mix(rgb, out, mode ? in : 255 - in);
    return true;
}
