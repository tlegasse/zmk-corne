// Drawing code for both screens. Plain C with no Zephyr dependencies, so it
// can also be compiled on a computer to preview the result.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// The panel is 160x68 but mounted on its side: we draw in portrait.
#define SCREEN_W 68
#define SCREEN_H 160
#define FB_STRIDE (SCREEN_H / 8)
#define FB_SIZE (FB_STRIDE * SCREEN_W)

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
    uint8_t beat; // changes while typing; the party marches in place to it
};

struct chase_view {
    bool running;
    bool linked;    // connected to the left half
    uint32_t frame; // advances while running
};

// fb is 1 bit per pixel in the panel's native orientation; 1 = black.
void render_status(uint8_t *fb, const struct status_view *v);
void render_chase(uint8_t *fb, const struct chase_view *v);

// False while someone is on or above a trampoline, so the chase should run on
// for a moment instead of freezing in mid-air.
bool chase_can_stop(uint32_t frame);

// Convert to what the nice!view expects: leftmost pixel in bit 0, 1 = white.
void to_panel(const uint8_t *fb, uint8_t *panel);
