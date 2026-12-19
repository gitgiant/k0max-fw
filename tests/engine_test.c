/* Checks for the controller engine, run on a computer: ./test.sh
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "harness.h"

int main(void) {
    k0_profile_t *p;

    // Scales: every one starts on the root, fits an octave, and the pads rise.
    fresh();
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
    fresh();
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
    run(ACT_CHANNEL, K0_UP);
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
    fresh();
    p = k0_profile();
    for (int i = 0; i < 20; i++) tap(S_M1, i * 50);
    is("octave stops at 9", p->octave, 9);
    for (int i = 0; i < 20; i++) tap(S_M2, i * 50);
    is("octave stops at -1", p->octave, -1);
    tap(S_MINUS, 0);
    is("root wraps down", p->root, 11);
    tap(S_PLUS, 0);
    is("root wraps up", p->root, 0);
    run(ACT_CHANNEL, K0_DOWN);
    is("channel wraps down", p->channel, 16);
    run(ACT_CHANNEL, K0_UP);
    is("channel wraps up", p->channel, 1);
    sent("none of that sends MIDI", "");

    // Tap and hold on one key (Enter: tap = next scale, hold = previous).
    fresh();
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
    fresh();
    p = k0_profile();
    k0_key(S_P0, true, 0);
    sent("sustain down", "cc 1 64 127;");
    run(ACT_CHANNEL, K0_UP);
    k0_key(S_P0, false, 50);
    sent("sustain up on the channel it went down on", "cc 1 64 0;");

    // Hold-only key (dot: hold = number pad). Held notes stop, and their releases do nothing.
    fresh();
    p = k0_profile();
    p->slots[S_DOT].tap.type = ACT_NONE;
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
    fresh();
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
    fresh();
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
    p->slots[S_M3] = (k0_slot_t){{ACT_CC, K0_TOGGLE, 80, 127}};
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
    fresh();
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

    // ---- M2 ----

    // Layouts.
    fresh();
    p = k0_profile();
    uint8_t n[K0_KEY_NOTES];
    p->layout = LAY_ISO;
    is("iso row 0", k0_pad_note(2), 64);
    is("iso row 1 starts 3 degrees up", k0_pad_note(3), 65);
    is("iso row 4", k0_pad_note(14), 60 + 24 + 0); // degree 14 = two octaves
    p->row_offset = 2;
    is("iso with another offset", k0_pad_note(3), 64);
    p->layout = LAY_CHROMATIC;
    is("chromatic", k0_pad_note(14), 74);
    p->layout = LAY_DRUM;
    is("drum pad 0", k0_pad_note(0), 36);
    is("drum pad 1", k0_pad_note(1), 38);
    p->layout = LAY_CHORD;
    is("chord pad: three notes", k0_pad_notes(0, n), 3);
    is("C", n[0], 60);
    is("E", n[1], 64);
    is("G", n[2], 67);
    k0_pad_notes(1, n);
    is("ii is minor: D", n[0], 62);
    is("F", n[1], 65);
    is("A", n[2], 69);
    p->chord = CH_SEVENTH;
    is("seventh: four notes", k0_pad_notes(4, n), 4);
    is("G7 has F on top", n[3], 77);
    p->chord = CH_NINTH;
    is("ninth: five notes", k0_pad_notes(0, n), 5);
    is("D on top", n[4], 74);
    p->chord = CH_SUS4;
    k0_pad_notes(0, n);
    is("sus4", n[1], 65);
    p->chord = CH_POWER;
    is("power: two notes", k0_pad_notes(0, n), 2);
    p->octave = 9;
    p->root   = 2;
    p->chord  = CH_TRIAD;
    is("chord notes past 127 are left out", k0_pad_notes(0, n), 2);

    // A chord pad: all its notes on, and the same ones off after a change.
    fresh();
    p = k0_profile();
    p->layout = LAY_CHORD;
    k0_key(S_P1, true, 0);
    sent("chord down", "on 1 60 127;on 1 64 127;on 1 67 127;");
    k0_key(S_P3, true, 10); // E minor: shares E and G
    sent("second chord", "on 1 64 127;on 1 67 127;on 1 71 127;");
    run(ACT_LAYOUT, LAY_SCALE);
    k0_key(S_P1, false, 20);
    sent("shared notes go on sounding", "off 1 60;");
    k0_key(S_P3, false, 30);
    sent("until their last key", "off 1 64;off 1 67;off 1 71;");

    // Chord actions on any key; drums on their own channel.
    p->slots[S_M1].tap = (k0_action_t){ACT_CHORD, 0, CH_SEVENTH, 4};
    p->slots[S_M2].tap = (k0_action_t){ACT_CHORD, 0, CH_MIN7, 57};
    tap(S_M1, 0);
    sent("diatonic chord action", "on 1 67 127;on 1 71 127;on 1 74 127;on 1 77 127;off 1 67;off 1 71;off 1 74;off 1 77;");
    tap(S_M2, 0);
    sent("fixed chord action", "on 1 57 127;on 1 60 127;on 1 64 127;on 1 67 127;off 1 57;off 1 60;off 1 64;off 1 67;");
    p->layout       = LAY_DRUM;
    p->drum_channel = 10;
    tap(S_P2, 0);
    sent("drum channel", "on 10 38 127;off 10 38;");
    p->slots[S_P2].tap.flags = 3;
    tap(S_P2, 0);
    sent("a pad's own channel wins", "on 3 38 127;off 3 38;");

    // Layout cycling and momentary settings.
    fresh();
    p = k0_profile();
    tap(S_M4, 0);
    is("layout next", p->layout, LAY_ISO);
    for (int i = 0; i < 4; i++) tap(S_M4, 100 * i);
    is("layouts wrap", p->layout, LAY_SCALE);
    p->slots[S_PLUS] = (k0_slot_t){{ACT_LAYOUT, K0_MOMENTARY, LAY_CHORD}};
    k0_key(S_PLUS, true, 0);
    is("momentary layout while held", p->layout, LAY_CHORD);
    k0_key(S_P1, true, 5);
    k0_key(S_PLUS, false, 10);
    is("and back on release", p->layout, LAY_SCALE);
    k0_key(S_P1, false, 20);
    sent("the chord started meanwhile ends whole", "on 1 60 127;on 1 64 127;on 1 67 127;off 1 60;off 1 64;off 1 67;");
    p->slots[S_MINUS] = (k0_slot_t){{ACT_OCTAVE, K0_MOMENTARY, K0_UP}};
    k0_key(S_MINUS, true, 0);
    is("momentary octave", p->octave, 5);
    k0_key(S_MINUS, false, 10);
    is("octave back", p->octave, 4);

    // Velocity: accent while held, humanize within its spread.
    fresh();
    p = k0_profile();
    p->velocity = 90;
    p->accent   = 120;
    p->slots[S_P0] = (k0_slot_t){{ACT_ACCENT}};
    tap(S_P1, 0);
    k0_key(S_P0, true, 30);
    tap(S_P1, 40);
    k0_key(S_P0, false, 70);
    tap(S_P1, 80);
    sent("accent", "on 1 60 90;off 1 60;on 1 60 120;off 1 60;on 1 60 90;off 1 60;");
    p->humanize = 10;
    int low = 127, high = 0;
    for (int i = 0; i < 300; i++) {
        tap(S_P1, 100 + i * 37);
        int v = atoi(strrchr(log_, 'n') + 7); // "on 1 60 <v>;off 1 60;"
        if (v < low) low = v;
        if (v > high) high = v;
        log_[0] = 0;
    }
    is("humanize reaches its lowest", low, 80);
    is("humanize reaches its highest", high, 100);
    p->velocity = 125;
    for (int i = 0; i < 300; i++) tap(S_P1, i * 41);
    is("never past 127", strstr(log_, " 128;") || strstr(log_, " 13"), 0);
    log_[0] = 0;

    // Latch: notes ring after release; the next notes after a pause replace them.
    fresh();
    tap(S_DOT, 0); // latch on
    tap(S_P1, 100);
    sent("latched note rings", "on 1 60 127;");
    k0_key(S_P2, true, 200);
    k0_key(S_P3, true, 210);
    k0_key(S_P2, false, 220);
    k0_key(S_P3, false, 230);
    sent("new notes replace it, and ring together", "off 1 60;on 1 62 127;on 1 64 127;");
    tap(S_P3, 300);
    sent("the same note again", "off 1 62;off 1 64;on 1 64 127;");
    tap(S_DOT, 400); // latch off
    sent("latch off stops them", "off 1 64;");
    tap(S_DOT, 500);
    tap(S_P1, 600);
    log_[0] = 0;
    tap(S_BKSP, 700);
    is("panic stops latched notes", strncmp(log_, "off 1 60;cc 1 123 0;", 20), 0);
    log_[0] = 0;
    tap(S_P1, 800);
    k0_key(S_M3, true, 900);
    k0_key(S_M3, false, 910); // next profile
    sent("so does a change of profile", "on 1 60 127;off 1 60;");

    // Program change and transport.
    k0_run((k0_action_t){ACT_PROGRAM, 4, 17});
    run(ACT_TRANSPORT, TR_START);
    run(ACT_TRANSPORT, TR_STOP);
    run(ACT_TRANSPORT, TR_CONTINUE);
    sent("program and transport", "program 4 17;transport 0;transport 1;transport 2;");

    // Profiles: the five layouts come first; changes are kept only when saved, and survive
    // a power cycle, as does the profile last chosen.
    memset(storage, 0xFF, sizeof storage);
    storage_news = 0;
    k0_init();
    p = k0_profile();
    is("empty storage is set up once", storage_news, 1);
    is("starts on profile 0", k0_profile_index(), 0);
    for (int i = 0; i < K0_LAYOUTS; i++) {
        k0_select_profile(i);
        is("factory profile's layout", p->layout, i);
    }
    is("drums are on channel 10", p->drum_channel, 10);
    is("named", strcmp(p->name, "Drums"), 0);
    k0_select_profile(0);
    tap(S_M1, 0);      // octave up
    tap(S_ENTER, 100); // minor
    p->slots[S_P1].tap = (k0_action_t){ACT_NOTE, 0, 99};
    tap(S_M3, 200); // next profile, unsaved
    is("on profile 1", k0_profile_index(), 1);
    k0_key(S_M3, true, 300);
    k0_tick(500); // hold: previous
    k0_key(S_M3, false, 600);
    is("back on profile 0", k0_profile_index(), 0);
    is("unsaved changes are gone", p->octave, 4);
    tap(S_M1, 700);
    tap(S_ENTER, 800);
    p->slots[S_P1].tap = (k0_action_t){ACT_NOTE, 0, 99};
    k0_key(S_M4, true, 900);
    k0_tick(1100); // hold: save
    k0_key(S_M4, false, 1200);
    k0_select_profile(6);
    writes = 0;
    k0_init(); // power cycle
    is("starting up writes nothing", writes, 0);
    is("comes back on the profile last chosen", k0_profile_index(), 6);
    is("an unsaved place is the factory profile", strcmp(p->name, "Spare 7"), 0);
    k0_select_profile(0);
    is("saved octave", p->octave, 5);
    is("saved scale", p->scale, SC_MINOR);
    is("saved slot", p->slots[S_P1].tap.a, 99);
    is("the others are untouched", (k0_select_profile(1), p->layout), LAY_ISO);
    is("no setup the second time", storage_news, 1);
    run(ACT_PROFILE, K0_DOWN);
    run(ACT_PROFILE, K0_DOWN);
    is("profiles wrap", k0_profile_index(), 7);
    run(ACT_PROFILE, 3);
    is("profile by number", k0_profile_index(), 3);

    // Damaged storage falls back to the factory profile instead of loading rubbish.
    k0_select_profile(0);
    storage[4 + 1 + K0_NAME + 3] = 200; // the saved profile's scale
    k0_init();
    is("bad checksum: factory profile", p->octave, 4);
    p->scale = 200; // a bad value saved with a good checksum
    k0_save();
    k0_init();
    is("bad value: factory profile", p->scale, SC_MAJOR);
    is("pads still play", k0_pad_note(0), 60);
    storage[2] = 99; // another format
    k0_init();
    is("unknown format: set up again", storage_news, 2);
    log_[0] = 0;

    // ---- chord modifiers (the factory chord profile: chords on 1 to 9, from C3) ----

    fresh();
    k0_select_profile(3);
    p = k0_profile();
    is("the chord profile", p->layout, LAY_CHORD);
    log_[0] = 0;
    k0_key(S_NUM, true, 0); // 7, held
    k0_key(S_P1, true, 10);
    sent("a seventh held: the chord has it", "on 1 48 127;on 1 52 127;on 1 55 127;on 1 59 127;");
    is("its key is lit", k0_key_lit(S_NUM), 1);
    k0_key(S_NUM, false, 500);
    sent("let go: only the seventh ends", "off 1 59;");
    is("and its light", k0_key_lit(S_NUM), 0);
    k0_key(S_SLASH, true, 600);
    sent("a ninth added while the chord sounds", "on 1 62 127;");
    k0_key(S_SLASH, false, 1000);
    sent("and taken away", "off 1 62;");
    k0_key(S_DEL, true, 1100);
    sent("minor forced on the sounding chord", "off 1 52;on 1 51 127;");
    k0_key(S_DEL, false, 1500);
    sent("and the scale's own again", "off 1 51;on 1 52 127;");
    k0_key(S_P1, false, 1600);
    sent("the chord ends", "off 1 48;off 1 52;off 1 55;");

    tap(S_NUM, 2000);
    is("a tap leaves a modifier on", k0_key_lit(S_NUM), 1);
    tap(S_P5, 2100);
    sent("V with the scale's seventh is G7", "on 1 55 127;on 1 59 127;on 1 62 127;on 1 65 127;off 1 55;off 1 59;off 1 62;off 1 65;");
    tap(S_ESC, 2200); // major, left on
    tap(S_P2, 2300);
    sent("under a quality the seventh is that quality's: D major 7", "on 1 50 127;on 1 54 127;on 1 57 127;on 1 61 127;off 1 50;off 1 54;off 1 57;off 1 61;");
    tap(S_NUM, 2400);
    tap(S_ESC, 2500);
    is("a second tap takes it off", k0_key_lit(S_NUM) || k0_key_lit(S_ESC), 0);
    tap(S_P2, 2600);
    sent("the scale's chord again", "on 1 50 127;on 1 53 127;on 1 57 127;off 1 50;off 1 53;off 1 57;");

    tap(S_TAB, 3000);
    tap(S_P1, 3100);
    sent("sus: first sus4", "on 1 48 127;on 1 53 127;on 1 55 127;off 1 48;off 1 53;off 1 55;");
    tap(S_TAB, 3200);
    tap(S_P1, 3300);
    sent("a second tap: sus2", "on 1 48 127;on 1 50 127;on 1 55 127;off 1 48;off 1 50;off 1 55;");
    tap(S_TAB, 3400);
    is("a third: off", k0_key_lit(S_TAB), 0);

    k0_key(S_ESC, true, 4000);
    k0_key(S_DEL, true, 4010);
    tap(S_P1, 4020);
    sent("two qualities held: the later one", "on 1 48 127;on 1 51 127;on 1 55 127;off 1 48;off 1 51;off 1 55;");
    k0_key(S_DEL, false, 4100);
    k0_key(S_ESC, false, 4110);
    is("used while held, so not left on", k0_key_lit(S_ESC) || k0_key_lit(S_DEL), 0);

    k0_key(S_ESC, true, 5000);
    k0_key(S_STAR, true, 5010);
    tap(S_P1, 5020);
    sent("an eleventh over major does without the third", "on 1 48 127;on 1 55 127;on 1 65 127;off 1 48;off 1 55;off 1 65;");
    k0_key(S_STAR, false, 5100);
    k0_key(S_ESC, false, 5110);
    k0_key(S_STAR, true, 5200);
    tap(S_P2, 5220);
    sent("over the scale's minor chord it keeps it", "on 1 50 127;on 1 53 127;on 1 57 127;on 1 67 127;off 1 50;off 1 53;off 1 57;off 1 67;");
    k0_key(S_STAR, false, 5300);

    k0_key(S_P0, true, 6000);
    tap(S_P1, 6010);
    sent("sub: the root an octave down as well", "on 1 36 127;on 1 48 127;on 1 52 127;on 1 55 127;off 1 36;off 1 48;off 1 52;off 1 55;");
    k0_key(S_P0, false, 6100);

    k0_key(S_DOT, true, 7000);
    k0_key(S_P3, true, 7010);
    sent("bass: the pad's root alone, an octave down", "on 1 40 127;");
    k0_key(S_DOT, false, 7100);
    sent("it stays when the modifier goes", "");
    k0_key(S_P1, true, 7200);
    sent("a chord over it", "on 1 48 127;on 1 52 127;on 1 55 127;");
    k0_key(S_NUM, true, 7300);
    sent("modifiers reach the chord, not the bass note", "on 1 59 127;");
    k0_key(S_NUM, false, 7700);
    k0_key(S_P1, false, 7800);
    k0_key(S_P3, false, 7900);
    sent("all ends", "off 1 59;off 1 48;off 1 52;off 1 55;off 1 40;");

    p->chord = CH_MINOR; // a fixed chord on each degree
    k0_key(S_NUM, true, 8000);
    k0_key(S_SLASH, true, 8010);
    tap(S_P1, 8020);
    sent("a fixed chord takes the extensions its third suggests", "on 1 48 127;on 1 51 127;on 1 55 127;on 1 58 127;on 1 62 127;off 1 48;off 1 51;off 1 55;off 1 58;off 1 62;");
    k0_key(S_SLASH, false, 8100);
    k0_key(S_NUM, false, 8110);
    p->chord = CH_TRIAD;

    tap(S_NUM, 9000);
    tap(S_PLUS, 9100);
    is("plus: a tap moves the root up", p->root, 1);
    k0_key(S_PLUS, true, 9200);
    k0_tick(9500);
    k0_key(S_PLUS, false, 9600);
    is("held, down", p->root, 0);
    run(ACT_PROFILE, K0_UP);
    run(ACT_PROFILE, K0_DOWN);
    is("another profile forgets what was left on", k0_key_lit(S_NUM), 0);
    run(ACT_CHORD_MOD, CM_SEVENTH);
    is("run without a key, a modifier switches", k0_key_lit(S_NUM), 1);
    sent("and none of that sent anything", "");

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
