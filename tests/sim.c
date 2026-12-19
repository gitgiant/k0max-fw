/* A numpad made of memory that speaks the SysEx protocol on its input and output, so host
 * programs (tools/k0.py, the editor) can be tried with no numpad: ./test.sh does.
 *
 * Each input line is a message in hex, answered by the messages it causes, one a line in hex,
 * then a line with a dot. "t <ms>" sets the clock instead.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "harness.h"
#include "lights.h"
#include "sysex.h"

void k0_port_sysex(const uint8_t *message, uint16_t size) {
    for (int i = 0; i < size; i++) printf(i ? " %02x" : "%02x", message[i]);
    printf("\n");
}
uint8_t k0_port_mode(void) { return 0; }

int main(void) {
    char     line[1024];
    uint32_t now = 0;
    fresh();
    k0_lights_reset();
    k0_sysex_init();
    while (fgets(line, sizeof line, stdin)) {
        if (line[0] == 't') {
            now = strtoul(line + 1, NULL, 10);
        } else {
            char *at = line, *next;
            for (unsigned long byte = strtoul(at, &next, 16); next != at; at = next, byte = strtoul(at, &next, 16)) k0_sysex_byte(byte, now);
        }
        k0_tick(now);
        k0_sysex_tick();
        log_[0] = 0;
        printf(".\n");
        fflush(stdout);
    }
    return 0;
}
