// The left half's menu.
#include "render.h"

#include <stdio.h>
#include <string.h>

#include "art.h"
#include "draw.h"

static void blit(uint8_t *fb, int x, int y, const uint8_t *ink, const uint8_t *mask, int size,
                 int stride) {
    for (int j = 0; j < size; j++) {
        for (int i = 0; i < size; i++) {
            int at = j * stride + i / 8;
            uint8_t bit = 0x80 >> (i % 8);
            if (mask[at] & bit) {
                set_px(fb, x + i, y + j, ink[at] & bit);
            }
        }
    }
}

static void icon(uint8_t *fb, int x, int y, const struct icon *icon) {
    blit(fb, x, y, icon->ink, icon->mask, ICON_SIZE, ICON_STRIDE);
}

// The outline of an icon, filled with white.
static void stencil(uint8_t *fb, int x, int y, const struct icon *icon) {
    static const uint8_t white[ICON_STRIDE * ICON_SIZE];
    blit(fb, x, y, white, icon->mask, ICON_SIZE, ICON_STRIDE);
}

// Small hand-drawn pictures, '#' = black.
static const char *const hand[] = {
    "..###.......", //
    ".#...#######", //
    "#..........#", //
    "#....#######", //
    "#......#....", //
    "#....##.....", //
    "#......#....", //
    ".#...##.....", //
    "..###.......", //
    0};
static const char *const heart_full[] = {
    ".##.##.", //
    "#..####", //
    "#.#####", //
    "#######", //
    ".#####.", //
    "..###..", //
    "...#...", //
    0};
static const char *const heart_half[] = {
    ".##.##.", //
    "####..#", //
    "####..#", //
    "####..#", //
    ".###.#.", //
    "..###..", //
    "...#...", //
    0};
static const char *const heart_empty[] = {
    ".##.##.", //
    "#..#..#", //
    "#.....#", //
    "#.....#", //
    ".#...#.", //
    "..#.#..", //
    "...#...", //
    0};
static const char *const bars[] = {
    "......##", //
    "......##", //
    "...##.##", //
    "...##.##", //
    "##.##.##", //
    "##.##.##", //
    0};
static const char *const arrow_right[] = {
    "#...", //
    "###.", //
    "####", //
    "###.", //
    "#...", //
    0};
static const char *const arrow_left[] = {
    "...#", //
    ".###", //
    "####", //
    ".###", //
    "...#", //
    0};

static void doodle(uint8_t *fb, int x, int y, bool black, const char *const *rows) {
    for (int j = 0; rows[j]; j++) {
        for (int i = 0; rows[j][i]; i++) {
            if (rows[j][i] == '#') {
                set_px(fb, x + i, y + j, black);
            }
        }
    }
}

// A menu window on the black screen, with its title set into the top edge:
// either a white plaque, or just a white border.
static void window(uint8_t *fb, int y, int h, bool plaque, const char *title) {
    const int w = SCREEN_W;
    for (int i = 0; i < 3; i++) { // rounded corners
        fill(fb, 2 - i, y + i, w - 4 + 2 * i, h - 2 * i, false);
    }
    if (!plaque) {
        fill(fb, 2, y + 2, w - 4, h - 4, true);
    }
    frame(fb, 3, y + 3, w - 6, h - 6, plaque);
    for (int i = 0; i < 4; i++) { // round the inner line too
        set_px(fb, i & 1 ? w - 4 : 3, i & 2 ? y + h - 4 : y + 3, !plaque);
        set_px(fb, i & 1 ? w - 5 : 4, i & 2 ? y + h - 5 : y + 4, plaque);
    }

    int tw = (int)strlen(title) * 8;
    fill(fb, (w - tw) / 2 - 2, y - 1, tw + 3, 8, true);
    text_center(fb, y - 1, 1, 1, false, title);
}

// One party member, white on black: portrait, name and battery as hearts.
static void member(uint8_t *fb, int y, const struct icon *who, char name, uint8_t level,
                   uint8_t beat) {
    char line[8];

    if (level > 100 && level != BATTERY_UNKNOWN) {
        level = 100;
    }
    if (level == BATTERY_UNKNOWN) {
        snprintf(line, sizeof(line), "%c  --", name);
    } else {
        snprintf(line, sizeof(line), "%c %3u", name, level);
    }
    for (int i = 0; i < 4; i++) { // white rim
        stencil(fb, 4 + (i == 0) - (i == 1), y + (i == 2) - (i == 3), &who[beat & 1]);
    }
    icon(fb, 4, y, &who[beat & 1]);
    text(fb, 23, y, 1, 1, false, line);

    // Five hearts, ten halves.
    int halves = level == BATTERY_UNKNOWN ? 0 : (level + 5) / 10;
    for (int i = 0; i < 5; i++) {
        doodle(fb, 23 + i * 8, y + 10, false,
               halves >= 2 * i + 2   ? heart_full
               : halves == 2 * i + 1 ? heart_half
                                     : heart_empty);
    }
}

void render_status(uint8_t *fb, const struct status_view *v) {
    uint8_t p = v->profile < STATUS_PROFILES ? v->profile : 0;

    memset(fb, 0xff, FB_SIZE);

    // A menu of places to type to, with the hand on the current one: USB if
    // plugged in, otherwise a Bluetooth slot, which is drawn twice as tall.
    window(fb, 4, 80, true, "LINK");
    int y = 16;
    const int space = 3;
    if (v->usb_output) {
        doodle(fb, 6, y - 1, true, hand);
        text(fb, 21, y, 1, 1, true, "USB");
        doodle(fb, 53, y + 1, true, bars);
        y += 8 + space;
    }
    for (int i = 0; i < STATUS_PROFILES; i++) {
        char digit[2] = {'1' + i, 0}; // numbered like the keys that select them
        const char *state = v->connected[i] ? "ON" : v->bonded[i] ? "OFF" : i == p ? "PAIR" : "...";
        int tall = i == p && !v->usb_output ? 2 : 1;

        if (tall == 2) {
            doodle(fb, 6, y + 3, true, hand);
            if (v->connected[i]) {
                doodle(fb, 53, y + 8, true, bars);
            }
        } else if (i == p) {
            doodle(fb, 13, y + 1, true, arrow_right);
        }
        text(fb, 19, y, 1, tall, true, digit);
        text(fb, 32, y, 1, tall, true, state);
        y += tall * 8 + space;
    }

    window(fb, 91, 52, false, "POWER");
    member(fb, 100, icon_mappy, 'L', v->battery_left, v->beat);
    member(fb, 120, icon_cat, 'R', v->battery_right, v->beat + 1);

    char layer[9] = "";
    snprintf(layer, sizeof(layer), "%s", v->layer ? v->layer : "");
    text_center(fb, 149, 1, 1, false, layer);
    if (strlen(layer) <= 6) {
        doodle(fb, 1, 150, false, arrow_left);
        doodle(fb, SCREEN_W - 5, 150, false, arrow_right);
    }
}
