/* Checks for the SysEx protocol and the lights, run on a computer: ./test.sh
 * A host made of functions sends every command and reads what comes back.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdarg.h>

#include "harness.h"
#include "fxlights.h"
#include "lights.h"
#include "sysex.h"

static uint8_t  reply[256];
static int      reply_size, replies;
static uint32_t clock_;

void k0_port_sysex(const uint8_t *message, uint16_t size) {
    replies++;
    reply_size = size;
    memcpy(reply, message, size);
}

static void bytes(const uint8_t *data, int size) {
    for (int i = 0; i < size; i++) k0_sysex_byte(data[i], clock_);
}

// Sends a command with a payload already fit for the wire.
static void send_raw(uint8_t command, const uint8_t *payload, int size) {
    uint8_t head[4] = {0xF0, K0_SYSEX_ID, K0_PROTOCOL, command}, tail = 0xF7;
    replies = reply_size = 0;
    bytes(head, 4);
    bytes(payload, size);
    bytes(&tail, 1);
}

// Sends a command; the payload bytes follow, ended by -1.
static void send(int command, ...) {
    uint8_t payload[128];
    int     size = 0, value;
    va_list args;
    va_start(args, command);
    while ((value = va_arg(args, int)) >= 0) payload[size++] = value;
    va_end(args);
    send_raw(command, payload, size);
}

// Compares the one message that came back with want, written as hex ("" for none).
static void got(const char *what, const char *want) {
    char hex[3 * sizeof reply + 1] = "";
    for (int i = 0; i < reply_size; i++) sprintf(hex + strlen(hex), i ? " %02x" : "%02x", reply[i]);
    checks++;
    if (strcmp(hex, want) || replies > 1) {
        failed++;
        printf("FAIL %s\n  want: %s\n  got:  %s (%d messages)\n", what, want, hex, replies);
    }
}

static void acked(const char *what, uint8_t command, uint8_t status) {
    char want[32];
    sprintf(want, "f0 7d 01 7f %02x %02x f7", command, status);
    got(what, want);
}

// The host's side of the packing: eight-bit bytes to the wire and back.
static int pack(const uint8_t *data, int size, uint8_t *to) {
    int count = 0;
    for (int i = 0; i < size; i += 7) {
        int n = size - i < 7 ? size - i : 7;
        to[count] = 0;
        for (int j = 0; j < n; j++) to[count] |= (data[i + j] >> 7) << j;
        for (int j = 0; j < n; j++) to[count + 1 + j] = data[i + j] & 0x7F;
        count += n + 1;
    }
    return count;
}

static int unpack(const uint8_t *data, int size, uint8_t *to) {
    int count = 0;
    for (int i = 0; i < size; i += 8) {
        int n = size - i < 8 ? size - i - 1 : 7;
        for (int j = 0; j < n; j++) to[count++] = data[i + 1 + j] | ((data[i] >> j & 1) << 7);
    }
    return count;
}

// Reads the numpad's buffer, a chunk at a time, as a host does.
static void read_buffer(k0_profile_t *to) {
    for (int at = 0; at < (int)sizeof *to; at += K0_CHUNK) {
        int n = (int)sizeof *to - at < K0_CHUNK ? (int)sizeof *to - at : K0_CHUNK;
        send(CMD_READ, at >> 7, at & 0x7F, n, -1);
        is("a chunk comes back", reply[3], CMD_READ);
        is("from where it was asked", reply[4] << 7 | reply[5], at);
        is("all of it", unpack(reply + 6, reply_size - 7, (uint8_t *)to + at), n);
    }
}

// Writes it, likewise.
static void write_buffer(const k0_profile_t *from) {
    for (int at = 0; at < (int)sizeof *from; at += K0_CHUNK) {
        int     n = (int)sizeof *from - at < K0_CHUNK ? (int)sizeof *from - at : K0_CHUNK;
        uint8_t payload[2 + 64] = {at >> 7, at & 0x7F};
        send_raw(CMD_WRITE, payload, 2 + pack((const uint8_t *)from + at, n, payload + 2));
        acked("a chunk is written", CMD_WRITE, ST_OK);
    }
}

static void commit(uint8_t target, const k0_profile_t *p) {
    send(CMD_COMMIT, target, k0_checksum(p) >> 7, k0_checksum(p) & 0x7F, -1);
}

// Asks for the lights and returns one LED's colour as 0xRRGGBB (seven bits each), or -1 where
// nothing is drawn over the numpad's own.
static long light(uint8_t slot) {
    uint8_t led = slot - 1;
    send(CMD_LIGHTS, -1);
    if (reply_size != 4 + 3 * K0_LEDS + 4 + 1 || reply[3] != CMD_LIGHTS) return -2;
    if (!(reply[4 + 3 * K0_LEDS + led / 7] >> led % 7 & 1)) return -1;
    return reply[4 + 3 * led] << 16 | reply[5 + 3 * led] << 8 | reply[6 + 3 * led];
}

// The brightest of a key's three colours.
static int most(uint8_t slot) {
    long c = light(slot);
    int  r = c >> 16 & 127, g = c >> 8 & 127, b = c & 127;
    return c < 0 ? -1 : r > g ? (r > b ? r : b) : g > b ? g : b;
}

static void rule(uint8_t n, k0_rule_t r) {
    uint8_t payload[11] = {n};
    pack((const uint8_t *)&r, sizeof r, payload + 1);
    send_raw(CMD_RULE, payload, 11);
}

static void start(void) {
    fresh();
    k0_lights_reset();
    k0_sysex_init();
    mode = clock_ = writes = 0;
    log_[0] = 0;
}

int main(void) {
    k0_profile_t *p = k0_profile(), a, b;

    // Identify: what the numpad is and how much it holds.
    start();
    send(CMD_IDENTIFY, -1);
    got("identify", "f0 7d 01 01 01 00 09 02 1b 1a 01 08 02 5a 16 1e 15 08 0e 08 08 38 f7");
    is("the profile size it reports", reply[12] << 7 | reply[13], sizeof(k0_profile_t));
    is("the storage size it reports", reply[14] << 7 | reply[15], K0_STORAGE_SIZE);

    // Messages that are wrong, or not ours.
    send(0x55, -1);
    acked("unknown command", 0x55, ST_UNKNOWN);
    send(CMD_IDENTIFY, 1, -1);
    acked("a payload where none belongs", CMD_IDENTIFY, ST_LENGTH);
    replies = reply_size = 0;
    bytes((const uint8_t[]){0xF0, K0_SYSEX_ID, 2, CMD_IDENTIFY, 0xF7}, 5);
    acked("another protocol version", CMD_IDENTIFY, ST_PROTOCOL);
    replies = reply_size = 0;
    bytes((const uint8_t[]){0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7}, 6);
    got("someone else's message", "");
    bytes((const uint8_t[]){K0_SYSEX_ID, K0_PROTOCOL, CMD_IDENTIFY, 0xF7}, 4);
    got("bytes outside a message", "");
    bytes((const uint8_t[]){0xF0, K0_SYSEX_ID, K0_PROTOCOL, 0x90, CMD_IDENTIFY, 0xF7}, 6);
    got("a message cut short by another", "");
    uint8_t much[200] = {0};
    send_raw(CMD_LIGHT_FRAME, much, sizeof much);
    acked("too long a message", CMD_LIGHT_FRAME, ST_LENGTH);
    send(CMD_IDENTIFY, -1);
    is("and the next one is still heard", reply[3], CMD_IDENTIFY);

    // State: asked for, and reported on change once the host wants that.
    start();
    send(CMD_STATE, -1);
    got("state", "f0 7d 01 02 00 00 00 00 05 01 00 00 00 00 f7");
    tap(S_M1, 0); // octave up
    replies = reply_size = 0;
    k0_sysex_tick();
    got("no reports unless asked", "");
    send(CMD_PUSH, 1, -1);
    acked("reports on", CMD_PUSH, ST_OK);
    replies = reply_size = 0;
    k0_sysex_tick();
    got("nothing changed since", "");
    tap(S_M1, 100);    // octave up
    tap(S_ENTER, 200); // minor
    tap(S_DOT, 300);   // latch
    mode = 1;
    k0_sysex_tick();
    got("a change is reported", "f0 7d 01 02 00 00 01 00 07 01 01 01 00 00 f7");
    replies = reply_size = 0;
    k0_sysex_tick();
    got("once", "");
    tap(S_M3, 400); // next profile
    k0_sysex_tick();
    got("a change of profile too", "f0 7d 01 02 01 01 00 00 05 01 01 01 00 00 f7");
    send(CMD_PUSH, 0, -1);
    tap(S_M3, 500);
    replies = reply_size = 0;
    k0_sysex_tick();
    got("reports off", "");
    send(CMD_PUSH, 2, -1);
    acked("push takes 0 or 1", CMD_PUSH, ST_VALUE);

    // Select: the host sets what the keys can.
    start();
    static const struct {
        uint8_t what, value, most;
    } selects[] = {
        {SEL_PROFILE, 4, 7}, {SEL_LAYOUT, LAY_CHORD, 4}, {SEL_SCALE, SC_DORIAN, K0_SCALES + K0_CUSTOM_SCALES - 1}, {SEL_ROOT, 9, 11}, {SEL_OCTAVE, 3, 10}, {SEL_CHANNEL, 10, 16}, {SEL_MODE, 1, K0_MODE_HOST}};
    for (int i = 0; i < K0_SELECTS; i++) {
        send(CMD_SELECT, selects[i].what, selects[i].value, -1);
        acked("select", CMD_SELECT, ST_OK);
        send(CMD_SELECT, selects[i].what, selects[i].most + 1, -1);
        acked("select past the end", CMD_SELECT, ST_VALUE);
    }
    send(CMD_STATE, -1);
    got("all selected", "f0 7d 01 02 04 03 04 09 03 0a 00 01 00 00 f7");
    send(CMD_PRESS, S_P1, 1, -1);
    acked("press: not as a number pad", CMD_PRESS, ST_VALUE);
    send(CMD_SELECT, SEL_MODE, 0, -1);
    acked("select: back to the controller", CMD_SELECT, ST_OK);
    is("the controller again", mode, 0);
    send(CMD_SELECT, SEL_MODE, K0_SEL_UP, -1);
    is("next: the other mode", mode, 1);
    send(CMD_SELECT, SEL_MODE, K0_SEL_DOWN, -1);
    is("and back", mode, 0);

    send(CMD_SELECT, SEL_ROOT, K0_SEL_UP, -1);
    send(CMD_SELECT, SEL_OCTAVE, K0_SEL_DOWN, -1);
    send(CMD_SELECT, SEL_PROFILE, K0_SEL_DOWN, -1);
    send(CMD_SELECT, SEL_ROOT, K0_SEL_UP, -1);
    send(CMD_STATE, -1);
    got("up and down", "f0 7d 01 02 03 03 00 01 04 01 00 00 00 00 f7");
    send(CMD_SELECT, SEL_CHANNEL, 0, -1);
    acked("there is no channel 0", CMD_SELECT, ST_VALUE);

    // The state tells which chord modifiers are on (profile 4 is the chord one).
    tap(S_TAB, 1000); // sus4
    tap(S_TAB, 1100); // sus2
    tap(S_P0, 1200);  // sub bass
    send(CMD_STATE, -1);
    got("modifiers left on", "f0 7d 01 02 03 03 00 01 04 01 00 00 0a 04 f7");
    k0_key(S_NUM, true, 1300);
    send(CMD_STATE, -1);
    got("and one held", "f0 7d 01 02 03 03 00 01 04 01 00 00 0a 14 f7");
    k0_key(S_P1, true, 1310);
    k0_key(S_P1, false, 1320);
    k0_key(S_NUM, false, 1330);
    tap(S_TAB, 1400);
    tap(S_P0, 1500);
    send(CMD_STATE, -1);
    got("all off again", "f0 7d 01 02 03 03 00 01 04 01 00 00 00 00 f7");

    // The bootloader, only when spelled out.
    log_[0] = 0;
    send(CMD_BOOT, -1);
    acked("boot needs its word", CMD_BOOT, ST_LENGTH);
    send(CMD_BOOT, 'D', 'F', 'X', -1);
    acked("and the right one", CMD_BOOT, ST_VALUE);
    sent("no restart so far", "");
    send(CMD_BOOT, 'D', 'F', 'U', -1);
    acked("boot", CMD_BOOT, ST_OK);
    sent("into the bootloader", "bootloader;");

    send(CMD_SELECT, K0_SELECTS, 0, -1);
    acked("nothing else to select", CMD_SELECT, ST_VALUE);
    send(CMD_SELECT, SEL_ROOT, -1);
    acked("select needs a value", CMD_SELECT, ST_LENGTH);
    k0_key(S_P1, true, 0);
    log_[0] = 0;
    send(CMD_SELECT, SEL_PROFILE, 0, -1);
    sent("a profile selected by the host stops held notes", "off 1 49;off 1 53;off 1 56;");
    k0_key(S_P1, false, 10);

    // Press: the host plays a key.
    start();
    send(CMD_PRESS, S_P1, 1, -1);
    acked("press", CMD_PRESS, ST_OK);
    sent("press: the pad's note", "on 1 60 127;");
    send(CMD_PRESS, S_P1, 0, -1);
    sent("release: its end", "off 1 60;");
    send(CMD_PRESS, S_FN, 1, -1);
    acked("press: a key of the keymap does nothing", CMD_PRESS, ST_OK);
    sent("nothing", "");
    send(CMD_PRESS, K0_KEYS, 1, -1);
    acked("press: no such key", CMD_PRESS, ST_VALUE);
    send(CMD_PRESS, S_P1, 2, -1);
    acked("press: down or up", CMD_PRESS, ST_VALUE);
    send(CMD_PRESS, S_P1, -1);
    acked("press: length", CMD_PRESS, ST_LENGTH);
    send(CMD_PRESS, S_P1, 1, -1);
    send(CMD_SELECT, SEL_MODE, 1, -1);
    sent("to the number pad: what sounds stops", "on 1 60 127;off 1 60;numpad;");
    send(CMD_PRESS, S_P1, 0, -1);
    acked("release there is taken", CMD_PRESS, ST_OK);

    // Action: any action, run as a short press.
    start();
    uint8_t wire[8];
    pack((const uint8_t *)&(k0_action_t){ACT_NOTE, 3, 72}, 4, wire);
    send_raw(CMD_ACTION, wire, 5);
    acked("action", CMD_ACTION, ST_OK);
    sent("a note on channel 3", "on 3 72 127;off 3 72;");
    pack((const uint8_t *)&(k0_action_t){ACT_OCTAVE, 0, K0_UP}, 4, wire);
    send_raw(CMD_ACTION, wire, 5);
    is("an action with a value over 127", p->octave, 5);
    pack((const uint8_t *)&(k0_action_t){ACT_TRANSPORT, 0, TR_START}, 4, wire);
    send_raw(CMD_ACTION, wire, 5);
    sent("transport", "transport 0;");
    pack((const uint8_t *)&(k0_action_t){ACT_KEYMAP}, 4, wire);
    send_raw(CMD_ACTION, wire, 5);
    acked("not an action for a host", CMD_ACTION, ST_VALUE);
    pack((const uint8_t *)&(k0_action_t){K0_ACTION_TYPES}, 4, wire);
    send_raw(CMD_ACTION, wire, 5);
    acked("no such action", CMD_ACTION, ST_VALUE);
    send_raw(CMD_ACTION, wire, 4);
    acked("half an action", CMD_ACTION, ST_LENGTH);

    // Profiles: read the live one, change it, write it back live, then to a place in storage.
    start();
    send(CMD_LOAD, K0_LIVE, -1);
    is("load answers", reply[3], CMD_LOAD);
    is("with what was loaded", reply[4], K0_LIVE);
    is("its size", reply[6] << 7 | reply[7], sizeof a);
    is("its checksum", reply[8] << 7 | reply[9], k0_checksum(p));
    read_buffer(&a);
    is("the host reads the live profile", memcmp(&a, p, sizeof a), 0);
    is("with its name", strcmp(a.name, "Scale"), 0);
    is("and the factory press rule", a.rules[0].effect, FX_FADE);

    strcpy(a.name, "Jam");
    a.root  = 9;
    a.scale = SC_MINOR;
    a.slots[S_PLUS].tap = (k0_action_t){ACT_LAYOUT, K0_MOMENTARY, LAY_CHORD};
    a.knob[KNOB_TURN].cc = 74;
    a.rules[1] = (k0_rule_t){S_ENTER, FX_FLASH, 255, 0, 128, 15};
    write_buffer(&a);
    commit(K0_LIVE, &a);
    acked("commit to the live profile", CMD_COMMIT, ST_OK);
    is("it plays at once", memcmp(&a, p, sizeof a), 0);
    is("A minor", k0_pad_note(2), 72);
    is("and nothing is stored yet", writes, 0);
    send(CMD_SAVE, 0, -1);
    acked("save", CMD_SAVE, ST_OK);
    k0_init();
    is("a saved profile survives the power going", memcmp(&a, p, sizeof a), 0);

    commit(3, &a);
    acked("commit to a place in storage", CMD_COMMIT, ST_OK);
    is("stored there", k0_stored(3, &b), 1);
    is("as sent", memcmp(&a, &b, sizeof a), 0);
    memset(&b, 0, sizeof b);
    send(CMD_LOAD, 3, -1);
    is("a stored profile loads as stored", reply[5], 1);
    read_buffer(&b);
    is("and reads back the same", memcmp(&a, &b, sizeof a), 0);
    send(CMD_LOAD, 5, -1);
    is("an empty place loads as not stored", reply[5], 0);
    read_buffer(&b);
    is("and reads as its factory profile", strcmp(b.name, "Spare 6"), 0);

    // Committing to the place in use changes what plays, and stops what sounds.
    k0_select_profile(3);
    a.root = 2;
    write_buffer(&a);
    k0_key(S_P1, true, 0);
    log_[0] = 0;
    commit(3, &a);
    sent("held notes stop", "off 1 69;");
    is("the profile in use follows its place", p->root, 2);
    k0_key(S_P1, false, 10);
    sent("and the release does nothing more", "");

    // What cannot be right is refused, and changes nothing.
    send(CMD_COMMIT, K0_LIVE, 0, (k0_checksum(&a) + 1) & 0x7F, -1);
    acked("wrong checksum", CMD_COMMIT, ST_CHECKSUM);
    b = a;
    b.channel = 0;
    write_buffer(&b);
    commit(K0_LIVE, &b);
    acked("a profile that cannot play", CMD_COMMIT, ST_VALUE);
    commit(2, &b);
    acked("is not stored either", CMD_COMMIT, ST_VALUE);
    is("the live profile is untouched", p->channel, 1);
    commit(K0_PROFILES, &b);
    acked("no such place", CMD_COMMIT, ST_VALUE);
    send(CMD_LOAD, K0_PROFILES, -1);
    acked("no such place to load", CMD_LOAD, ST_VALUE);
    send(CMD_READ, sizeof a >> 7, sizeof a & 0x7F, 1, -1);
    acked("reading past the end", CMD_READ, ST_VALUE);
    send(CMD_READ, 0, 0, K0_CHUNK + 1, -1);
    acked("reading too much at once", CMD_READ, ST_VALUE);
    send(CMD_WRITE, sizeof a >> 7, sizeof a & 0x7F, 0, 1, -1);
    acked("writing past the end", CMD_WRITE, ST_VALUE);
    send(CMD_WRITE, 0, 0, 0, -1);
    acked("writing nothing", CMD_WRITE, ST_LENGTH);

    // Factory: a place goes back to what it was made with.
    send(CMD_FACTORY, 3, -1);
    acked("factory", CMD_FACTORY, ST_OK);
    is("nothing is stored there now", k0_stored(3, &b), 0);
    is("and the profile in use is the factory one", strcmp(p->name, "Chords"), 0);
    send(CMD_FACTORY, K0_PROFILES, -1);
    acked("no such place to reset", CMD_FACTORY, ST_VALUE);
    send(CMD_SAVE, 2, -1);
    acked("nothing else to save", CMD_SAVE, ST_VALUE);

    // Custom scales and chords.
    start();
    send(CMD_SCALE, 0, 397 >> 7, 397 & 0x7F, -1); // 0 2 3 7 8
    acked("a custom scale", CMD_SCALE, ST_OK);
    send(CMD_SELECT, SEL_SCALE, K0_SCALES, -1);
    static const int own[] = {60, 62, 63, 67, 68, 72};
    for (int i = 0; i < 6; i++) is("the custom scale plays", k0_pad_note(i), own[i]);
    send(CMD_SCALE, 1, 0, 0x7E, -1); // without its root
    is("the root is always in the scale", k0_tables()->scales[1][0], 0x7F);
    send(CMD_SCALE, 1, 0, 0, -1);
    send(CMD_SELECT, SEL_SCALE, SC_CHROMATIC, -1);
    send(CMD_SELECT, SEL_SCALE, K0_SEL_UP, -1);
    is("next goes on to the custom scale", p->scale, K0_SCALES);
    send(CMD_SELECT, SEL_SCALE, K0_SEL_UP, -1);
    is("and passes over the ones not set", p->scale, SC_MAJOR);
    send(CMD_SELECT, SEL_SCALE, K0_SEL_DOWN, -1);
    is("previous too", p->scale, K0_SCALES);
    send(CMD_SELECT, SEL_SCALE, K0_SCALES + 5, -1);
    is("a custom scale not set plays every note", k0_pad_note(3), 63);
    send(CMD_SCALE, K0_CUSTOM_SCALES, 0, 1, -1);
    acked("no such custom scale", CMD_SCALE, ST_VALUE);
    send(CMD_SCALE, 0, 0x20, 0, -1);
    acked("a scale has twelve notes", CMD_SCALE, ST_VALUE);

    send(CMD_CHORD, 0, 0, 3, 7, 10, -1);
    acked("a custom chord", CMD_CHORD, ST_OK);
    uint8_t notes[K0_KEY_NOTES];
    send(CMD_SELECT, SEL_SCALE, SC_MAJOR, -1);
    send(CMD_SELECT, SEL_LAYOUT, LAY_CHORD, -1);
    p->chord = K0_CHORDS;
    is("the custom chord has four notes", k0_pad_notes(1, notes), 4);
    is("on the pad's scale note", notes[0], 62);
    is("its own semitones above", notes[3], 72);
    p->chord = CH_MIN7;
    is("a fixed chord fills the pads the same way", (k0_pad_notes(2, notes), notes[1]), 67);
    p->chord = K0_CHORDS + 1;
    is("a custom chord not set plays as a triad", k0_pad_notes(0, notes), 3);
    k0_run((k0_action_t){ACT_CHORD, 0, K0_CHORDS, 50});
    sent("a custom chord on a key", "on 1 50 127;on 1 53 127;on 1 57 127;on 1 60 127;off 1 50;off 1 53;off 1 57;off 1 60;");
    send(CMD_CHORD, 0, 0, 1, 2, 3, 4, 5, -1);
    acked("a chord has five notes at most", CMD_CHORD, ST_VALUE);
    send(CMD_CHORD, K0_CUSTOM_CHORDS, 0, -1);
    acked("no such custom chord", CMD_CHORD, ST_VALUE);

    k0_tables_t tables;
    send(CMD_TABLES, -1);
    is("the tables come back", reply[3], CMD_TABLES);
    is("whole", unpack(reply + 4, reply_size - 5, (uint8_t *)&tables), sizeof tables);
    is("as they are", memcmp(&tables, k0_tables(), sizeof tables), 0);
    is("the scale", tables.scales[0][0] | tables.scales[0][1] << 8, 397);
    is("the chord", tables.chords[0][3], 10);
    is("its end", tables.chords[0][4], 0xFF);
    is("not stored until saved", writes, 0);
    send(CMD_SAVE, 1, -1);
    acked("save the tables", CMD_SAVE, ST_OK);
    send(CMD_SCALE, 0, 0, 0, -1);
    send(CMD_CHORD, 0, -1);
    is("cleared", k0_tables()->chords[0][0], 0xFF);
    k0_init();
    is("saved tables survive the power going", memcmp(&tables, k0_tables(), sizeof tables), 0);

    // Lights: the host's layer over the numpad's own.
    start();
    send(CMD_LIGHTS, -1);
    is("nothing is drawn to begin with", light(S_P1), -1);
    send(CMD_LIGHT_KEY, S_P1, 0x7F, 0x10, 0, -1);
    got("light commands are not answered", "");
    is("a key's colour", light(S_P1), 0x7F1000);
    is("only that key's", light(S_P2), -1);
    send(CMD_LIGHT_KEY, S_KNOB_PRESS, 1, 1, 1, -1);
    got("the knob has no light; that is no error", "");
    send(CMD_LIGHT_KEY, K0_KEYS, 1, 1, 1, -1);
    acked("no such key", CMD_LIGHT_KEY, ST_VALUE);
    send(CMD_LIGHT_KEY, S_P1, 1, 1, 1, K0_HOST_EFFECTS, -1);
    acked("no such effect", CMD_LIGHT_KEY, ST_VALUE);
    send(CMD_LIGHT_KEY, S_P1, 1, 1, -1);
    acked("a colour has three parts", CMD_LIGHT_KEY, ST_LENGTH);

    send(CMD_LIGHT_KEY, S_P2, 0x7F, 0x7F, 0x7F, HFX_BLINK, 10, -1); // on and off in 200 ms
    clock_ = 50;
    is("blink: on", light(S_P2), 0x7F7F7F);
    clock_ = 150;
    is("blink: off", light(S_P2), 0);
    clock_ = 250;
    is("blink: on again", light(S_P2), 0x7F7F7F);
    send(CMD_LIGHT_KEY, S_P3, 0, 0x7F, 0, HFX_PULSE, 10, -1);
    is("pulse: from dark", light(S_P3), 0);
    clock_ = 350;
    is("pulse: to full", light(S_P3), 0x007F00);
    clock_ = 400;
    is("pulse: and half way back", light(S_P3), 0x003F00);
    send(CMD_LIGHT_KEY, S_P4, 0, 0, 0x7F, HFX_FADE, 10, -1);
    is("fade: from full", light(S_P4), 0x00007F);
    clock_ = 500;
    is("fade: half way", light(S_P4), 0x000040);
    clock_ = 600;
    is("fade: then the key is the numpad's again", light(S_P4), -1);

    uint8_t frame[3 * K0_LEDS];
    for (int i = 0; i < K0_LEDS; i++) frame[3 * i] = i, frame[3 * i + 1] = 2 * i, frame[3 * i + 2] = 0x7F;
    send_raw(CMD_LIGHT_FRAME, frame, sizeof frame);
    got("a frame is not answered", "");
    is("a frame: the first LED", light(S_ESC), 0x00007F);
    is("a frame: the last LED", light(S_ENTER), 0x19327F);
    is("a frame ends the effects", light(S_P2), 0x14287F);
    send_raw(CMD_LIGHT_FRAME, frame, sizeof frame - 3);
    acked("a frame is every LED", CMD_LIGHT_FRAME, ST_LENGTH);
    send(CMD_LIGHT_TRANSPARENT, S_ENTER, -1);
    is("one key transparent", light(S_ENTER), -1);
    is("the rest stay", light(S_ESC), 0x00007F);
    send(CMD_LIGHT_TRANSPARENT, K0_T_PADS, -1);
    is("the pads transparent", light(S_ESC), -1);
    is("the controls stay", light(S_M1), 0x04087F);
    send(CMD_LIGHT_TRANSPARENT, 0x40, -1);
    acked("no such target", CMD_LIGHT_TRANSPARENT, ST_VALUE);
    send(CMD_LIGHT_RELEASE, -1);
    got("release is not answered", "");
    is("released", light(S_M1), -1);
    send(CMD_LIGHTS, -1);
    is("nothing drawn at all", reply[4 + 3 * K0_LEDS] | reply[5 + 3 * K0_LEDS] | reply[6 + 3 * K0_LEDS] | reply[7 + 3 * K0_LEDS], 0);

    // Levels: one number from the host, drawn by the numpad.
    send(CMD_LIGHT_LEVEL, K0_T_PADS, 64, LVL_METER, -1);
    got("a level is not answered", "");
    is("meter: the bottom row is full", light(S_P2), 0x7F7F7F);
    is("meter: the second row too", light(S_P5), 0x7F7F7F);
    is("meter: the third row is part lit", light(S_P8), 0x424242);
    is("meter: the rows above are dark", light(S_NUM), 0);
    is("meter: only on the target", light(S_M1), -1);
    send(CMD_LIGHT_KEY, S_P1, 0x7F, 0, 0, -1);
    is("a level uses the key's colour", light(S_P1), 0x7F0000);
    send(CMD_LIGHT_LEVEL, S_ENTER, 32, LVL_PULSE, -1);
    is("pulse: brightness", light(S_ENTER), 0x202020);
    send(CMD_LIGHT_LEVEL, K0_T_CONTROLS, 0, LVL_HUE, -1);
    is("hue: blue at the bottom", light(S_M1), 0x00007F);
    send(CMD_LIGHT_LEVEL, K0_T_CONTROLS, 127, LVL_HUE, -1);
    is("hue: red at the top", light(S_M1), 0x7F0000);
    send(CMD_LIGHT_LEVEL, K0_T_ALL, 0, LVL_OFF, -1);
    is("level off", light(S_M1), -1);
    is("the key's colour stays", light(S_P1), 0x7F0000);
    send(CMD_LIGHT_LEVEL, K0_T_ALL, 0, K0_LEVEL_STYLES, -1);
    acked("no such style", CMD_LIGHT_LEVEL, ST_VALUE);
    send(CMD_LIGHT_LEVEL, K0_T_ALL, 0, -1);
    acked("a level has a style", CMD_LIGHT_LEVEL, ST_LENGTH);

    // Press rules: the numpad answers a press with light by itself.
    start();
    clock_ = 1000;
    k0_lights_key(S_P1, true, 1000);
    is("the factory rule lights a pad as it is hit", light(S_P1), 0x7F7F7F);
    is("not a control", (k0_lights_key(S_M1, true, 1000), light(S_M1)), -1);
    clock_ = 1125;
    is("it fades", light(S_P1), 0x404040);
    clock_ = 1250;
    is("and is gone", light(S_P1), -1);
    k0_lights_key(S_P1, false, 1260);

    rule(0, (k0_rule_t){S_ENTER, FX_FLASH, 255, 0, 0, 15});
    acked("a rule", CMD_RULE, ST_OK);
    is("is in the live profile", p->rules[0].target, S_ENTER);
    rule(1, (k0_rule_t){K0_T_CONTROLS, FX_SOLID, 0, 0, 255});
    rule(2, (k0_rule_t){S_M2, FX_BLINK, 0, 255, 0, 20});
    rule(3, (k0_rule_t){S_M3, FX_PULSE, 0, 255, 0, 20});
    clock_ = 2000;
    k0_lights_key(S_ENTER, true, 2000);
    is("flash, and solid under it: the brightest of each", light(S_ENTER), 0x7F007F);
    k0_lights_key(S_ENTER, false, 2050);
    clock_ = 2100;
    is("solid ends with the press, flash goes on", light(S_ENTER), 0x7F0000);
    clock_ = 2550;
    is("flash ends on time", light(S_ENTER), -1);
    k0_lights_key(S_M2, true, 3000);
    k0_lights_key(S_M3, true, 3000);
    clock_ = 3050;
    is("blink: on", light(S_M2), 0x007F7F);
    is("pulse: rising", light(S_M3), 0x003F7F);
    clock_ = 3150;
    is("blink: off, the solid rule still shows", light(S_M2), 0x00007F);
    k0_lights_key(S_M2, false, 3160);
    k0_lights_key(S_M3, false, 3160);
    clock_ = 3170;
    is("blink ends with the press", light(S_M2), -1);

    // The spreading effects, from the middle pad.
    rule(1, (k0_rule_t){0});
    rule(2, (k0_rule_t){0});
    rule(3, (k0_rule_t){0});
    rule(0, (k0_rule_t){K0_T_PADS, FX_RIPPLE, 0, 255, 255, 40, 4});
    k0_lights_key(S_P5, true, 4000);
    clock_ = 4000;
    is("ripple: starts at the key", light(S_P5), 0x007F7F);
    is("ripple: not yet further out", light(S_M3), -1);
    clock_ = 4200;
    is("ripple: two keys out at half time", light(S_M3), 0x007F7F);
    is("ripple: straight up as well", light(S_SLASH), 0x007F7F);
    is("ripple: and has left the key", light(S_P5), -1);
    clock_ = 4400;
    is("ripple: over", light(S_M3), -1);
    k0_lights_key(S_P5, false, 4400);
    rule(0, (k0_rule_t){K0_T_PADS, FX_SPLASH, 255, 255, 255, 40, 4});
    k0_lights_key(S_P5, true, 5000);
    clock_ = 5200;
    is("splash: the ring fades as it goes", light(S_M3), 0x404040);
    clock_ = 5400;
    k0_lights_key(S_P5, false, 5400);
    rule(0, (k0_rule_t){K0_T_PADS, FX_CROSS, 255, 255, 255, 40, 2});
    k0_lights_key(S_P5, true, 6000);
    clock_ = 6100;
    is("cross: along the row", light(S_P4), 0x606060);
    is("cross: along the column", light(S_P8), 0x606060);
    is("cross: not the diagonal", light(S_P7), -1);
    is("cross: not past its radius", light(S_DEL), -1);
    clock_ = 6400;
    k0_lights_key(S_P5, false, 6400);
    rule(0, (k0_rule_t){K0_T_PADS, FX_WIDE, 255, 255, 255, 40, 1});
    k0_lights_key(S_P5, true, 7000);
    clock_ = 7000;
    is("wide: the key", light(S_P5), 0x7F7F7F);
    is("wide: a neighbour, dimmer", light(S_P4), 0x3F3F3F);
    is("wide: not two away", light(S_M3), -1);
    clock_ = 7400;
    k0_lights_key(S_P5, false, 7400);

    // Over the host's colour an effect adds light and gives the colour back.
    rule(0, (k0_rule_t){K0_T_PADS, FX_FADE, 255, 255, 255, 20});
    send(CMD_LIGHT_KEY, S_P5, 0x7F, 0, 0, -1);
    k0_lights_key(S_P5, true, 8000);
    clock_ = 8100;
    is("over the host's colour", light(S_P5), 0x7F4040);
    clock_ = 8200;
    is("back to the host's colour", light(S_P5), 0x7F0000);
    k0_lights_key(S_P5, false, 8200);

    rule(K0_RULES, (k0_rule_t){S_ENTER, FX_FLASH});
    acked("no such rule", CMD_RULE, ST_VALUE);
    rule(0, (k0_rule_t){S_ENTER, K0_EFFECTS});
    acked("no such effect in a rule", CMD_RULE, ST_VALUE);
    rule(0, (k0_rule_t){0x40, FX_FLASH});
    acked("no such target in a rule", CMD_RULE, ST_VALUE);
    send(CMD_RULE, 0, 0, -1);
    acked("half a rule", CMD_RULE, ST_LENGTH);

    // More presses than there is room for: the oldest effects give way, nothing breaks.
    rule(0, (k0_rule_t){K0_T_ALL, FX_SOLID, 255, 255, 255});
    for (int i = 0; i < K0_KEYS; i++) k0_lights_key(i, true, 9000 + i);
    clock_ = 9100;
    is("the last key pressed is lit", light(S_ENTER), 0x7F7F7F);
    for (int i = 0; i < K0_KEYS; i++) k0_lights_key(i, false, 9200);
    clock_ = 9300;
    is("all released", light(S_ENTER), -1);

    // Host mode: held keys are let go (latch keeps its notes), keys and knob go to the host.
    start();
    log_[0] = 0;
    k0_key(S_P1, true, 0);
    is("a pad sounds", strstr(log_, "on ") != NULL, 1);
    log_[0] = 0;
    send(CMD_SELECT, SEL_MODE, K0_MODE_HOST, -1);
    acked("select: host mode", CMD_SELECT, ST_OK);
    is("host mode is on", k0_host(), 1);
    is("the held pad was let go", strstr(log_, "off ") != NULL, 1);
    log_[0] = 0;
    k0_key(S_P1, false, 50);
    sent("its real release sends nothing more", "");
    send(CMD_STATE, -1);
    is("the state says host", reply[11], K0_MODE_HOST);
    is("every key went dark", light(S_P5), 0);
    replies = reply_size = 0;
    k0_host_key(S_P2, true);
    got("a key goes to the host", "f0 7d 01 34 15 01 f7");
    replies = reply_size = 0;
    k0_host_knob(false);
    got("the knob goes to the host", "f0 7d 01 35 00 f7");
    send(CMD_SELECT, SEL_MODE, 0, -1);
    is("host mode off again", k0_host(), 0);
    run(ACT_LATCH, 0);
    k0_key(S_P1, true, 100);
    log_[0] = 0;
    k0_set_host(true);
    sent("latched: the note rings on", "");
    k0_set_host(false);
    run(ACT_LATCH, 0);
    is("latch off: the note stops", strstr(log_, "off ") != NULL, 1);
    k0_set_host(true);
    send(CMD_SELECT, SEL_MODE, 1, -1);
    is("the number pad leaves host mode", k0_host(), 0);
    is("and is the number pad", mode, 1);
    k0_port_controller();

    // Number pad mode: the lights for a synth.
    start();
    is("nothing held: nothing drawn", light(S_P5), -1);
    k0_lights_pad_key(S_P5, true, 0);
    clock_ = 700;
    is("chords until a synth says notes: rings from the key", light(S_P5) > 0 && light(S_ESC) > 0, 1);
    k0_lights_reset();
    k0_lights_pad_key(S_P1, true, 0);
    k0_lights_pad_key(S_P1, false, 60);
    clock_ = 500;
    is("a tap sends one ring: near", most(S_P4) > 32, 1);
    is("not yet far", light(S_BKSP), 0);
    k0_lights_pad_key(S_P1, true, 500);
    k0_lights_pad_key(S_P1, false, 560);
    clock_ = 1160;
    is("then far, as bright, a second tap or not", most(S_BKSP) > 32, 1);
    clock_ = 2700;
    is("and it is over", light(S_BKSP), -1);
    k0_lights_reset();
    k0_lights_pad_set(PAD_SET_CHORDS, 0);
    clock_ = 0;
    k0_lights_pad_key(S_DOT, true, 0);
    is("a key without an effect", light(S_DOT), -1);
    k0_lights_pad_key(S_ENTER, true, 0);
    k0_lights_pad_set(PAD_SET_TONE, K0_TONE_MAX);
    clock_ = 75;
    is("Enter comes in: half way", light(S_ENTER), 0x3F3F3F);
    clock_ = 200;
    is("Enter held is white", light(S_ENTER), 0x7F7F7F);
    is("a chequerboard: one key on", light(S_P5) > 0, 1);
    long first = light(S_P5);
    is("the next off", light(S_P6), 0);
    clock_ = 300;
    is("then they swap", light(S_P5), 0);
    is("both of them", light(S_P6) > 0, 1);
    k0_lights_pad_key(S_P5, true, 300);
    is("a number played over it is white", light(S_P5), 0x7F7F7F);
    is("and the effect goes on", light(S_P6) > 0, 1);
    k0_lights_pad_key(S_P5, false, 300);
    k0_lights_pad_key(S_SLASH, true, 300);
    clock_ = 450;
    is("/ as well: the last one draws, on every key", light(S_P5) > 0 && light(S_P6) > 0, 1);
    is("Enter is still white", light(S_ENTER), 0x7F7F7F);
    k0_lights_pad_key(S_SLASH, false, 450);
    clock_ = 1000;
    is("/ let go: Enter's effect again", light(S_P6) > 0 && !light(S_P5), 1);
    clock_ = 1400;
    is("its colour has moved on", light(S_P5) != first, 1);
    k0_lights_pad_key(S_ENTER, false, 1400);
    // Over the numpad's own light (here green) it goes out without a jump.
    int worst = 0, before = 0;
    for (uint32_t t = 1400; t <= 1920; t += 10) {
        uint8_t rgb[3] = {0, 200, 0};
        if (k0_lights_begin(t)) k0_lights_led(S_ENTER - 1, rgb);
        if (t == 1400) is("white before it goes", rgb[0], 255);
        else if (abs(rgb[0] - before) > worst) worst = abs(rgb[0] - before);
        before = rgb[0];
    }
    is("then no step over 8 of 255", worst <= 8, 1);
    is("to the numpad's own light", before, 0);
    clock_ = 2000;
    is("all let go: nothing drawn", light(S_P5), -1);
    is("an effect out of range", k0_lights_pad_set(PAD_NOTES, K0_PAD_EFFECTS), 0);
    is("a thing out of range", k0_lights_pad_set(K0_PAD_THINGS, 0), 0);
    k0_lights_pad_key(S_P5, true, 2000);
    is("a note lights its key at once, brightly", most(S_P5) >= 126, 1);
    long tapped = light(S_P5);
    k0_lights_pad_key(S_P9, true, 2000);
    is("the next starts in another colour", light(S_P9) != tapped, 1);
    k0_lights_pad_key(S_P9, false, 2000);
    is("not yet the far ones", light(S_ESC), -1);
    k0_lights_pad_key(S_P5, false, 2000);
    clock_ = 2550;
    is("and it is over", light(S_P5), -1);
    k0_lights_pad_set(PAD_SET_CHORDS, 1);
    k0_lights_pad_set(PAD_SET_TONE, 0);
    k0_lights_pad_key(S_P5, true, 2600);
    clock_ = 2600;
    is("a dark chord is dim", most(S_P5) > 20 && most(S_P5) < 50, 1);
    long dim = light(S_P5);
    clock_ = 3000;
    is("its colour moves while it is held", light(S_P5) != dim, 1);
    is("and rings go out from it", light(S_P6) > 0, 1);
    // A modifier pressed again while it fades goes on from there.
    k0_lights_pad_key(S_PLUS, true, 2100);
    k0_lights_pad_key(S_PLUS, false, 2700);
    clock_ = 2900;
    long was = light(S_PLUS);
    k0_lights_pad_key(S_PLUS, true, 2900);
    is("no jump on a second press", light(S_PLUS), was);
    k0_lights_pad_key(S_PLUS, false, 2901);
    clock_ = 3500;
    // Bass and lead: thick rings from 0, thin ones from anywhere over them, and both show together.
    k0_lights_pad_key(S_P5, false, 3500);
    k0_lights_pad_key(S_P0, true, 4100);
    clock_ = 4300;
    is("the bass starts at the bottom", light(S_DOT) > 0 && !light(S_ESC), 1);
    clock_ = 5200;
    is("and reaches the top as it leaves the bottom", light(S_ESC) > 0 && !light(S_DOT), 1);
    k0_lights_pad_key(S_MINUS, true, 5000);
    is("the lead over it leaves it in sight", light(S_ESC) > 0, 1);
    k0_lights_pad_key(S_P0, false, 5200);
    clock_ = 6000;
    int lit = 0;
    for (int slot = 1; slot < K0_KEYS; slot++) lit += light(slot) > 0;
    is("alone it is on some keys", lit > 3 && lit < 26, 1);
    k0_lights_pad_set(PAD_MINUS, PFX_BOUNCE);
    lit = 0;
    for (int slot = 1; slot < K0_KEYS; slot++) lit += light(slot) > 0;
    is("a ball is on a few", lit > 2 && lit < 14, 1);
    k0_lights_pad_key(S_P0, true, 6500);
    k0_lights_pad_set(PAD_ZERO, PFX_PUMP);
    clock_ = 7100;
    is("a pump has sunk to the bottom row", light(S_DOT) > 0, 1);
    k0_lights_pad_key(S_MINUS, false, 7100);
    k0_lights_pad_key(S_P0, false, 7100);
    k0_lights_pad_set(PAD_SET_TONE, 0);
    k0_lights_pad_key(S_P5, true, 8000);
    clock_ = 8000;
    // The same settings by lock lights: 6 steps of 3 bits, Caps Lock as the clock.
    uint8_t what = PAD_SET_TONE, value = K0_TONE_MAX, check = (what * 5 + value * 3 + 42) & 63;
    uint8_t steps[6] = {what >> 3, what & 7, value >> 3, value & 7, check >> 3, check & 7};
    for (int i = 0; i < 6; i++) k0_lights_link(steps[i] << 2 | (i % 2 ? 0 : 2), 8000 + 40 * i);
    long bright = light(S_P5);
    is("the tone came by the lock lights", most(S_P5) > 120, 1);
    steps[3] ^= 1;
    for (int i = 0; i < 6; i++) k0_lights_link(steps[i] << 2 | (i % 2 ? 0 : 2), 9000 + 40 * i);
    is("a damaged message changes nothing", light(S_P5), bright);
    k0_lights_pad_set(PAD_ENTER, PFX_GLOW);
    k0_lights_reset();
    k0_lights_pad_key(S_ENTER, true, 9500);
    clock_ = 9700;
    is("a chosen effect is still there after a restart", light(S_ENTER) > 0 && light(S_P5) == -1, 1);
    is("Caps Lock by hand is no message", k0_lights_link(2, 9900) || k0_lights_link(0, 10400), 0);

    // All the lights, from a synth that says it at each connection.
    log_[0] = 0;
    k0_lights_pad_set(PAD_SET_LIGHTS, 1);
    sent("on already, whatever Fn + 0 did", "");
    k0_lights_pad_set(PAD_SET_LIGHTS, 0);
    k0_lights_pad_set(PAD_SET_LIGHTS, 0);
    k0_lights_pad_set(PAD_NOTES, PFX_GLOW);
    k0_lights_reset();
    k0_lights_pad_set(PAD_SET_LIGHTS, 0);
    sent("off once, also over a restart", "lights off;");
    k0_lights_pad_set(PAD_SET_LIGHTS, 1);
    sent("on again", "lights on;");
    is("neither on nor off", k0_lights_pad_set(PAD_SET_LIGHTS, 2), 0);

    // A synth's live effects: the keys are effects, and the lights keep its beat.
    k0_lights_reset();
    what = FXS_MODE, value = 1, check = (what * 5 + value * 3 + 42) & 63;
    uint8_t on[6] = {what >> 3, what & 7, value >> 3, value & 7, check >> 3, check & 7};
    for (int i = 0; i < 6; i++) k0_lights_link(on[i] << 2 | (i % 2 ? 0 : 2), 19000 + 25 * i);
    is("FX mode came by the lock lights", k0_fx_on(), 1);
    k0_fx_set(FXS_BEAT, 0, 20000); // 120 bpm: 125 ms a 1/16
    clock_ = 20050;
    is("nothing held: a key without an effect is dark", light(S_ESC), 0);
    k0_lights_pad_key(S_P1, true, 20060);
    clock_ = 20110;
    is("chop waits for the next 1/16", light(S_ESC), 0);
    clock_ = 20150;
    is("then the whole numpad is on", light(S_ESC), 0x7F0000);
    clock_ = 20200;
    is("off half way through the 1/16", light(S_ESC), 0);
    clock_ = 20270;
    is("and on with the next", light(S_ESC), 0x7F0000);
    k0_fx_set(FXS_CHARACTER + KFX_CHOP, 0, 20270); // 1/4
    clock_ = 20450;
    is("slower: still on after 200 ms of a beat, off after 300", light(S_ESC) == 0, 1);
    k0_lights_pad_key(S_P1, false, 20460);
    clock_ = 20600;
    is("let go: over at the next 1/16", light(S_ESC), 0);
    k0_lights_pad_key(S_P1, true, 21000);
    k0_lights_pad_key(S_ENTER, true, 21010);
    k0_lights_pad_key(S_P1, false, 21020);
    clock_ = 21520;
    is("Enter keeps it on", light(S_ESC), 0x7F0000);
    k0_lights_pad_key(S_ENTER, false, 21530);
    k0_lights_pad_key(S_ENTER, true, 21540);
    clock_ = 22100;
    is("and ends it", light(S_ESC), 0);
    k0_fx_set(FXS_TEMPO, 600 >> 6, 23000);
    k0_fx_set(FXS_TEMPO + 1, 600 & 63, 23000); // 60 bpm
    k0_fx_set(FXS_BEAT, 60, 23000);
    k0_lights_pad_key(S_P1, true, 23010);
    clock_ = 23400;
    is("half the tempo, half as fast: on", light(S_ESC), 0x7F0000);
    clock_ = 23600;
    is("and off", light(S_ESC), 0);
    // Every effect, with every step of it and over a long time: nothing runs out of its tables.
    for (int fx = 0; fx < K0_FXS; fx++) {
        for (int step = 0; k0_fx_set(FXS_CHARACTER + fx, step, 24000); step++) {
            k0_fx_set(FXS_KEPT + fx / 6, 1 << fx % 6, 24000);
            for (int t = 0; t < 9000; t += 370) {
                uint8_t rgb[3] = {0};
                if (k0_lights_begin(24000 + t)) for (int led = 0; led < K0_LEDS; led++) k0_lights_led(led, rgb);
            }
        }
        k0_fx_set(FXS_KEPT + fx / 6, 0, 24000);
    }
    is("a step out of range", k0_fx_set(FXS_CHARACTER, 7, 24000), 0);
    k0_fx_set(FXS_MODE, 0, 40000);
    clock_ = 42000;
    is("FX mode off: the numpad's own light again", light(S_ESC), -1);

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
