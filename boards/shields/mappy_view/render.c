#include "render.h"
#include "art.h"

#include <stdio.h>
#include <string.h>

static void set_px(uint8_t *fb, int x, int y, bool black) {
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) {
        return;
    }
    // Rotate portrait to the panel's landscape orientation.
    int px = SCREEN_H - 1 - y;
    uint8_t bit = 0x80 >> (px % 8);
    uint8_t *byte = &fb[x * FB_STRIDE + px / 8];
    *byte = black ? (*byte | bit) : (*byte & ~bit);
}

static void fill(uint8_t *fb, int x, int y, int w, int h, bool black) {
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) {
            set_px(fb, i, j, black);
        }
    }
}

static void frame(uint8_t *fb, int x, int y, int w, int h) {
    fill(fb, x, y, w, h, true);
    fill(fb, x + 1, y + 1, w - 2, h - 2, false);
}

// Text in 8x8 cells, stretched by sx and sy.
static void text(uint8_t *fb, int x, int y, int sx, int sy, bool black, const char *s) {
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

static void text_center(uint8_t *fb, int y, int sx, int sy, bool black, const char *s) {
    text(fb, (SCREEN_W - (int)strlen(s) * 8 * sx) / 2, y, sx, sy, black, s);
}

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

static void picture(uint8_t *fb, int x, int y, const struct art *art) {
    blit(fb, x, y, art->ink, art->mask, ART_SIZE, ART_STRIDE);
}

static void icon(uint8_t *fb, int x, int y, const struct icon *icon) {
    blit(fb, x, y, icon->ink, icon->mask, ICON_SIZE, ICON_STRIDE);
}

// ---------------------------------------------------------------- Left half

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
static const char *const star[] = {
    "...#...", //
    "..###..", //
    "#######", //
    ".#####.", //
    "..###..", //
    ".##.##.", //
    ".#...#.", //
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

static void doodle(uint8_t *fb, int x, int y, const char *const *rows) {
    for (int j = 0; rows[j]; j++) {
        for (int i = 0; rows[j][i]; i++) {
            if (rows[j][i] == '#') {
                set_px(fb, x + i, y + j, true);
            }
        }
    }
}

// A menu window: heavy rounded border, thin line inside it, and a title set
// into the top edge.
static void window(uint8_t *fb, int y, int h, const char *title) {
    const int w = SCREEN_W;
    fill(fb, 2, y, w - 4, h, true);
    fill(fb, 1, y + 1, w - 2, h - 2, true);
    fill(fb, 0, y + 2, w, h - 4, true);
    fill(fb, 2, y + 2, w - 4, h - 4, false);
    frame(fb, 3, y + 3, w - 6, h - 6);
    // Round the inner line too.
    for (int i = 0; i < 4; i++) {
        set_px(fb, i & 1 ? w - 4 : 3, i & 2 ? y + h - 4 : y + 3, false);
        set_px(fb, i & 1 ? w - 3 : 2, i & 2 ? y + h - 3 : y + 2, true);
    }

    int tw = (int)strlen(title) * 8;
    fill(fb, (w - tw) / 2 - 2, y - 1, tw + 3, 8, false);
    text_center(fb, y - 1, 1, 1, true, title);
}

// Outlined letters with a drop shadow, like a title screen.
static void logo(uint8_t *fb, int y, const char *s) {
    int x = (SCREEN_W - (int)strlen(s) * 10) / 2 + 1;
    for (; *s; s++, x += 10) {
        char c[2] = {*s, 0};
        for (int d = -1; d <= 1; d++) {
            for (int e = -1; e <= 1; e++) {
                text(fb, x + d, y + e, 1, 2, true, c);
            }
        }
        text(fb, x + 1, y + 2, 1, 2, true, c);
        text(fb, x, y, 1, 2, false, c);
    }
}

// One party member: portrait, name and battery as hearts.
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
    icon(fb, 4, y, &who[beat & 1]);
    text(fb, 23, y, 1, 1, true, line);

    // Five hearts, ten halves.
    int halves = level == BATTERY_UNKNOWN ? 0 : (level + 5) / 10;
    for (int i = 0; i < 5; i++) {
        doodle(fb, 23 + i * 8, y + 10,
               halves >= 2 * i + 2   ? heart_full
               : halves == 2 * i + 1 ? heart_half
                                     : heart_empty);
    }
}

void render_status(uint8_t *fb, const struct status_view *v) {
    uint8_t p = v->profile < STATUS_PROFILES ? v->profile : 0;

    memset(fb, 0, FB_SIZE);

    doodle(fb, 0, 7, star);
    doodle(fb, SCREEN_W - 7, 7, star);
    logo(fb, 2, "CORNE");

    // A menu of places to type to, with the hand on the current one: USB if
    // plugged in, otherwise a Bluetooth slot, which is drawn twice as tall.
    window(fb, 25, 68, "LINK");
    int y = 35;
    if (v->usb_output) {
        doodle(fb, 6, y - 1, hand);
        text(fb, 21, y, 1, 1, true, "USB");
        doodle(fb, 53, y + 1, bars);
        y += 9;
    }
    for (int i = 0; i < STATUS_PROFILES; i++) {
        char digit[2] = {'1' + i, 0}; // numbered like the keys that select them
        const char *state = v->connected[i] ? "ON" : v->bonded[i] ? "OFF" : i == p ? "PAIR" : "...";
        int tall = i == p && !v->usb_output ? 2 : 1;

        if (tall == 2) {
            doodle(fb, 6, y + 3, hand);
            if (v->connected[i]) {
                doodle(fb, 53, y + 8, bars);
            }
        } else if (i == p) {
            doodle(fb, 13, y + 1, arrow_right);
        }
        text(fb, 19, y, 1, tall, true, digit);
        text(fb, 32, y, 1, tall, true, state);
        y += tall * 8 + 1;
    }

    window(fb, 98, 49, "POWER");
    member(fb, 107, icon_mappy, 'L', v->battery_left, v->beat);
    member(fb, 125, icon_cat, 'R', v->battery_right, v->beat + 1);

    char layer[9] = "";
    snprintf(layer, sizeof(layer), "%s", v->layer ? v->layer : "");
    text_center(fb, 151, 1, 1, true, layer);
    if (strlen(layer) <= 6) {
        doodle(fb, 1, 152, arrow_left);
        doodle(fb, SCREEN_W - 5, 152, arrow_right);
    }
}

// --------------------------------------------------------------- Right half

#define STEP 2   // pixels scrolled per frame
#define LOOP 480 // the level repeats after this many pixels; multiple of 16

// The three tracks, by the y of their floor.
#define TOP_FLOOR 36
#define MIDDLE_FLOOR 108
#define BOTTOM_FLOOR 151

#define GOODS ((int)(sizeof(art_goods) / sizeof(art_goods[0])))

// Trampolines replace part of the middle floor, and the top floor is open
// above them so there is room to jump. Windows go where there is a floor.
static const int16_t trampolines[] = {110, 310};
static const int16_t windows[] = {175, 385, 465};
#define WINDOWS ((int)(sizeof(windows) / sizeof(windows[0])))
#define OPENING_LEFT 62  // how far the opening reaches left of the trampoline
#define OPENING_W 98
#define TRAMPOLINES ((int)(sizeof(trampolines) / sizeof(trampolines[0])))
#define TRAMP_W 40
#define TRAMP_SAG 8
#define JUMP_HEIGHT 72
#define JUMP_FROM (TRAMP_W / 2) // launch from the middle...
#define JUMP_TO 92              // ...and land this far past the near edge

#define HALF (ART_SIZE / 2)
#define CAT_IDLE_X 34

// Screen x of something at level position pos. They run left, so the level
// moves right. Nothing is more than 100 pixels wide, hence the 100.
static int level_x(int pos, uint32_t frame_no) {
    return (int)((pos + 100 + (frame_no % LOOP) * STEP) % LOOP) - 100;
}

// The cat gains on Mappy, then falls back.
static int cat_x(uint32_t frame_no) {
    static const int8_t gap[16] = {0, 1, 2, 3, 5, 7, 9, 10, 10, 9, 7, 5, 3, 2, 1, 0};
    return 33 + gap[(frame_no / 6) % 16];
}

// How far a runner centered at x is past the near (right) edge of trampoline
// i. Negative means not there yet.
static int past_edge(int i, int x, uint32_t frame_no) {
    return level_x(trampolines[i], frame_no) + TRAMP_W - x;
}

// Vertical offset of a runner: positive = sunk into a trampoline, negative =
// in the air.
static int bounce(int x, uint32_t frame_no) {
    for (int i = 0; i < TRAMPOLINES; i++) {
        int s = past_edge(i, x, frame_no);
        if (s >= 0 && s < JUMP_FROM) {
            return TRAMP_SAG * s / JUMP_FROM;
        }
        if (s >= JUMP_FROM && s < JUMP_TO) {
            int t = s - JUMP_FROM, len = JUMP_TO - JUMP_FROM;
            return TRAMP_SAG * (len - t) / len - 4 * JUMP_HEIGHT * t * (len - t) / (len * len);
        }
    }
    return 0;
}

static bool clear_of_trampolines(int x, uint32_t frame_no) {
    for (int i = 0; i < TRAMPOLINES; i++) {
        int s = past_edge(i, x, frame_no);
        if (s > -HALF && s < JUMP_TO) {
            return false;
        }
    }
    return true;
}

bool chase_can_stop(uint32_t frame_no) {
    return clear_of_trampolines(HALF, frame_no) &&
           clear_of_trampolines(cat_x(frame_no) + HALF, frame_no) &&
           clear_of_trampolines(CAT_IDLE_X + HALF, frame_no);
}

// A floor: solid line, then a gray band that scrolls with the level.
static void floor_slab(uint8_t *fb, int y, int scroll) {
    fill(fb, 0, y, SCREEN_W, 2, true);
    for (int x = 0; x < SCREEN_W; x++) {
        bool joint = ((x - scroll) & 15) == 0;
        for (int j = 2; j < 6; j++) {
            set_px(fb, x, y + j, joint || ((x - scroll + j) & 1));
        }
    }
    fill(fb, 0, y + 6, SCREEN_W, 1, true);
}

static void trampoline(uint8_t *fb, int i, const struct chase_view *v) {
    int x0 = level_x(trampolines[i], v->frame);
    int low_x = TRAMP_W / 2, low = 1; // lowest point of the mat

    // Sag under whoever is on it, then wobble after they have left.
    const int runners[] = {HALF, cat_x(v->frame) + HALF};
    for (int r = 0; r < 2; r++) {
        int s = past_edge(i, runners[r], v->frame);
        if (s >= 0 && s < JUMP_FROM) {
            low_x = TRAMP_W - s;
            low = 1 + TRAMP_SAG * s / JUMP_FROM;
            break;
        }
        if (s >= JUMP_FROM && s < JUMP_FROM + 20) {
            static const int8_t wobble[5] = {-3, 3, -2, 2, 0};
            low = 1 + wobble[(s - JUMP_FROM) / 4];
        }
    }

    fill(fb, x0, MIDDLE_FLOOR, TRAMP_W, 7, false);
    fill(fb, x0 - 2, MIDDLE_FLOOR - 1, 3, 9, true);
    fill(fb, x0 + TRAMP_W - 1, MIDDLE_FLOOR - 1, 3, 9, true);
    for (int x = 1; x < TRAMP_W; x++) {
        int reach = x <= low_x ? low_x : TRAMP_W - low_x;
        int from = x <= low_x ? x : TRAMP_W - x;
        int dy = reach ? low * from * (2 * reach - from) / (reach * reach) : 0;
        fill(fb, x0 + x, MIDDLE_FLOOR + dy, 1, 2, true);
    }
}

static void runner(uint8_t *fb, int x, const struct art *run, const struct art *jump,
                   uint32_t frame_no) {
    int dy = bounce(x + HALF, frame_no);
    picture(fb, x, MIDDLE_FLOOR - ART_SIZE + 1 + dy, dy < 0 ? jump : run);
}

void render_chase(uint8_t *fb, const struct chase_view *v) {
    memset(fb, 0, FB_SIZE);

    for (int i = 0; i < WINDOWS; i++) {
        picture(fb, level_x(windows[i], v->frame), 1, &art_window[0]);
    }
    for (int i = 0; i < GOODS; i++) {
        picture(fb, level_x(10 + i * (LOOP / GOODS), v->frame), BOTTOM_FLOOR - ART_SIZE + 1,
                &art_goods[i]);
    }

    int scroll = (int)(v->frame % LOOP) * STEP % LOOP;
    floor_slab(fb, TOP_FLOOR, scroll);
    floor_slab(fb, MIDDLE_FLOOR, scroll);
    floor_slab(fb, BOTTOM_FLOOR, scroll);
    for (int i = 0; i < TRAMPOLINES; i++) {
        int x = level_x(trampolines[i] - OPENING_LEFT, v->frame);
        fill(fb, x, TOP_FLOOR, OPENING_W, 7, false);
        fill(fb, x - 1, TOP_FLOOR, 1, 7, true);
        fill(fb, x + OPENING_W, TOP_FLOOR, 1, 7, true);
        trampoline(fb, i, v);
    }

    if (!v->linked) {
        text_center(fb, 48, 1, 1, true, "NO LINK");
    }

    if (v->running) {
        runner(fb, cat_x(v->frame), &art_cat_run[(v->frame / 3 + 1) % 4], &art_cat_jump[0], v->frame);
        runner(fb, 0, &art_mappy_run[v->frame / 3 % 4], &art_mappy_jump[0], v->frame);
    } else {
        picture(fb, CAT_IDLE_X, MIDDLE_FLOOR - ART_SIZE + 1, &art_cat_idle[0]);
        picture(fb, 0, MIDDLE_FLOOR - ART_SIZE + 1, &art_mappy_idle[0]);
    }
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
