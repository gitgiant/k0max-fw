# K0 Max controller: design decisions

Running log from the design interview (Dec 19 2026). Not yet a full PRD; open items are at the end.

## Principles
- Generic, modular MIDI controller. Not tied to the ESP synth; any MIDI host (synth, DJ software, DAW) must work.
- **Hard requirement: live instrument, no added latency.** Pads fire on key-down with no gesture wait; lights, SysEx and config work never delay note output. Any feature that adds latency is off by default or rejected.
- Nothing hard-coded: roles, actions and maps are configuration.

## Architecture
- **Smart numpad.** Scales, chord mode, layouts and key mapping live in the firmware; it plays standalone with no host.
- **Config bridge: MIDI SysEx over USB.** Edited on a web page (Web MIDI, desktop Chrome). The ESP synth's existing web dashboard can host the editor and relay SysEx; it costs nothing during play (pushes happen only on save). Decided: the editor is a standalone page on GitHub Pages, in `editor/` of this repo (k0max-fw goes public); the ESP dashboard links to or embeds it and can relay SysEx.
- **WebUSB landing page:** the numpad advertises the editor URL so Chrome offers it on plug-in.
- iPhone: Safari has no Web MIDI, so no phone editing for now.
- The numpad is never the editing UI; it stores and plays.

## Layout
- **No hard-coded roles.** Every key, the knob turn, knob click and push-and-turn is a slot that can be assigned any action. Pad layouts and the pad/control split are only mapping presets that fill those slots; a profile stores the resulting per-key map.
- Only fixed behaviour: a recovery escape (hold Fn while plugging in: bootloader / reset profiles) so a bad map can't lock the device out.
- Default: the 15 same-size keys (3 wide x 5 tall: Esc Del Tab / Num / * / 7 8 9 / 4 5 6 / 1 2 3) are play pads.
- Remaining keys (M1-M4, Backspace, -, +, Enter, 0, .) are control keys by default. Any key can be set as pad or control.
- Fn (bottom-left) stays the config/system button.

## Pad layouts (all supported, per profile)
1. Scale-locked linear (default): root bottom-left, next scale degree per pad.
2. Isomorphic rows (Launchpad style).
3. Chromatic.
4. Chord mode: one pad plays a chord in the current scale.
5. Drum mode: fixed note per pad.

## Control keys
- Each key: assignable action per gesture. Gestures: tap and hold. Double tap only where needed (it delays the single tap ~200 ms).
- Actions include chord mode, scale next/prev, root up/down, octave up/down, latch, send note/CC, and fixed chord buttons.

## Knob
- Turn: assignable CC, absolute or relative (relative for DJ scrolling).
- Click: tap and hold actions (e.g. load track).
- Push-and-turn: second turn action. Must be confirmed on hardware first.
- Holding a control key while turning gives further knob actions.

## Lights and two-way
- Per-key RGB shows state: scale/root, mode colours, hits.
- Guide lights: built-in chord hints (light good next notes), host can override with its own suggestions.
- Numpad reports its state over SysEx; announces its hardware (keys, lights, knob) so a host can adapt.
- Two-way: host can set key colours and switch modes; host lights sit over the numpad's own until released.
- **Light API is fully open, not chord-specific.** Primitives over SysEx: set one key (RGB, brightness, effect: solid/blink/pulse/fade, rate), set a full frame of all 26 LEDs at once, per-key "transparent" to show the numpad's own layer beneath, clear/release. Chord hints, sequencer steps, deck status etc. are just host uses of these primitives.
- **Host-uploaded press rules:** simple local reactions (e.g. on press of key N, flash colour C for T ms) run on the numpad with no host round trip; the host handles anything richer.

## Profiles and storage
- About 8 profiles (layout, scale, root, actions, knob, colours), switched by control action or SysEx.
- MCU is STM32L432; stock EEPROM emulation is 2 KB (partly used). Decided: enlarge to ~8 KB (one-time settings reset on first flash; no existing settings to keep).

## Velocity
- Fixed per profile, default 127. Accent (hold a key) and humanize as options.

## Scales
- Built-in library plus custom scales/chords uploaded over SysEx.
- v1 library: major, natural/harmonic/melodic minor, modes, major/minor pentatonic, blues, whole tone, Hirajoshi, In, Kumoi, Phrygian dominant, double harmonic, Bhairav, Hungarian minor.
- Microtonal (24-TET etc.): v2/v3. The synth owns tuning (MIDI Tuning Standard); the numpad just sends notes.

## Wireless
- MIDI is USB only. Keychron's radio module (LKBT51) has closed firmware carrying HID only; BLE MIDI on the numpad is infeasible.
- Wireless option: a battery-powered ESP32-S3 as USB host + BLE MIDI bridge (or CME WIDI Uhost). Cable stays primary for live play.

## SysEx
- Manufacturer ID 0x7D (non-commercial/DIY), then a protocol version byte so editor and firmware detect mismatches.

## Open
- None. Next: PRD, then implementation (first test: push-and-turn on hardware).
