#!/usr/bin/env python3
"""Talks to a K0 Max over its SysEx protocol (docs/PROTOCOL.md).

  tools/k0.py identify     what the numpad is
  tools/k0.py state        its profile, layout, scale, root, octave, channel
  tools/k0.py watch        prints the state whenever it changes (Ctrl-C to stop)
  tools/k0.py dfu          restarts it into its bootloader, to be flashed (firmware 0.8 on)
  tools/k0.py check        sends every command and checks every answer; leaves the numpad's
                           profiles and tables as they were (its lights end up released)

Needs: pip install python-rtmidi (see README.md for the Python to use). With --sim PROGRAM it talks to the stand-in numpad that
./test.sh builds, and needs nothing.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse
import subprocess
import sys
import time

ID, PROTOCOL = 0x7D, 1
IDENTIFY, STATE, PUSH = 0x01, 0x02, 0x03
LOAD, READ, WRITE, COMMIT, SAVE, FACTORY, TABLES, SCALE, CHORD = 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x18, 0x19, 0x1A
LIGHT_KEY, LIGHT_FRAME, LIGHT_TRANSPARENT, LIGHT_RELEASE, LIGHT_LEVEL, LIGHTS, RULE = 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26
SELECT, ACTION, PRESS, BOOT, ACK = 0x30, 0x31, 0x32, 0x33, 0x7F
OK, UNKNOWN, LENGTH, VALUE, CHECKSUM, WRONG_PROTOCOL = range(6)
LIVE, PADS, CONTROLS, ALL, DOWN, UP = 0x7F, 0x7D, 0x7E, 0x7F, 0x7E, 0x7F
SEL_PROFILE, SEL_LAYOUT, SEL_SCALE, SEL_ROOT, SEL_OCTAVE, SEL_CHANNEL, SEL_MODE = range(7)
LEDS = 26
STATE_NAMES = ("profile", "layout", "scale", "root", "octave", "channel", "latch", "mode", "chord_mods_high", "chord_mods")


def pack(data):
    """Eight-bit bytes, seven at a time: a byte of their top bits, then the seven without them."""
    out = []
    for i in range(0, len(data), 7):
        group = data[i:i + 7]
        out.append(sum((b >> 7) << j for j, b in enumerate(group)))
        out += [b & 0x7F for b in group]
    return out


def unpack(data):
    out = []
    for i in range(0, len(data), 8):
        out += [b | ((data[i] >> j & 1) << 7) for j, b in enumerate(data[i + 1:i + 8])]
    return bytes(out)


def checksum(data):
    total = 0x5A
    for b in data:
        total = (total * 31 + b) & 0xFF
    return total


def n14(value):
    return [value >> 7, value & 0x7F]


class Sim:
    """The stand-in numpad: tests/sim.c, built by ./test.sh."""

    def __init__(self, program):
        self.process = subprocess.Popen([program], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.waiting = []

    def _line(self, line):
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        while (answer := self.process.stdout.readline().strip()) != ".":
            self.waiting.append([int(x, 16) for x in answer.split()])

    def send(self, message):
        self._line(" ".join("%02x" % b for b in message))

    def receive(self, timeout):
        if not self.waiting:
            self._line("")  # time passes: the numpad reports a change of state
        return self.waiting.pop(0) if self.waiting else None

    def sleep(self, seconds):
        self.now = getattr(self, "now", 0) + int(seconds * 1000)
        self._line("t %d" % self.now)


class Usb:
    """A real numpad, by its MIDI port."""

    def __init__(self, name):
        import rtmidi
        self.out, self.inp = rtmidi.MidiOut(), rtmidi.MidiIn()
        for port, ports in ((self.out, self.out.get_ports()), (self.inp, self.inp.get_ports())):
            found = [i for i, p in enumerate(ports) if name.lower() in p.lower()]
            if not found:
                sys.exit("No MIDI port named like %r. Ports: %s" % (name, ", ".join(ports) or "none"))
            port.open_port(found[0])
        self.inp.ignore_types(sysex=False)

    def send(self, message):
        self.out.send_message(message)

    def receive(self, timeout):
        end = time.time() + timeout
        while time.time() < end:
            got = self.inp.get_message()
            if got and got[0][0] == 0xF0:
                return got[0]
            if not got:
                time.sleep(0.001)
        return None

    def sleep(self, seconds):
        time.sleep(seconds)


class K0:
    def __init__(self, link):
        self.link = link

    def send(self, command, *payload, protocol=PROTOCOL):
        self.link.send([0xF0, ID, protocol, command, *payload, 0xF7])

    def receive(self, timeout=1.0):
        """The next message of ours: (command, payload), or None."""
        while (m := self.link.receive(timeout)) is not None:
            if len(m) >= 5 and m[1] == ID:
                return m[3], list(m[4:-1])
        return None

    def ask(self, command, *payload):
        """Sends a command and returns its answer's payload; an ACK that is not OK is an error."""
        self.send(command, *payload)
        got = self.receive()
        if got is None:
            raise RuntimeError("no answer to command 0x%02X" % command)
        if got[0] == ACK and got[1][0] == command:
            if got[1][1] != OK:
                raise RuntimeError("command 0x%02X refused: status %d" % (command, got[1][1]))
            return []
        if got[0] != command:
            raise RuntimeError("command 0x%02X answered by 0x%02X" % (command, got[0]))
        return got[1]

    def status(self, command, *payload, protocol=PROTOCOL):
        """Sends a command and returns the status it is acknowledged with, or None."""
        self.send(command, *payload, protocol=protocol)
        got = self.receive()
        return got[1][1] if got and got[0] == ACK and got[1][0] == command else None

    def identify(self):
        d = self.ask(IDENTIFY)
        return {"protocol": d[0], "firmware": "%d.%d" % (d[1], d[2]), "profile_format": d[3], "keys": d[4], "leds": d[5],
                "knobs": d[6], "profiles": d[7], "profile_size": d[8] << 7 | d[9], "storage_size": d[10] << 7 | d[11],
                "scales": d[12], "custom_scales": d[13], "chords": d[14], "custom_chords": d[15], "rules": d[16], "chunk": d[17]}

    def state(self):
        return dict(zip(STATE_NAMES, self.ask(STATE)))

    def load(self, place):
        """Fills the numpad's buffer from a place (or LIVE). Returns (stored, size, checksum)."""
        d = self.ask(LOAD, place)
        return d[1], d[2] << 7 | d[3], d[4] << 7 | d[5]

    def read(self, size, chunk):
        data = b""
        while len(data) < size:
            n = min(chunk, size - len(data))
            d = self.ask(READ, *n14(len(data)), n)
            data += unpack(d[2:])
        return data

    def get_profile(self, place, info):
        stored, size, total = self.load(place)
        data = self.read(size, info["chunk"])
        if checksum(data) != total:
            raise RuntimeError("profile %d read with a wrong checksum" % place)
        return stored, data

    def write(self, data, chunk):
        for at in range(0, len(data), chunk):
            self.ask(WRITE, *n14(at), *pack(data[at:at + chunk]))

    def put_profile(self, place, data, info):
        self.write(data, info["chunk"])
        self.ask(COMMIT, place, *n14(checksum(data)))

    def tables(self):
        return unpack(self.ask(TABLES))

    def lights(self):
        """What is drawn over the numpad's own lights: for each LED a colour, or None."""
        d = self.ask(LIGHTS)
        return [tuple(d[3 * i:3 * i + 3]) if d[3 * LEDS + i // 7] >> i % 7 & 1 else None for i in range(LEDS)]


def check(k0):
    """Sends every command and checks every answer."""
    failed = []

    def want(what, got, wanted):
        ok = got == wanted
        print("%s %s" % ("ok  " if ok else "FAIL", what) + ("" if ok else ": wanted %r, got %r" % (wanted, got)))
        if not ok:
            failed.append(what)

    def quiet(what):
        got = k0.receive(0.05)
        want(what + " is not answered", got, None)

    info = k0.identify()
    print("     ", info)
    want("identify: protocol", info["protocol"], PROTOCOL)
    want("identify: keys and lights", (info["keys"], info["leds"]), (27, 26))
    want("unknown command", k0.status(0x55), UNKNOWN)
    want("another protocol version", k0.status(IDENTIFY, protocol=2), WRONG_PROTOCOL)
    want("bad length", k0.status(IDENTIFY, 0), LENGTH)

    # State and its reports. Everything changed here is put back.
    before = k0.state()
    print("     ", before)
    live = k0.get_profile(LIVE, info)[1]
    want("live profile: size", len(live), info["profile_size"])
    k0.ask(PUSH, 1)
    k0.ask(SELECT, SEL_ROOT, UP)
    got = k0.receive()
    want("a change of state is reported", got and got[0] == STATE and got[1][3], (before["root"] + 1) % 12)
    k0.ask(PUSH, 0)
    k0.ask(SELECT, SEL_ROOT, DOWN)
    want("no report once they are off", k0.receive(0.05), None)
    for what, name, value in ((SEL_LAYOUT, "layout", 2), (SEL_SCALE, "scale", 4), (SEL_ROOT, "root", 7), (SEL_OCTAVE, "octave", 6), (SEL_CHANNEL, "channel", 9)):
        k0.ask(SELECT, what, value)
        want("select " + name, k0.state()[name], value)
    want("select: bad value", k0.status(SELECT, SEL_ROOT, 12), VALUE)
    k0.ask(ACTION, *pack([8, 0, 0x81, 0]))  # channel down
    want("action", k0.state()["channel"], 8)
    want("action: not one", k0.status(ACTION, *pack([0x60, 0, 0, 0])), VALUE)
    for value in (1, 0):
        k0.ask(SELECT, SEL_MODE, value)
        want("select mode", k0.state()["mode"], value)
    k0.ask(SELECT, SEL_MODE, before["mode"])
    want("press: a key of the keymap (Fn) does nothing", k0.status(PRESS, 23, 1), OK)
    k0.ask(PRESS, 23, 0)
    want("press: no such key", k0.status(PRESS, 27, 1), VALUE)

    # Profiles: live, then a place in storage.
    changed = bytearray(live)
    changed[0:4] = b"Test"
    k0.put_profile(LIVE, changed, info)
    want("commit live, read back", k0.get_profile(LIVE, info)[1], bytes(changed))
    want("commit: wrong checksum", k0.status(COMMIT, LIVE, *n14((checksum(changed) + 1) & 0xFF)), CHECKSUM)
    bad = bytearray(live)
    bad[16] = 0  # channel 0
    k0.write(bad, info["chunk"])
    want("commit: a profile that cannot play", k0.status(COMMIT, LIVE, *n14(checksum(bad))), VALUE)
    k0.put_profile(LIVE, live, info)
    want("the live profile is back as it was", k0.get_profile(LIVE, info)[1], live)
    want("and so is the state", k0.state(), before)

    place = info["profiles"] - 1
    k0.ask(SELECT, SEL_PROFILE, place)
    stored, original = k0.get_profile(place, info)
    k0.put_profile(place, changed, info)
    want("commit to storage, read back", k0.get_profile(place, info), (1, bytes(changed)))
    want("the profile in use follows", k0.get_profile(LIVE, info)[1], bytes(changed))
    k0.ask(FACTORY, place)
    want("factory", k0.get_profile(place, info)[0], 0)
    k0.ask(SAVE, 0)
    want("save", k0.get_profile(place, info)[0], 1)
    if stored:
        k0.put_profile(place, original, info)
    else:
        k0.ask(FACTORY, place)
    want("that place is back as it was", k0.get_profile(place, info), (stored, original))
    k0.ask(SELECT, SEL_PROFILE, before["profile"])
    k0.put_profile(LIVE, live, info)
    want("read: past the end", k0.status(READ, *n14(info["profile_size"]), 1), VALUE)
    want("load: no such place", k0.status(LOAD, info["profiles"]), VALUE)

    # Custom scales and chords, in the last place of each.
    tables = k0.tables()
    want("tables: size", len(tables), 2 * info["custom_scales"] + 5 * info["custom_chords"])
    s, c = info["custom_scales"] - 1, info["custom_chords"] - 1
    k0.ask(SCALE, s, *n14(0b000110001101))  # 0 2 3 7 8
    k0.ask(CHORD, c, 0, 3, 7, 10)
    now = k0.tables()
    want("scale set", now[2 * s] | now[2 * s + 1] << 8, 0b000110001101)
    want("chord set", now[2 * info["custom_scales"] + 5 * c:][:5], bytes([0, 3, 7, 10, 0xFF]))
    want("scale: too many notes", k0.status(SCALE, s, 0x20, 0), VALUE)
    want("chord: too many notes", k0.status(CHORD, c, 0, 1, 2, 3, 4, 5), VALUE)
    old = tables[2 * s] | tables[2 * s + 1] << 8
    k0.ask(SCALE, s, *n14(old))
    k0.ask(CHORD, c, *[b for b in tables[2 * info["custom_scales"] + 5 * c:][:5] if b != 0xFF])
    want("tables are back as they were", k0.tables(), tables)
    k0.ask(SAVE, 1)
    want("save: nothing else", k0.status(SAVE, 2), VALUE)

    # Lights.
    k0.send(LIGHT_RELEASE)
    quiet("release")
    want("nothing drawn", k0.lights(), [None] * LEDS)
    k0.send(LIGHT_KEY, 20, 0x7F, 0x20, 0)  # the 1 key
    quiet("a key's colour")
    want("a key's colour shows", k0.lights()[19], (0x7F, 0x20, 0))
    k0.send(LIGHT_KEY, 21, 0, 0, 0x7F, 3, 5)  # the 2 key, fading out in 100 ms
    k0.link.sleep(0.3)
    want("a fade ends transparent", k0.lights()[20], None)
    k0.send(LIGHT_FRAME, *[x for i in range(LEDS) for x in (i, 0x7F - i, 1)])
    quiet("a frame")
    want("a frame shows", k0.lights(), [(i, 0x7F - i, 1) for i in range(LEDS)])
    k0.send(LIGHT_TRANSPARENT, 26)  # Enter
    want("transparent", k0.lights()[25], None)
    k0.send(LIGHT_LEVEL, 26, 64, 2)
    want("a level draws in white where no colour is set", k0.lights()[25], (0x40, 0x40, 0x40))
    k0.send(LIGHT_LEVEL, ALL, 0, 0)
    want("light: no such key", k0.status(LIGHT_KEY, 27, 1, 1, 1), VALUE)
    want("level: no such style", k0.status(LIGHT_LEVEL, ALL, 0, 4), VALUE)
    k0.send(LIGHT_RELEASE)
    want("released", k0.lights(), [None] * LEDS)

    # A press rule, read back from the live profile, which is then put back.
    rule = [26, 1, 255, 0, 128, 15, 0, 0]  # Enter flashes for 150 ms
    k0.ask(RULE, 7, *pack(rule))
    want("a rule is in the live profile", k0.get_profile(LIVE, info)[1][-8:], bytes(rule))
    want("rule: no such effect", k0.status(RULE, 7, *pack([26, 99, 0, 0, 0, 0, 0, 0])), VALUE)
    k0.put_profile(LIVE, live, info)
    want("the live profile ends as it began", k0.get_profile(LIVE, info)[1], live)
    want("and the state", k0.state(), before)

    print("%d failed" % len(failed) if failed else "all passed")
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("identify", "state", "watch", "dfu", "check"))
    parser.add_argument("--port", default="K0 Max", help="part of the MIDI port's name")
    parser.add_argument("--sim", metavar="PROGRAM", help="talk to the stand-in numpad instead")
    args = parser.parse_args()
    k0 = K0(Sim(args.sim) if args.sim else Usb(args.port))
    if args.command == "check":
        return check(k0)
    if args.command == "identify":
        print(k0.identify())
    if args.command == "state":
        print(k0.state())
    if args.command == "dfu":
        k0.ask(BOOT, *b"DFU")
        print("restarting into the bootloader")
    if args.command == "watch":
        print(k0.state())
        k0.ask(PUSH, 1)
        try:
            while True:
                got = k0.receive(1.0)
                if got and got[0] == STATE:
                    print(dict(zip(STATE_NAMES, got[1])))
        except KeyboardInterrupt:
            k0.ask(PUSH, 0)
    return 0


if __name__ == "__main__":
    sys.exit(main())
