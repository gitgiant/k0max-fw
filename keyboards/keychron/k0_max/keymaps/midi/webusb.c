/* WebUSB landing page: the numpad tells Chrome where its editor is, so Chrome offers to open it
 * when the numpad is plugged in. Nothing else of WebUSB is used: the editor talks MIDI.
 *
 * QMK has no place for this, so two of its functions are reached from here instead of changed:
 * get_usb_descriptor is wrapped by the linker (rules.mk), and the MIDI endpoint's unused
 * control-request hook answers the one request Chrome makes.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <string.h>

#include <hal.h>

#include "usb_descriptor.h"
#include "usb_driver.h"
#include "usb_endpoints.h"

// Without "https://": the scheme is a byte of its own.
#define LANDING_PAGE "gitgiant.github.io/k0max-fw/"

#define DTYPE_BOS 0x0F
#define WEBUSB_REQUEST 0x57 // our choice; the BOS descriptor tells Chrome
#define WEBUSB_GET_URL 2
#define LANDING_PAGE_INDEX 1
#define URL_HTTPS 1

static const uint8_t bos[] = {
    5,  DTYPE_BOS, 29, 0, 1, // BOS: 29 bytes in all, one capability
    24, 0x10,      5,  0,    // a platform capability: WebUSB, by its UUID
    0x38, 0xB6, 0x08, 0x34, 0xA9, 0x09, 0xA0, 0x47, 0x8B, 0xFD, 0xA0, 0x76, 0x88, 0x15, 0xB6, 0x65,
    0x00, 0x01,              // WebUSB 1.0
    WEBUSB_REQUEST, LANDING_PAGE_INDEX,
};

static const struct {
    uint8_t size, type, scheme;
    char    address[sizeof(LANDING_PAGE) - 1];
} url = {sizeof url, 3, URL_HTTPS, LANDING_PAGE};

extern usb_endpoint_in_t usb_endpoints_in[USB_ENDPOINT_IN_COUNT]; // usb_endpoints.c

uint16_t __real_get_usb_descriptor(const uint16_t wValue, const uint16_t wIndex, const uint16_t wLength, const void **const address);

uint16_t __wrap_get_usb_descriptor(const uint16_t wValue, const uint16_t wIndex, const uint16_t wLength, const void **const address) {
    if (wValue >> 8 == DTYPE_BOS) {
        *address = bos;
        return sizeof bos;
    }
    uint16_t size = __real_get_usb_descriptor(wValue, wIndex, wLength, address);
    if (wValue >> 8 == DTYPE_Device && size == sizeof(USB_Descriptor_Device_t)) {
        // A host asks for the BOS descriptor only of a device that says it is USB 2.1.
        static USB_Descriptor_Device_t device;
        memcpy(&device, *address, sizeof device);
        device.USBSpecification = 0x0210;
        *address                = &device;
    }
    return size;
}

// Vendor request, device to host, to the device: the URL of the landing page.
static bool webusb_request(USBDriver *usbp) {
    const uint8_t *setup = usbp->setup;
    if (setup[0] != 0xC0 || setup[1] != WEBUSB_REQUEST || setup[4] != WEBUSB_GET_URL || setup[2] != LANDING_PAGE_INDEX) return false;
    usbSetupTransfer(usbp, (uint8_t *)&url, sizeof url, NULL);
    return true;
}

// Before USB starts.
void keyboard_pre_init_user(void) {
    usb_endpoints_in[USB_ENDPOINT_IN_MIDI].usb_requests_cb = webusb_request;
}
