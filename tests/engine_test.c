/* Checks for the controller engine, run on a computer: ./test.sh
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <string.h>

#include "engine.h"

static char log_[4096];
static int  failed, checks;

void k0_port_note_on(uint8_t c, uint8_t n, uint8_t v) { sprintf(log_ + strlen(log_), "on %d %d %d;", c, n, v); }
void k0_port_note_off(uint8_t c, uint8_t n) { sprintf(log_ + strlen(log_), "off %d %d;", c, n); }
void k0_port_cc(uint8_t c, uint8_t n, uint8_t v) { sprintf(log_ + strlen(log_), "cc %d %d %d;", c, n, v); }
void k0_port_numpad(void) { strcat(log_, "numpad;"); }

// Compares what was sent since the last check with want, and clears it.
static void sent(const char *what, const char *want) {
    checks++;
    if (strcmp(log_, want)) {
        failed++;
        printf("FAIL %s\n  want: %s\n  got:  %s\n", what, want, log_);
    }
    log_[0] = 0;
}

static void is(const char *what, long got, long want) {
    checks++;
    if (got != want) {
        failed++;
        printf("FAIL %s: want %ld, got %ld\n", what, want, got);
    }
}

static void tap(uint8_t slot, uint32_t at) {
    k0_key(slot, true, at);
    k0_key(slot, false, at + 20);
}

int main(void) {
    k0_profile_t *p;

    // Scales: every one starts on the root, fits an octave, and the pads rise.
    k0_init();
    p = k0_profile();
    for (int s = 0; s < K0_SCALES; s++) {
        p->scale = s;
        is("scale has its root", k0_scale_masks[s] & 1, 1);
        is("scale fits 12 bits", k0_scale_masks[s] >> 12, 0);
        is("pad 0 is the root", k0_pad_note(0), 60);
        for (int i = 1; i < K0_PADS; i++) is("pads rise", k0_pad_note(i) > k0_pad_note(i - 1), 1);
    }
    p->scale = SC_MAJOR;
    static const int major[K0_PADS] = {60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 77, 79, 81, 83, 84};
    for (int i = 0; i < K0_PADS; i++) is("C major pads", k0_pad_note(i), major[i]);
    p->scale = SC_MINOR_PENTATONIC;
    p->root  = 9;
    p->octave = 3;
    is("A minor pentatonic pad 0", k0_pad_note(0), 57);
    is("A minor pentatonic pad 5", k0_pad_note(5), 69);
    is("A minor pentatonic pad 6", k0_pad_note(6), 72);
    p->octave = 9;
    is("a note past 127 is not played", k0_pad_note(14), -1);

    // Pads fire on press, with no wait.
    k0_init();
    p = k0_profile();
    is("pad press is taken", k0_key(S_P1, true, 0), 1);
    sent("pad 0 down", "on 1 60 127;");
    is("pad release is taken", k0_key(S_P1, false, 30), 1);
    sent("pad 0 up", "off 1 60;");
    k0_key(S_TAB, true, 40);
    k0_key(S_TAB, false, 50);
    sent("pad 14", "on 1 84 127;off 1 84;");

    // No stuck notes: the release undoes what the press sent, whatever changed in between.
    k0_key(S_P2, true, 100);
    tap(S_M1, 110);    // octave up
    tap(S_PLUS, 140);  // root up
    tap(S_M3, 170);    // channel up
    k0_key(S_ENTER, true, 200);
    k0_key(S_ENTER, false, 220); // scale next
    is("octave", p->octave, 5);
    is("root", p->root, 1);
    is("channel", p->channel, 2);
    is("scale", p->scale, SC_MINOR);
    sent("only the note so far", "on 1 62 127;");
    k0_key(S_P2, false, 300);
    sent("released as sent", "off 1 62;");
    k0_key(S_P2, true, 310);
    k0_key(S_P2, false, 320);
    sent("new settings apply to the next press", "on 2 75 127;off 2 75;"); // C#5 minor, 2nd degree

    // Limits and wrapping.
    k0_init();
    p = k0_profile();
    for (int i = 0; i < 20; i++) tap(S_M1, i * 50);
    is("octave stops at 9", p->octave, 9);
    for (int i = 0; i < 20; i++) tap(S_M2, i * 50);
    is("octave stops at -1", p->octave, -1);
    tap(S_MINUS, 0);
    is("root wraps down", p->root, 11);
    tap(S_PLUS, 0);
    is("root wraps up", p->root, 0);
    tap(S_M4, 0);
    is("channel wraps down", p->channel, 16);
    tap(S_M3, 0);
    is("channel wraps up", p->channel, 1);
    sent("none of that sends MIDI", "");

    // Tap and hold on one key (Enter: tap = next scale, hold = previous).
    k0_init();
    p = k0_profile();
    k0_key(S_ENTER, true, 1000);
    k0_tick(1199);
    is("nothing before release or hold time", p->scale, SC_MAJOR);
    k0_key(S_ENTER, false, 1199);
    is("tap", p->scale, SC_MINOR);
    k0_key(S_ENTER, true, 2000);
    k0_tick(2200);
    is("hold fires at hold_ms", p->scale, SC_MAJOR);
    k0_tick(2500);
    k0_key(S_ENTER, false, 2600);
    is("hold fires once, and no tap after it", p->scale, SC_MAJOR);
    k0_key(S_ENTER, true, 3000);
    k0_tick(3200);
    is("previous wraps to the last scale", p->scale, K0_SCALES - 1);
    k0_key(S_ENTER, false, 3300);
    // The timer wrapping round does not break a hold.
    k0_key(S_ENTER, true, 0xFFFFFFF0u);
    k0_tick(0xFFFFFFFFu);
    is("not yet", p->scale, K0_SCALES - 1);
    k0_tick(0xFFFFFFF0u + 200);
    is("hold across the wrap", p->scale, K0_SCALES - 2);
    k0_key(S_ENTER, false, 300);

    // Momentary controller (the 0 key is the sustain pedal).
    k0_init();
    p = k0_profile();
    k0_key(S_P0, true, 0);
    sent("sustain down", "cc 1 64 127;");
    tap(S_M3, 10);
    k0_key(S_P0, false, 50);
    sent("sustain up on the channel it went down on", "cc 1 64 0;");

    // Hold-only key (dot: hold = number pad). Held notes stop, and their releases do nothing.
    k0_init();
    tap(S_DOT, 0);
    k0_tick(500);
    sent("a tap on a hold-only key does nothing", "");
    k0_key(S_P1, true, 1000);
    k0_key(S_P0, true, 1000);
    k0_key(S_DOT, true, 1010);
    k0_tick(1210);
    sent("to the number pad", "on 1 60 127;cc 1 64 127;off 1 60;cc 1 64 0;numpad;");
    is("release still the engine's", k0_key(S_P1, false, 1300), 1);
    is("release still the engine's", k0_key(S_P0, false, 1300), 1);
    is("release still the engine's", k0_key(S_DOT, false, 1300), 1);
    is("then no longer", k0_key(S_DOT, false, 1310), 0);
    sent("and silent", "");

    // Fn belongs to the keymap.
    is("Fn press is not taken", k0_key(S_FN, true, 0), 0);
    is("Fn release is not taken", k0_key(S_FN, false, 10), 0);
    is("no such slot", k0_key(K0_NO_SLOT, true, 0), 0);

    // Panic.
    k0_init();
    k0_key(S_P1, true, 0);
    k0_key(S_P3, true, 0);
    log_[0] = 0;
    tap(S_BKSP, 10);
    sent("all notes off",
         "off 1 60;off 1 64;"
         "cc 1 123 0;cc 2 123 0;cc 3 123 0;cc 4 123 0;cc 5 123 0;cc 6 123 0;cc 7 123 0;cc 8 123 0;"
         "cc 9 123 0;cc 10 123 0;cc 11 123 0;cc 12 123 0;cc 13 123 0;cc 14 123 0;cc 15 123 0;cc 16 123 0;");
    k0_key(S_P1, false, 50);
    k0_key(S_P3, false, 50);
    sent("no second note-off", "");

    // Two keys on one note: it sounds until the last is released.
    k0_init();
    p = k0_profile();
    p->slots[S_M1].tap = (k0_action_t){ACT_NOTE, 0, 60};
    p->slots[S_M2].tap = (k0_action_t){ACT_NOTE, 10, 36}; // on channel 10
    k0_key(S_P1, true, 0);
    k0_key(S_M1, true, 0);
    k0_key(S_P1, false, 10);
    sent("still held by the other key", "on 1 60 127;on 1 60 127;");
    k0_key(S_M1, false, 20);
    sent("last release", "off 1 60;");
    tap(S_M2, 30);
    sent("an action's own channel", "on 10 36 127;off 10 36;");

    // Toggling controller.
    p->slots[S_M3].tap = (k0_action_t){ACT_CC, K0_TOGGLE, 80, 127};
    tap(S_M3, 0);
    tap(S_M3, 50);
    tap(S_M3, 100);
    sent("toggle", "cc 1 80 127;cc 1 80 0;cc 1 80 127;");

    // A note as the tap of a tap-and-hold key is a short note on release.
    p->slots[S_M4] = (k0_slot_t){{ACT_NOTE, 0, 40}, {ACT_NOTE, 0, 41}};
    tap(S_M4, 0);
    sent("tap note", "on 1 40 127;off 1 40;");
    k0_key(S_M4, true, 1000);
    k0_tick(1200);
    sent("hold note starts", "on 1 41 127;");
    k0_key(S_M4, false, 1500);
    sent("hold note ends on release", "off 1 41;");

    // Knob: absolute values, each with its own position, clamped.
    k0_init();
    p = k0_profile();
    k0_knob(true);
    k0_knob(true);
    k0_knob(false);
    sent("turn", "cc 1 30 66;cc 1 30 68;cc 1 30 66;");
    k0_key(S_KNOB_PRESS, true, 0);
    k0_knob(false);
    k0_key(S_KNOB_PRESS, false, 100);
    k0_knob(true);
    sent("push and turn", "cc 1 31 62;cc 1 30 68;");
    for (int i = 0; i < 40; i++) k0_knob(true);
    log_[0] = 0;
    k0_knob(true);
    sent("stops at 127", "cc 1 30 127;");
    for (int i = 0; i < 80; i++) k0_knob(false);
    log_[0] = 0;
    k0_knob(false);
    sent("stops at 0", "cc 1 30 0;");

    // Knob: relative, and actions; a push-and-turn cancels the knob's tap and hold.
    p->knob[KNOB_TURN].mode = KNOB_RELATIVE;
    k0_knob(true);
    k0_knob(false);
    sent("relative", "cc 1 30 65;cc 1 30 63;");
    p->knob[KNOB_PUSH_TURN] = (k0_knob_t){KNOB_ACTIONS, 0, 0, {ACT_ROOT, 0, K0_UP}, {ACT_ROOT, 0, K0_DOWN}};
    p->slots[S_KNOB_PRESS]  = (k0_slot_t){{ACT_NOTE, 0, 100}, {ACT_NOTE, 0, 101}};
    k0_key(S_KNOB_PRESS, true, 0);
    k0_knob(true);
    k0_knob(true);
    k0_tick(500);
    k0_key(S_KNOB_PRESS, false, 600);
    is("push-and-turn actions", p->root, 2);
    sent("and no tap or hold from the push", "");
    tap(S_KNOB_PRESS, 1000);
    sent("a plain click still taps", "on 1 100 127;off 1 100;");

    // Actions from outside the slot table.
    k0_run((k0_action_t){ACT_OCTAVE, 0, K0_UP});
    is("run", p->octave, 5);
    k0_run((k0_action_t){ACT_NOTE, 0, 50});
    sent("a run note is released at once", "on 1 50 127;off 1 50;");

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
