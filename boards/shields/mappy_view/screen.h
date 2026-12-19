#pragma once

#include "render.h"

// The bitmap shown on screen. Only touch it from the display work queue.
uint8_t *screen_fb(void);

// Push the bitmap to the panel. Works even while ZMK's display tick is
// stopped because the keyboard is idle.
void screen_show(void);

// Implemented by each half; called once the screen exists.
void screen_start(void);
