/* What the lights are drawn with: lights.c and fxlights.c.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <stdint.h>

#include "engine.h"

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

static inline uint8_t isqrt(uint16_t n) {
    uint8_t r = 0;
    while ((uint16_t)(r + 1) * (r + 1) <= n) r++;
    return r;
}

// 0-255: up to the top by the middle of the period, and back down.
static inline uint32_t triangle(uint32_t t, uint32_t period) {
    t %= period;
    return t * 2 < period ? t * 510 / period : (period - t) * 510 / period;
}

// A colour of the rainbow, 0-255 round the circle: 0 red, 86 green, 172 blue.
static inline void rainbow(uint8_t h, uint8_t rgb[3]) {
    uint8_t part = h / 86, up = h % 86 * 255 / 85, most = up > 127 ? up : 255 - up;
    rgb[part]           = (255 - up) * 255 / most;
    rgb[(part + 1) % 3] = up * 255 / most;
    rgb[(part + 2) % 3] = 0;
}

// Any number to one that looks random.
static inline uint32_t scatter(uint32_t h) {
    h *= 2654435761u, h ^= h >> 15, h *= 2246822519u;
    return h ^ h >> 13;
}

// Lays a colour over what is there: by = 255 hides that.
static inline void mix(uint8_t rgb[3], const uint8_t over[3], uint32_t by) {
    for (uint8_t i = 0; i < 3; i++) rgb[i] = (rgb[i] * (255 - by) + over[i] * by) / 255;
}
