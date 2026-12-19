/* Checks the editor's side of the protocol (editor/k0.js) against the numpad made of memory
 * (tests/sim.c): node tests/editor_test.mjs PROGRAM. ./test.sh runs it when node is installed.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { createInterface } from 'node:readline';
import * as k from '../editor/k0.js';

// The stand-in numpad: a message in hex a line, answered by lines of hex, then a dot.
const sim = spawn(process.argv[2], { stdio: ['pipe', 'pipe', 'inherit'] });
const link = { onmessage: null, turns: [] };
createInterface({ input: sim.stdout }).on('line', (line) => {
  if (line.trim() === '.') link.turns.shift()();
  else link.onmessage(line.trim().split(' ').map((x) => parseInt(x, 16)));
});
link.send = (bytes) => new Promise((done) => {
  link.turns.push(done);
  sim.stdin.write(bytes.map((b) => b.toString(16)).join(' ') + '\n');
});

let failed = 0, checks = 0;
function is(what, got, want) {
  checks++;
  if (JSON.stringify(got) === JSON.stringify(want)) return;
  failed++;
  console.log(`FAIL ${what}\n  want: ${JSON.stringify(want)}\n  got:  ${JSON.stringify(got)}`);
}
async function refused(what, promise, status) {
  is(what, await promise.then(() => 'done', (e) => e.status), status);
}

const k0 = new k.K0(link, 2000);
const info = await k0.identify();
is('identify', [info.protocol, info.profileFormat, info.profileSize, info.profiles, info.keys], [k.PROTOCOL, k.PROFILE_FORMAT, k.PROFILE_SIZE, k.PROFILES, k.KEYS]);
is('identify: what the editor lists', [info.scales, info.customScales, info.chords, info.customChords, info.rules], [k.SCALES.length, k.CUSTOM, k.CHORDS.length, k.CUSTOM, k.RULES]);
is('pack and unpack', [...k.unpack(k.pack([0, 255, 128, 127, 1, 2, 3, 200, 9]))], [0, 255, 128, 127, 1, 2, 3, 200, 9]);

// The profiles the numpad starts with are the ones the editor shows with no numpad, byte for byte,
// and each survives being read, written as JSON and read back.
const tables = await k0.tables();
is('tables: none set', tables, k.noTables());
for (let place = 0; place < k.PROFILES; place++) {
  const { stored, bytes } = await k0.getProfile(place, info.chunk);
  is(`place ${place}: nothing stored`, stored, false);
  is(`place ${place}: the editor's factory profile is the numpad's`, [...k.encodeProfile(k.factoryProfile(place))], [...bytes]);
  is(`place ${place}: bytes to profile and back`, [...k.encodeProfile(k.decodeProfile(bytes))], [...bytes]);
  const json = JSON.parse(JSON.stringify(k.profileToJson(k.decodeProfile(bytes), tables)));
  is(`place ${place}: JSON and back`, [...k.encodeProfile(k.profileFromJson(json, tables).profile)], [...bytes]);
}

// What the pads play, as engine_test.c has it.
const p = k.factoryProfile(0);
is('scale layout', [0, 1, 7, 14].map((pad) => k.padNotes(p, tables, pad)), [[60], [62], [72], [84]]);
is('iso layout', [0, 3, 4].map((pad) => k.padNotes({ ...p, layout: 1 }, tables, pad)), [[60], [65], [67]]);
is('chromatic layout', k.padNotes({ ...p, layout: 2 }, tables, 5), [65]);
is('chord layout', k.padNotes({ ...p, layout: 3 }, tables, 1), [62, 65, 69]);
is('chord layout, a fixed chord', k.padNotes({ ...p, layout: 3, chord: 7 }, tables, 1), [62, 66, 69]);
is('drum layout', k.padNotes({ ...p, layout: 4 }, tables, 1), [38]);
is('a note past the top is left out', k.padNotes({ ...p, octave: 9 }, tables, 14), []);

// A change made in the editor: to the live profile, then to a place, and back out as it went in.
const edited = k.factoryProfile(2);
edited.name = 'Edited';
edited.root = 9;
edited.scale = k.SCALES.findIndex((s) => s.name === 'dorian');
edited.slots[k.SLOTS.indexOf('m1')] = { tap: { type: k.ACT.NOTE, flags: 10, a: 36, b: 0 }, hold: { type: k.ACT.TRANSPORT, flags: 0, a: 1, b: 0 } };
edited.knobs[1] = { mode: 2, cc: 0, step: 0, up: { type: k.ACT.SCALE, flags: 0, a: k.UP, b: 0 }, down: { type: k.ACT.SCALE, flags: 0, a: k.DOWN, b: 0 } };
edited.rules[3] = { target: k.SLOTS.indexOf('enter'), effect: 6, r: 0, g: 160, b: 255, ms: 400, radius: 4 };
const bytes = k.encodeProfile(edited);
await k0.putProfile(k.LIVE, bytes, info.chunk);
is('live: read back', [...(await k0.getProfile(k.LIVE, info.chunk)).bytes], [...bytes]);
is('live: the state follows', (({ root, scale }) => [root, scale])(await k0.state()), [9, edited.scale]);
is('live: nothing stored', (await k0.getProfile(2, info.chunk)).stored, false);
await k0.putProfile(2, bytes, info.chunk);
is('stored: read back', await k0.getProfile(2, info.chunk), { stored: true, bytes });
is('decoded', k.decodeProfile(bytes), edited);
await k0.factory(2);
is('factory', (await k0.getProfile(2, info.chunk)).stored, false);
await refused('a profile that cannot play is refused', k0.putProfile(k.LIVE, k.encodeProfile({ ...edited, channel: 0 }), info.chunk), 3);
is('and the editor says why first', typeof k.profileProblem({ ...edited, channel: 0 }), 'string');
is('a profile that can', k.profileProblem(edited), null);

// State reports.
const reports = [];
k0.onstate = (s) => reports.push(s.profile);
await k0.push(true);
await k0.select(k.SELECT.PROFILE, 4);
await k0.state();
is('a change of profile is reported', reports, [4]);
await k0.push(false);
await k0.select(k.SELECT.PROFILE, 0);

// The mode, and a key pressed from here.
await k0.select(k.SELECT.MODE, 1);
is('to the number pad', (await k0.state()).numpad, true);
is('no press there', await k0.press(k.SLOTS.indexOf('p1'), true).catch((e) => e.status), 3);
await k0.select(k.SELECT.MODE, 0);
is('and back to the controller', (await k0.state()).numpad, false);
is('a press and a release', [await k0.press(k.SLOTS.indexOf('p1'), true), await k0.press(k.SLOTS.indexOf('p1'), false)], [[], []]);

// Chord modifiers left on show in the state.
await k0.select(k.SELECT.PROFILE, 3);
const tap = async (name) => (await k0.press(k.SLOTS.indexOf(name), true), await k0.press(k.SLOTS.indexOf(name), false));
await tap('tab'), await tap('tab'), await tap('star');
is('sus2 and the eleventh are on', (await k0.state()).mods, 1 << k.CHORD_MODS.indexOf('sus') | k.MOD_SUS2 | 1 << k.CHORD_MODS.indexOf('eleventh'));
await tap('tab'), await tap('star');
is('and off', (await k0.state()).mods, 0);
await k0.select(k.SELECT.PROFILE, 0);

// Custom scales and chords.
await k0.setScale(7, k.maskOf([0, 2, 3, 7, 8]));
await k0.setChord(6, [0, 3, 7, 10]);
const set = await k0.tables();
is('custom scale and chord', [set.scales[7], set.chords[6]], [k.maskOf([0, 2, 3, 7, 8]), [0, 3, 7, 10]]);
await k0.setScale(7, 0);
await k0.setChord(6, []);
is('and cleared', await k0.tables(), k.noTables());

// The examples of docs/CONFIG_SPEC.md are profiles the numpad takes.
const spec = readFileSync(new URL('../docs/CONFIG_SPEC.md', import.meta.url), 'utf8');
const examples = [...spec.split('## Examples')[1].matchAll(/```json\n([\s\S]*?)```/g)].map((m) => JSON.parse(m[1]));
is('the spec has examples', examples.length >= 2, true);
for (const example of examples) {
  const read = k.profileFromJson(example, tables);
  is(`example ${example.name}: nothing left out`, read.notes, []);
  await k0.putProfile(k.LIVE, k.encodeProfile(read.profile), info.chunk);
  is(`example ${example.name}: JSON, profile, JSON`, k.profileToJson(k.profileFromJson(k.profileToJson(read.profile, tables), tables).profile, tables), k.profileToJson(read.profile, tables));
}
const jam = k.profileFromJson(examples[0], tables).profile, slot = (name) => jam.slots[k.SLOTS.indexOf(name)];
is('Jam: A minor from A3', [jam.root, jam.octave, k.SCALES[jam.scale].name, k.padNotes(jam, tables, 0)], [9, 3, 'minor', [57]]);
is('Jam: plus holds chord mode', slot('plus').tap, { type: k.ACT.LAYOUT, flags: k.MOMENTARY, a: 3, b: 0 });
is('Jam: enter', slot('enter'), { tap: { type: k.ACT.SCALE, flags: 0, a: k.UP, b: 0 }, hold: { type: k.ACT.SCALE, flags: 0, a: k.DOWN, b: 0 } });
is('Jam: keys not named do nothing', slot('m3').tap.type, k.ACT.NONE);
is('Jam: the pads and Fn stay', [slot('p1').tap, slot('fn').tap.type], [{ type: k.ACT.PAD, flags: 0, a: 0, b: 0 }, k.ACT.KEYMAP]);
is('Jam: the knob', jam.knobs.map((x) => [x.mode, x.cc]), [[0, 74], [2, 31]]);

// JSON the numpad cannot hold as it is.
const read = k.profileFromJson({
  scale: 'mine', custom_scales: { mine: [0, 2, 3, 7, 8] }, pads: ['p1', 'p2', 'p0'], lights: { root: '#FF6A00' },
  slots: { m1: { chord: [0, 3, 7, 10, 14], root: 48 }, m2: { chord: [0, 4, 7], root: 50 }, m3: { chord: 'seventh', degree: 4 }, m4: { sequencer: 'toggle' }, fn: null },
}, tables);
is('a custom scale takes a free place', [read.profile.scale, read.tables.scales[0]], [k.SCALES.length, k.maskOf([0, 2, 3, 7, 8])]);
is('a chord of its own does too', [read.profile.slots[5].tap, read.tables.chords[0]], [{ type: k.ACT.CHORD, flags: 0, a: k.CHORDS.length, b: 48 }, [0, 3, 7, 10, 14]]);
is('a chord the numpad has built in', read.profile.slots[10].tap, { type: k.ACT.CHORD, flags: 0, a: 7, b: 50 });
is('degree 1 is the root', read.profile.slots[15].tap, { type: k.ACT.CHORD, flags: 0, a: 1, b: 3 });
is('pads as listed', ['p1', 'p2', 'p0', 'p3'].map((s) => read.profile.slots[k.SLOTS.indexOf(s)].tap.type), [k.ACT.PAD, k.ACT.PAD, k.ACT.PAD, k.ACT.NONE]);
is('Fn can be emptied', read.profile.slots[k.SLOTS.indexOf('fn')].tap.type, k.ACT.NONE);
is('what is not built is said', read.notes.length, 2);
is('the tables given are not changed', tables, k.noTables());
const again = k.profileFromJson(k.profileToJson(read.profile, read.tables), read.tables);
is('all of that, to JSON and back', [again.profile, again.tables], [read.profile, read.tables]);
for (const [bad, where] of [[{ channel: 17 }, 'channel'], [{ scale: 'nope' }, 'scale'], [{ slots: { q: {} } }, 'slots.q'], [{ slots: { m1: { jump: 1 } } }, 'slots.m1'],
  [{ press_rules: [{ slot: 'pads', effect: 'boom' }] }, 'press_rules[0].effect'], [[], 'profile']]) {
  let said = 'no error';
  try {
    k.profileFromJson(bad, tables);
  } catch (e) {
    said = e.message.split(':')[0];
  }
  is(`an error says where: ${where}`, said, where);
}

sim.stdin.end();
console.log(`editor: ${checks} checks, ${failed} failed`);
process.exit(failed ? 1 : 0);
