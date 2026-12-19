// Drawing basics shared by both halves.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "render.h"

void set_px(uint8_t *fb, int x, int y, bool black);
void fill(uint8_t *fb, int x, int y, int w, int h, bool black);
void frame(uint8_t *fb, int x, int y, int w, int h, bool black);
// Text in 8x8 cells, stretched by sx and sy.
void text(uint8_t *fb, int x, int y, int sx, int sy, bool black, const char *s);
void text_center(uint8_t *fb, int y, int sx, int sy, bool black, const char *s);
