// The left half's picture.
#include "render.h"

#include <stdio.h>
#include <string.h>

#include "art.h"
#include "cast.h"
#include "draw.h"

// From top to bottom
#define ROOF_TOP 3
#define SIGN_Y 27   // the sign with the layer's name, and the awning below it
#define FLOOR_1 82  // Mappy's bedroom: the connection in use
#define FLOOR_2 109 // the hallway: a door for each Bluetooth slot
#define LARDER_L 118 // the cellar: the batteries
#define LARDER_R 140
#define FLOOR_H 6

#define PUFFS 4
#define CAT_EVERY 200 // steps between visits
#define POP_FRAMES 8

enum cat { AWAY, SNEAKING, LOOKING, BLASTED };

static struct {
    uint32_t frame;
    bool moving; // while you type; otherwise it is a still picture
    struct puff {
        int8_t x, y, t;
    } puffs[PUFFS]; // of hearts, from the chimney
    enum cat cat;
    int16_t cat_x, cat_t, wave_x;
    int8_t door; // the one that blasts, or -1
    const char *layer;
    uint8_t letters; // of the layer's name on the sign so far
    uint8_t sign;
    uint8_t news;    // frames left of a fresh speech bubble
    int8_t slot;
    bool on;
} h;

static int door_x(int slot) { return 2 + slot * 13; }

static void step_puffs(int keys) {
    for (int i = 0; i < PUFFS; i++) {
        struct puff *p = &h.puffs[i];
        if (p->t && h.frame % 2) {
            p->y--;
            p->t = p->y < -7 ? 0 : p->t + 1;
        }
    }
    static int wait;
    wait -= wait > 0;
    for (int i = 0; keys && !wait && i < PUFFS; i++) {
        if (!h.puffs[i].t) {
            h.puffs[i] = (struct puff){.x = 11, .y = 8, .t = 1};
            wait = 10;
        }
    }
}

// A cat tries to sneak past the doors. The connected one is a power door, like
// in the arcade: it blows him right back out.
static void step_cat(void) {
    if (h.cat == BLASTED) {
        return;
    }
    h.cat_t++;
    switch (h.cat) {
    case AWAY:
        if (h.cat_t > CAT_EVERY) {
            h.cat = SNEAKING;
            h.cat_x = -12;
        }
        break;
    case SNEAKING:
        h.cat_x += h.cat_t % 2;
        if (h.door >= 0 && h.cat_x >= door_x(h.door) + 16) {
            h.cat = BLASTED;
            h.cat_t = 0;
            h.wave_x = door_x(h.door) + 8;
        } else if (h.door < 0 && h.cat_x == 34) {
            h.cat = LOOKING;
            h.cat_t = 0;
        } else if (h.cat_x > SCREEN_W + 12) {
            h.cat = AWAY;
            h.cat_t = 0;
        }
        break;
    default: // all clear?
        if (h.cat_t > 45) {
            h.cat = SNEAKING;
            h.cat_x++;
        }
        break;
    }
}

// Every frame, so that it is smooth
static void step_blast(void) {
    h.cat_t++;
    h.wave_x++;
    h.cat_x += h.cat_t > 10;
    if (h.cat_x > SCREEN_W + 12 && h.wave_x > SCREEN_W + 16) {
        h.cat = AWAY;
        h.cat_t = 0;
    }
}

bool house_step(bool typing, int keys) {
    static int pace, unseen;

    h.moving = true;
    // News goes up right away; everything else takes it easy, at 3 steps in 10
    // frames.
    h.letters += h.letters < 8 && ++h.sign % 2;
    h.news -= h.news > 0;
    unseen += keys;
    if (h.cat == BLASTED) {
        step_blast();
    }
    pace += 3;
    if (pace >= 10) {
        pace -= 10;
        h.frame++;
        step_puffs(unseen);
        step_cat();
        unseen = 0;
    }
    // Otherwise it stops right where it is. The cat freezes on his toes.
    h.moving = typing || h.cat == BLASTED || h.news;
    return h.moving;
}

static void blit(uint8_t *fb, int x, int y, const uint8_t *ink, const uint8_t *mask, int size,
                 int stride) {
    for (int j = 0; j < size; j++) {
        for (int i = 0; i < size; i++) {
            int at = j * stride + i / 8;
            uint8_t bit = 0x80 >> (i % 8);
            if (mask[at] & bit) {
                set_px(fb, x + i, y + j, ink[at] & bit ? BLACK : WHITE);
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


// Small hand-drawn pictures: '#' is in the shade asked for, 'o' in gray.
static const char *const heart[] = {
    ".##.##.", //
    "#######", //
    "#######", //
    ".#####.", //
    "..###..", //
    "...#...", //
    0};
static const char *const cheese_full[] = {
    "....##.", //
    "..#####", //
    "###o###", //
    "#######", //
    "#o###o#", //
    "#######", //
    0};
static const char *const cheese_half[] = {
    "....##.", //
    "..##..#", //
    "####..#", //
    "####..#", //
    "#o##..#", //
    "#######", //
    0};
static const char *const cheese_empty[] = {
    "....##.", //
    "..##..#", //
    "##....#", //
    "#.....#", //
    "#.....#", //
    "#######", //
    0};
static const char *const fish_full[] = {
    "..##..#", //
    ".####.#", //
    "#o#####", //
    "#######", //
    ".####.#", //
    "..##..#", //
    0};
static const char *const fish_half[] = {
    "..##..#", //
    ".##.#.#", //
    "#o#..##", //
    "###..##", //
    ".##.#.#", //
    "..##..#", //
    0};
static const char *const fish_empty[] = {
    "..##..#", //
    ".#..#.#", //
    "#....##", //
    "#....##", //
    ".#..#.#", //
    "..##..#", //
    0};
static const char *const pointer[] = {
    "#####", //
    ".###.", //
    "..#..", //
    0};
static const char *const big_z[] = {
    "#####", //
    "...#.", //
    "..#..", //
    ".#...", //
    "#####", //
    0};
static const char *const small_z[] = {
    "###", //
    ".#.", //
    "###", //
    0};
static const char *const mouse[2][6] = {{
                                            "..##....", //
                                            ".####..#", //
                                            "#.#####.", //
                                            "#######.", //
                                            ".#...#..", //
                                            0,
                                        },
                                        {
                                            "..##....", //
                                            ".####...", //
                                            "#.#####.", //
                                            "#######.#", //
                                            "..#.#...", //
                                            0,
                                        }};
static const char *const sound[] = {
    "#...", //
    ".#..", //
    "..#.", //
    "..##", //
    "...#", //
    "...#", //
    "...#", //
    "...#", //
    "..##", //
    "..#.", //
    ".#..", //
    "#...", //
    0};
static const char *const star[] = {
    ".#.", //
    "#.#", //
    ".#.", //
    0};

static void doodle_flip(uint8_t *fb, int x, int y, enum shade shade, const char *const *rows,
                        int flip_w) {
    for (int j = 0; rows[j]; j++) {
        for (int i = 0; rows[j][i]; i++) {
            if (rows[j][i] != '.') {
                set_px(fb, flip_w ? x + flip_w - 1 - i : x + i, y + j,
                       rows[j][i] == 'o' ? GRAY : shade);
            }
        }
    }
}

static void doodle(uint8_t *fb, int x, int y, enum shade shade, const char *const *rows) {
    doodle_flip(fb, x, y, shade, rows, 0);
}

// The moon is made of cheese, of course.
static void draw_moon(uint8_t *fb) {
    static const uint8_t half[] = {2, 4, 5, 6, 6, 7, 7, 7, 7, 6, 6, 5, 4, 2};

    for (int i = 0; i < 14; i++) {
        fill(fb, 59 - half[i], 1 + i, 2 * half[i], 1, WHITE);
    }
    fill(fb, 57, 2, 3, 2, GRAY);
    fill(fb, 63, 8, 2, 2, GRAY);
    fill(fb, 54, 10, 2, 2, GRAY);
    fill(fb, 58, 11, 3, 1, BLACK);
}

static void draw_roof(uint8_t *fb) {
    fill(fb, 11, 11, 8, 16, WHITE); // the chimney
    fill(fb, 12, 13, 6, 14, GRAY);
    for (int y = ROOF_TOP; y < SIGN_Y; y++) {
        int half = (y - ROOF_TOP) * 33 / (SIGN_Y - ROOF_TOP) + 2;
        fill(fb, 34 - half, y, 2 * half, 1, WHITE);
        fill(fb, 34 - half + 2, y, 2 * half - 4, 1, GRAY);
        // Scalloped shingles, every other row shifted
        int row = (y - ROOF_TOP) / 5, line = (y - ROOF_TOP) % 5;
        for (int x = 34 - half + 2; x < 34 + half - 2; x++) {
            int in = (x + row * 4) % 8;
            if ((line == 4 && in > 1 && in < 6) || (line == 3 && (in == 1 || in == 6)) ||
                (line < 3 && in == 0)) {
                set_px(fb, x, y, BLACK);
            }
        }
    }
}

static void draw_awning(uint8_t *fb) {
    static const uint8_t drop[] = {4, 6, 7, 7, 7, 7, 6, 4};

    for (int x = 1; x < SCREEN_W - 1; x++) {
        int in = (x + 2) % 8;
        fill(fb, x, SIGN_Y + 12, 1, drop[in], (x + 2) / 8 % 2 ? GRAY : WHITE);
        fill(fb, x, SIGN_Y + 12 + drop[in] - 1, 1, 1, BLACK);
        if (in == 0) {
            fill(fb, x, SIGN_Y + 12, 1, 4, BLACK);
        }
    }
}

// The game's floors: black, with white holes
static void draw_floor(uint8_t *fb, int y) {
    fill(fb, 0, y, SCREEN_W, FLOOR_H, BLACK);
    for (int x = 2; x < SCREEN_W; x += 4) {
        fill(fb, x, y + 2, 2, 2, WHITE);
    }
}

static void draw_portrait(uint8_t *fb, int y, const struct icon *who) {
    for (int i = 0; i < 4; i++) { // white rim
        stencil(fb, 3 + (i == 0) - (i == 1), y + (i == 2) - (i == 3), who);
    }
    icon(fb, 3, y, who);
}

// Everything that never changes, or only marches in place: drawn only once.
static void draw_house(uint8_t *fb) {
    static uint8_t houses[2][FB_BYTES];
    static bool built[2];
    const int step = h.moving ? h.frame / 8 % 2 : 0;
    uint8_t *house = houses[step];

    if (!built[step]) {
        built[step] = true;
        clear(house, BLACK);
        draw_moon(house);
        draw_roof(house);
        fill(house, 1, SIGN_Y + 1, SCREEN_W - 2, FLOOR_2 - SIGN_Y - 1, WHITE);
        frame(house, 0, SIGN_Y, SCREEN_W, 12, BLACK);
        draw_awning(house);
        draw_floor(house, FLOOR_1);
        draw_floor(house, FLOOR_2);
        static const uint8_t hole[] = {2, 3, 4, 4, 4, 4}; // a mouse's front door
        for (int i = 0; i < 6; i++) {
            fill(house, 61 - hole[i], FLOOR_1 - 6 + i, 2 * hole[i], 1, BLACK);
        }
        draw_portrait(house, LARDER_L, &icon_mappy[step]);
        draw_portrait(house, LARDER_R, &icon_cat[!step]);
    }
    memcpy(fb, house, FB_BYTES);
}

static void draw_sky(uint8_t *fb) {
    static const uint8_t stars[][2] = {{4, 4}, {14, 1}, {22, 8}, {47, 3}, {66, 23}, {2, 17}, {61, 18}};

    for (int i = 0; i < 7; i++) {
        // They twinkle one after another.
        if (h.moving && h.frame / 6 % 14 == 2u * i) {
            doodle(fb, stars[i][0] - 1, stars[i][1] - 1, WHITE, star);
        } else {
            set_px(fb, stars[i][0], stars[i][1], WHITE);
        }
    }
    // The moon keeps watch while you type, and dozes otherwise.
    for (int i = 0; i < 2; i++) {
        int x = 55 + i * 6;
        if (h.moving && h.frame % 90 > 4) {
            fill(fb, x + 1, 5, 1, 3, BLACK);
        } else {
            fill(fb, x, 7, 3, 1, BLACK);
        }
    }
    if (h.moving) {
        set_px(fb, 57, 10, BLACK);
        set_px(fb, 61, 10, BLACK);
    }

    // Now and then, a shooting star
    int t = h.frame % 400;
    if (h.moving && t < 14) {
        for (int i = 0; i < 6; i++) {
            set_px(fb, 52 - t * 2 + i, t + 1 - i / 2, i < 3 ? WHITE : GRAY);
        }
    }

    // The chimney smokes hearts as you type.
    for (int i = 0; i < PUFFS; i++) {
        const struct puff *p = &h.puffs[i];
        if (p->t) {
            static const int8_t sway[] = {0, 1, 1, 0, -1, -1};
            doodle(fb, p->x + sway[p->t / 2 % 6], p->y - 4, WHITE, heart);
        }
    }
    fill(fb, 10, 10, 10, 3, WHITE);
}

static void draw_attic(uint8_t *fb, bool connected) {
    // A round attic window: lit when there is a connection. Otherwise it is
    // dark in there, and someone looks out.
    static const uint8_t pane[] = {3, 5, 6, 6, 7, 7, 7, 6, 6, 5, 3};
    for (int i = 0; i < 11; i++) {
        fill(fb, 33 - pane[i], 13 + i, 2 * pane[i] + 2, 1, connected ? BLACK : WHITE);
        if (i && i < 10) {
            fill(fb, 35 - pane[i], 13 + i, 2 * pane[i] - 2, 1, connected ? WHITE : BLACK);
        }
    }
    if (connected) {
        doodle(fb, 31, 16, BLACK, heart);
    } else {
        int t = h.frame % 70, look = h.frame / 70 % 3 - 1;
        for (int i = 0; i < 2; i++) {
            int x = 30 + i * 5;
            if (t < 4) {
                fill(fb, x, 18, 3, 1, WHITE);
            } else {
                fill(fb, x, 16, 3, 4, WHITE);
                fill(fb, x + 1 + look, 17, 1, 2, BLACK);
            }
        }
    }
}

static void draw_sign(uint8_t *fb, const char *layer) {
    char name[9] = "";

    snprintf(name, sizeof(name), "%s", layer ? layer : "");
    int x0 = (SCREEN_W - (int)strlen(name) * 8) / 2;
    for (int i = 0; name[i] && (i < h.letters || !h.moving); i++) {
        // A new name is put up letter by letter.
        char letter[2] = {name[i], 0};
        text(fb, x0 + i * 8, SIGN_Y + 2 - (h.moving && i == h.letters - 1), 1, 1, BLACK, letter);
    }
}

static void disc(uint8_t *fb, int cx, int cy, int across, enum shade shade) {
    const int r = across / 2;
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            if (x * x + y * y <= r * r + r / 2) {
                set_px(fb, cx + x, cy + y, shade);
            }
        }
    }
}

// Mappy, tucked in with his nightcap on. He does his running on the other half.
static void draw_bed(uint8_t *fb) {
    const int breath = h.moving && h.frame / 28 % 2; // in and out

    for (int i = 0; i < 2; i++) { // bedposts, with a knob on top
        fill(fb, 1 + i * 24, 66, 3, FLOOR_1 - 66, BLACK);
        fill(fb, 2 + i * 24, 65, 1, 1, BLACK);
    }
    fill(fb, 4, 68, 21, 6, GRAY);
    for (int i = 0; i < 2; i++) { // ears
        disc(fb, 6 + i * 16, 58, 11, BLACK);
        disc(fb, 6 + i * 16, 58, 9, WHITE);
        disc(fb, 6 + i * 16, 58, 5, GRAY);
    }
    disc(fb, 14, 66, 17, BLACK); // head
    disc(fb, 14, 66, 15, WHITE);
    for (int i = 0; i < 2; i++) { // eyes closed, a nose and a smile
        set_px(fb, 9 + i * 7, 65, BLACK);
        fill(fb, 10 + i * 7, 66, 2, 1, BLACK);
        set_px(fb, 12 + i * 7, 65, BLACK);
    }
    fill(fb, 13, 67, 3, 2, BLACK);
    for (int i = 0; i < 9; i++) { // nightcap
        fill(fb, 14 - i * 2 / 3 - 1, 52 + i, i * 2 / 3 * 2 + 3, 1, BLACK);
        fill(fb, 14 - i * 2 / 3, 52 + i, i * 2 / 3 * 2 + 1, 1, GRAY);
    }
    fill(fb, 7, 60, 15, 3, BLACK);
    fill(fb, 8, 61, 13, 1, WHITE);
    disc(fb, 14, 50, 5, BLACK);
    disc(fb, 14, 50, 3, WHITE);
    for (int x = 0; x < 28; x++) { // the blanket, folded over at the top
        const int top = (x < 1 || x > 26 ? 72 : 71) - (x > 2 && x < 25 ? breath : 0);
        fill(fb, x, top, 1, FLOOR_1 - top, BLACK);
        if (x > 0 && x < 27) {
            fill(fb, x, top + 1, 1, 2 + breath, WHITE);
            for (int y = 75; y < FLOOR_1; y++) { // patchwork
                set_px(fb, x, y, (x / 4 + (y - 75) / 4) % 2 ? GRAY : WHITE);
            }
        }
    }
    // Snoring: a small one, then a big one, then a pause
    int snore = h.moving ? h.frame / 28 % 4 : 1;
    if (snore == 0 || snore == 1) {
        doodle(fb, 20, 49, BLACK, small_z);
    }
    if (snore == 1 || snore == 2) {
        doodle(fb, 3, 47, BLACK, big_z);
    }
}

// Someone else lives behind the skirting board.
static void draw_mouse(uint8_t *fb) {
    int t = h.frame % 220;
    if (!h.moving || t >= 130) {
        // Home: two eyes in the dark
        if (h.moving ? t % 50 > 3 : false) {
            set_px(fb, 59, FLOOR_1 - 4, WHITE);
            set_px(fb, 62, FLOOR_1 - 4, WHITE);
        }
        return;
    }
    // Out for a stroll: there, a pause, and back
    const bool back = t > 75;
    int out = t < 50 ? t / 2 : back ? (130 - t) / 2 : 25;
    out = out > 25 ? 25 : out;
    int step = out < 25 || back ? t / 4 % 2 : 0;
    doodle_flip(fb, 57 - out, FLOOR_1 - 5, BLACK, mouse[step], back ? 8 : 0);
}

// Mappy talks in his sleep, about the connection in use
static void draw_bubble(uint8_t *fb, const struct status_view *v, int slot) {
    const bool on = v->usb_output || v->connected[slot];
    const char *state = on ? "ON" : v->bonded[slot] ? "OFF" : "PAIR";
    char name[5] = "USB";
    const int x = 29, y = 47, w = 37, height = 27;

    // News pops up.
    if (h.moving && h.news > POP_FRAMES / 2) {
        int size = (POP_FRAMES + 1 - h.news) * 4;
        fill(fb, x, y + height - 6 - size, size * 3 / 2, size, BLACK);
        fill(fb, x + 1, y + height - 5 - size, size * 3 / 2 - 2, size - 2, WHITE);
        return;
    }

    if (!v->usb_output) {
        snprintf(name, sizeof(name), "BT %c", '1' + slot);
    }
    fill(fb, x + 2, y, w - 4, height, BLACK);
    fill(fb, x, y + 2, w, height - 4, BLACK);
    fill(fb, x + 1, y + 1, w - 2, height - 2, BLACK);
    fill(fb, x + 2, y + 1, w - 4, height - 2, WHITE);
    fill(fb, x + 1, y + 2, w - 2, height - 4, WHITE);
    for (int i = 0; i < 4; i++) { // its tail, towards Mappy
        fill(fb, x - 3 + i, y + 17 - i, 1, 1, BLACK);
        fill(fb, x - 3 + i, y + 18, 1, 1, BLACK);
        fill(fb, x - 3 + i, y + 18 - i, 1, i, WHITE);
    }
    int tw = (int)strlen(name) * 8;
    text(fb, x + (w - tw) / 2 + 1, y + 4, 1, 1, BLACK, name);
    if (on) {
        text(fb, x + 5, y + 15, 1, 1, BLACK, state);
        // His heart beats for it.
        doodle(fb, x + 25, y + 16 - (h.moving && h.frame / 8 % 2), BLACK, heart);
    } else {
        tw = (int)strlen(state) * 8;
        text(fb, x + (w - tw) / 2 + 1, y + 15, 1, 1, BLACK, state);
    }
}

// A door per Bluetooth slot: lit when connected, dark when paired but not
// connected, and only a sketch of one when empty.
static void draw_doors(uint8_t *fb, const struct status_view *v, int slot) {
    for (int i = 0; i < STATUS_PROFILES; i++) {
        const int x = door_x(i), y = FLOOR_2 - 16;
        const char digit[2] = {'1' + i, 0}; // numbered like the keys that select them
        const bool on = v->connected[i], paired = v->bonded[i];

        if (on || paired) {
            fill(fb, x + 2, y, 8, 1, BLACK);
            fill(fb, x + 1, y + 1, 10, 1, BLACK);
            fill(fb, x, y + 2, 12, 14, BLACK);
            if (on) {
                fill(fb, x + 2, y + 1, 8, 1, WHITE);
                fill(fb, x + 1, y + 2, 10, 14, WHITE);
            }
            text(fb, x + 2, y + 4, 1, 1, on ? BLACK : WHITE, digit);
            set_px(fb, x + 9, y + 13, on ? BLACK : WHITE); // the knob
        } else {
            for (int k = 0; k < 14; k += 2) {
                set_px(fb, x, y + 2 + k, BLACK);
                set_px(fb, x + 11, y + 2 + k, BLACK);
            }
            for (int k = 2; k < 10; k += 2) {
                set_px(fb, x + k, y, BLACK);
            }
            text(fb, x + 2, y + 4, 1, 1, BLACK, digit);
        }
        if (i == slot) {
            int hop = h.moving && h.frame / 8 % 2;
            doodle(fb, x + 4, y - 4 - hop, v->usb_output ? GRAY : BLACK, pointer);
        }
    }
    if (h.cat == BLASTED) {
        for (int i = 0; i < 4; i++) {
            if (h.wave_x - i * 5 > door_x(h.door) + 5) {
                doodle(fb, h.wave_x - i * 5, FLOOR_2 - 14, BLACK, sound);
            }
        }
    }
    if (h.cat == SNEAKING) {
        draw_sprite(fb, h.cat_x, FLOOR_2, &spr_cat_run[h.cat_t / 6 % 3], true);
    } else if (h.cat != AWAY) {
        int up = h.cat == BLASTED ? h.cat_t / 3 % 4 : 0;
        draw_sprite(fb, h.cat_x, FLOOR_2 - up, &spr_cat_jump[h.cat_t / (h.cat == BLASTED ? 6 : 12) % 2],
                    false);
    }
    fill(fb, 0, FLOOR_2, SCREEN_W, 2, BLACK); // the floor's edge, over their feet
}

// One battery, as something to eat: half of the keyboard, percentage, food.
static void draw_larder(uint8_t *fb, int y, char side, uint8_t level,
                        const char *const *const food[3]) {
    char line[8];

    if (level == BATTERY_UNKNOWN) {
        snprintf(line, sizeof(line), "%c  --", side);
    } else {
        level = level > 100 ? 100 : level;
        snprintf(line, sizeof(line), "%c %3u", side, level);
        if (level <= 15 && h.moving && h.frame / 10 % 2) {
            line[0] = ' '; // nearly out of food!
        }
    }
    text(fb, 25, y, 1, 1, WHITE, line);

    // Five pieces, ten halves
    int halves = level == BATTERY_UNKNOWN ? 0 : (level + 5) / 10;
    for (int i = 0; i < 5; i++) {
        int left = halves - 2 * i;
        int hop = h.moving && left > 0 && h.frame / 3 % 24 == (uint32_t)i;
        doodle(fb, 25 + i * 8, y + 11 - hop, WHITE, food[left >= 2 ? 2 : left == 1 ? 1 : 0]);
    }
}

void house_draw(uint8_t *fb, const struct status_view *v) {
    static const char *const *const cheese[] = {cheese_empty, cheese_half, cheese_full};
    static const char *const *const fish[] = {fish_empty, fish_half, fish_full};
    const int slot = v->profile < STATUS_PROFILES ? v->profile : 0;

    const bool on = v->usb_output || v->connected[slot];

    if (h.layer != v->layer) {
        h.layer = v->layer;
        h.letters = 0;
    }
    if (h.on != on || h.slot != (v->usb_output ? -1 : slot)) {
        h.on = on;
        h.slot = v->usb_output ? -1 : slot;
        h.news = POP_FRAMES;
    }
    if (h.cat != BLASTED) {
        h.door = on && !v->usb_output ? slot : -1;
    }

    draw_house(fb);
    draw_sky(fb);
    draw_attic(fb, on);
    draw_sign(fb, v->layer);
    draw_doors(fb, v, slot);
    draw_mouse(fb);
    draw_bubble(fb, v, slot);
    draw_bed(fb);
    draw_larder(fb, LARDER_L, 'L', v->battery_left, cheese);
    draw_larder(fb, LARDER_R, 'R', v->battery_right, fish);
}
