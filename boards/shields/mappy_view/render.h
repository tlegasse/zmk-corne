// The left half's picture: Mappy's house at night, with the connections and
// batteries worked into it. Plain C with no Zephyr dependencies, so it can also
// be compiled on a computer to preview the result.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "draw.h"

#define STATUS_PROFILES 5
#define BATTERY_UNKNOWN 0xff

struct status_view {
    bool usb_output; // keystrokes currently go over USB
    uint8_t profile;
    bool bonded[STATUS_PROFILES];
    bool connected[STATUS_PROFILES];
    uint8_t battery_left;
    uint8_t battery_right; // or BATTERY_UNKNOWN when that half is not connected
    const char *layer;
};

// Advance by one frame, in which this many keys were pressed. With typing
// false, all comes to a halt; returns false once it has.
bool house_step(bool typing, int keys);

void house_draw(uint8_t *fb, const struct status_view *v);
