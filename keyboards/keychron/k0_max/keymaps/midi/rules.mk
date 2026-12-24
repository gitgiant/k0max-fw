VIA_ENABLE = yes
MIDI_ENABLE = yes
SRC += engine.c lights.c fxlights.c sysex.c webusb.c
# webusb.c adds to the USB descriptors QMK hands out.
EXTRALDFLAGS += -Wl,--wrap=get_usb_descriptor
# keymap.c keeps the colours the numpad's own lighting sends to the LEDs, to blend with.
EXTRALDFLAGS += -Wl,--wrap=snled27351_set_color -Wl,--wrap=snled27351_set_color_all
