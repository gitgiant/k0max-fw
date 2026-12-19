VIA_ENABLE = yes
MIDI_ENABLE = yes
SRC += engine.c lights.c sysex.c webusb.c
# webusb.c adds to the USB descriptors QMK hands out.
EXTRALDFLAGS += -Wl,--wrap=get_usb_descriptor
