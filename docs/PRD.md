# PRD: K0 Max generic MIDI controller

Dec 19, 2026 · @giant · Source of truth (linked from gitgiant/prds) · Decision log: [DECISIONS.md](DECISIONS.md)

## Overview and goals

Custom QMK firmware that turns the Keychron K0 Max numpad into a **generic, fully programmable USB MIDI controller**. First host is the [ESP synth](https://github.com/gitgiant/prds/blob/main/prds/espsynth.md), but nothing is tied to it: any MIDI synth, DJ app or DAW must work. A web editor (GitHub Pages) configures it over SysEx.

**Goals**
- Plays standalone: scales, chord mode and layouts live in the firmware; plain MIDI notes out.
- Nothing hard-coded: every key and every knob gesture is an assignable slot.
- Two-way: the numpad announces its hardware and state; hosts can drive its lights fully.
- **Live instrument, zero added latency** (hard requirement).

**Non-goals (v1):** Bluetooth/2.4 G MIDI (radio firmware is closed, HID only), microtonal tuning (v2/v3, owned by the synth via MIDI Tuning Standard), on-device editing UI, iPhone editing (Safari has no Web MIDI).

## Hardware facts

| Item | Value |
|---|---|
| MCU | STM32L432, stm32-dfu bootloader in ROM (unbrickable) |
| Inputs | 27 keys + rotary encoder with push (knob press is a matrix key) |
| LEDs | 26 per-key RGB |
| Storage | Wear-levelled EEPROM in flash: stock 2 KB, **enlarged to ~8 KB** (one-time reset) |
| Radio | Keychron LKBT51 module, closed firmware, HID reports only |
| Base | Keychron QMK fork, branch `wls_2025q1`; current repo already does a fixed MIDI keymap |

## Input model

- **Slots:** 27 keys, knob turn, knob click, push-and-turn, plus "hold control key + turn" combos. Each slot holds an action.
- **Gestures (control keys):** tap, hold. Double tap only where configured (delays that key's tap ~200 ms). Pads fire on key-down, never wait.
- **Knob turn:** assignable CC, absolute or relative (relative for DJ browse). Push-and-turn is a second turn action (verify on hardware first).
- **Default map:** 15 same-size keys (3×5: Esc Del Tab / Num / * / 7 8 9 / 4 5 6 / 1 2 3) are pads; M1–M4, Backspace, −, +, Enter, 0, . are controls; Fn (bottom-left) is the config key.
- **Recovery:** hold Fn while plugging in → bootloader / reset profiles. The only fixed behaviour.

## Pad layouts (mapping presets that fill slots)

1. Scale-locked linear (default): root bottom-left, next scale degree per pad.
2. Isomorphic rows (Launchpad-style).
3. Chromatic.
4. Chord mode: each pad plays a chord built on its scale degree.
5. Drum mode: fixed note per pad.

## QMK features to reuse

| Feature | Use here | Constraint |
|---|---|---|
| Combos | Two keys together fire a third action (e.g. 7+9 = octave up) | Combos make their keys wait ~30–50 ms, so **control keys only**; pads never join a combo |
| Step sequencer | Drum patterns on the pads, tempo from knob or host clock | Sends per-track notes; sync to MIDI clock to follow the host |
| Dynamic macros | Record and replay a phrase (mini looper) | RAM buffer limits length; looped playback |
| MIDI keycodes | Octave, transpose, velocity, sustain, channel actions | Already in the build (MIDI_ADVANCED) |
| RGB matrix effects | Background light modes under the local layer: typing heatmap, reactive, splash, rainbow, breathing etc. | Profile picks one; host layer and press rules draw on top |
| Layers | How momentary/hold modes and Fn are implemented | Internal; not exposed as its own concept |

All of these are compiled in, then switched on or off per profile from an editor settings menu (`features` in the spec); off costs no CPU. Light refresh is capped (`light_fps`, default 60) so lighting never delays scanning. If flash or RAM runs short, the build drops the heaviest RGB effects first; a build-time feature list lives in `rules.mk`.

## Actions

Note, chord (fixed or diatonic), CC, scale next/prev, root up/down, octave up/down, layout select, profile select, latch, accent, all notes off, transport-style MIDI notes/CC for DJ use. Extendable by table.

## Scales

Built-in: major, natural/harmonic/melodic minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian, major/minor pentatonic, blues, whole tone, Hirajoshi, In, Kumoi, Phrygian dominant, double harmonic, Bhairav, Hungarian minor. Custom scales (12-bit masks) and chords (interval lists) uploaded over SysEx.

## Velocity

Fixed per profile, default 127. Options: accent (hold key → set velocity), humanize (small random spread).

## Lights

- Local layer: root/scale colours, mode colour, hit flash, **guide lights** (chord tones of the last note).
- Host layer over local layer. Primitives: set key (RGB, brightness, effect solid/blink/pulse/fade, rate), full 26-LED frame, per-key transparent, release.
- Press rules can also spread to other keys: ripple, splash, cross and wide (radius and speed configurable), building on QMK's reactive and splash effects.
- **Press rules** uploaded by the host run locally (e.g. on press key N flash colour C for T ms), so feedback needs no round trip.
- Host suggestions override built-in guide lights.
- **Audio-reactive lights:** host sends a compact `level` command (target, 0–127, style meter/pulse/hue) and the numpad renders it locally; the ESP drives it from its own envelopes/output level, no audio analysis or full frames needed.
- The web editor (and the ESP dashboard through it) exposes press rules and light effects per key, so the whole light bridge is configurable without code.

## Profiles and storage

~8 profiles: slot map, layout, scale, root, octave, channel, velocity mode, knob config, colours, press rules. Switch via action or SysEx. Budget ~150 B/profile plus custom scale/chord tables inside ~8 KB. As built in M3: 348 B a profile (8 press rules included), stored unpacked, plus 58 B for 8 custom scales and 8 custom chords shared by all profiles: 2.8 KB of a 4 KB block. Colours are not in the profile yet (M5).

## SysEx protocol (v1)

`F0 7D <ver> <cmd> <payload…> F7` — 0x7D (non-commercial ID), protocol version byte so editor and firmware detect mismatch. 7-bit packing for binary payloads. Every message as built: [PROTOCOL.md](PROTOCOL.md).

| Cmd group | Purpose |
|---|---|
| Identify | Device info: protocol version, slot count, LED count, encoder, storage size |
| State | Current profile/layout/scale/root/octave; numpad pushes changes |
| Config | Read/write slot map, profile fields, scales, chords; save to EEPROM |
| Lights | Set key, frame, transparent, release, press rules |
| Control | Select profile/layout/scale from the host |

## Editor

Static Web MIDI page in `editor/` of k0max-fw (repo goes public), served by GitHub Pages; desktop Chrome. WebUSB landing-page descriptor points Chrome to it on plug-in. ESP dashboard links/embeds it and can relay SysEx. Pushes only on save, so no cost during play. As built in M4: a change in the editor is also sent to the numpad's live profile at once, so it can be heard before it is saved; an editor left open and untouched sends nothing.

## Robustness and I/O

- **No stuck notes:** the firmware records the exact note(s) each key sent and releases those on key-up, even if scale, root, octave, layout, channel or profile changed while held. Panic action sends all-notes-off on every channel; profile switch releases held notes first.
- **Power cap:** LED current limit (global brightness ceiling, per-profile `brightness`) so the numpad stays within what a USB host port supplies (ESP32-S3/Teensy host ~500 mA budget). Default cap set conservatively; measure draw at full white.
- **Channels:** per profile default channel, overridable per slot, per pad group and per layout (e.g. pads → synth on ch 1, drum keys → drum machine on ch 10).
- **MIDI in:** incoming notes can light matching pads (follow-the-host mode), incoming CC can drive lights; incoming MIDI clock and start/stop/continue drive the sequencer and tempo-synced light effects. The numpad can also send start/stop/continue as actions.
- **Profile files:** editor exports and imports profiles (and the full set) as JSON files matching `docs/CONFIG_SPEC.md`, for backup, sharing and LLM editing.
- **Latency test plan:** measure key-down → MIDI-out on the host with a USB analyser or logic analyser on the switch plus host timestamps; compare against the stock MIDI build and with lights/sequencer/press rules all on. Pass = no measurable increase (within one 1 ms USB frame).

## LLM profile generation

- `docs/CONFIG_SPEC.md` in k0max-fw is the LLM-facing profile format (one JSON per profile, examples included).
- Not built yet (the editor takes pasted JSON, M4). The editor gets a "describe it" box: prompt + spec → LLM → profile JSON → validate → preview → save over SysEx.
- Endpoint is configurable: Anthropic API, any OpenAI-compatible endpoint, or a local model. Key kept in the browser, or behind a small proxy on the home server over Tailscale so it never sits in the page.
- Note: needs API credits (Claude Console); a claude.ai subscription alone does not provide an API key.

## Wireless

USB MIDI only. Optional later: battery ESP32-S3 as USB host + BLE MIDI bridge (or CME WIDI Uhost). Cable stays primary for live play.

## Milestones

| M | Scope | Exit test |
|---|---|---|
| M0 | Push-and-turn spike; EEPROM to ~8 KB (built Dec 19) | Turn while pressed sends CC 31 on hardware |
| M1 | Slot table engine, tap/hold, default map, scale-locked layout, built-in scales (done Dec 19: plays the ESP synth in key on hardware) | Plays ESP synth in key; no added latency vs current build |
| M2 | Remaining layouts, chord mode, actions, velocity options, profiles in EEPROM (built Dec 19, `./test.sh` passes; not yet on hardware) | All 5 layouts; profiles survive power cycle |
| M3 | SysEx protocol: identify, state, config, lights, press rules (done Dec 19: `tools/k0.py check` passes all 51 checks on hardware, and `./test.sh` runs the same against a simulated numpad; host lights and press rules not yet looked at by eye) | Scripted host round-trips every command |
| M4 | Web editor on Pages + WebUSB landing (built Dec 19: `editor/`, checked against a simulated numpad by `./test.sh`, and in Chrome against the numpad on M3 firmware: edit, save, read back. M4 firmware flashed and Pages switched on the same day, repo public: firmware 0.4 passes `tools/k0.py check` on hardware and the editor is served at gitgiant.github.io/k0max-fw; Chrome offering the page on plug-in not yet seen) | Edit and save a profile from Chrome |
| M5 | Local lights: scale colours, guide lights | Guide lights track played notes |
| M6 | Combos, step sequencer, phrase looper, background light modes | Each usable from a profile; pads keep zero added latency |
| v2+ | Microtonal (synth side, MTS), BLE bridge, iOS editor | — |

## Risks

- Encoder push-and-turn ergonomics (pressing may skew turning).
- EEPROM wear from frequent saves: save only on explicit save.
- QMK MIDI SysEx buffer size limits large frames: chunk messages.
- VIA dynamic keymap overlaps the slot table: likely drop VIA or keep it on the plain number pad layer only.
