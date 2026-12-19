// What the two halves share: showing pictures, and animating while you type.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "draw.h"

// Someone typed: animate until a while after the last time this was
// called. Safe to call from anywhere.
void screen_wake(void);

// Something to show has changed. Safe to call from anywhere.
void screen_redraw(void);

// ------- Implemented by each half; called from the display work queue only

// How long to keep moving after the last key press. Costs battery.
extern const uint32_t screen_keep_moving_ms;

// Called once, before anything else.
void screen_start(void);

// Advance the animation by one frame, 30 times a second. With typing false,
// bring it to an end; returns false once there is nothing left to move.
bool screen_step(bool typing);

void screen_draw(uint8_t *fb);
