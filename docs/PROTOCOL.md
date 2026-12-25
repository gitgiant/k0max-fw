# K0 Max SysEx protocol (v1)

How a host (the web editor, the ESP synth, a script) talks to the numpad over USB MIDI. The code is `sysex.c`; `tools/k0.py` is a host that uses all of it, and `./test.sh` runs both against each other.

## Messages

```
F0 7D <protocol> <command> <payload…> F7
```

- `7D` is the ID kept for non-commercial use. Messages with any other ID are ignored.
- `<protocol>` is 1. The numpad answers any other number with `ACK <command> 5` and does nothing.
- A message is at most 96 bytes, `F0` and `F7` included.
- The numpad answers a command with a message carrying the same command number, or with `7F ACK <command> <status>`. Light commands (`20` to `24`) are answered only when they fail, so a host can send them fast.
- Nothing here runs on a key press: notes never wait for SysEx.

| Status | Means |
|---|---|
| 0 | Done |
| 1 | Unknown command |
| 2 | Payload of the wrong length, or message too long |
| 3 | A value out of range, or a profile that cannot be used |
| 4 | Wrong checksum |
| 5 | Wrong protocol version |

**Numbers.** Every payload byte is 0 to 127. A number up to 16383 is two bytes, high seven bits first (`<n:2>` below). Bytes of eight bits are **packed**: for every 7 bytes, one byte holding their top bits (the first byte's in bit 0), then the 7 bytes without them; a last group may be shorter.

**Colours** in light commands are three bytes of 0 to 127 (red, green, blue); the numpad doubles them. Colours inside a profile are 0 to 255.

**Targets** are a slot (0 to 26, below) or `7D` every pad, `7E` every key that is not a pad, `7F` every key.

## Commands

| Cmd | Name | Payload | Answer |
|---|---|---|---|
| `01` | Identify | none | `01` protocol, firmware major, minor, profile format, keys (27), LEDs (26), knobs (1), profiles (8), profile size:2, storage size:2, built-in scales, custom scale places, built-in chords, custom chord places, press rules a profile, chunk size |
| `02` | State | none | `02` profile, layout, scale, root, octave + 1, channel, latch (0/1), mode (0 controller, 1 number pad, 2 host: firmware 0.9 on), chord modifiers:2 (firmware 0.7 on): those on, held or left on by a tap, a bit each in the order of the chord modifier action's numbers, and bit 10 where sus is sus2 |
| `03` | Push | 0 or 1 | ACK. When on, the numpad sends `02` by itself whenever the state changes. Off at power-on |
| `10` | Load | place 0 to 7, or `7F` for the live profile | `10` place, stored (0: nothing stored there, the factory profile was loaded), size:2, checksum:2. Fills the buffer |
| `11` | Read | offset:2, count (1 to chunk size) | `11` offset:2, packed bytes of the buffer |
| `12` | Write | offset:2, packed bytes (up to chunk size) | ACK. Writes into the buffer |
| `13` | Commit | place 0 to 7 or `7F`, checksum:2 | ACK. Checks the buffer, then makes it the live profile (`7F`), or stores it in the place (and makes it live if that place is in use) |
| `14` | Save | 0: the live profile to its place. 1: the custom scales and chords | ACK |
| `15` | Factory | place | ACK. The place holds its factory profile again |
| `18` | Tables | none | `18` packed: 8 scales of 2 bytes (12-bit mask, low byte first), 8 chords of 5 bytes (semitones, `FF` ends) |
| `19` | Scale | place 0 to 7, mask:2 | ACK. Bit n of the mask: n semitones above the root is in the scale. The root is always in; 0 clears the place |
| `1A` | Chord | place 0 to 7, then 0 to 5 semitones | ACK. None clears the place |
| `20` | Light key | slot, colour, then optionally effect and rate | Sets the host's colour on a key. Effect 0 solid, 1 blink, 2 pulse, 3 fade (then transparent). Rate: one blink, pulse or fade, in 20 ms (0 = half a second) |
| `21` | Light frame | 26 colours, LED order | All 26 at once, solid |
| `22` | Light transparent | target | The numpad's own light shows there again |
| `23` | Light release | none | The whole host layer off, levels too |
| `24` | Light level | target, value 0 to 127, style | Style 0 off, 1 meter (a bar up the rows of pads), 2 pulse (brightness), 3 hue (blue to red). Draws with the colour set on the key, white where none is |
| `25` | Lights | none | `25` 26 colours, then 4 bytes whose bits (LED 0 lowest, 7 a byte) are set where the host layer or a press rule is drawing |
| `26` | Rule | rule 0 to 7, packed rule (8 bytes) | ACK. Sets a press rule of the live profile |
| `30` | Select | what, value | ACK. What: 0 profile, 1 layout, 2 scale, 3 root, 4 octave + 1, 5 channel, 6 mode (0 controller, 1 number pad; firmware 0.5 on; 2 host, firmware 0.9 on; next and previous switch only the first two). Value: the number, or `7F` next, `7E` previous |
| `31` | Action | packed action (4 bytes) | ACK. Runs any action as a short press |
| `32` | Press | slot, 1 down or 0 up | ACK. The key goes down or up as under a finger: its notes go out, its press rules light. The host must send the up. Refused (value) for a down while a number pad. Firmware 0.5 on |
| `33` | Boot | `44 46 55` ("DFU") | ACK, then the numpad restarts into its bootloader, to be flashed. Firmware 0.8 on |

### Over Bluetooth: the number pad's lights

There is no SysEx over Bluetooth. What a host can send there is the keyboard's lock-light byte, and in
number pad mode a synth sets the light effects with it (`k0_lights_link`, `lights.c`). **Not yet tried on
the numpad:** that its Bluetooth module passes on all five bits, and how fast.

A message is 6 steps, 25 to 40 ms apart, then 150 ms of rest. Each step is one byte: bit 1 (Caps Lock) is the
clock, on in the first step and changing every step; bits 2 to 4 carry 3 bits of data; bit 0 (Num Lock)
stays 0. The data, high bits first: what (6 bits), value (6 bits), check (6 bits:
`(what * 5 + value * 3 + 42) & 63`). A gap of over 100 ms starts afresh. Nothing is answered, so send
each message twice.

| What | Value |
|---|---|
| 0 to 9: notes, chords, M1, Num, `/`, `*`, `-`, `+`, Enter, 0 | Its effect, stored in the numpad: 0 off, 1 glow, 2 ripple, 3 bloom, 4 rainbow, 5 spin, 6 breathe, 7 sparkle, 8 scan, 9 rings, 10 flip, 11 rise, 12 pump, 13 bounce, 14 swell, 15 drops (firmware of Dec 24 on; older ones ignore them) |
| 16 | 1-9 play notes (0) or chords (1, also at power-on). Not stored |
| 17 | How dark (0, dim lights) or bright (14, full) the scale or chord is; 7 at power-on. Not stored |
| 18 | Live FX mode on (1) or off (0): the keys are then the synth's effects, 1-9 0 + Num / * - . in the order of `fxlights.h`, and their lights do what the effects do to the sound. The numpad follows its own keys (also Enter: keep, M1-M3: saved ones) |
| 19 to 34 | Each effect's character, the synth's own steps (note values, or how far) |
| 35, 36 | The tempo in 0.1 bpm, high and low 6 bits. It counts from 36 on |
| 37 | The beat: at the message's last step it is this 1/16 of four bars (0 to 63). Every few seconds |
| 38, 39 | Quantize and filter glide, the synth's steps (0 to 5) |
| 40 | The DJ filter: 0 dark, 20 off, 40 thin |
| 41 to 43 | The effects that stay on with no key held: 16 bits, the lowest 6 first |
| 44 to 52 | What M1, M2 and M3 play: the same, 3 messages each |
| 53 | All the lights on (1) or off (0), kept over a power-off. Only a change counts, so repeating it leaves Fn + `0` as it was set |

### Host mode (firmware 0.9 on)

Fn + knob press, or Select mode 2, turns host mode on; the same gesture, Select mode 0 or 1, or
the number pad (Fn + `-`) turns it off. It is off at power-on. In host mode the controller sends
no notes or controllers of its own and its press rules do not light: every key of the controller
layer (Fn stays Fn) and every click of the knob goes to the host, which draws the lights.
Turning it on darkens every key (the host draws over that) and lets go of held keys as fingers would (latch keeps its notes; a key that was
waiting to be a tap or a hold does neither) and leaves the number pad; turning it off gives the
lights back to the numpad (as Release). The state's mode says 2 throughout.

Sent by the numpad, never answered:

| Command | Name | Payload |
|---|---|---|
| `34` | Key | slot, 1 down or 0 up. An up may come without its down (a key held as the mode changed) |
| `35` | Knob | 1 clockwise, 0 the other way: one message a click. The knob press is a Key (slot 0) |

The buffer holds one profile. To read a profile: Load, then Read it in chunks. To change one: Write all of it in chunks, then Commit with its checksum: start at `5A`, then for each byte `sum = (sum * 31 + byte) & FF`. A profile that fails the numpad's checks (a channel of 0, an unknown action) is refused whole. Commit to `7F` and Select change what plays but store nothing; Save, and Commit to a place, write to the numpad's storage.

LED n is under slot n + 1 (the knob has none). The host layer and the press rules follow the numpad's brightness setting, and need its lighting switched on.

## Profile (346 bytes, format 2)

| Offset | Size | Field |
|---|---|---|
| 0 | 16 | Name (not always 0-terminated) |
| 16 | 1 | Channel, 1 to 16 |
| 17 | 1 | Root, 0 (C) to 11 |
| 18 | 1 | Octave, −1 to 9, signed: pad 0 plays the root in it (4 with C is note 60) |
| 19 | 1 | Scale: 0 to 20 built in (order of `docs/CONFIG_SPEC.md`), 21 to 28 the custom ones |
| 20 | 1 | Layout: 0 scale, 1 iso, 2 chromatic, 3 chord, 4 drum |
| 21 | 1 | Iso row offset |
| 22 | 1 | Chord of the chord layout (numbers below) |
| 23 | 1 | Drum channel, 0 for the profile's |
| 24 | 3 | Velocity, accent velocity, humanize |
| 27 | 1 | Hold time, in 10 ms |
| 28 | 15 | Drum notes, a pad each |
| 43 | 1 | Reserved, 0 |
| 44 | 216 | 27 slots of 8 bytes: tap action, hold action |
| 260 | 22 | 2 knobs (turn, push and turn) of 11 bytes: mode (0 absolute, 1 relative, 2 actions), controller, step, up action, down action |
| 282 | 64 | 8 press rules of 8 bytes |

**Slots**, in order: knob press, Esc, Del, Tab, Backspace, M1, Num, `/`, `*`, `-`, M2, 7, 8, 9, `+`, M3, 4, 5, 6, M4, 1, 2, 3, Fn, 0, `.`, Enter.

**Action**: type, flags, a, b.

| Type | Action | a, b |
|---|---|---|
| 0 | None | |
| 1 | Keymap (the key is QMK's: Fn) | |
| 2 | Pad | pad number |
| 3 | Note | note |
| 4 | Controller | number, value |
| 5 | Scale | number, `80` next, `81` previous |
| 6 | Root | 0 to 11, `80`, `81` |
| 7 | Octave | `80` up, `81` down |
| 8 | Channel | 1 to 16, `80`, `81` |
| 9 | All notes off | |
| 10 | Number pad | |
| 11 | Chord | chord, then scale degree (diatonic chords) or root note (fixed and custom) |
| 12 | Program change | program |
| 13 | Layout | number, `80`, `81` |
| 14 | Profile | 0 to 7, `80`, `81` |
| 15 | Save | |
| 16 | Accent, while held | |
| 17 | Latch on / off | |
| 18 | Transport | 0 start, 1 stop, 2 continue |

Flags: the low five bits are a channel for this action alone (0: the profile's); `20` momentary (undone on release); `40` toggle (a controller alternates between its value and 0).

**Chords**: 0 triad, 1 seventh, 2 sus2, 3 sus4, 4 power, 5 add9, 6 ninth (diatonic); 7 major, 8 minor, 9 diminished, 10 augmented, 11 major 7th, 12 minor 7th, 13 dominant 7th (fixed); 14 to 21 the custom ones.

**Press rule**: target, effect, red, green, blue, time in 10 ms (0 = 150 ms), radius in keys (0 = 3), 0.

| Effect | Does |
|---|---|
| 0 | Rule not used |
| 1 flash | On for the time |
| 2 fade | On, fading out over the time |
| 3 pulse | Up and down once |
| 4 blink | On and off while held |
| 5 solid | On while held |
| 6 ripple | A ring moving out from the key, to the radius |
| 7 splash | A ripple that fades |
| 8 cross | The key's row and column, fading |
| 9 wide | The key and its neighbours, fading |

A pressed key starts every rule whose target it is in. Up to 12 effects run at once; the oldest gives way.
