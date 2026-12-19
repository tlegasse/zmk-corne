#include "draw.h"

#include <string.h>

#include "art.h"

void set_px(uint8_t *fb, int x, int y, bool black) {
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) {
        return;
    }
    // Rotate portrait to the panel's landscape orientation.
    int px = SCREEN_H - 1 - y;
    uint8_t bit = 0x80 >> (px % 8);
    uint8_t *byte = &fb[x * FB_STRIDE + px / 8];
    *byte = black ? (*byte | bit) : (*byte & ~bit);
}

void fill(uint8_t *fb, int x, int y, int w, int h, bool black) {
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) {
            set_px(fb, i, j, black);
        }
    }
}

void frame(uint8_t *fb, int x, int y, int w, int h, bool black) {
    fill(fb, x, y, w, 1, black);
    fill(fb, x, y + h - 1, w, 1, black);
    fill(fb, x, y, 1, h, black);
    fill(fb, x + w - 1, y, 1, h, black);
}

// Text in 8x8 cells, stretched by sx and sy.
void text(uint8_t *fb, int x, int y, int sx, int sy, bool black, const char *s) {
    for (; *s; s++, x += 8 * sx) {
        char c = (*s >= 'a' && *s <= 'z') ? *s - 'a' + 'A' : *s;
        const uint8_t *glyph = art_font[c & 0x7f];
        for (int j = 0; j < 8; j++) {
            for (int i = 0; i < 8; i++) {
                if (glyph[j] & (0x80 >> i)) {
                    fill(fb, x + i * sx, y + j * sy, sx, sy, black);
                }
            }
        }
    }
}

void text_center(uint8_t *fb, int y, int sx, int sy, bool black, const char *s) {
    text(fb, (SCREEN_W - (int)strlen(s) * 8 * sx) / 2, y, sx, sy, black, s);
}

void to_panel(const uint8_t *fb, uint8_t *panel) {
    for (int i = 0; i < FB_SIZE; i++) {
        uint8_t b = fb[i];
        b = (b & 0xf0) >> 4 | (b & 0x0f) << 4;
        b = (b & 0xcc) >> 2 | (b & 0x33) << 2;
        b = (b & 0xaa) >> 1 | (b & 0x55) << 1;
        panel[i] = ~b;
    }
}
