/* The K0 Max from a host's side: its SysEx protocol (docs/PROTOCOL.md), the bytes of a profile,
 * and the JSON form of one (docs/CONFIG_SPEC.md).
 *
 * No page in it, so tests/editor_test.mjs runs it in node against the numpad made of memory.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

export const PROTOCOL = 1;
export const PROFILE_FORMAT = 2;
export const PROFILE_SIZE = 346;
export const PROFILES = 8;
export const KEYS = 27;
export const PADS = 15;
export const RULES = 8;
export const CUSTOM = 8; // custom scales, and custom chords
export const MAX_NOTES = 5;

export const CMD = {
  IDENTIFY: 0x01, STATE: 0x02, PUSH: 0x03,
  LOAD: 0x10, READ: 0x11, WRITE: 0x12, COMMIT: 0x13, SAVE: 0x14, FACTORY: 0x15, TABLES: 0x18, SCALE: 0x19, CHORD: 0x1a,
  LIGHT_KEY: 0x20, LIGHT_FRAME: 0x21, LIGHT_TRANSPARENT: 0x22, LIGHT_RELEASE: 0x23, LIGHT_LEVEL: 0x24, LIGHTS: 0x25, RULE: 0x26,
  SELECT: 0x30, ACTION: 0x31, PRESS: 0x32, ACK: 0x7f,
};
export const STATUS = ['done', 'unknown command', 'wrong length', 'value out of range', 'wrong checksum', 'wrong protocol version'];
export const LIVE = 0x7f;
export const SELECT = { PROFILE: 0, LAYOUT: 1, SCALE: 2, ROOT: 3, OCTAVE: 4, CHANNEL: 5, MODE: 6 };
export const TARGET = { PADS: 0x7d, CONTROLS: 0x7e, ALL: 0x7f };

// Slots, in the numpad's order. PAD_SLOTS: the 15 same-size keys, pad 0 bottom-left.
export const SLOTS = ['knob_press', 'esc', 'del', 'tab', 'bksp', 'm1', 'num', 'slash', 'star', 'minus', 'm2', 'p7', 'p8', 'p9', 'plus',
  'm3', 'p4', 'p5', 'p6', 'm4', 'p1', 'p2', 'p3', 'fn', 'p0', 'dot', 'enter'];
export const PAD_SLOTS = ['p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7', 'p8', 'p9', 'num', 'slash', 'star', 'esc', 'del', 'tab'].map((s) => SLOTS.indexOf(s));
const FN = SLOTS.indexOf('fn');

export const SCALES = [
  ['major', [0, 2, 4, 5, 7, 9, 11]], ['minor', [0, 2, 3, 5, 7, 8, 10]], ['harmonic_minor', [0, 2, 3, 5, 7, 8, 11]],
  ['melodic_minor', [0, 2, 3, 5, 7, 9, 11]], ['dorian', [0, 2, 3, 5, 7, 9, 10]], ['phrygian', [0, 1, 3, 5, 7, 8, 10]],
  ['lydian', [0, 2, 4, 6, 7, 9, 11]], ['mixolydian', [0, 2, 4, 5, 7, 9, 10]], ['locrian', [0, 1, 3, 5, 6, 8, 10]],
  ['major_pentatonic', [0, 2, 4, 7, 9]], ['minor_pentatonic', [0, 3, 5, 7, 10]], ['blues', [0, 3, 5, 6, 7, 10]],
  ['whole_tone', [0, 2, 4, 6, 8, 10]], ['hirajoshi', [0, 2, 3, 7, 8]], ['in', [0, 1, 5, 7, 8]], ['kumoi', [0, 2, 3, 7, 9]],
  ['phrygian_dominant', [0, 1, 4, 5, 7, 8, 10]], ['double_harmonic', [0, 1, 4, 5, 7, 8, 11]], ['bhairav', [0, 1, 4, 5, 7, 8, 11]],
  ['hungarian_minor', [0, 2, 3, 6, 7, 8, 11]], ['chromatic', [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]],
].map(([name, steps]) => ({ name, steps, mask: maskOf(steps) }));

export const LAYOUTS = ['scale', 'iso', 'chromatic', 'chord', 'drum'];

// The first seven stack scale degrees (diatonic); the rest are semitones on any root note (fixed).
export const CHORDS = [
  ['triad', [0, 2, 4]], ['seventh', [0, 2, 4, 6]], ['sus2', [0, 1, 4]], ['sus4', [0, 3, 4]], ['power', [0, 4]], ['add9', [0, 2, 4, 8]],
  ['ninth', [0, 2, 4, 6, 8]], ['major', [0, 4, 7]], ['minor', [0, 3, 7]], ['diminished', [0, 3, 6]], ['augmented', [0, 4, 8]],
  ['major7', [0, 4, 7, 11]], ['minor7', [0, 3, 7, 10]], ['dominant7', [0, 4, 7, 10]],
].map(([name, steps]) => ({ name, steps }));
export const DIATONIC = 7; // chords below this number are diatonic

export const EFFECTS = ['none', 'flash', 'fade', 'pulse', 'blink', 'solid', 'ripple', 'splash', 'cross', 'wide'];
export const KNOB_MODES = ['absolute', 'relative', 'actions'];
export const TRANSPORT = ['start', 'stop', 'continue'];
// What a chord modifier key does to the chord pads (engine.h, enum k0_chord_mod).
export const CHORD_MODS = ['major', 'minor', 'sus', 'dim', 'seventh', 'ninth', 'eleventh', 'thirteenth', 'sub', 'bass'];
export const MOD_SUS2 = 1 << CHORD_MODS.length; // beside the bit of sus, in a state's mods: sus is sus2
export const GM_KIT = [36, 38, 42, 46, 41, 45, 48, 49, 51, 37, 39, 44, 56, 54, 53];

export const ACT = {
  NONE: 0, KEYMAP: 1, PAD: 2, NOTE: 3, CC: 4, SCALE: 5, ROOT: 6, OCTAVE: 7, CHANNEL: 8, ALL_NOTES_OFF: 9, NUMPAD: 10, CHORD: 11,
  PROGRAM: 12, LAYOUT: 13, PROFILE: 14, SAVE: 15, ACCENT: 16, LATCH: 17, TRANSPORT: 18, CHORD_MOD: 19,
};
export const ACTION_TYPES = 20;
export const UP = 0x80, DOWN = 0x81;
export const CHANNEL_MASK = 0x1f, MOMENTARY = 0x20, TOGGLE = 0x40;

// ---- numbers on the wire ----

export function maskOf(steps) {
  return steps.reduce((mask, s) => mask | (1 << s), 0);
}

export function stepsOf(mask) {
  return [...Array(12).keys()].filter((i) => mask >> i & 1);
}

// Eight-bit bytes, seven at a time: a byte of their top bits, then the seven without them.
export function pack(data) {
  const out = [];
  for (let i = 0; i < data.length; i += 7) {
    const group = [...data.slice(i, i + 7)];
    out.push(group.reduce((tops, b, j) => tops | (b >> 7) << j, 0), ...group.map((b) => b & 0x7f));
  }
  return out;
}

export function unpack(data) {
  const out = [];
  for (let i = 0; i < data.length; i += 8) {
    for (let j = 1; j < 8 && i + j < data.length; j++) out.push(data[i + j] | (data[i] >> (j - 1) & 1) << 7);
  }
  return Uint8Array.from(out);
}

export function checksum(data) {
  let sum = 0x5a;
  for (const b of data) sum = (sum * 31 + b) & 0xff;
  return sum;
}

const n14 = (n) => [n >> 7, n & 0x7f];

// ---- the protocol ----

/* link: { send(bytes): may return a promise, onmessage: set here, called with each whole message
 * received, F0 to F7 }. Commands go out one at a time, each after the answer to the one before. */
export class K0 {
  constructor(link, timeout = 1000) {
    this.link = link;
    this.timeout = timeout;
    this.queue = Promise.resolve();
    this.waiting = null;
    this.onstate = null; // called with a state the numpad reports by itself
    link.onmessage = (m) => this.#got(m);
  }

  #got(m) {
    if (m.length < 5 || m[0] !== 0xf0 || m[1] !== 0x7d) return;
    const command = m[3], payload = [...m.slice(4, -1)], w = this.waiting;
    if (w && (command === w.command || (command === CMD.ACK && payload[0] === w.command))) {
      this.waiting = null;
      w.resolve([command, payload]);
    } else if (command === CMD.STATE && this.onstate) {
      this.onstate(stateOf(payload));
    }
  }

  #next(run) {
    const result = this.queue.then(run);
    this.queue = result.catch(() => {});
    return result;
  }

  // Sends a command that is answered only when it fails (the light commands).
  send(command, ...payload) {
    return this.#next(() => this.link.send([0xf0, 0x7d, PROTOCOL, command, ...payload, 0xf7]));
  }

  // Sends a command and returns its answer's payload. A refusal is an error.
  ask(command, ...payload) {
    return this.#next(async () => {
      const answer = new Promise((resolve, reject) => {
        const timer = setTimeout(() => {
          this.waiting = null;
          reject(new Error('The numpad did not answer.'));
        }, this.timeout);
        this.waiting = { command, resolve: (got) => (clearTimeout(timer), resolve(got)) };
      });
      await this.link.send([0xf0, 0x7d, PROTOCOL, command, ...payload, 0xf7]);
      const [got, data] = await answer;
      if (got === CMD.ACK && command !== CMD.ACK) {
        if (data[1]) throw Object.assign(new Error(`The numpad refused: ${STATUS[data[1]] ?? data[1]}.`), { status: data[1] });
        return [];
      }
      return data;
    });
  }

  async identify() {
    const d = await this.ask(CMD.IDENTIFY);
    return {
      protocol: d[0], firmware: `${d[1]}.${d[2]}`, profileFormat: d[3], keys: d[4], leds: d[5], knobs: d[6], profiles: d[7],
      profileSize: d[8] << 7 | d[9], storageSize: d[10] << 7 | d[11], scales: d[12], customScales: d[13], chords: d[14],
      customChords: d[15], rules: d[16], chunk: d[17],
    };
  }

  async state() {
    return stateOf(await this.ask(CMD.STATE));
  }

  push(on) {
    return this.ask(CMD.PUSH, on ? 1 : 0);
  }

  // A profile's bytes, from a place (0 to 7) or LIVE. stored is false where the place holds its factory profile.
  async getProfile(place, chunk = 56) {
    const d = await this.ask(CMD.LOAD, place);
    const size = d[2] << 7 | d[3], bytes = new Uint8Array(size);
    for (let at = 0; at < size; at += chunk) {
      const got = await this.ask(CMD.READ, ...n14(at), Math.min(chunk, size - at));
      bytes.set(unpack(got.slice(2)), at);
    }
    if (checksum(bytes) !== (d[4] << 7 | d[5])) throw new Error('A profile was read with a wrong checksum.');
    return { stored: !!d[1], bytes };
  }

  // To LIVE: plays at once, stores nothing. To a place: stored (and played, if that profile is in use).
  async putProfile(place, bytes, chunk = 56) {
    for (let at = 0; at < bytes.length; at += chunk) await this.ask(CMD.WRITE, ...n14(at), ...pack(bytes.slice(at, at + chunk)));
    await this.ask(CMD.COMMIT, place, ...n14(checksum(bytes)));
  }

  // The custom scales (12-bit masks, 0 where not set) and chords (lists of semitones, empty where not set).
  async tables() {
    const t = unpack(await this.ask(CMD.TABLES));
    return {
      scales: [...Array(CUSTOM).keys()].map((i) => t[2 * i] | t[2 * i + 1] << 8),
      chords: [...Array(CUSTOM).keys()].map((i) => {
        const chord = [...t.slice(2 * CUSTOM + MAX_NOTES * i, 2 * CUSTOM + MAX_NOTES * (i + 1))];
        return chord.slice(0, chord.includes(0xff) ? chord.indexOf(0xff) : MAX_NOTES);
      }),
    };
  }

  setScale(place, mask) {
    return this.ask(CMD.SCALE, place, ...n14(mask));
  }

  setChord(place, semitones) {
    return this.ask(CMD.CHORD, place, ...semitones);
  }

  saveProfile() {
    return this.ask(CMD.SAVE, 0);
  }

  saveTables() {
    return this.ask(CMD.SAVE, 1);
  }

  factory(place) {
    return this.ask(CMD.FACTORY, place);
  }

  select(what, value) {
    return this.ask(CMD.SELECT, what, value);
  }

  // A key goes down or up as under a finger (firmware 0.5 on).
  press(slot, down) {
    return this.ask(CMD.PRESS, slot, down ? 1 : 0);
  }

  // Colours here are 0 to 255, as in a profile.
  lightKey(slot, r, g, b, effect = 0, rate = 0) {
    return this.send(CMD.LIGHT_KEY, slot, r >> 1, g >> 1, b >> 1, effect, rate);
  }

  lightTransparent(target) {
    return this.send(CMD.LIGHT_TRANSPARENT, target);
  }

  lightRelease() {
    return this.send(CMD.LIGHT_RELEASE);
  }
}

function stateOf(d) {
  return { profile: d[0], layout: d[1], scale: d[2], root: d[3], octave: d[4] - 1, channel: d[5], latch: !!d[6], numpad: d[7] === 1, host: d[7] === 2,
    // The chord modifiers that are on, held or left on: a bit for each of CHORD_MODS, and MOD_SUS2 (firmware 0.7 on; 0 before).
    mods: d.length > 9 ? d[8] << 7 | d[9] : 0,
  };
}

// ---- a profile and its bytes ----

const action = (type = 0, flags = 0, a = 0, b = 0) => ({ type, flags, a, b });
const NO_ACTION = () => action();

function readAction(b, at) {
  return action(b[at], b[at + 1], b[at + 2], b[at + 3]);
}

function writeAction(b, at, a) {
  b.set([a.type, a.flags, a.a, a.b], at);
}

export function decodeProfile(b) {
  if (b.length !== PROFILE_SIZE) throw new Error(`A profile is ${PROFILE_SIZE} bytes, not ${b.length}.`);
  const name = [...b.slice(0, 16)];
  return {
    name: String.fromCharCode(...name.slice(0, name.includes(0) ? name.indexOf(0) : 16)),
    channel: b[16], root: b[17], octave: b[18] << 24 >> 24, scale: b[19], layout: b[20], rowOffset: b[21], chord: b[22],
    drumChannel: b[23], velocity: b[24], accent: b[25], humanize: b[26], holdMs: b[27] * 10,
    drumNotes: [...b.slice(28, 43)],
    slots: [...Array(KEYS).keys()].map((i) => ({ tap: readAction(b, 44 + 8 * i), hold: readAction(b, 48 + 8 * i) })),
    knobs: [0, 1].map((i) => {
      const at = 260 + 11 * i;
      return { mode: b[at], cc: b[at + 1], step: b[at + 2], up: readAction(b, at + 3), down: readAction(b, at + 7) };
    }),
    rules: [...Array(RULES).keys()].map((i) => {
      const at = 282 + 8 * i;
      return { target: b[at], effect: b[at + 1], r: b[at + 2], g: b[at + 3], b: b[at + 4], ms: b[at + 5] * 10, radius: b[at + 6] };
    }),
  };
}

export function encodeProfile(p) {
  const b = new Uint8Array(PROFILE_SIZE);
  [...p.name].slice(0, 16).forEach((c, i) => (b[i] = c.charCodeAt(0) < 0x7f && c.charCodeAt(0) >= 0x20 ? c.charCodeAt(0) : 0x3f));
  b.set([p.channel, p.root, p.octave & 0xff, p.scale, p.layout, p.rowOffset, p.chord, p.drumChannel, p.velocity, p.accent, p.humanize,
    Math.round(p.holdMs / 10)], 16);
  b.set(p.drumNotes, 28);
  p.slots.forEach((s, i) => (writeAction(b, 44 + 8 * i, s.tap), writeAction(b, 48 + 8 * i, s.hold)));
  p.knobs.forEach((k, i) => {
    const at = 260 + 11 * i;
    b.set([k.mode, k.cc, k.step], at);
    writeAction(b, at + 3, k.up);
    writeAction(b, at + 7, k.down);
  });
  p.rules.forEach((r, i) => b.set([r.target, r.effect, r.r, r.g, r.b, Math.round(r.ms / 10), r.radius, 0], 282 + 8 * i));
  return b;
}

// A profile with the default pads and Fn, and nothing on the other keys: what a JSON profile starts from.
export function blankProfile() {
  const p = {
    name: '', channel: 1, root: 0, octave: 4, scale: 0, layout: 0, rowOffset: 3, chord: 0, drumChannel: 0, velocity: 127, accent: 127,
    humanize: 0, holdMs: 200, drumNotes: [...GM_KIT],
    slots: [...Array(KEYS)].map(() => ({ tap: NO_ACTION(), hold: NO_ACTION() })),
    knobs: [30, 31].map((cc) => ({ mode: 0, cc, step: 2, up: NO_ACTION(), down: NO_ACTION() })),
    rules: [...Array(RULES)].map(() => ({ target: 0, effect: 0, r: 0, g: 0, b: 0, ms: 0, radius: 0 })),
  };
  PAD_SLOTS.forEach((slot, pad) => (p.slots[slot].tap = action(ACT.PAD, 0, pad)));
  p.slots[FN].tap = action(ACT.KEYMAP);
  return p;
}

// The numpad's factory profile for a place (engine.c, k0_factory): the editor's when no numpad is connected.
export function factoryProfile(place) {
  const p = blankProfile(), slot = (name) => p.slots[SLOTS.indexOf(name)];
  p.name = ['Scale', 'Iso', 'Chromatic', 'Chords', 'Drums', 'Spare 6', 'Spare 7', 'Spare 8'][place];
  p.layout = place < LAYOUTS.length ? place : 0;
  slot('m1').tap = action(ACT.OCTAVE, 0, UP);
  slot('m2').tap = action(ACT.OCTAVE, 0, DOWN);
  slot('m3').tap = action(ACT.PROFILE, 0, UP);
  slot('m3').hold = action(ACT.PROFILE, 0, DOWN);
  slot('m4').tap = action(ACT.LAYOUT, 0, UP);
  slot('m4').hold = action(ACT.SAVE);
  slot('bksp').tap = action(ACT.ALL_NOTES_OFF);
  slot('minus').tap = action(ACT.ROOT, 0, DOWN);
  slot('plus').tap = action(ACT.ROOT, 0, UP);
  slot('enter').tap = action(ACT.SCALE, 0, UP);
  slot('enter').hold = action(ACT.SCALE, 0, DOWN);
  slot('p0').tap = action(ACT.CC, MOMENTARY, 64, 127);
  slot('dot').tap = action(ACT.LATCH);
  slot('dot').hold = action(ACT.NUMPAD);
  p.rules[0] = { target: TARGET.PADS, effect: EFFECTS.indexOf('fade'), r: 255, g: 255, b: 255, ms: 250, radius: 0 };
  if (LAYOUTS[p.layout] === 'chord') {
    ['esc', 'del', 'tab', 'bksp', 'num', 'slash', 'star', 'minus', 'p0', 'dot'].forEach((name, mod) => Object.assign(slot(name), { tap: action(ACT.CHORD_MOD, 0, mod), hold: action() }));
    slot('plus').hold = action(ACT.ROOT, 0, DOWN);
    p.octave = 3;
  }
  if (LAYOUTS[p.layout] === 'drum') {
    p.drumChannel = 10;
    p.velocity = 90;
    slot('p0').tap = action(ACT.ACCENT);
  }
  return p;
}

export const noTables = () => ({ scales: Array(CUSTOM).fill(0), chords: [...Array(CUSTOM)].map(() => []) });
export const copy = (x) => structuredClone(x);
export const sameBytes = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);

// Why the numpad would refuse a profile (engine.c, k0_profile_ok), or null.
export function profileProblem(p) {
  const within = (v, low, high) => Number.isInteger(v) && v >= low && v <= high;
  if (!within(p.channel, 1, 16)) return 'The channel is 1 to 16.';
  if (!within(p.root, 0, 11) || !within(p.octave, -1, 9)) return 'The root is 0 to 11 and the octave -1 to 9.';
  if (!within(p.scale, 0, SCALES.length + CUSTOM - 1) || !within(p.layout, 0, LAYOUTS.length - 1)) return 'No such scale or layout.';
  if (!within(p.chord, 0, CHORDS.length + CUSTOM - 1) || !within(p.drumChannel, 0, 16)) return 'No such chord or drum channel.';
  if (!within(p.velocity, 1, 127) || !within(p.accent, 1, 127)) return 'Velocities are 1 to 127.';
  if (!within(p.humanize, 0, 127) || !within(p.holdMs, 0, 2550) || !within(p.rowOffset, 0, 127)) return 'A setting is out of range.';
  return null;
}

// ---- what plays ----

function scaleSteps(p, tables) {
  const mask = p.scale < SCALES.length ? SCALES[p.scale].mask : tables.scales[p.scale - SCALES.length] & 0xfff;
  return stepsOf(mask || 0xfff);
}

function degreeNote(p, tables, degree) {
  const steps = scaleSteps(p, tables);
  return 12 * (p.octave + 1) + p.root + 12 * Math.floor(degree / steps.length) + steps[degree % steps.length];
}

// Whether a chord number plays as a diatonic chord (a custom chord that is not set plays as a triad).
export function isDiatonic(chord, tables) {
  return chord < DIATONIC || chord >= CHORDS.length + CUSTOM || (chord >= CHORDS.length && !tables.chords[chord - CHORDS.length].length);
}

// A chord's notes: diatonic ones on scale degree at, fixed and custom ones on root note at.
export function chordNotes(p, tables, chord, at) {
  const custom = chord >= CHORDS.length ? tables.chords[chord - CHORDS.length] ?? [] : null;
  const diatonic = isDiatonic(chord, tables);
  const steps = custom ? (custom.length ? custom : CHORDS[0].steps) : CHORDS[chord].steps;
  return steps.map((s) => (diatonic ? degreeNote(p, tables, at + s) : at + s)).filter((n) => n >= 0 && n <= 127).slice(0, MAX_NOTES);
}

// The notes a pad plays (engine.c, k0_pad_notes).
export function padNotes(p, tables, pad) {
  const one = (n) => (n >= 0 && n <= 127 ? [n] : []);
  switch (LAYOUTS[p.layout]) {
    case 'iso': return one(degreeNote(p, tables, Math.floor(pad / 3) * p.rowOffset + pad % 3));
    case 'chromatic': return one(12 * (p.octave + 1) + p.root + pad);
    case 'chord': {
      if (isDiatonic(p.chord, tables)) return chordNotes(p, tables, p.chord, pad);
      const root = degreeNote(p, tables, pad);
      return root >= 0 && root <= 127 ? chordNotes(p, tables, p.chord, root) : [];
    }
    case 'drum': return one(pad < PADS ? p.drumNotes[pad] : -1);
    default: return one(degreeNote(p, tables, pad));
  }
}

// ---- JSON (docs/CONFIG_SPEC.md) ----

const hex = (r, g, b) => '#' + [r, g, b].map((v) => v.toString(16).padStart(2, '0')).join('').toUpperCase();
const customName = (n) => `custom_${n + 1}`;
const STATE_ACTIONS = { scale: ACT.SCALE, root: ACT.ROOT, octave: ACT.OCTAVE, layout: ACT.LAYOUT, profile: ACT.PROFILE };
const TARGET_NAMES = { pads: TARGET.PADS, controls: TARGET.CONTROLS, all: TARGET.ALL };

function chordToJson(chord, out, tables) {
  if (chord < DIATONIC) return CHORDS[chord].name;
  if (chord < CHORDS.length) return CHORDS[chord].steps;
  const n = chord - CHORDS.length;
  if (tables.chords[n]?.length) (out.custom_chords ??= {})[customName(n)] = tables.chords[n];
  return customName(n);
}

function scaleToJson(scale, out, tables) {
  if (scale < SCALES.length) return SCALES[scale].name;
  const n = scale - SCALES.length;
  if (tables.scales[n]) (out.custom_scales ??= {})[customName(n)] = stepsOf(tables.scales[n]);
  return customName(n);
}

function actionToJson(a, out, tables) {
  const step = (name, named) => ({ [name]: a.a === UP ? named[0] : a.a === DOWN ? named[1] : named[2](a.a) });
  let j;
  switch (a.type) {
    case ACT.NONE: return null;
    case ACT.KEYMAP: j = { keymap: true }; break;
    case ACT.PAD: j = { pad: a.a }; break;
    case ACT.NOTE: j = { note: a.a }; break;
    case ACT.CC: j = { cc: a.a, value: a.b }; break;
    case ACT.PROGRAM: j = { program: a.a }; break;
    case ACT.SCALE: j = step('scale', ['next', 'prev', (n) => scaleToJson(n, out, tables)]); break;
    case ACT.ROOT: j = step('root', ['up', 'down', (n) => n]); break;
    case ACT.OCTAVE: j = step('octave', ['up', 'down', (n) => n]); break;
    case ACT.CHANNEL: j = step('channel', ['up', 'down', (n) => n]); break;
    case ACT.LAYOUT: j = step('layout', ['next', 'prev', (n) => LAYOUTS[n] ?? n]); break;
    case ACT.PROFILE: j = step('profile', ['next', 'prev', (n) => n + 1]); break;
    case ACT.CHORD: j = { chord: chordToJson(a.a, out, tables), ...(isDiatonic(a.a, tables) ? { degree: a.b + 1 } : { root: a.b }) }; break;
    case ACT.SAVE: j = { save: true }; break;
    case ACT.ACCENT: j = { velocity: 'accent' }; break;
    case ACT.LATCH: j = { latch: true }; break;
    case ACT.ALL_NOTES_OFF: j = { all_notes_off: true }; break;
    case ACT.NUMPAD: j = { mode: 'numpad' }; break;
    case ACT.TRANSPORT: j = { transport: TRANSPORT[a.a] ?? 'start' }; break;
    case ACT.CHORD_MOD: j = { chord_mod: CHORD_MODS[a.a] ?? 'major' }; break;
    default: return null;
  }
  const channel = a.flags & CHANNEL_MASK;
  if (channel >= 1 && channel <= 16 && a.type !== ACT.CHANNEL) j.channel = channel;
  if (a.flags & MOMENTARY) j.momentary = true;
  if (a.flags & TOGGLE) j.toggle = true;
  return j;
}

// A profile as the JSON of docs/CONFIG_SPEC.md. Custom scales and chords it uses are written out with it.
export function profileToJson(p, tables = noTables()) {
  const blank = blankProfile(), j = { name: p.name, channel: p.channel, root: p.root, octave: p.octave };
  j.scale = scaleToJson(p.scale, j, tables);
  j.layout = LAYOUTS[p.layout];
  if (p.rowOffset !== blank.rowOffset) j.row_offset = p.rowOffset;
  if (p.chord !== blank.chord) j.chord = chordToJson(p.chord, j, tables);
  if (p.drumChannel) j.drum_channel = p.drumChannel;
  if (p.drumNotes.some((n, i) => n !== GM_KIT[i])) j.drum_notes = p.drumNotes;
  if (p.velocity !== 127 || p.accent !== 127 || p.humanize) j.velocity = { mode: 'fixed', value: p.velocity, accent: p.accent, humanize: p.humanize };
  if (p.holdMs !== blank.holdMs) j.hold_ms = p.holdMs;

  // Pads: the default 15, another list of keys in pad order, or pad actions key by key.
  const padOf = p.slots.map((s) => (s.tap.type === ACT.PAD && !s.tap.flags ? s.tap.a : -1));
  const pads = [...new Set(padOf.filter((n) => n >= 0))].sort((a, b) => a - b);
  const asList = pads.every((n, i) => n === i) && pads.length === padOf.filter((n) => n >= 0).length;
  const isDefault = asList && pads.length === PADS && PAD_SLOTS.every((slot, pad) => padOf[slot] === pad);
  if (!isDefault) j.pads = asList ? pads.map((n) => SLOTS[padOf.indexOf(n)]) : [];
  const listed = (i) => (isDefault || asList) && padOf[i] >= 0;

  const slots = {};
  p.slots.forEach((s, i) => {
    const tap = listed(i) ? null : actionToJson(s.tap, j, tables), hold = actionToJson(s.hold, j, tables);
    if (i === FN && s.tap.type === ACT.KEYMAP && !hold) return;
    if (listed(i) && !hold) return;
    if (!tap && !hold && i !== FN) return;
    slots[SLOTS[i]] = hold ? { ...(tap ? { tap } : {}), hold } : tap;
  });
  if (Object.keys(slots).length) j.slots = slots;

  const knob = {};
  p.knobs.forEach((k, i) => {
    const b = blank.knobs[i];
    if (k.mode === 2) knob[['turn', 'push_turn'][i]] = { up: actionToJson(k.up, j, tables), down: actionToJson(k.down, j, tables) };
    else if (k.mode !== b.mode || k.cc !== b.cc || k.step !== b.step) knob[['turn', 'push_turn'][i]] = { cc: k.cc, mode: KNOB_MODES[k.mode], step: k.step };
  });
  if (Object.keys(knob).length) j.knob = knob;

  const rules = p.rules.filter((r) => r.effect).map((r) => ({
    slot: r.target < KEYS ? SLOTS[r.target] : Object.keys(TARGET_NAMES).find((n) => TARGET_NAMES[n] === r.target),
    color: hex(r.r, r.g, r.b), effect: EFFECTS[r.effect], ...(r.ms ? { ms: r.ms } : {}), ...(r.radius ? { radius: r.radius } : {}),
  }));
  if (rules.length) j.press_rules = rules;
  return j;
}

// Reads a profile from JSON. Returns { profile, tables, notes }: tables is a copy of the ones given,
// with any custom scale or chord of the JSON put in a free place; notes lists what was left out.
// Anything that cannot be understood is an error that says where.
export function profileFromJson(json, tablesIn = noTables()) {
  const j = json && typeof json === 'object' && !Array.isArray(json) ? { ...json } : json;
  const tables = copy(tablesIn), notes = [], p = blankProfile();
  const fail = (where, what) => {
    throw new Error(`${where}: ${what}`);
  };
  const int = (v, low, high, where) => (Number.isInteger(v) && v >= low && v <= high ? v : fail(where, `must be a whole number from ${low} to ${high}`));
  const oneOf = (v, names, where) => (names.includes(v) ? names.indexOf(v) : fail(where, `must be one of ${names.join(', ')}`));
  if (!j || typeof j !== 'object' || Array.isArray(j)) fail('profile', 'must be one JSON object');

  const steps = (list, max, where) => {
    if (!Array.isArray(list) || !list.length) fail(where, 'must be a list of semitones');
    return list.map((s, i) => int(s, 0, max, `${where}[${i}]`));
  };
  const custom = (name, kind, where) => {
    // A name of the JSON's own, or custom_1 to custom_8 for what the numpad already holds.
    const defined = j[`custom_${kind}s`]?.[name], held = /^custom_([1-8])$/.exec(name);
    const list = kind === 'scale' ? tables.scales : tables.chords;
    if (defined === undefined) return held ? held[1] - 1 : fail(where, `no ${kind} named "${name}"`);
    const value = kind === 'scale' ? maskOf(steps(defined, 11, `custom_scales.${name}`)) | 1 : steps(defined, 127, `custom_chords.${name}`);
    if (kind === 'chord' && value.length > MAX_NOTES) fail(`custom_chords.${name}`, `a chord has at most ${MAX_NOTES} notes`);
    const same = (x) => (kind === 'scale' ? x === value : x.length === value.length && x.every((s, i) => s === value[i]));
    const empty = (x) => (kind === 'scale' ? !x : !x.length);
    let place = list.findIndex(same);
    if (place < 0 && held && empty(list[held[1] - 1])) place = held[1] - 1;
    if (place < 0) place = list.findIndex(empty);
    if (place < 0) fail(where, `the numpad's ${CUSTOM} custom ${kind}s are all in use`);
    list[place] = value;
    return place;
  };
  const scale = (v, where) => {
    if (typeof v !== 'string') fail(where, 'must be a scale name');
    const n = SCALES.findIndex((s) => s.name === v);
    return n >= 0 ? n : SCALES.length + custom(v, 'scale', where);
  };
  const chord = (v, where) => {
    if (Array.isArray(v)) {
      const fixed = CHORDS.findIndex((c, i) => i >= DIATONIC && c.steps.length === v.length && c.steps.every((s, k) => s === v[k]));
      if (fixed >= 0) return fixed;
      j.custom_chords = { ...j.custom_chords, [`_${v.join('_')}`]: v };
      return CHORDS.length + custom(`_${v.join('_')}`, 'chord', where);
    }
    if (typeof v !== 'string') fail(where, 'must be a chord name or a list of semitones');
    const n = CHORDS.findIndex((c) => c.name === v);
    return n >= 0 ? n : CHORDS.length + custom(v, 'chord', where);
  };
  const stepped = (v, names, value, where) => (v === names[0] ? UP : v === names[1] ? DOWN : value(v, where));

  const readAction = (v, where) => {
    if (v === null || v === undefined) return NO_ACTION();
    if (typeof v !== 'object' || Array.isArray(v)) fail(where, 'must be an action');
    let a;
    if ('note' in v) a = action(ACT.NOTE, 0, int(v.note, 0, 127, `${where}.note`));
    else if ('chord_mod' in v) a = action(ACT.CHORD_MOD, 0, oneOf(v.chord_mod, CHORD_MODS, `${where}.chord_mod`));
    else if ('chord' in v) {
      const c = chord(v.chord, `${where}.chord`);
      a = isDiatonic(c, tables)
        ? action(ACT.CHORD, 0, c, int(v.degree ?? 1, 1, 64, `${where}.degree`) - 1)
        : action(ACT.CHORD, 0, c, int(v.root ?? 60, 0, 127, `${where}.root`));
    } else if ('cc' in v) a = action(ACT.CC, 0, int(v.cc, 0, 127, `${where}.cc`), int(v.value ?? 127, 0, 127, `${where}.value`));
    else if ('program' in v) a = action(ACT.PROGRAM, 0, int(v.program, 0, 127, `${where}.program`));
    else if ('pad' in v) a = action(ACT.PAD, 0, int(v.pad, 0, 63, `${where}.pad`));
    else if ('scale' in v) a = action(ACT.SCALE, 0, stepped(v.scale, ['next', 'prev'], scale, `${where}.scale`));
    else if ('root' in v) a = action(ACT.ROOT, 0, stepped(v.root, ['up', 'down'], (x, w) => int(x, 0, 11, w), `${where}.root`));
    else if ('octave' in v) a = action(ACT.OCTAVE, 0, stepped(v.octave, ['up', 'down'], (x, w) => fail(w, 'must be "up" or "down"'), `${where}.octave`));
    else if ('layout' in v) a = action(ACT.LAYOUT, 0, stepped(v.layout, ['next', 'prev'], (x, w) => oneOf(x, LAYOUTS, w), `${where}.layout`));
    else if ('profile' in v) a = action(ACT.PROFILE, 0, stepped(v.profile, ['next', 'prev'], (x, w) => int(x, 1, PROFILES, w) - 1, `${where}.profile`));
    else if ('velocity' in v) a = v.velocity === 'accent' ? action(ACT.ACCENT) : fail(`${where}.velocity`, 'must be "accent"');
    else if ('latch' in v) a = action(ACT.LATCH);
    else if ('all_notes_off' in v) a = action(ACT.ALL_NOTES_OFF);
    else if ('transport' in v) a = action(ACT.TRANSPORT, 0, oneOf(v.transport, TRANSPORT, `${where}.transport`));
    else if ('mode' in v) a = v.mode === 'numpad' ? action(ACT.NUMPAD) : fail(`${where}.mode`, 'must be "numpad"');
    else if ('save' in v) a = action(ACT.SAVE);
    else if ('keymap' in v) a = action(ACT.KEYMAP);
    else if ('channel' in v) return action(ACT.CHANNEL, v.momentary ? MOMENTARY : 0, stepped(v.channel, ['up', 'down'], (x, w) => int(x, 1, 16, w), `${where}.channel`));
    else if ('sequencer' in v || 'looper' in v) {
      notes.push(`${where}: the sequencer and the looper are not built yet; the key is left empty.`);
      return NO_ACTION();
    } else fail(where, 'is not an action this numpad knows');
    if ('channel' in v) a.flags |= int(v.channel, 1, 16, `${where}.channel`);
    if (v.momentary) a.flags |= MOMENTARY;
    if (v.toggle) a.flags |= TOGGLE;
    return a;
  };

  if ('name' in j) p.name = String(j.name).slice(0, 16);
  if ('channel' in j) p.channel = int(j.channel, 1, 16, 'channel');
  if ('root' in j) p.root = int(j.root, 0, 11, 'root');
  if ('octave' in j) p.octave = int(j.octave, -1, 9, 'octave');
  if ('scale' in j) p.scale = scale(j.scale, 'scale');
  if ('layout' in j) p.layout = oneOf(j.layout, LAYOUTS, 'layout');
  if ('row_offset' in j) p.rowOffset = int(j.row_offset, 0, 12, 'row_offset');
  if ('chord' in j) p.chord = chord(j.chord, 'chord');
  if ('drum_channel' in j) p.drumChannel = int(j.drum_channel, 0, 16, 'drum_channel');
  if ('drum_notes' in j) {
    if (!Array.isArray(j.drum_notes) || j.drum_notes.length > PADS) fail('drum_notes', `must be a list of up to ${PADS} notes`);
    j.drum_notes.forEach((n, i) => (p.drumNotes[i] = int(n, 0, 127, `drum_notes[${i}]`)));
  }
  if ('hold_ms' in j) p.holdMs = int(j.hold_ms, 10, 2550, 'hold_ms');
  if ('velocity' in j) {
    const v = typeof j.velocity === 'number' ? { value: j.velocity } : j.velocity ?? {};
    if (v.mode && v.mode !== 'fixed') fail('velocity.mode', 'must be "fixed"');
    p.velocity = int(v.value ?? 127, 1, 127, 'velocity.value');
    p.accent = int(v.accent ?? 127, 1, 127, 'velocity.accent');
    p.humanize = int(v.humanize ?? 0, 0, 127, 'velocity.humanize');
  }

  if ('pads' in j && j.pads !== 'default') {
    if (!Array.isArray(j.pads)) fail('pads', 'must be "default" or a list of slot names');
    PAD_SLOTS.forEach((slot) => (p.slots[slot].tap = NO_ACTION()));
    j.pads.forEach((name, pad) => (p.slots[oneOf(name, SLOTS, `pads[${pad}]`)].tap = action(ACT.PAD, 0, pad)));
  }
  for (const [name, v] of Object.entries(j.slots ?? {})) {
    const where = `slots.${name}`, slot = p.slots[oneOf(name, SLOTS, where)];
    if (v && typeof v === 'object' && ('tap' in v || 'hold' in v)) {
      if ('tap' in v) slot.tap = readAction(v.tap, `${where}.tap`);
      slot.hold = readAction(v.hold, `${where}.hold`);
    } else {
      slot.tap = readAction(v, where);
    }
  }

  for (const [name, v] of Object.entries(j.knob ?? {})) {
    const where = `knob.${name}`, k = p.knobs[oneOf(name, ['turn', 'push_turn'], where)];
    if (!v || typeof v !== 'object') fail(where, 'must be an object');
    if ('up' in v || 'down' in v) {
      k.mode = 2;
      k.up = readAction(v.up, `${where}.up`);
      k.down = readAction(v.down, `${where}.down`);
    } else {
      if ('cc' in v) k.cc = int(v.cc, 0, 127, `${where}.cc`);
      if ('mode' in v) k.mode = oneOf(v.mode, ['absolute', 'relative'], `${where}.mode`);
      if ('step' in v) k.step = int(v.step, 1, 64, `${where}.step`);
    }
  }

  if ('press_rules' in j) {
    if (!Array.isArray(j.press_rules)) fail('press_rules', 'must be a list');
    if (j.press_rules.length > RULES) fail('press_rules', `a profile holds ${RULES} press rules`);
    j.press_rules.forEach((r, i) => {
      const where = `press_rules[${i}]`, rgb = /^#([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(r.color ?? '#FFFFFF');
      if (!rgb) fail(`${where}.color`, 'must be "#RRGGBB"');
      p.rules[i] = {
        target: TARGET_NAMES[r.slot] ?? oneOf(r.slot, SLOTS, `${where}.slot`),
        effect: oneOf(r.effect, EFFECTS.slice(1), `${where}.effect`) + 1,
        r: parseInt(rgb[1], 16), g: parseInt(rgb[2], 16), b: parseInt(rgb[3], 16),
        ms: Math.round(int(r.ms ?? 0, 0, 2550, `${where}.ms`) / 10) * 10, radius: int(r.radius ?? 0, 0, 8, `${where}.radius`),
      };
    });
  }

  for (const later of ['lights', 'combos', 'sequencer', 'background', 'features', 'midi_in', 'pad_channel']) {
    if (later in j) notes.push(`${later}: not built yet, left out.`);
  }
  const known = ['name', 'channel', 'root', 'octave', 'scale', 'layout', 'row_offset', 'chord', 'drum_channel', 'drum_notes', 'hold_ms', 'velocity',
    'pads', 'slots', 'knob', 'press_rules', 'custom_scales', 'custom_chords', 'lights', 'combos', 'sequencer', 'background', 'features', 'midi_in', 'pad_channel'];
  for (const key of Object.keys(j)) {
    if (!known.includes(key)) notes.push(`${key}: not a field of a profile, left out.`);
  }
  p.holdMs = Math.round(p.holdMs / 10) * 10;
  return { profile: p, tables, notes };
}
