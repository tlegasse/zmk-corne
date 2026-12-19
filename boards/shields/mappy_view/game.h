// The right half's game: Mappy runs through the stages of Mappy-Land with the
// cats behind him. Plain C with no Zephyr dependencies, so it can also be
// compiled on a computer to preview the result.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Call once before anything else. The seed picks the stage to start in.
void game_init(uint32_t seed);

// Stir the dice, so no two runs are the same.
void game_seed(uint32_t seed);

// Advance by one frame. With run false everyone finishes what they are doing
// (bounces, changing stage) and then stands still.
void game_step(bool run);

// True once everyone stands still, so nothing needs redrawing.
bool game_resting(void);

// fb: see draw.h. linked: connected to the left half.
void game_draw(uint8_t *fb, bool linked);
