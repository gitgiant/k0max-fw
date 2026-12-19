# K0 Max config spec (for humans and LLMs)

A profile is one JSON document. The web editor (`editor/`, "Profile as JSON") reads it, says what is wrong with it if anything is, and sends it to the numpad over SysEx; the numpad stores up to 8. To make a new mapping, give an LLM this file plus a description of what you want, and ask for one profile JSON.

Status: the editor reads and writes everything here except what is marked **not built yet** (M5, M6 of [PRD.md](PRD.md)); it leaves those fields out and says so.

## Rules

- Output exactly one JSON object. No comments. Omit a field to use its default.
- Every name below is a fixed string; anything else is invalid.
- Notes are MIDI numbers 0–127 (60 = middle C). Channels are 1–16. Colours are `"#RRGGBB"`.
- Unassigned slots do nothing, except the 15 pads and `fn`, which keep their defaults unless named. `fn` may be reassigned (`"fn": null` empties it); hold Fn while plugging in always enters recovery.

## Slots

```
row 0:  knob_press  esc   del    tab    bksp
row 1:  m1          num   slash  star   minus
row 2:  m2          p7    p8     p9     plus     (plus is 2 rows tall)
row 3:  m3          p4    p5     p6
row 4:  m4          p1    p2     p3     enter    (enter is 2 rows tall)
row 5:  fn          p0 (2 wide)  dot
knob:   knob_turn, knob_push_turn
```

The 15 same-size keys (`esc del tab num slash star p7 p8 p9 p4 p5 p6 p1 p2 p3`) form a 3-wide × 5-tall grid called `pads`, numbered 0–14 from bottom-left, left to right, then up (`p1`=0, `p2`=1, `p3`=2, `p4`=3 … `tab`=14).

## Profile

```json
{
  "name": "Jam",                       // ≤16 chars
  "channel": 1,
  "root": 0,                           // 0=C … 11=B
  "octave": 4,                         // pad 0 starts at root in this octave (C4 = 60)
  "scale": "minor",
  "layout": "scale",                   // see Layouts; fills the pads group
  "pads": "default",                   // "default" = the 15 keys above, or a list of slot names in pad order
  "velocity": { "mode": "fixed", "value": 127, "accent": 127, "humanize": 0 },
  "slots": { "<slot>": { "tap": <action>, "hold": <action> } },
  "knob": {
    "turn":      { "cc": 30, "mode": "absolute", "step": 2 },
    "push_turn": { "cc": 31, "mode": "absolute", "step": 2 }
  },
  "lights": { ... },
  "press_rules": [ ... ]
}
```

Also: `"hold_ms"` (how long a hold is, default 200), and for the layouts below `"row_offset"`, `"chord"`, `"drum_notes"`, `"drum_channel"`. `velocity.mode` is always `fixed`.

A slot entry may also be a bare action (same as `{"tap": action}`). A slot with both `tap` and `hold` fires `tap` on release if held less than `hold_ms` (default 200). Slots with only `tap` fire on press. Pads always fire on press.

## Layouts (fill the pads group)

| `layout` | Pad i plays |
|---|---|
| `scale` | scale degree i from root (wrapping into higher octaves) |
| `iso` | scale-locked, each row starts `row_offset` degrees above the row below (default 3) |
| `chromatic` | root + i semitones |
| `chord` | chord of `chord` type (default `triad`) built on scale degree i |
| `drum` | `drum_notes[i]` (default GM kit: 36,38,42,46,...) |

Explicit `slots` entries override whatever the layout put on that key.

## Scales

`major minor harmonic_minor melodic_minor dorian phrygian lydian mixolydian locrian major_pentatonic minor_pentatonic blues whole_tone hirajoshi in kumoi phrygian_dominant double_harmonic bhairav hungarian_minor chromatic`

Custom: `"custom_scales": { "myscale": [0,2,3,7,8] }` (semitones above root), then `"scale": "myscale"`. The numpad holds 8 custom scales and 8 custom chords (up to 5 notes), shared by all profiles and not named: the editor puts a new one in a free place, and writes the ones a profile uses as `custom_1` to `custom_8`.

## Chords

`triad seventh sus2 sus4 power add9 ninth` are diatonic (built from the current scale). Fixed: `{"chord": [0,4,7]}` with explicit semitones, on a `root` note; any list of up to 5 works (the numpad has major, minor, diminished, augmented and three sevenths built in, and the rest take a custom chord's place). Custom: `"custom_chords": { "name": [0,3,7,10] }`, then `"chord": "name"`.

Chord modifiers (`chord_mod`) change what the chord layout's pads play, as they are struck and while they sound. Held, one lasts as long as the key; a tap alone leaves it on (its key lit) until the next tap.

- `major minor sus dim`: a quality instead of the scale's own chord. `sus` is sus4; a second tap makes it sus2, a third takes it off. Of two held, the later press counts.
- `seventh ninth eleventh thirteenth`: each adds its one note, and they add up (seventh + ninth is a ninth chord). The note comes from the scale, or from the quality when one is forced (major: major 7th; minor, sus: minor 7th; dim: diminished 7th). An eleventh over a major chord leaves the third out.
- `sub`: the chord's root an octave down as well.
- `bass`: a pad plays its root alone, an octave down, and other modifiers leave that note be: hold it, strike a pad, and play chords over it (slash chords).

A key can sound up to 8 notes.

## Actions

```json
{ "note": 60 }                         // or { "note": 60, "channel": 10 }
{ "chord": "seventh", "degree": 4 }    // diatonic chord on scale degree 4 (1 is the root)
{ "chord": [0,4,7], "root": 62 }       // fixed chord
{ "cc": 64, "value": 127 }             // send once; add "toggle": true to alternate 127/0
{ "program": 5 }
{ "scale": "next" } | { "scale": "prev" } | { "scale": "dorian" }
{ "root": "up" } | { "root": "down" } | { "root": 7 }
{ "octave": "up" } | { "octave": "down" }
{ "layout": "chord" }                  // add "momentary": true to apply only while held
{ "profile": 3 } | { "profile": "next" } | { "profile": "prev" }   // 1 to 8
{ "velocity": "accent" }               // momentary
{ "latch": true }                      // toggles sustain-style note latch
{ "all_notes_off": true }               // panic: every channel
{ "transport": "start" } | { "transport": "stop" } | { "transport": "continue" }
{ "channel": "up" } | { "channel": 10 }
{ "mode": "numpad" }                   // switch to plain number pad typing
{ "save": true }                     // store the profile as it is now
{ "chord_mod": "seventh" }           // shapes the pads of the chord layout; see below
{ "pad": 3 }                         // a pad on a key outside the pads list
{ "keymap": true }                   // the numpad's own key (Fn's default)
```

A scale, root, octave, channel or layout action can take `"momentary": true` to undo itself on release; with it a `cc` goes back to 0. A note, chord, cc, program or pad can take `"channel"`.

## Knob

`mode`: `absolute` (0–127, starts at 64) or `relative` (sends 65+ for right, 63− for left, the common DJ format). `knob_turn` and `knob_push_turn` may instead hold an action with `"up"` / `"down"` sub-actions, e.g. `{"up": {"scale":"next"}, "down": {"scale":"prev"}}`.

## Lights (not built yet)

```json
"lights": {
  "root":   "#FF6A00",
  "scale":  "#202060",
  "off":    "#000000",
  "hit":    "#FFFFFF",
  "guide":  "#00C08A",                 // chord-tone hints after a note; "" disables
  "controls": { "plus": "#8000FF" },   // fixed colour per slot
  "brightness": 200                    // 0–255, limited by the firmware's power cap
}
```

## Press rules

Run on the numpad with no host round trip.

```json
"press_rules": [
  { "slot": "enter", "color": "#FF0000", "effect": "flash", "ms": 150 },
  { "slot": "pads",  "color": "#FFFFFF", "effect": "fade",  "ms": 300 }
]
```

`effect`: `flash` `fade` `pulse` `blink` `solid` (solid holds while pressed). Spreading effects light other keys from the one pressed: `ripple` (ring expanding outward), `splash` (ripple that fades in colour), `cross` (row and column), `wide` (neighbours). They take `"radius"` (keys, default 3) and `"ms"` (travel time).

Example: `{ "slot": "pads", "color": "#00A0FF", "effect": "ripple", "radius": 4, "ms": 400 }` `slot` may be a slot name, `pads`, or `controls`.

## Host lights (live, not stored)

Hosts send these at run time over SysEx (the editor and ESP use the same names):
`set_key {slot, color, effect, rate}` · `frame [26 colours, slot order]` · `transparent {slot}` · `release` (hand lights back to the numpad) · `level {target, value 0–127, style}` for audio-reactive lights: the host (e.g. the ESP, which knows its own envelopes and output level) sends one small number per update and the numpad draws it locally. `target` is a slot, `pads`, `controls` or `all`; `style` is `meter` (bar up the pad grid), `pulse` (brightness) or `hue` (colour shift).

## Combos, sequencer, looper, background lights (not built yet)

```json
"combos": [ { "keys": ["p7","p9"], "action": { "octave": "up" } } ],
"sequencer": { "tracks": [36,38,42,46], "steps": 16, "bpm": 120, "clock": "internal" },
"background": "typing_heatmap"
```

- `combos`: control keys only (pads never wait). `action` is any action.
- `sequencer`: `clock` is `internal` or `midi` (follow host clock). Actions `{ "sequencer": "toggle" }`, `{ "sequencer": "edit" }` (pads become steps).
- Looper actions: `{ "looper": "record" }`, `{ "looper": "play" }`, `{ "looper": "stop" }`.
- `background`: `none solid breathing rainbow reactive splash typing_heatmap`; drawn under scale colours, press rules and host lights.

## Channels and MIDI in

- An action that sends takes `"channel"`, and the drum layout can use `"drum_channel": 10`. Not built yet: a pad group's own `"pad_channel": 1`.
- Not built yet: `"midi_in": { "light_notes": true, "clock": "follow" }` lights pads for incoming notes and follows incoming clock and start/stop.
- Notes are always released exactly as sent, even if settings change while a key is held.

## Feature switches (not built yet)

Every optional feature can be switched on or off per profile; off means it uses no CPU time.

```json
"features": { "combos": true, "sequencer": false, "looper": false, "guide_lights": true,
              "press_rules": true, "background": true, "light_fps": 60 }
```

`light_fps` caps light refresh (15–120, default 60) so lighting can never delay key scanning or notes.

## A set of profiles

The editor's "Download all 8" writes `{ "profiles": [ ...8 profiles... ] }`, and reads the same back.

## Examples

Synth jam: pads in A minor, plus holds chord mode, Enter steps scales, knob is filter cutoff.

```json
{
  "name": "Jam",
  "root": 9, "octave": 3, "scale": "minor", "layout": "scale",
  "slots": {
    "plus":  { "layout": "chord", "momentary": true },
    "enter": { "tap": { "scale": "next" }, "hold": { "scale": "prev" } },
    "m1": { "octave": "up" }, "m2": { "octave": "down" },
    "minus": { "all_notes_off": true }
  },
  "knob": { "turn": { "cc": 74, "mode": "absolute", "step": 2 },
            "push_turn": { "up": { "root": "up" }, "down": { "root": "down" } } }
}
```

DJ browse: knob scrolls, click loads, pads are hot cues on channel 2.

```json
{
  "name": "DJ",
  "channel": 2, "layout": "drum",
  "drum_notes": [36,37,38,39,40,41,42,43,44,45,46,47,48,49,50],
  "slots": { "knob_press": { "tap": { "note": 100 }, "hold": { "note": 101 } } },
  "knob": { "turn": { "cc": 20, "mode": "relative" } },
  "press_rules": [ { "slot": "pads", "color": "#00FFFF", "effect": "flash", "ms": 120 } ]
}
```
