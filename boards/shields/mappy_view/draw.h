// Drawing basics shared by both halves. Plain C with no Zephyr dependencies, so
// it can also be compiled on a computer to preview the result.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// The panel is 160x68 but mounted on its side: we draw in portrait.
#define SCREEN_W 68
#define SCREEN_H 160
#define FB_STRIDE (SCREEN_H / 8)
#define FB_SIZE (FB_STRIDE * SCREEN_W)

// The panel only knows black and white. A picture (fb) is therefore two in a
// row, FB_SIZE bytes each, that screen.c shows in turn: what is black in only
// one of them looks gray. One bit per pixel, a screen column after another,
// bottom pixel first; 1 = black.
#define FB_BYTES (2 * FB_SIZE)

// The first two can be given as a bool, "black".
enum shade { WHITE, BLACK, GRAY, LIGHT, DARK };

// One character's pose
struct sprite {
    uint8_t w, h;
    // One word per row, leftmost pixel in bit 31
    const uint32_t *ink, *gray, *mask;
};

void clear(uint8_t *fb, enum shade shade); // WHITE or BLACK
void set_px(uint8_t *fb, int x, int y, enum shade shade);
void fill(uint8_t *fb, int x, int y, int w, int h, enum shade shade);
void frame(uint8_t *fb, int x, int y, int w, int h, enum shade shade);
// Text in 8x8 cells, stretched by sx and sy.
void text(uint8_t *fb, int x, int y, int sx, int sy, enum shade shade, const char *s);
void text_center(uint8_t *fb, int y, int sx, int sy, enum shade shade, const char *s);
// (x, y): the middle of the bottom edge, not counting the sprite's rim. The
// rim is left out below the feet of someone standing on a floor.
void draw_sprite(uint8_t *fb, int x, int y, const struct sprite *s, bool grounded);
// A trampoline, its middle pressed down by low pixels
void draw_trampoline(uint8_t *fb, int x, int y, int w, int low);

// How far a trampoline bends, this many frames after someone left it
#define WOBBLE_FRAMES 12
int wobble(int frames);
