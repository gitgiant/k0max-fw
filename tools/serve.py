#!/usr/bin/env python3
"""Serves the editor on this computer, with a numpad made of memory behind it.

  tools/serve.py [PORT]     then open http://localhost:8137/?sim (no numpad needed),
                            or http://localhost:8137/ to use a real one

The stand-in numpad is tests/sim.c, built here with the C compiler; it forgets everything when
this stops. Needs nothing but Python 3.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import functools
import http.server
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KEYMAP = os.path.join(ROOT, "keyboards/keychron/k0_max/keymaps/midi")


def build():
    out = os.path.join(tempfile.gettempdir(), "k0_sim")
    sources = [os.path.join(ROOT, "tests/sim.c")] + [os.path.join(KEYMAP, f) for f in ("engine.c", "lights.c", "sysex.c")]
    subprocess.run(["cc", "-std=c11", "-Wno-deprecated-declarations", "-I", KEYMAP, "-o", out] + sources, check=True)
    return out


class Handler(http.server.SimpleHTTPRequestHandler):
    sim = None

    def do_POST(self):
        """Each line of the body goes to the numpad; the answer is the lines it sends back."""
        if self.path.split("?")[0] != "/sim":
            return self.send_error(404)
        answer = []
        for line in self.rfile.read(int(self.headers.get("Content-Length", 0))).decode().split("\n"):
            self.sim.stdin.write(line.strip() + "\n")
            self.sim.stdin.flush()
            while (got := self.sim.stdout.readline().strip()) != ".":
                answer.append(got)
        body = "\n".join(answer).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8137
    Handler.sim = subprocess.Popen([build()], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    handler = functools.partial(Handler, directory=os.path.join(ROOT, "editor"))
    print("The editor, with a numpad made of memory: http://localhost:%d/?sim" % port)
    print("The editor, for a real numpad:             http://localhost:%d/" % port)
    try:
        http.server.HTTPServer(("127.0.0.1", port), handler).serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
