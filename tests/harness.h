/* What the checks share: a numpad made of memory, and a record of what it sent.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"

static char log_[16384];
static int  failed, checks;

void k0_port_note_on(uint8_t c, uint8_t n, uint8_t v) { sprintf(log_ + strlen(log_), "on %d %d %d;", c, n, v); }
void k0_port_note_off(uint8_t c, uint8_t n) { sprintf(log_ + strlen(log_), "off %d %d;", c, n); }
void k0_port_cc(uint8_t c, uint8_t n, uint8_t v) { sprintf(log_ + strlen(log_), "cc %d %d %d;", c, n, v); }
static uint8_t mode; // 0: controller, 1: number pad
void k0_port_numpad(void) {
    strcat(log_, "numpad;");
    mode = 1;
}
void    k0_port_controller(void) { mode = 0; }
void    k0_port_bootloader(void) { strcat(log_, "bootloader;"); }
void    k0_port_lights(bool on) { strcat(log_, on ? "lights on;" : "lights off;"); }
uint8_t k0_port_mode(void) { return mode; }
void k0_port_program(uint8_t c, uint8_t n) { sprintf(log_ + strlen(log_), "program %d %d;", c, n); }
void k0_port_transport(uint8_t what) { sprintf(log_ + strlen(log_), "transport %d;", what); }

// Storage that outlives k0_init, as the numpad's does a power cycle.
static uint8_t storage[K0_STORAGE_SIZE + K0_LIGHTS_STORAGE];
static int     storage_news, writes;
void k0_port_read(uint16_t offset, void *data, uint16_t size) {
    if (offset + size > sizeof storage) failed++, printf("FAIL read past the end of storage\n");
    else memcpy(data, storage + offset, size);
}
void k0_port_write(uint16_t offset, const void *data, uint16_t size) {
    writes++;
    if (offset + size > sizeof storage) failed++, printf("FAIL write past the end of storage\n");
    else memcpy(storage + offset, data, size);
}
void k0_port_storage_new(void) { storage_news++; }

// A numpad with nothing stored.
static inline void fresh(void) {
    memset(storage, 0xFF, sizeof storage);
    k0_init();
}

static inline void run(uint8_t type, uint8_t a) { k0_run((k0_action_t){type, 0, a, 0}); }

// Compares what was sent since the last check with want, and clears it.
static inline void sent(const char *what, const char *want) {
    checks++;
    if (strcmp(log_, want)) {
        failed++;
        printf("FAIL %s\n  want: %s\n  got:  %s\n", what, want, log_);
    }
    log_[0] = 0;
}

static inline void is(const char *what, long got, long want) {
    checks++;
    if (got != want) {
        failed++;
        printf("FAIL %s: want %ld, got %ld\n", what, want, got);
    }
}

static inline void tap(uint8_t slot, uint32_t at) {
    k0_key(slot, true, at);
    k0_key(slot, false, at + 20);
}
