#include "draw.h"

#include <string.h>

#include "art.h"

// Eight pixels of a shade, by whether the screen column is odd, and by picture.
// Gray is a checkerboard that swaps its squares between the two pictures; light
// and dark are half of that.
static const uint8_t patterns[][2][2] = {
    [WHITE] = {{0x00, 0x00}, {0x00, 0x00}}, //
    [BLACK] = {{0xff, 0xff}, {0xff, 0xff}}, //
    [GRAY] = {{0xaa, 0x55}, {0x55, 0xaa}},  //
    [LIGHT] = {{0x55, 0x00}, {0x00, 0xaa}}, //
    [DARK] = {{0xaa, 0xff}, {0xff, 0x55}},
};

static inline void put(uint8_t *byte, const uint8_t *pattern, uint8_t bits) {
    byte[0] = (byte[0] & ~bits) | (pattern[0] & bits);
    byte[FB_SIZE] = (byte[FB_SIZE] & ~bits) | (pattern[1] & bits);
}

void clear(uint8_t *fb, enum shade shade) { memset(fb, shade == BLACK ? 0xff : 0, FB_BYTES); }

void set_px(uint8_t *fb, int x, int y, enum shade shade) {
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) {
        return;
    }
    int up = SCREEN_H - 1 - y;
    put(&fb[x * FB_STRIDE + up / 8], patterns[shade][x & 1], 0x80 >> up % 8);
}

void fill(uint8_t *fb, int x, int y, int w, int h, enum shade shade) {
    int right = x + w < SCREEN_W ? x + w : SCREEN_W;
    int from = SCREEN_H - y - h, to = SCREEN_H - 1 - y; // counted from the bottom

    from = from < 0 ? 0 : from;
    to = to >= SCREEN_H ? SCREEN_H - 1 : to;
    if (from > to) {
        return;
    }
    const uint8_t first = 0xff >> from % 8, last = 0xff << (7 - to % 8);
    const int bytes = to / 8 - from / 8;
    for (x = x < 0 ? 0 : x; x < right; x++) {
        const uint8_t *pattern = patterns[shade][x & 1];
        uint8_t *byte = &fb[x * FB_STRIDE + from / 8];
        if (!bytes) {
            put(byte, pattern, first & last);
            continue;
        }
        put(byte, pattern, first);
        for (int i = 1; i < bytes; i++) {
            put(byte + i, pattern, 0xff);
        }
        put(byte + bytes, pattern, last);
    }
}

void frame(uint8_t *fb, int x, int y, int w, int h, enum shade shade) {
    fill(fb, x, y, w, 1, shade);
    fill(fb, x, y + h - 1, w, 1, shade);
    fill(fb, x, y, 1, h, shade);
    fill(fb, x + w - 1, y, 1, h, shade);
}

// Text in 8x8 cells, stretched by sx and sy.
void text(uint8_t *fb, int x, int y, int sx, int sy, enum shade shade, const char *s) {
    for (; *s; s++, x += 8 * sx) {
        char c = (*s >= 'a' && *s <= 'z') ? *s - 'a' + 'A' : *s;
        const uint8_t *glyph = art_font[c & 0x7f];
        for (int j = 0; j < 8; j++) {
            for (int i = 0; i < 8; i++) {
                if (!(glyph[j] & (0x80 >> i))) {
                    continue;
                }
                if (sx == 1 && sy == 1) {
                    set_px(fb, x + i, y + j, shade);
                } else {
                    fill(fb, x + i * sx, y + j * sy, sx, sy, shade);
                }
            }
        }
    }
}

void text_center(uint8_t *fb, int y, int sx, int sy, enum shade shade, const char *s) {
    text(fb, (SCREEN_W - (int)strlen(s) * 8 * sx) / 2, y, sx, sy, shade, s);
}

void draw_sprite(uint8_t *fb, int x, int y, const struct sprite *s, bool grounded) {
    int left = x - s->w / 2, top = y - s->h + 2;

    for (int j = 0; j < s->h - grounded; j++) {
        uint32_t mask = s->mask[j], ink = s->ink[j], gray = s->gray[j];
        for (int i = 0; mask; i++, mask <<= 1, ink <<= 1, gray <<= 1) {
            if (mask >> 31) {
                set_px(fb, left + i, top + j, gray >> 31 ? GRAY : ink >> 31 ? BLACK : WHITE);
            }
        }
    }
}

void draw_trampoline(uint8_t *fb, int x, int y, int w, int low) {
    const int half = w / 2;

    for (int i = 0; i < w; i++) {
        int from = i < half ? i + 1 : w - i;
        int bend = low * from * (2 * half - from);
        int at = y + (bend + (bend > 0 ? 1 : -1) * half * half / 2) / (half * half);
        fill(fb, x + i, at - 1, 1, 4, WHITE);
        fill(fb, x + i, at, 1, 2, BLACK);
    }
}

int wobble(int frames) {
    static const int8_t bend[] = {0, -3, -2, 1, 2, 2, 0, -1, -1, 0, 1, 0, 0};
    return bend[frames];
}
