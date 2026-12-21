/* K0 Max SysEx protocol: a host identifies the numpad, follows its state, edits profiles, draws
 * on its lights and runs its actions. The messages are set out in docs/PROTOCOL.md.
 *
 * Plain C with no QMK in it, as engine.c. Nothing here runs on a key press.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define K0_SYSEX_ID 0x7D // the ID kept for non-commercial use
#define K0_PROTOCOL 1
#define K0_FIRMWARE_MAJOR 0
#define K0_FIRMWARE_MINOR 9

// A message is F0 7D <protocol> <command> <payload> F7. Replies carry the command's own number.
enum k0_command {
    CMD_IDENTIFY = 0x01,
    CMD_STATE    = 0x02, // also sent unasked when the state changes, once CMD_PUSH turned that on
    CMD_PUSH     = 0x03,

    // Profiles pass through a buffer the size of one: load or write it, then read or commit it.
    CMD_LOAD    = 0x10,
    CMD_READ    = 0x11,
    CMD_WRITE   = 0x12,
    CMD_COMMIT  = 0x13,
    CMD_SAVE    = 0x14,
    CMD_FACTORY = 0x15,
    CMD_TABLES  = 0x18,
    CMD_SCALE   = 0x19,
    CMD_CHORD   = 0x1A,

    // Lights: answered only when something is wrong with them.
    CMD_LIGHT_KEY         = 0x20,
    CMD_LIGHT_FRAME       = 0x21,
    CMD_LIGHT_TRANSPARENT = 0x22,
    CMD_LIGHT_RELEASE     = 0x23,
    CMD_LIGHT_LEVEL       = 0x24,
    CMD_LIGHTS            = 0x25,
    CMD_RULE              = 0x26,

    CMD_SELECT = 0x30,
    CMD_ACTION = 0x31,
    CMD_PRESS  = 0x32, // a key goes down or up, as under a finger
    CMD_BOOT   = 0x33, // "DFU": restarts into the bootloader, for flashing
    // Host mode (firmware 0.9 on): sent by the numpad, never answered.
    CMD_KEY  = 0x34, // <slot> <1 down, 0 up>
    CMD_KNOB = 0x35, // <1 clockwise, 0 the other way>

    CMD_ACK = 0x7F, // <command> <enum k0_status>
};

enum k0_status { ST_OK, ST_UNKNOWN, ST_LENGTH, ST_VALUE, ST_CHECKSUM, ST_PROTOCOL };

enum k0_select { SEL_PROFILE, SEL_LAYOUT, SEL_SCALE, SEL_ROOT, SEL_OCTAVE, SEL_CHANNEL, SEL_MODE, K0_SELECTS };
#define K0_SEL_DOWN 0x7E
#define K0_SEL_UP 0x7F

#define K0_LIVE 0x7F  // the live profile, where a command takes a profile's number
#define K0_CHUNK 56   // most profile bytes in one CMD_READ or CMD_WRITE (64 on the wire)
#define K0_FRAME 96   // the longest message taken or sent, F0 and F7 included

// Forgets any message half received and turns the state reports off.
void k0_sysex_init(void);

// One byte of an incoming SysEx message, F0 and F7 included. Messages that are not ours are ignored.
void k0_sysex_byte(uint8_t byte, uint32_t now);

// Call often: reports a change of state to a host that asked for that.
void k0_sysex_tick(void);
// Host mode: no notes; every key and knob click goes to the host (CMD_KEY, CMD_KNOB), which draws
// the lights. Off at power-on. Turning it on lets go of held keys and leaves the number pad;
// turning it off gives the lights back.
#define K0_MODE_HOST 2
bool k0_host(void);
void k0_set_host(bool on);
void k0_host_key(uint8_t slot, bool pressed);
void k0_host_knob(bool clockwise);

// Provided by the firmware (or the test).
void    k0_port_sysex(const uint8_t *message, uint16_t size); // sends a whole message, F0 to F7
uint8_t k0_port_mode(void);                                   // 0: controller, 1: number pad
void    k0_port_bootloader(void);                             // restarts into the bootloader, once the answer has gone out
void    k0_port_controller(void);                             // back from the number pad to the controller
