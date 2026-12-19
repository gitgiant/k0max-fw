/* K0 Max editor: the page. The protocol and the profile format are in k0.js.
 *
 * Eight drafts, one a place of the numpad. The draft on screen is the profile the numpad plays:
 * a change is sent to it at once (stored nowhere), and Save stores it.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
import * as k from './k0.js';

const { ACT } = k;
const LEGENDS = ['Knob', 'Esc', 'Del', 'Tab', 'Bksp', 'M1', 'Num', '/', '*', '−', 'M2', '7', '8', '9', '+', 'M3', '4', '5', '6', 'M4', '1', '2', '3', 'Fn', '0', '.', 'Enter'];
// Where a key is drawn: row, column, rows tall, columns wide. Column 1 is the gap beside the left column.
const PLACE = [[1, 1], [1, 3], [1, 4], [1, 5], [1, 6], [2, 1], [2, 3], [2, 4], [2, 5], [2, 6], [3, 1], [3, 3], [3, 4], [3, 5], [3, 6, 2],
  [4, 1], [4, 3], [4, 4], [4, 5], [5, 1], [5, 3], [5, 4], [5, 5], [6, 1], [6, 3, 1, 2], [6, 5], [5, 6, 2]];
const NOTES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
const INTERVALS = ['1', '♭2', '2', '♭3', '3', '4', '♭5', '5', '♭6', '6', '♭7', '7'];
const DRUMS = { 35: 'Kick 2', 36: 'Kick', 37: 'Rim', 38: 'Snare', 39: 'Clap', 40: 'Snare 2', 41: 'Tom lo', 42: 'Hat', 43: 'Tom lo', 44: 'Pedal hat',
  45: 'Tom', 46: 'Open hat', 47: 'Tom', 48: 'Tom hi', 49: 'Crash', 50: 'Tom hi', 51: 'Ride', 52: 'China', 53: 'Bell', 54: 'Tamb', 55: 'Splash', 56: 'Cowbell',
  57: 'Crash 2', 59: 'Ride 2' };
const EFFECT_NAMES = ['None', 'Flash', 'Fade', 'Pulse', 'Blink while held', 'Solid while held', 'Ripple', 'Splash', 'Cross', 'Wide'];
const LAYOUT_NAMES = ['Scale', 'Iso rows', 'Chromatic', 'Chords', 'Drums'];
const pretty = (name) => name.replaceAll('_', ' ');
const noteName = (n) => `${NOTES[n % 12]}${Math.floor(n / 12) - 1}`;

const S = {
  k0: null, info: null, link: null, state: null,
  places: [...Array(k.PROFILES).keys()].map((n) => ({ profile: k.factoryProfile(n), saved: k.encodeProfile(k.factoryProfile(n)), stored: false })),
  tables: k.noTables(), savedTables: k.noTables(), sentTables: k.noTables(),
  current: 0, selected: null, // a slot, 'knob', or null
  live: null, // the bytes the numpad is playing, when known
  timer: 0, busy: 0, say: { text: '', kind: '' }, notes: [], lit: null,
};
const cur = () => S.places[S.current];
const dirty = (place) => !k.sameBytes(k.encodeProfile(place.profile), place.saved);
const tablesDirty = () => JSON.stringify(S.tables) !== JSON.stringify(S.savedTables);

// ---- small DOM helpers ----

const $ = (id) => document.getElementById(id);

function h(tag, attrs = {}, ...children) {
  const el = document.createElement(tag);
  for (const [name, value] of Object.entries(attrs)) {
    if (name.startsWith('on')) el.addEventListener(name.slice(2), value);
    else if (name.startsWith('aria-')) el.setAttribute(name, String(!!value));
    else if (value === true) el.setAttribute(name, '');
    else if (value !== false && value != null) el.setAttribute(name, value);
  }
  el.append(...children.flat(Infinity).filter((c) => c != null && c !== false));
  return el;
}

// options: [value, label] pairs, or [group label, [pairs]].
function select(id, value, options, set) {
  const option = ([v, label]) => h('option', { value: v, selected: String(v) === String(value) }, label);
  return h('select', { id, onchange: (e) => edit(() => set(Number(e.target.value))) },
    options.map((o) => (Array.isArray(o[1]) ? h('optgroup', { label: o[0] }, o[1].map(option)) : option(o))));
}

function number(id, value, low, high, set, step = 1) {
  return h('input', {
    id, type: 'number', value, min: low, max: high, step,
    onchange: (e) => edit(() => {
      const v = Math.round(Number(e.target.value));
      if (e.target.value !== '' && Number.isFinite(v)) set(Math.min(high, Math.max(low, v)));
    }),
  });
}

const range = (low, high, label = (i) => i) => [...Array(high - low + 1).keys()].map((i) => [low + i, label(low + i)]);
const field = (label, ...controls) => [h('label', {}, label), h('div', {}, ...controls)];

// ---- what a key says ----

function scaleLabel(n) {
  if (n < k.SCALES.length) return pretty(k.SCALES[n].name);
  const mask = S.tables.scales[n - k.SCALES.length];
  return `custom ${n - k.SCALES.length + 1}${mask ? '' : ' (not set)'}`;
}

function chordLabel(n) {
  if (n < k.CHORDS.length) return pretty(k.CHORDS[n].name);
  return `custom ${n - k.CHORDS.length + 1}${S.tables.chords[n - k.CHORDS.length]?.length ? '' : ' (not set)'}`;
}

function actionLabel(a, p) {
  const step = (name, value) => (a.a === k.UP ? `${name} +` : a.a === k.DOWN ? `${name} −` : `${name} ${value(a.a)}`);
  switch (a.type) {
    case ACT.KEYMAP: return 'Fn';
    case ACT.PAD: {
      const notes = k.padNotes(p, S.tables, a.a);
      if (!notes.length) return '–';
      if (k.LAYOUTS[p.layout] === 'drum') return DRUMS[notes[0]] ?? `Note ${notes[0]}`;
      return notes.length > 1 ? notes.map((n) => NOTES[n % 12]).join(' ') : noteName(notes[0]);
    }
    case ACT.NOTE: return noteName(a.a);
    case ACT.CC: return `CC ${a.a}`;
    case ACT.PROGRAM: return `Program ${a.a}`;
    case ACT.SCALE: return step('Scale', scaleLabel);
    case ACT.ROOT: return step('Root', (n) => NOTES[n % 12]);
    case ACT.OCTAVE: return step('Octave', (n) => n);
    case ACT.CHANNEL: return step('Channel', (n) => n);
    case ACT.LAYOUT: return step('Layout', (n) => LAYOUT_NAMES[n] ?? n);
    case ACT.PROFILE: return step('Profile', (n) => n + 1);
    case ACT.CHORD: return k.isDiatonic(a.a, S.tables) ? `${chordLabel(a.a)} ${a.b + 1}` : `${NOTES[a.b % 12]} ${chordLabel(a.a)}`;
    case ACT.SAVE: return 'Save';
    case ACT.ACCENT: return 'Accent';
    case ACT.LATCH: return 'Latch';
    case ACT.ALL_NOTES_OFF: return 'All off';
    case ACT.NUMPAD: return 'Number pad';
    case ACT.TRANSPORT: return ['Start', 'Stop', 'Continue'][a.a] ?? 'Start';
    case ACT.CHORD_MOD: return MOD_NAMES[a.a]?.[0] ?? '';
    default: return '';
  }
}

// ---- changes ----

function say(text, kind = '') {
  S.say = { text, kind };
  renderBar();
}

// Every change to a draft goes through here: draw it, then send it to the numpad to be played.
function edit(change) {
  change();
  render();
  sendSoon();
}

function sendSoon() {
  if (!S.k0) return;
  clearTimeout(S.timer);
  S.timer = setTimeout(() => {
    S.timer = 0;
    send();
  }, 200);
}

async function sendTables() {
  for (let i = 0; i < k.CUSTOM; i++) {
    if (S.tables.scales[i] !== S.sentTables.scales[i]) await S.k0.setScale(i, S.tables.scales[i]);
    if (String(S.tables.chords[i]) !== String(S.sentTables.chords[i])) await S.k0.setChord(i, S.tables.chords[i]);
  }
  S.sentTables = k.copy(S.tables);
}

async function send() {
  const problem = k.profileProblem(cur().profile);
  if (problem) return say(problem, 'bad');
  S.busy++;
  try {
    await sendTables();
    const bytes = k.encodeProfile(cur().profile);
    if (!S.live || !k.sameBytes(bytes, S.live)) {
      await S.k0.putProfile(k.LIVE, bytes, S.info.chunk);
      S.live = bytes;
    }
    if (S.say.kind === 'bad') say('');
  } catch (e) {
    lost(e);
  } finally {
    S.busy--;
  }
}

function lost(e) {
  say(e.message, 'bad');
}

async function save(n) {
  const place = S.places[n], problem = k.profileProblem(place.profile);
  if (problem) return say(problem, 'bad');
  if (!S.k0) return say('Connect the numpad to save to it. Until then, Download keeps a profile as a file.', 'bad');
  clearTimeout(S.timer);
  S.timer = 0;
  S.busy++;
  try {
    await sendTables();
    if (tablesDirty()) {
      await S.k0.saveTables();
      S.savedTables = k.copy(S.tables);
    }
    const bytes = k.encodeProfile(place.profile);
    await S.k0.putProfile(n, bytes, S.info.chunk);
    place.saved = bytes;
    place.stored = true;
    if (n === S.current) S.live = bytes;
    say(`Saved “${place.profile.name}” in the numpad, as profile ${n + 1}.`, 'good');
  } catch (e) {
    lost(e);
  } finally {
    S.busy--;
  }
  render();
}

async function saveAll() {
  for (let n = 0; n < k.PROFILES; n++) {
    if (dirty(S.places[n])) await save(n);
  }
  if (S.say.kind === 'good') say('Saved every changed profile in the numpad.', 'good');
}

function revert() {
  edit(() => {
    cur().profile = k.decodeProfile(cur().saved);
    S.tables = k.copy(S.savedTables);
  });
  say('Back to what is saved.');
}

async function factory() {
  const n = S.current;
  if (!confirm(`Put profile ${n + 1} back to its factory settings?${S.k0 ? ' This clears what the numpad has saved there.' : ''}`)) return;
  if (S.k0) {
    try {
      await S.k0.factory(n);
      await read(n, true);
      S.live = cur().saved;
    } catch (e) {
      return lost(e);
    }
  } else {
    S.places[n] = { profile: k.factoryProfile(n), saved: k.encodeProfile(k.factoryProfile(n)), stored: false };
  }
  render();
  say(`Profile ${n + 1} is the factory one again.`);
}

// Reads a place from the numpad. A draft with changes not yet saved is kept, unless told otherwise.
async function read(n, replace = false) {
  const place = S.places[n], keep = !replace && dirty(place), got = await S.k0.getProfile(n, S.info.chunk);
  place.saved = got.bytes;
  place.stored = got.stored;
  if (!keep) place.profile = k.decodeProfile(got.bytes);
}

// Shows a profile, and has the numpad play it.
async function show(n, tell = true) {
  S.current = n;
  render();
  if (!S.k0) return;
  try {
    if (tell) await S.k0.select(k.SELECT.PROFILE, n);
    await read(n);
    S.live = cur().saved; // the numpad plays what it has stored, until the draft is sent
    render();
    if (dirty(cur())) sendSoon();
  } catch (e) {
    lost(e);
  }
}

// The numpad reports what was changed on its keys: the draft follows.
function onState(state) {
  const mods = modsOn();
  S.state = state;
  if (modsOn() !== mods) renderBoard(), renderSettings();
  if (state.profile !== S.current) {
    show(state.profile, false);
  } else if (!S.timer && !S.busy) {
    const p = cur().profile;
    for (const name of ['layout', 'scale', 'root', 'octave', 'channel']) {
      if (p[name] !== state[name]) {
        p[name] = state[name];
        S.live = null;
      }
    }
    render();
  }
  renderHeader();
}

// A click on a key that plays notes presses it on the numpad, which sends them as from a finger.
function sound(slot) {
  const type = cur().profile.slots[slot].tap.type;
  if (!S.k0 || S.state?.numpad || S.sounding != null || ![ACT.PAD, ACT.NOTE, ACT.CHORD].includes(type)) return;
  S.sounding = slot;
  S.k0.press(slot, true).catch(() => {}); // older firmware: silence
}

function unsound() {
  if (S.sounding == null) return;
  S.k0?.press(S.sounding, false).catch(() => {});
  S.sounding = null;
}
for (const event of ['pointerup', 'pointercancel', 'blur']) addEventListener(event, unsound);

function needs05(e) {
  say(e.status === 3 ? 'Switching from here needs firmware 0.5 on the numpad; until then, Fn + minus on its keys.' : e.message, 'bad');
}

// The chord modifiers that are on at the numpad, held or left on by a tap (bits as k.CHORD_MODS).
function modsOn() {
  return (S.k0 && S.state?.mods) || 0;
}

function modsLabel() {
  const mods = modsOn();
  return MOD_NAMES.map(([name], i) => (i === 2 ? (mods & k.MOD_SUS2 ? 'Sus2' : 'Sus4') : name)).filter((_, i) => mods >> i & 1).join(', ');
}

function pick(what) {
  S.selected = what;
  render();
  if (!S.k0) return;
  // The chosen key glows on the numpad (the knob has no light).
  if (S.lit) S.k0.lightTransparent(S.lit).catch(() => {});
  S.lit = Number.isInteger(what) && what > 0 ? what : null;
  if (S.lit) S.k0.lightKey(S.lit, 0, 170, 255, 2, 30).catch(() => {});
}

// ---- connecting ----

async function midiLink() {
  if (!navigator.requestMIDIAccess) throw new Error('This browser has no Web MIDI. Use Chrome or Edge on a computer.');
  let access;
  try {
    access = await navigator.requestMIDIAccess({ sysex: true });
  } catch {
    throw new Error('The browser did not allow MIDI. Allow “MIDI devices” for this page and connect again.');
  }
  const find = (ports) => [...ports.values()].find((p) => /k0 max/i.test(p.name ?? ''));
  const input = find(access.inputs), output = find(access.outputs);
  if (!input || !output) throw new Error('No K0 Max found. Plug it in by cable, with its switch on Cable, and connect again.');
  const link = { onmessage: null, send: (bytes) => output.send(bytes), close: () => (input.onmidimessage = access.onstatechange = null) };
  input.onmidimessage = (e) => e.data[0] === 0xf0 && link.onmessage?.(e.data);
  access.onstatechange = (e) => e.port.state === 'disconnected' && (e.port.id === input.id || e.port.id === output.id) && disconnect('The numpad was unplugged.');
  return link;
}

// With ?sim in the address, the numpad made of memory that tools/serve.py runs.
function simLink() {
  const started = Date.now(), link = { onmessage: null };
  const post = async (lines) => {
    const answer = await fetch('sim', { method: 'POST', body: lines.join('\n') });
    for (const line of (await answer.text()).split('\n')) {
      if (line.trim()) link.onmessage?.(Uint8Array.from(line.trim().split(' '), (x) => parseInt(x, 16)));
    }
  };
  link.send = (bytes) => post([`t ${Date.now() - started}`, [...bytes].map((b) => b.toString(16)).join(' ')]);
  const timer = setInterval(() => post(['']).catch(() => {}), 500); // lets it report its state
  link.close = () => clearInterval(timer);
  return link;
}

// quiet: tried by the page itself, so a numpad that is not there is not an error.
async function connect(quiet = false) {
  say('Connecting…');
  try {
    S.link = new URLSearchParams(location.search).has('sim') ? simLink() : await midiLink();
    const k0 = new k.K0(S.link);
    const info = await k0.identify();
    if (info.protocol !== k.PROTOCOL || info.profileFormat !== k.PROFILE_FORMAT || info.profileSize !== k.PROFILE_SIZE || info.profiles !== k.PROFILES) {
      throw new Error(`This editor and the numpad's firmware (${info.firmware}) do not match. Flash the firmware this editor comes with.`);
    }
    S.k0 = k0;
    S.info = info;
    const changed = tablesDirty(), tables = await k0.tables();
    S.savedTables = tables;
    S.sentTables = k.copy(tables);
    if (!changed) S.tables = k.copy(tables);
    for (let n = 0; n < k.PROFILES; n++) await read(n);
    S.state = await k0.state();
    S.current = S.state.profile;
    // What the numpad plays may differ from what it has stored: changes made on its keys show as not saved.
    const live = await k0.getProfile(k.LIVE, info.chunk);
    S.live = live.bytes;
    if (!dirty(cur())) cur().profile = k.decodeProfile(live.bytes);
    k0.onstate = onState;
    await k0.push(true);
    say(`Connected. Changes play on the numpad at once; Save keeps them.`, 'good');
    render();
    sendSoon();
  } catch (e) {
    disconnect(quiet ? '' : e.message);
  }
}

function disconnect(why = '') {
  if (S.k0 && S.lit) S.k0.lightTransparent(S.lit).catch(() => {});
  if (S.k0) S.k0.push(false).catch(() => {});
  S.link?.close?.();
  S.k0 = S.link = S.state = S.live = S.lit = null;
  clearTimeout(S.timer);
  S.timer = 0;
  render();
  say(why, why ? 'bad' : '');
}

// ---- drawing ----

function renderHeader() {
  const s = S.state, p = cur().profile;
  $('connect').textContent = S.k0 ? 'Disconnect' : 'Connect';
  $('connect').className = S.k0 ? '' : 'primary';
  $('state').replaceChildren(...(S.k0 && s
    ? [h('span', { class: 'dot on' }), h('b', {}, `Firmware ${S.info.firmware}`),
      ` · playing profile ${s.profile + 1}: ${NOTES[s.root]} ${scaleLabel(s.scale)}, octave ${s.octave}, channel ${s.channel}`,
      s.latch ? ' · latch on' : '', s.numpad ? ' · as a number pad ' : ' ',
      h('button', { id: 'mode', title: 'On the numpad: Fn + minus', onclick: () => S.k0.select(k.SELECT.MODE, s.numpad ? 0 : 1).then(() => S.k0.state()).then(onState, needs05) },
        s.numpad ? 'Back to the controller' : 'Use as a number pad')]
    : [h('span', { class: 'dot' }), `Not connected. Profiles can be edited and kept as files; connect to play and save “${p.name}” on the numpad.`]));
}

function renderTabs() {
  $('tabs').replaceChildren(...S.places.map((place, n) => h('button', {
    id: `tab${n}`, 'aria-current': n === S.current, class: dirty(place) ? 'unsaved' : '', title: dirty(place) ? 'Changes not saved' : '',
    onclick: () => show(n),
  }, h('small', {}, `Profile ${n + 1}${place.stored ? '' : ' · factory'}`), place.profile.name || '(no name)')));
}

function renderBar() {
  const others = S.places.filter((place, n) => n !== S.current && dirty(place)).length;
  const changed = dirty(cur()) || tablesDirty();
  $('bar').replaceChildren(...[
    h('button', { id: 'save', class: 'primary', disabled: !changed, onclick: () => save(S.current) }, 'Save to numpad'),
    others ? h('button', { id: 'saveall', onclick: saveAll }, `Save all (${others + (changed ? 1 : 0)})`) : null,
    h('button', { id: 'revert', disabled: !changed, onclick: revert }, 'Revert'),
    h('button', { id: 'factory', onclick: factory }, 'Factory profile'),
    h('span', { id: 'say', class: `say ${S.say.kind}`, role: 'status' }, S.say.text),
  ].filter(Boolean));
}

function scaleOptions() {
  return [['Built in', k.SCALES.map((s, i) => [i, pretty(s.name)])], ['Custom', range(k.SCALES.length, k.SCALES.length + k.CUSTOM - 1, scaleLabel)]];
}

function chordOptions() {
  return [['From the scale', range(0, k.DIATONIC - 1, chordLabel)], ['Fixed', range(k.DIATONIC, k.CHORDS.length - 1, chordLabel)],
    ['Custom', range(k.CHORDS.length, k.CHORDS.length + k.CUSTOM - 1, chordLabel)]];
}

function renderSettings() {
  const p = cur().profile, layout = k.LAYOUTS[p.layout];
  $('settings').replaceChildren(
    h('h2', {}, 'Profile'),
    h('div', { class: 'fields' },
      field('Name', h('input', {
        id: 'name', type: 'text', maxlength: 16, value: p.name,
        oninput: (e) => {
          p.name = e.target.value;
          renderTabs(), renderBar(), renderJson(), sendSoon();
        },
      })),
      field('Layout', select('layout', p.layout, LAYOUT_NAMES.map((name, i) => [i, name]), (v) => (p.layout = v))),
      layout === 'iso' && field('Row offset', number('rowoffset', p.rowOffset, 0, 12, (v) => (p.rowOffset = v)), h('span', { class: 'note' }, 'notes a row')),
      layout === 'chord' && field('Chord', select('chord', p.chord, chordOptions(), (v) => (p.chord = v))),
      layout === 'chord' && modsOn() > 0 && field('On now', h('span', { id: 'modson', class: 'mods' }, modsLabel()),
        h('span', { class: 'note' }, modsOn() & 0x20f ? 'on the numpad, in place of this chord' : 'on the numpad, added to it')),
      layout === 'drum' && field('Drum channel', select('drumchannel', p.drumChannel, [[0, 'The profile’s'], ...range(1, 16)], (v) => (p.drumChannel = v))),
      field('Root', select('root', p.root, NOTES.map((name, i) => [i, name]), (v) => (p.root = v)),
        select('octave', p.octave, range(-1, 9), (v) => (p.octave = v))),
      field('Scale', select('scale', p.scale, scaleOptions(), (v) => (p.scale = v))),
      field('Channel', select('channel', p.channel, range(1, 16), (v) => (p.channel = v))),
      field('Velocity', number('velocity', p.velocity, 1, 127, (v) => (p.velocity = v))),
      field('Accent', number('accent', p.accent, 1, 127, (v) => (p.accent = v)), h('span', { class: 'note' }, 'with an accent key')),
      field('Humanize', number('humanize', p.humanize, 0, 64, (v) => (p.humanize = v)), h('span', { class: 'note' }, '± at random')),
      field('Hold', number('holdms', p.holdMs, 50, 2550, (v) => (p.holdMs = Math.round(v / 10) * 10), 10), h('span', { class: 'note' }, 'ms')),
    ),
  );
}

function renderBoard() {
  const p = cur().profile;
  const keys = p.slots.map((slot, i) => {
    const [row, col, tall = 1, wide = 1] = PLACE[i], isPad = slot.tap.type === ACT.PAD;
    const notes = isPad ? k.padNotes(p, S.tables, slot.tap.a) : [];
    const isRoot = isPad && k.LAYOUTS[p.layout] !== 'drum' && notes.length && notes[0] % 12 === p.root;
    const does = actionLabel(slot.tap, p), held = slot.hold.type ? actionLabel(slot.hold, p) : '';
    const chosen = S.selected === i || (i === 0 && S.selected === 'knob');
    const on = slot.tap.type === ACT.CHORD_MOD && !!(modsOn() >> slot.tap.a & 1);
    return h('button', {
      id: `key${i}`, class: `key${i === 0 ? ' knob' : ''}${isPad ? ' pad' : ''}${isRoot ? ' root' : ''}${does || i === 0 ? '' : ' empty'}${chosen ? ' selected' : ''}${on ? ' on' : ''}`,
      style: `grid-area: ${row} / ${col} / span ${tall} / span ${wide}`, 'aria-pressed': chosen,
      title: `${LEGENDS[i]}: ${does || 'nothing'}${held ? `, hold: ${held}` : ''}${on ? ' (on now, at the numpad)' : ''}`,
      onclick: () => pick(i === 0 ? 'knob' : i),
      onpointerdown: (e) => e.button === 0 && sound(i),
    }, h('span', { class: 'legend' }, LEGENDS[i]), h('span', { class: 'does' }, i === 0 ? knobLabel(p) : does || '–'), held && h('span', { class: 'held' }, `hold: ${held}`));
  });
  $('board').replaceChildren(h('div', { class: 'case' }, keys),
    h('p', { class: 'hint' }, 'Choose a key to set what it does; with the numpad connected, a key that plays notes sounds while the mouse is down. A pad shows the note it plays in this layout, scale and octave; the root is tinted.'));
}

function knobLabel(p) {
  const kn = p.knobs[0];
  return kn.mode === 2 ? `${actionLabel(kn.up, p) || '–'}` : `CC ${kn.cc}`;
}

const MOD_NAMES = [['Major', 'Force major'], ['Minor', 'Force minor'], ['Sus', 'Force sus4; from the second tap, sus2'], ['Dim', 'Force diminished'],
  ['+7', 'Add the seventh'], ['+9', 'Add the ninth'], ['+11', 'Add the eleventh'], ['+13', 'Add the thirteenth'],
  ['Sub bass', 'Add the root an octave down'], ['Bass note', 'Pads play their root alone, an octave down']];

const KINDS = [
  ['', [[ACT.NONE, 'Nothing']]],
  ['Play', [[ACT.PAD, 'Pad: what the layout says'], [ACT.NOTE, 'Note'], [ACT.CHORD, 'Chord'], [ACT.CHORD_MOD, 'Chord modifier, for the chord layout']]],
  ['Send', [[ACT.CC, 'Controller (CC)'], [ACT.PROGRAM, 'Program change'], [ACT.TRANSPORT, 'Start, stop or continue'], [ACT.ALL_NOTES_OFF, 'All notes off']]],
  ['Change', [[ACT.SCALE, 'Scale'], [ACT.ROOT, 'Root'], [ACT.OCTAVE, 'Octave'], [ACT.CHANNEL, 'Channel'], [ACT.LAYOUT, 'Layout'], [ACT.PROFILE, 'Profile']]],
  ['Other', [[ACT.LATCH, 'Latch on or off'], [ACT.ACCENT, 'Accent, while held'], [ACT.SAVE, 'Save this profile'], [ACT.NUMPAD, 'Switch to the number pad'],
    [ACT.KEYMAP, 'Fn: the numpad’s own layer']]],
];
const HAS_CHANNEL = [ACT.PAD, ACT.NOTE, ACT.CHORD, ACT.CC, ACT.PROGRAM];
const HELD_ONLY = [ACT.SCALE, ACT.ROOT, ACT.OCTAVE, ACT.CHANNEL, ACT.LAYOUT];

function fresh(type, slot) {
  const pad = Number.isInteger(slot) ? Math.max(0, k.PAD_SLOTS.indexOf(slot)) : 0;
  const a = { [ACT.PAD]: pad, [ACT.NOTE]: 60, [ACT.CC]: 1, [ACT.SCALE]: k.UP, [ACT.ROOT]: k.UP, [ACT.OCTAVE]: k.UP, [ACT.CHANNEL]: k.UP, [ACT.LAYOUT]: k.UP,
    [ACT.PROFILE]: k.UP }[type] ?? 0;
  return { type, flags: 0, a, b: type === ACT.CC ? 127 : 0 };
}

// The controls for one action. a is changed in place; onKnob leaves out what a turn of the knob cannot do.
function actionEditor(id, title, a, slot, onKnob = false) {
  const p = cur().profile, rows = [];
  const stepped = (label, up, down, values) => rows.push(field(label, select(`${id}a`, a.a, [[k.UP, up], [k.DOWN, down], ...values], (v) => (a.a = v))));
  const kinds = onKnob ? KINDS.map(([g, list]) => [g, list.filter(([t]) => ![ACT.KEYMAP, ACT.ACCENT].includes(t))]) : KINDS;
  rows.push(field(title, select(`${id}type`, a.type, kinds.flatMap(([g, list]) => (g ? [[g, list]] : list)), (v) => Object.assign(a, fresh(v, slot)))));
  switch (a.type) {
    case ACT.PAD:
      rows.push(field('Pad', number(`${id}a`, a.a + 1, 1, 64, (v) => (a.a = v - 1)), h('span', { class: 'note' }, `plays ${actionLabel(a, p)}`)));
      if (k.LAYOUTS[p.layout] === 'drum' && a.a < k.PADS) {
        rows.push(field('Drum note', number(`${id}drum`, p.drumNotes[a.a], 0, 127, (v) => (p.drumNotes[a.a] = v)), h('span', { class: 'note' }, DRUMS[p.drumNotes[a.a]] ?? '')));
      }
      break;
    case ACT.NOTE:
      rows.push(field('Note', number(`${id}a`, a.a, 0, 127, (v) => (a.a = v)), h('span', { class: 'note' }, noteName(a.a))));
      break;
    case ACT.CHORD: {
      const was = k.isDiatonic(a.a, S.tables);
      rows.push(field('Chord', select(`${id}a`, a.a, chordOptions(), (v) => {
        a.a = v;
        if (k.isDiatonic(v, S.tables) !== was) a.b = was ? 60 : 0;
      })));
      if (was) rows.push(field('On degree', number(`${id}b`, a.b + 1, 1, 64, (v) => (a.b = v - 1)), h('span', { class: 'note' }, `of the scale: ${k.chordNotes(p, S.tables, a.a, a.b).map((n) => NOTES[n % 12]).join(' ')}`)));
      else rows.push(field('Root note', number(`${id}b`, a.b, 0, 127, (v) => (a.b = v)), h('span', { class: 'note' }, noteName(a.b))));
      break;
    }
    case ACT.CC:
      rows.push(field('Controller', number(`${id}a`, a.a, 0, 127, (v) => (a.a = v))));
      rows.push(field('Value', number(`${id}b`, a.b, 0, 127, (v) => (a.b = v))));
      if (!onKnob) {
        rows.push(field('Sends', select(`${id}mode`, a.flags & k.TOGGLE ? 2 : a.flags & k.MOMENTARY ? 1 : 0,
          [[0, 'The value, once'], [1, 'The value while held, then 0'], [2, 'The value and 0 in turn']],
          (v) => (a.flags = (a.flags & k.CHANNEL_MASK) | [0, k.MOMENTARY, k.TOGGLE][v]))));
      }
      break;
    case ACT.PROGRAM:
      rows.push(field('Program', number(`${id}a`, a.a, 0, 127, (v) => (a.a = v))));
      break;
    case ACT.CHORD_MOD:
      rows.push(field('Does', select(`${id}a`, a.a, MOD_NAMES.map(([, does], i) => [i, does]), (v) => (a.a = v))),
        h('p', { class: 'hint' }, 'Held, it shapes the chords struck and sounding meanwhile. A tap alone leaves it on, lit, until the next tap.'));
      break;
    case ACT.TRANSPORT:
      rows.push(field('Sends', select(`${id}a`, a.a, [[0, 'Start'], [1, 'Stop'], [2, 'Continue']], (v) => (a.a = v))));
      break;
    case ACT.SCALE: stepped('To', 'The next', 'The one before', scaleOptions()); break;
    case ACT.ROOT: stepped('To', 'A semitone up', 'A semitone down', NOTES.map((name, i) => [i, name])); break;
    case ACT.OCTAVE: stepped('To', 'One up', 'One down', []); break;
    case ACT.CHANNEL: stepped('To', 'The next', 'The one before', range(1, 16)); break;
    case ACT.LAYOUT: stepped('To', 'The next', 'The one before', LAYOUT_NAMES.map((name, i) => [i, name])); break;
    case ACT.PROFILE: stepped('To', 'The next', 'The one before', S.places.map((place, n) => [n, `${n + 1}: ${place.profile.name}`])); break;
  }
  if (HAS_CHANNEL.includes(a.type)) {
    rows.push(field('Channel', select(`${id}ch`, a.flags & k.CHANNEL_MASK, [[0, 'The profile’s'], ...range(1, 16)], (v) => (a.flags = (a.flags & ~k.CHANNEL_MASK) | v))));
  }
  if (HELD_ONLY.includes(a.type) && !onKnob) {
    rows.push(field('', h('label', { class: 'check' }, h('input', {
      id: `${id}held`, type: 'checkbox', checked: !!(a.flags & k.MOMENTARY),
      onchange: (e) => edit(() => (a.flags = e.target.checked ? a.flags | k.MOMENTARY : a.flags & ~k.MOMENTARY)),
    }), 'Only while held')));
  }
  return h('div', { class: 'action fields' }, rows);
}

function knobEditor(id, title, kn) {
  const rows = [field(title, select(`${id}mode`, kn.mode, [[0, 'A controller, 0 to 127'], [1, 'A controller, relative (65 / 63)'], [2, 'Two actions']], (v) => {
    kn.mode = v;
    if (v < 2 && !kn.step) kn.step = 2;
  }))];
  if (kn.mode < 2) rows.push(field('Controller', number(`${id}cc`, kn.cc, 0, 127, (v) => (kn.cc = v))));
  if (kn.mode === 0) rows.push(field('A click adds', number(`${id}step`, kn.step, 1, 64, (v) => (kn.step = v))));
  const box = h('div', { class: 'action' }, h('div', { class: 'fields' }, rows));
  if (kn.mode === 2) box.append(actionEditor(`${id}up`, 'To the right', kn.up, null, true), actionEditor(`${id}down`, 'To the left', kn.down, null, true));
  return box;
}

function renderInspector() {
  const p = cur().profile, s = S.selected;
  if (s === null) {
    return $('inspector').replaceChildren(h('h2', {}, 'Key'), h('p', { class: 'hint' }, 'No key chosen. Choose one on the left: a key has an action for a tap and one for a hold; the knob has two turns as well.'));
  }
  const slot = p.slots[s === 'knob' ? 0 : s], isPad = slot.tap.type === ACT.PAD;
  const parts = [
    h('h2', {}, s === 'knob' ? 'Knob' : `Key ${LEGENDS[s]}`),
    s === 'knob' && h('h3', {}, 'Turned'),
    s === 'knob' && knobEditor('turn', 'Sends', p.knobs[0]),
    s === 'knob' && h('h3', {}, 'Pushed in and turned'),
    s === 'knob' && knobEditor('pushturn', 'Sends', p.knobs[1]),
    s === 'knob' && h('h3', {}, 'Pressed'),
    actionEditor('tap', 'Tap', slot.tap, s),
    actionEditor('hold', 'Hold', slot.hold, s),
    h('p', { class: 'hint', style: 'margin-top:12px' }, isPad
      ? 'A pad sounds the moment it goes down, so a hold action on it never runs.'
      : slot.hold.type ? `With a hold action, the tap runs on release, if released within ${p.holdMs} ms.` : 'With no hold action, the tap runs the moment the key goes down.'),
    s === 'knob' && p.knobs[1].mode !== 2 && (slot.tap.type || slot.hold.type) ? h('p', { class: 'hint' }, 'Turning while pressed is the second knob, and then no tap or hold runs.') : null,
  ];
  $('inspector').replaceChildren(...parts.filter(Boolean));
}

function renderRules() {
  const p = cur().profile;
  const targets = [['Groups', [[k.TARGET.PADS, 'Any pad'], [k.TARGET.CONTROLS, 'Any other key'], [k.TARGET.ALL, 'Any key']]], ['One key', LEGENDS.map((name, i) => [i, name]).slice(1)]];
  const hex = (r) => '#' + [r.r, r.g, r.b].map((v) => v.toString(16).padStart(2, '0')).join('');
  const row = (r, i) => h('tr', {},
    h('td', { class: 'n' }, i + 1),
    h('td', {}, select(`rule${i}fx`, r.effect, EFFECT_NAMES.map((name, n) => [n, name]), (v) => {
      if (!r.effect && v && !(r.r | r.g | r.b)) Object.assign(r, { target: r.target || k.TARGET.PADS, r: 255, g: 255, b: 255 });
      r.effect = v;
    })),
    ...(r.effect ? [
      h('td', {}, select(`rule${i}on`, r.target, targets, (v) => (r.target = v))),
      h('td', {}, h('input', {
        id: `rule${i}rgb`, type: 'color', value: hex(r), 'aria-label': 'Colour',
        onchange: (e) => edit(() => Object.assign(r, { r: parseInt(e.target.value.slice(1, 3), 16), g: parseInt(e.target.value.slice(3, 5), 16), b: parseInt(e.target.value.slice(5, 7), 16) })),
      })),
      h('td', {}, number(`rule${i}ms`, r.ms || 150, 10, 2550, (v) => (r.ms = Math.round(v / 10) * 10), 10), ' ms'),
      h('td', {}, r.effect >= 6 ? [number(`rule${i}rad`, r.radius || 3, 1, 8, (v) => (r.radius = v)), ' keys'] : ''),
    ] : [h('td', { colspan: 4 })]));
  $('rules').replaceChildren(
    h('h2', {}, 'Press rules'),
    h('p', { class: 'hint', style: 'margin-bottom:10px' }, 'What a key’s light does when it is pressed. The numpad runs these by itself, so they cost a note no time. Its lighting must be on (Fn + knob press).'),
    h('table', {}, h('thead', {}, h('tr', {}, ['', 'Light', 'When pressed', 'Colour', 'Lasts', 'Reaches'].map((t) => h('th', {}, t)))), h('tbody', {}, p.rules.map(row))),
  );
}

function renderTables() {
  const t = S.tables;
  const scale = (mask, i) => h('tr', {},
    h('td', { class: 'n' }, i + 1),
    h('td', {}, h('div', { class: 'steps' }, INTERVALS.map((name, n) => h('button', {
      id: `scale${i}n${n}`, 'aria-pressed': !!(mask >> n & 1), title: `${n} semitones above the root`,
      onclick: () => edit(() => {
        const next = n === 0 ? 0 : mask ^ (1 << n);
        t.scales[i] = next & ~1 ? next | 1 : 0; // the root is always in; with nothing else, the place is empty
      }),
    }, name)))),
    h('td', { class: 'hint' }, mask ? `${k.stepsOf(mask).length} notes` : 'not set'));
  const chord = (steps, i) => h('tr', {},
    h('td', { class: 'n' }, i + 1),
    h('td', {}, h('input', {
      id: `chord${i}`, type: 'text', value: steps.join(' '), placeholder: 'not set', size: 16,
      onchange: (e) => edit(() => (t.chords[i] = (e.target.value.match(/\d+/g) ?? []).map(Number).filter((n) => n <= 127).slice(0, k.MAX_NOTES))),
    })),
    h('td', { class: 'hint' }, steps.length ? steps.map((s) => NOTES[s % 12]).join(' ') + ' on C' : ''));
  $('tables').replaceChildren(
    h('h2', {}, 'Custom scales and chords'),
    h('p', { class: 'hint', style: 'margin-bottom:10px' }, 'Eight of each, kept in the numpad beside the profiles and shared by all of them. A scale is the notes above its root; a chord is up to five semitones above its root note, such as 0 4 7.'),
    h('div', { class: 'pair' },
      h('table', {}, h('thead', {}, h('tr', {}, ['', 'Scale', ''].map((x) => h('th', {}, x)))), h('tbody', {}, t.scales.map(scale))),
      h('table', {}, h('thead', {}, h('tr', {}, ['', 'Chord', ''].map((x) => h('th', {}, x)))), h('tbody', {}, t.chords.map(chord)))),
  );
}

// JSON with each short list and each action on a line of its own.
function format(json) {
  const short = (all) => (all.length < 400 ? all.replace(/\s+/g, ' ') : all);
  return JSON.stringify(json, null, 2).replace(/\[[^[\]{}]*\]/g, short).replace(/\{[^{}]*\}/g, (all) => (all.replace(/\s+/g, ' ').length < 90 ? short(all) : all));
}

function download(name, json) {
  const a = h('a', { href: URL.createObjectURL(new Blob([format(json) + '\n'], { type: 'application/json' })), download: name });
  a.click();
  URL.revokeObjectURL(a.href);
}

// Takes one profile for the draft on screen, or a set of eight (what Download all writes).
function applyJson(text) {
  let json;
  try {
    json = JSON.parse(text);
  } catch (e) {
    return say(`That is not JSON: ${e.message}`, 'bad');
  }
  try {
    const set = Array.isArray(json?.profiles) ? json.profiles : null;
    if (set && set.length > k.PROFILES) throw new Error(`profiles: the numpad holds ${k.PROFILES}`);
    let tables = S.tables;
    const read = (set ?? [json]).map((one, i) => {
      const got = k.profileFromJson(one, tables);
      tables = got.tables;
      return { ...got, notes: got.notes.map((note) => (set ? `Profile ${i + 1}: ${note}` : note)) };
    });
    edit(() => {
      S.tables = tables;
      read.forEach((got, i) => (S.places[set ? i : S.current].profile = got.profile));
      S.notes = read.flatMap((got) => got.notes);
    });
    say(set ? `Read ${set.length} profiles. They are not saved in the numpad until you save them.` : `Read “${cur().profile.name}” into profile ${S.current + 1}. It is not saved yet.`);
  } catch (e) {
    say(e.message, 'bad');
  }
}

function renderJson() {
  const box = $('json'), json = format(k.profileToJson(cur().profile, S.tables));
  if (!box.firstChild) {
    box.replaceChildren(
      h('h2', {}, 'Profile as JSON'),
      h('p', { class: 'hint', style: 'margin-bottom:10px' }, 'The same profile in the form of the config spec: keep it as a file, share it, or have a language model write one and apply it here.'),
      h('textarea', { id: 'jsontext', spellcheck: 'false', 'aria-label': 'Profile as JSON' }),
      h('div', { class: 'row' },
        h('button', { id: 'jsonapply', onclick: () => applyJson($('jsontext').value) }, 'Apply'),
        h('button', { id: 'jsoncopy', onclick: () => navigator.clipboard.writeText($('jsontext').value).then(() => say('Copied.')) }, 'Copy'),
        h('button', { id: 'jsondownload', onclick: () => download(`${cur().profile.name.trim() || 'profile'}.json`, k.profileToJson(cur().profile, S.tables)) }, 'Download'),
        h('button', { id: 'jsonall', onclick: () => download('k0max-profiles.json', { profiles: S.places.map((place) => k.profileToJson(place.profile, S.tables)) }) }, 'Download all 8'),
        h('button', { id: 'jsonopen', onclick: () => $('jsonfile').click() }, 'Open a file…'),
        h('input', { id: 'jsonfile', type: 'file', accept: '.json,application/json', hidden: true, onchange: async (e) => {
          if (e.target.files[0]) applyJson(await e.target.files[0].text());
          e.target.value = '';
        } })),
      h('ul', { id: 'jsonnotes' }),
    );
  }
  if (document.activeElement !== $('jsontext')) $('jsontext').value = json;
  $('jsonnotes').replaceChildren(...S.notes.map((note) => h('li', {}, note)));
}

function render() {
  const focused = document.activeElement?.id;
  renderHeader(), renderTabs(), renderBar(), renderSettings(), renderBoard(), renderInspector(), renderRules(), renderTables(), renderJson();
  if (focused && document.activeElement?.id !== focused) $(focused)?.focus();
}

$('connect').addEventListener('click', () => (S.k0 ? disconnect() : connect()));
addEventListener('pagehide', () => S.k0 && disconnect());
addEventListener('beforeunload', (e) => {
  if (S.places.some(dirty) || tablesDirty()) e.preventDefault();
});
render();

// Connect by itself where the browser already allows it (and with the numpad made of memory).
if (new URLSearchParams(location.search).has('sim')) connect();
else navigator.permissions?.query({ name: 'midi', sysex: true }).then((p) => p.state === 'granted' && connect(true), () => {});
