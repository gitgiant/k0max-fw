/* K0 Max SysEx protocol. See sysex.h and docs/PROTOCOL.md.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sysex.h"

#include <string.h>

#include "engine.h"
#include "lights.h"

#define STATE_SIZE 10

static uint8_t      in[K0_FRAME];
static uint16_t     in_count;
static bool         receiving, too_long;
static uint8_t      out[K0_FRAME];
static uint16_t     out_count;
static k0_profile_t buffer; // the profile being read or written
static bool         push;
static uint8_t      pushed[STATE_SIZE];

static bool host;

void k0_sysex_init(void) {
    receiving = push = host = false;
    memset(&buffer, 0, sizeof buffer);
}

// ---- sending ----

static void begin(uint8_t command) {
    out[0] = 0xF0, out[1] = K0_SYSEX_ID, out[2] = K0_PROTOCOL, out[3] = command;
    out_count = 4;
}

static void put(uint8_t value) {
    if (out_count < K0_FRAME - 1) out[out_count++] = value & 0x7F;
}

// A number up to 16383, high seven bits first.
static void put14(uint16_t value) {
    put(value >> 7);
    put(value);
}

// Bytes of eight bits, seven at a time: a byte holding their top bits (the first byte's lowest),
// then the seven without them.
static void put_packed(const uint8_t *data, uint16_t size) {
    for (uint16_t i = 0; i < size; i += 7) {
        uint8_t n = size - i < 7 ? size - i : 7, tops = 0;
        for (uint8_t j = 0; j < n; j++) tops |= (data[i + j] >> 7) << j;
        put(tops);
        for (uint8_t j = 0; j < n; j++) put(data[i + j]);
    }
}

static void end(void) {
    out[out_count++] = 0xF7;
    k0_port_sysex(out, out_count);
}

static void ack(uint8_t command, uint8_t status) {
    begin(CMD_ACK);
    put(command);
    put(status);
    end();
}

// The reverse of put_packed. Returns how many bytes came out, or -1 if they are not well packed
// or more than max.
static int16_t unpack(const uint8_t *data, uint16_t size, uint8_t *to, uint16_t max) {
    uint16_t count = 0;
    for (uint16_t i = 0; i < size; i += 8) {
        uint8_t n = size - i < 8 ? size - i - 1 : 7;
        if (n == 0 || count + n > max) return -1;
        for (uint8_t j = 0; j < n; j++) to[count++] = data[i + 1 + j] | ((data[i] >> j & 1) << 7);
    }
    return count;
}

static void state(uint8_t *s) {
    const k0_profile_t *p = k0_profile();
    s[0] = k0_profile_index();
    s[1] = p->layout;
    s[2] = p->scale;
    s[3] = p->root;
    s[4] = p->octave + 1;
    s[5] = p->channel;
    s[6] = k0_latch();
    s[7] = host ? K0_MODE_HOST : k0_port_mode();
    s[8] = k0_chord_mods() >> 7;
    s[9] = k0_chord_mods() & 0x7F;
}

static void send_state(void) {
    state(pushed);
    begin(CMD_STATE);
    for (uint8_t i = 0; i < STATE_SIZE; i++) put(pushed[i]);
    end();
}

void k0_sysex_tick(void) {
    uint8_t now[STATE_SIZE];
    if (!push) return;
    state(now);
    if (memcmp(now, pushed, STATE_SIZE)) send_state();
}

// ---- host mode ----

bool k0_host(void) {
    return host;
}

void k0_set_host(bool on) {
    if (on == host) return;
    if (on) {
        static const uint8_t dark[K0_LEDS * 3];
        k0_port_controller();
        k0_let_go();
        k0_lights_frame(dark); // dark until the host draws: the mode shows at once
    } else {
        k0_lights_release();
    }
    host = on;
}

void k0_host_key(uint8_t slot, bool pressed) {
    begin(CMD_KEY);
    put(slot);
    put(pressed);
    end();
}

void k0_host_knob(bool clockwise) {
    begin(CMD_KNOB);
    put(clockwise);
    end();
}

// ---- commands ----

// A colour as sent: three values of 0-127, doubled for the lights.
static uint8_t wide(uint8_t seven) {
    return seven << 1 | seven >> 6;
}

static uint8_t wire_value(uint8_t value) {
    return value == K0_SEL_UP ? K0_UP : value == K0_SEL_DOWN ? K0_DOWN : value;
}

// d is the payload, n its length. Returns a status; ST_OK is acknowledged unless the command
// answered for itself (*answered) or is a light command.
static uint8_t run(uint8_t command, const uint8_t *d, uint16_t n, uint32_t now, bool *answered) {
    switch (command) {
        case CMD_IDENTIFY:
            if (n) return ST_LENGTH;
            begin(CMD_IDENTIFY);
            put(K0_PROTOCOL);
            put(K0_FIRMWARE_MAJOR);
            put(K0_FIRMWARE_MINOR);
            put(K0_PROFILE_FORMAT);
            put(K0_KEYS);
            put(K0_LEDS);
            put(1); // knobs
            put(K0_PROFILES);
            put14(sizeof(k0_profile_t));
            put14(K0_STORAGE_SIZE);
            put(K0_SCALES);
            put(K0_CUSTOM_SCALES);
            put(K0_CHORDS);
            put(K0_CUSTOM_CHORDS);
            put(K0_RULES);
            put(K0_CHUNK);
            end();
            *answered = true;
            return ST_OK;

        case CMD_STATE:
            if (n) return ST_LENGTH;
            send_state();
            *answered = true;
            return ST_OK;

        case CMD_PUSH:
            if (n != 1) return ST_LENGTH;
            if (d[0] > 1) return ST_VALUE;
            push = d[0];
            state(pushed);
            return ST_OK;

        case CMD_LOAD: {
            if (n != 1) return ST_LENGTH;
            bool stored = true;
            if (d[0] == K0_LIVE) {
                buffer = *k0_profile();
            } else if (d[0] < K0_PROFILES) {
                stored = k0_stored(d[0], &buffer);
            } else {
                return ST_VALUE;
            }
            begin(CMD_LOAD);
            put(d[0]);
            put(stored);
            put14(sizeof buffer);
            put14(k0_checksum(&buffer));
            end();
            *answered = true;
            return ST_OK;
        }

        case CMD_READ: {
            if (n != 3) return ST_LENGTH;
            uint16_t at = d[0] << 7 | d[1];
            if (d[2] < 1 || d[2] > K0_CHUNK || at + d[2] > sizeof buffer) return ST_VALUE;
            begin(CMD_READ);
            put14(at);
            put_packed((const uint8_t *)&buffer + at, d[2]);
            end();
            *answered = true;
            return ST_OK;
        }

        case CMD_WRITE: {
            if (n < 4) return ST_LENGTH;
            uint16_t at = d[0] << 7 | d[1];
            uint8_t  bytes[K0_CHUNK];
            int16_t  count = unpack(d + 2, n - 2, bytes, sizeof bytes);
            if (count < 0) return ST_LENGTH;
            if (at + count > (int16_t)sizeof buffer) return ST_VALUE;
            memcpy((uint8_t *)&buffer + at, bytes, count);
            return ST_OK;
        }

        case CMD_COMMIT:
            if (n != 3) return ST_LENGTH;
            if ((d[1] << 7 | d[2]) != k0_checksum(&buffer)) return ST_CHECKSUM;
            if (d[0] == K0_LIVE ? k0_set_live(&buffer) : k0_store(d[0], &buffer)) return ST_OK;
            return ST_VALUE;

        case CMD_SAVE:
            if (n != 1) return ST_LENGTH;
            if (d[0] > 1) return ST_VALUE;
            if (d[0] == 0) k0_save();
            if (d[0] == 1) k0_save_tables();
            return ST_OK;

        case CMD_FACTORY:
            if (n != 1) return ST_LENGTH;
            if (d[0] >= K0_PROFILES) return ST_VALUE;
            k0_forget(d[0]);
            return ST_OK;

        case CMD_TABLES:
            if (n) return ST_LENGTH;
            begin(CMD_TABLES);
            put_packed((const uint8_t *)k0_tables(), sizeof(k0_tables_t));
            end();
            *answered = true;
            return ST_OK;

        case CMD_SCALE:
            if (n != 3) return ST_LENGTH;
            return k0_set_scale(d[0], d[1] << 7 | d[2]) ? ST_OK : ST_VALUE;

        case CMD_CHORD:
            if (n < 1) return ST_LENGTH;
            return k0_set_chord(d[0], d + 1, n - 1 > K0_MAX_NOTES ? K0_MAX_NOTES + 1 : n - 1) ? ST_OK : ST_VALUE;

        case CMD_LIGHT_KEY:
            if (n < 4 || n > 6) return ST_LENGTH;
            return k0_lights_set(d[0], wide(d[1]), wide(d[2]), wide(d[3]), n > 4 ? d[4] : HFX_SOLID, n > 5 ? d[5] : 0, now) ? ST_OK : ST_VALUE;

        case CMD_LIGHT_FRAME: {
            if (n != 3 * K0_LEDS) return ST_LENGTH;
            uint8_t rgb[3 * K0_LEDS];
            for (uint8_t i = 0; i < 3 * K0_LEDS; i++) rgb[i] = wide(d[i]);
            k0_lights_frame(rgb);
            return ST_OK;
        }

        case CMD_LIGHT_TRANSPARENT:
            if (n != 1) return ST_LENGTH;
            return k0_lights_transparent(d[0]) ? ST_OK : ST_VALUE;

        case CMD_LIGHT_RELEASE:
            if (n) return ST_LENGTH;
            k0_lights_release();
            return ST_OK;

        case CMD_LIGHT_LEVEL:
            if (n != 3) return ST_LENGTH;
            return k0_lights_level(d[0], d[1], d[2]) ? ST_OK : ST_VALUE;

        case CMD_LIGHTS: {
            if (n) return ST_LENGTH;
            // What the host's layer and the press rules show now: a colour for each LED, then
            // four bytes whose bits (LED 0 lowest) are set where they show anything at all.
            uint8_t rgb[3], drawn[4] = {0};
            bool    any = k0_lights_begin(now);
            begin(CMD_LIGHTS);
            for (uint8_t i = 0; i < K0_LEDS; i++) {
                if (!any || !k0_lights_led(i, rgb)) {
                    rgb[0] = rgb[1] = rgb[2] = 0;
                } else {
                    drawn[i / 7] |= 1 << i % 7;
                }
                for (uint8_t j = 0; j < 3; j++) put(rgb[j] >> 1);
            }
            for (uint8_t i = 0; i < 4; i++) put(drawn[i]);
            end();
            *answered = true;
            return ST_OK;
        }

        case CMD_RULE: {
            if (n != 11) return ST_LENGTH;
            k0_rule_t rule;
            if (d[0] >= K0_RULES || unpack(d + 1, 10, (uint8_t *)&rule, sizeof rule) != sizeof rule) return ST_VALUE;
            if (rule.effect >= K0_EFFECTS || (rule.target >= K0_KEYS && rule.target < K0_T_PADS) || rule.target > K0_T_ALL) return ST_VALUE;
            k0_profile()->rules[d[0]] = rule;
            return ST_OK;
        }

        case CMD_SELECT: {
            static const uint8_t actions[SEL_MODE] = {ACT_PROFILE, ACT_LAYOUT, ACT_SCALE, ACT_ROOT, ACT_OCTAVE, ACT_CHANNEL};
            static const uint8_t most[SEL_MODE]    = {K0_PROFILES - 1, K0_LAYOUTS - 1, K0_SCALES + K0_CUSTOM_SCALES - 1, 11, 10, 16};
            if (n != 2) return ST_LENGTH;
            if (d[0] == SEL_MODE) {
                // 0 controller, 1 number pad, 2 host; next and previous switch the first two.
                if (d[1] > K0_MODE_HOST && d[1] < K0_SEL_DOWN) return ST_VALUE;
                if (d[1] == K0_MODE_HOST) {
                    k0_set_host(true);
                    return ST_OK;
                }
                k0_set_host(false);
                if (d[1] > K0_MODE_HOST ? !k0_port_mode() : d[1]) {
                    k0_run((k0_action_t){ACT_NUMPAD});
                } else {
                    k0_port_controller();
                }
                return ST_OK;
            }
            if (d[0] >= K0_SELECTS || (d[1] < K0_SEL_DOWN && (d[1] > most[d[0]] || (d[0] == SEL_CHANNEL && d[1] < 1)))) return ST_VALUE;
            k0_run((k0_action_t){actions[d[0]], 0, wire_value(d[1]), 0});
            return ST_OK;
        }

        case CMD_ACTION: {
            if (n != 5) return ST_LENGTH;
            k0_action_t action;
            if (unpack(d, 5, (uint8_t *)&action, sizeof action) != sizeof action) return ST_VALUE;
            if (action.type == ACT_NONE || action.type == ACT_KEYMAP || action.type >= K0_ACTION_TYPES) return ST_VALUE;
            k0_run(action);
            return ST_OK;
        }

        case CMD_PRESS:
            // The number pad's keys are not the engine's, so nothing goes down there; up always may.
            if (n != 2) return ST_LENGTH;
            if (d[0] >= K0_KEYS || d[1] > 1 || (d[1] && k0_port_mode())) return ST_VALUE;
            if (k0_key(d[0], d[1], now)) k0_lights_key(d[0], d[1], now);
            return ST_OK;
        case CMD_BOOT:
            // Spelled out, so that no stray message does this.
            if (n != 3) return ST_LENGTH;
            if (d[0] != 'D' || d[1] != 'F' || d[2] != 'U') return ST_VALUE;
            k0_port_bootloader();
            return ST_OK;
    }
    return ST_UNKNOWN;
}

void k0_sysex_byte(uint8_t byte, uint32_t now) {
    if (byte == 0xF0) {
        receiving = true;
        too_long  = false;
        in_count  = 0;
        return;
    }
    if (!receiving) return;
    if (byte != 0xF7) {
        if (byte & 0x80) {
            receiving = false; // cut short by another message
        } else if (in_count < sizeof in) {
            in[in_count++] = byte;
        } else {
            too_long = true;
        }
        return;
    }
    receiving = false;
    if (in_count < 3 || in[0] != K0_SYSEX_ID) return; // not for us
    uint8_t command = in[2];
    if (in[1] != K0_PROTOCOL) {
        ack(command, ST_PROTOCOL);
        return;
    }
    bool    answered = false;
    uint8_t status   = too_long ? ST_LENGTH : run(command, in + 3, in_count - 3, now, &answered);
    bool    light    = command >= CMD_LIGHT_KEY && command <= CMD_LIGHT_LEVEL;
    if (status != ST_OK || !(answered || light)) ack(command, status);
}
