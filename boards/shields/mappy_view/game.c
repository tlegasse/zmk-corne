#include "game.h"

#include <stdio.h>
#include <string.h>

#include "draw.h"
#include "land.h"

#define SCENES ((int)(sizeof(scenes) / sizeof(scenes[0])))

// Everything moves at the game's own scale: one screen pixel per game pixel,
// which makes its four floors exactly as tall as the screen. Speeds and jumps
// were measured in the original, and halved from 60 to 30 frames a second.
#define FLOORS 4
#define BOTTOM 3 // floors are numbered from the top
#define FLOOR_Y(n) (32 + (n) * 40)
#define COLUMN 8 // the floor plans are in columns this wide
#define SHAFT_W 32

#define AIR_SPEED 4    // up and down the trampolines: always the same
#define LAUNCH_SPEED 6 // just after leaving one
#define LAUNCH_FRAMES 3
#define CLIMB_SPEED 3
#define SKY 30 // highest the feet go, so that the head stays in view

#define STEP 4 // sideways speed when hopping on or off
static const int8_t hop_on[] = {-4, -6, -2, 0};     // heights over the edge
static const int8_t hop_off[] = {-3, -6, -7, -5, 0}; // and back onto a floor
static const int8_t dip[] = {3, 5, 2};               // the trampoline, when bouncing
static const int8_t deep_dip[] = {3, 6, 7, 6, 3};    // and before getting off

#define CAMERA_X 38 // where Mappy is on the screen
#define WIPE_FRAMES 14
#define CARD_FRAMES 40
#define POPUP_FRAMES 18
#define CHEESE_ABOVE 22 // how high cheese hangs where there is only the ground

enum state {
    RUN,
    HOP_ON,  // over the edge, to the middle of a shaft
    UP,      // between bounces
    DOWN,
    DIP,     // pressing the trampoline down
    HOP_OFF, // onto a floor
    FALL,    // off the end of a floor, to the one below
    CLIMB,   // a ladder
    LEAP,    // over a gap, or to a vine
    HANG,    // on a vine
};

struct actor {
    const struct sprite *run, *jump, *hop;
    uint8_t run_frames, jump_frames;
    uint8_t gap; // how far to stay behind Mappy; 0 for Mappy himself

    enum state state;
    int16_t x, y;  // middle of the feet, in level pixels
    int8_t floor;  // the floor they are on, or on their way to
    int8_t shaft;  // the one they are in, or -1
    int16_t land_x; // where they got onto this floor
    int16_t from_x, from_y, to_x, to_y; // of a leap
    uint8_t t, frames, vine, bounces;
    bool leaving; // this is the bounce that gets them out
    bool moving;
};

enum mode { PLAY, WIPE_OUT, CARD, WIPE_IN };

static struct {
    struct actor actors[3]; // Mappy first
    enum mode mode;
    uint8_t t, scene;
    const struct layout *plan;
    uint32_t frame, dice;
    uint8_t eaten[8]; // a bit per cheese
    uint16_t cheese;
    uint8_t wobble[16][FLOORS]; // per trampoline
    bool hurry; // typing has stopped: wrap up
    struct {
        int16_t x, y;
        uint8_t t;
    } popup;
} g;

#define mappy (g.actors[0])

static uint32_t roll(uint32_t sides) {
    g.dice ^= g.dice << 13;
    g.dice ^= g.dice >> 17;
    g.dice ^= g.dice << 5;
    return (g.dice >> 8) % sides;
}

static int root(int n) {
    int r = 0;
    while ((r + 1) * (r + 1) <= n) {
        r++;
    }
    return r;
}

// ------------------------------------------------------------- Floor plans

enum way { FLOOR = 0, ONWARD = 4, ALIVE = 8, LADDER_UP = 12 };

static bool way(enum way what, int floor, int x) {
    int column = x < 0 ? 0 : x / COLUMN;
    if (column >= scenes[g.scene].width / COLUMN) {
        return floor == BOTTOM && what != LADDER_UP;
    }
    return g.plan->ways[column] >> (what + floor) & 1;
}

// The shaft that starts in this column, or -1.
static int shaft_at(int x) {
    for (int i = 0; i < g.plan->shafts; i++) {
        if (g.plan->shaft[i].x / COLUMN == x / COLUMN) {
            return i;
        }
    }
    return -1;
}

// Whether a shaft is closed off at this floor, which takes one column of it.
static bool blocked(const struct shaft *s, int floor) {
    for (int x = s->x; x < s->x + SHAFT_W; x += COLUMN) {
        if (way(FLOOR, floor, x)) {
            return true;
        }
    }
    return s->mats >> floor & 1;
}

// How high someone on this trampoline can get.
static int roof_over(const struct shaft *s, int mat) {
    for (int f = mat - 1; f >= 0; f--) {
        if (blocked(s, f)) {
            return FLOOR_Y(f) + 30;
        }
    }
    return SKY;
}

// Pick a floor to get off at, coming from this trampoline.
static int pick_floor(const struct actor *a, const struct shaft *s, int mat) {
    uint8_t exits = 0;

    for (int f = mat; f >= 0; f--) {
        if (f < mat && blocked(s, f)) {
            break;
        }
        if (way(ALIVE, f, s->x + SHAFT_W)) {
            exits |= 1 << f;
        }
    }
    if (a == &g.actors[1] && exits >> mappy.floor & 1 && roll(3)) {
        return mappy.floor;
    }
    // Higher floors make for a better jump, so the lowest one is rare.
    if (exits & (exits - 1) && roll(6)) {
        exits &= ~(1 << mat);
    }
    int f;
    do {
        f = roll(FLOORS);
    } while (exits && !(exits >> f & 1));
    return exits ? f : mat;
}

static void enter_scene(void) {
    const struct scene *s = &scenes[g.scene];

    g.plan = &s->layout[roll(s->layouts)];
    mappy = (struct actor){
        .run = spr_mappy_run, .jump = spr_mappy_jump, .hop = spr_mappy_hop, .run_frames = 2,
        .jump_frames = 2};
    for (int i = 1; i < 3; i++) {
        // Nyamco himself waits indoors.
        const bool boss = i == 2 && s->part > 1;
        g.actors[i] = (struct actor){
            .run = boss ? spr_boss_run : spr_cat_run,
            .jump = boss ? spr_boss_jump : spr_cat_jump,
            .run_frames = boss ? 2 : 3,
            .jump_frames = boss ? 1 : 2,
            .gap = i == 1 ? 26 : 50,
        };
    }
    for (int i = 0; i < 3; i++) {
        struct actor *a = &g.actors[i];
        a->floor = BOTTOM;
        a->x = -12 - a->gap;
        a->y = FLOOR_Y(BOTTOM);
        a->shaft = -1;
        a->land_x = -32;
    }
    memset(g.eaten, 0, sizeof(g.eaten));
    memset(g.wobble, 0, sizeof(g.wobble));
    g.popup.t = 0;
}

void game_seed(uint32_t seed) {
    g.dice ^= seed;
    if (!g.dice) {
        g.dice = 1;
    }
}

void game_init(uint32_t seed) {
    memset(&g, 0, sizeof(g));
    g.dice = 0x4d617070;
    game_seed(seed);
    g.scene = roll(SCENES);
    enter_scene();
    // Start out standing there.
    mappy.x = 20;
}

// ------------------------------------------------------------------ Moving

static void set_state(struct actor *a, enum state state) {
    a->state = state;
    a->t = 0;
}

static void land(struct actor *a) {
    set_state(a, RUN);
    a->y = FLOOR_Y(a->floor);
    a->land_x = a->x;
    a->shaft = -1;
}

// Mappy only stops where there is room for the cats to join him, if he can.
static bool can_stand(void) {
    return mappy.x >= mappy.land_x + 52 ||
           (mappy.x > mappy.land_x + 8 && !way(FLOOR, mappy.floor, mappy.x + COLUMN));
}

static int run_speed(const struct actor *a, bool run) {
    const int stride = 2 + g.frame % 2; // 2.5 pixels a frame

    if (a == &mappy) {
        return run || !can_stand() ? stride : 0;
    }
    // Cats close in, but only catch up with Mappy on the trampolines.
    int behind = mappy.x - a->x, gap = a->gap;
    if (mappy.shaft >= 0 && mappy.state != LEAP && mappy.state != HANG &&
        !way(FLOOR, a->floor, g.plan->shaft[mappy.shaft].x)) {
        gap = 0;
    }
    return behind > 120 ? 6 : behind > gap + 8 ? 4 : behind > gap ? stride : 0;
}

static void leap(struct actor *a, int x, int y) {
    int far = x - a->x;

    set_state(a, LEAP);
    a->from_x = a->x;
    a->from_y = a->y;
    a->to_x = x;
    a->to_y = y;
    a->frames = far < 16 ? 6 : (far + 3) / 3;
}

// Across a gap without a trampoline: on to the next vine, or the far side.
static void leap_on(struct actor *a) {
    const struct shaft *s = &g.plan->shaft[a->shaft];

    if (a->vine < s->vines) {
        leap(a, s->vine[a->vine].x, s->vine[a->vine].y);
    } else {
        leap(a, s->x + s->w + 12, FLOOR_Y(a->floor));
    }
    a->vine++;
}

// At a ladder: climb it if the way onward is there, or just for a change.
static bool take_ladder(struct actor *a) {
    for (int to = a->floor - 1; to <= a->floor + 1; to += 2) {
        if (to < 0 || to >= FLOORS || !way(LADDER_UP, to < a->floor ? a->floor : to, a->x) ||
            !way(ONWARD, to, a->x)) {
            continue;
        }
        if (!way(ONWARD, a->floor, a->x) || (a == &mappy ? !g.hurry && !roll(3)
                                                         : to == mappy.floor && roll(3))) {
            a->floor = to;
            set_state(a, CLIMB);
            return true;
        }
    }
    return false;
}

static void run_on(struct actor *a, bool run) {
    const int was = a->x;

    a->x += run_speed(a, run);

    // The middle of a ladder: its left half is in the column before.
    int middle = (a->x / COLUMN) * COLUMN;
    if (was < middle && a->x >= middle && middle >= COLUMN) {
        a->x = middle - 1;
        if (take_ladder(a)) {
            return;
        }
        a->x = was + run_speed(a, run);
    }

    if (way(FLOOR, a->floor, a->x)) {
        // Jump for cheese that hangs in the air.
        for (int i = 0; a == &mappy && a->x > was && i < g.plan->cheeses; i++) {
            const struct spot *c = &g.plan->cheese[i];
            int ahead = c->x - a->x;
            if (c->y == a->y - CHEESE_ABOVE && ahead >= 11 && ahead <= 14 &&
                !(g.eaten[i / 8] >> i % 8 & 1)) {
                leap(a, a->x + 30, a->y);
                return;
            }
        }
        return;
    }
    int shaft = shaft_at(a->x), edge = a->x / COLUMN * COLUMN;
    if (shaft < 0) {
        set_state(a, FALL);
        a->to_x = edge + COLUMN + 3;
        do {
            a->floor++;
        } while (a->floor < BOTTOM && !way(FLOOR, a->floor, a->to_x));
    } else if (!g.plan->shaft[shaft].mats) {
        a->shaft = shaft;
        a->vine = 0;
        leap_on(a);
    } else if (a->x >= edge + 2) {
        a->x = edge + 2;
        a->shaft = shaft;
        a->bounces = 0;
        set_state(a, HOP_ON);
    }
}

static void touch_mat(struct actor *a, int mat) {
    const struct shaft *s = &g.plan->shaft[a->shaft];

    set_state(a, DIP);
    if (a == &mappy) {
        // One high bounce, now and then two, and off.
        a->leaving = g.hurry || a->bounces > (a->bounces == 1 && !roll(4));
    } else {
        // Bounce until Mappy has landed, then go after him.
        a->leaving = mappy.shaft != a->shaft;
    }
    a->floor = a->leaving ? pick_floor(a, s, mat) : mat;
    a->to_y = FLOOR_Y(mat);
}

static void move(struct actor *a, bool run) {
    const int was = a->x;
    const struct shaft *s = a->shaft >= 0 ? &g.plan->shaft[a->shaft] : NULL;

    switch (a->state) {
    case RUN:
        run_on(a, run);
        break;
    case HOP_ON:
        a->y = FLOOR_Y(a->floor) + hop_on[a->t];
        a->x += STEP;
        if (++a->t >= sizeof(hop_on)) {
            a->x = s->x + SHAFT_W / 2;
            set_state(a, DOWN);
        }
        break;
    case DOWN: {
        // Down to the first trampoline from here
        int mat = a->y <= FLOOR_Y(0) ? 0 : (a->y - FLOOR_Y(0) + 39) / 40;
        while (mat < BOTTOM && !(s->mats >> mat & 1)) {
            mat++;
        }
        a->y += AIR_SPEED;
        if (a->y >= FLOOR_Y(mat)) {
            a->y = FLOOR_Y(mat);
            touch_mat(a, mat);
        }
        break;
    }
    case DIP: {
        const int8_t *shape = a->leaving ? deep_dip : dip;
        int frames = a->leaving ? sizeof(deep_dip) : sizeof(dip);
        int mat = (a->to_y - FLOOR_Y(0)) / 40;
        a->y = a->to_y + shape[a->t];
        if (++a->t >= frames) {
            g.wobble[a->shaft][mat] = 1;
            a->bounces++;
            set_state(a, UP);
            a->to_y = roof_over(s, mat);
            if (!a->leaving) {
                // Nearly to the top
                int top = FLOOR_Y(mat) - 100 - (int)roll(24);
                a->to_y = top > a->to_y ? top : a->to_y;
            }
        }
        break;
    }
    case UP:
        a->y -= a->t < LAUNCH_FRAMES ? LAUNCH_SPEED : AIR_SPEED;
        a->t += a->t < LAUNCH_FRAMES;
        if (a->leaving && a->y <= FLOOR_Y(a->floor)) {
            a->y = FLOOR_Y(a->floor);
            set_state(a, HOP_OFF);
        } else if (a->y <= a->to_y) {
            a->y = a->to_y;
            set_state(a, DOWN);
        }
        break;
    case HOP_OFF:
        a->y = FLOOR_Y(a->floor) + hop_off[a->t];
        a->x += STEP;
        if (++a->t >= sizeof(hop_off)) {
            land(a);
        }
        break;
    case FALL:
        a->x = a->x + 2 < a->to_x ? a->x + 2 : a->to_x;
        a->y += a->t < 3 ? ++a->t : AIR_SPEED;
        if (a->y >= FLOOR_Y(a->floor)) {
            a->x = a->to_x;
            land(a);
        }
        break;
    case CLIMB: {
        int to = FLOOR_Y(a->floor);
        a->y += a->y > to ? -CLIMB_SPEED : CLIMB_SPEED;
        if (a->y - to < CLIMB_SPEED && to - a->y < CLIMB_SPEED) {
            a->x++; // off the ladder's middle, so as not to take it again
            land(a);
        }
        break;
    }
    case LEAP: {
        int t = ++a->t, n = a->frames, high = 8 + n;
        a->x = a->from_x + (a->to_x - a->from_x) * t / n;
        a->y = a->from_y + (a->to_y - a->from_y) * t / n - 4 * high * t * (n - t) / (n * n);
        if (t >= n) {
            if (s && a->vine <= s->vines) {
                set_state(a, HANG);
            } else {
                int land_x = a->land_x;
                land(a);
                a->land_x = s ? a->x : land_x;
            }
        }
        break;
    }
    case HANG:
        // Slide down a little. Cats wait for Mappy to move on.
        a->y += a->t % 2 && a->t < 8;
        if (++a->t >= 8 && (a == &mappy || mappy.shaft != a->shaft || mappy.x - a->x > 44)) {
            leap_on(a);
        }
        a->t = a->t > 100 ? 100 : a->t;
        break;
    }
    a->moving = a->state != RUN || a->x != was;
}

static void eat_cheese(void) {
    for (int i = 0; i < g.plan->cheeses; i++) {
        const struct spot *c = &g.plan->cheese[i];
        int dx = c->x - mappy.x, dy = c->y - mappy.y;
        if (!(g.eaten[i / 8] >> i % 8 & 1) && dx > -9 && dx < 9 && dy > -12 && dy < 12) {
            g.eaten[i / 8] |= 1 << i % 8;
            g.cheese = (g.cheese + 1) % 1000;
            g.popup.x = c->x;
            g.popup.y = c->y - 30;
            g.popup.t = POPUP_FRAMES;
        }
    }
}

void game_step(bool run) {
    g.hurry = !run;
    g.frame++;
    if (g.popup.t) {
        g.popup.t--;
    }
    for (int i = 0; i < g.plan->shafts; i++) {
        for (int f = 0; f < FLOORS; f++) {
            if (g.wobble[i][f] && ++g.wobble[i][f] > 12) {
                g.wobble[i][f] = 0;
            }
        }
    }
    if (g.mode != CARD) {
        for (int i = 0; i < 3; i++) {
            move(&g.actors[i], run);
        }
        eat_cheese();
    }

    g.t++;
    switch (g.mode) {
    case PLAY:
        if (mappy.x >= scenes[g.scene].finish) {
            g.mode = WIPE_OUT;
            g.t = 0;
        }
        break;
    case WIPE_OUT:
        if (g.t >= WIPE_FRAMES) {
            g.scene = (g.scene + 1) % SCENES;
            enter_scene();
            g.mode = CARD;
            g.t = 0;
        }
        break;
    case CARD:
        if (g.t >= (g.hurry ? CARD_FRAMES / 2 : CARD_FRAMES)) {
            g.mode = WIPE_IN;
            g.t = 0;
        }
        break;
    case WIPE_IN:
        if (g.t >= WIPE_FRAMES) {
            g.mode = PLAY;
        }
        break;
    }
}

bool game_resting(void) {
    return g.mode == PLAY && !mappy.moving && !g.actors[1].moving && !g.actors[2].moving &&
           !g.popup.t;
}

// ----------------------------------------------------------------- Drawing

// (x, y): the middle of the bottom edge, not counting the sprite's rim.
static void draw_sprite(uint8_t *fb, int x, int y, const struct sprite *s, bool grounded) {
    int left = x - s->w / 2, top = y - s->h + 2;

    // Feet merge with the floor, so leave out the white rim below them.
    for (int j = 0; j < s->h - grounded; j++) {
        uint32_t mask = s->mask[j], ink = s->ink[j];
        for (int i = 0; mask; i++, mask <<= 1, ink <<= 1) {
            if (mask & 1u << 31) {
                set_px(fb, left + i, top + j, ink >> 31);
            }
        }
    }
}

static void draw_mat(uint8_t *fb, int i, int floor, int camera) {
    int left = g.plan->shaft[i].x - camera, level = FLOOR_Y(floor), low = 0;

    if (left >= SCREEN_W || left + SHAFT_W < 0) {
        return;
    }
    for (int k = 0; k < 3; k++) {
        const struct actor *a = &g.actors[k];
        if (a->state == DIP && a->shaft == i && a->to_y == level && a->y - level > low) {
            low = a->y - level;
        }
    }
    if (!low && g.wobble[i][floor]) {
        static const int8_t wobble[] = {-3, -3, -2, 1, 2, 2, 0, -1, -1, 0, 1, 0, 0};
        low = wobble[g.wobble[i][floor]];
    }
    for (int x = 0; x < SHAFT_W; x++) {
        int from = x < SHAFT_W / 2 ? x + 1 : SHAFT_W - x, half = SHAFT_W / 2;
        int bend = low * from * (2 * half - from);
        int y = level + (bend + (bend > 0 ? 1 : -1) * half * half / 2) / (half * half);
        fill(fb, left + x, y - 1, 1, 4, false);
        fill(fb, left + x, y, 1, 2, true);
    }
}

// Floors, ladders and vines, which are different every round
static void draw_floors(uint8_t *fb, int camera) {
    for (int x = 0; x < SCREEN_W; x++) {
        int at = camera + x;
        const uint8_t *column = floor_patterns[g.plan->patterns[at / COLUMN]];
        for (int r = 0; r < FB_STRIDE; r++) {
            if (column[r]) {
                fb[x * FB_STRIDE + r] = floor_tiles[column[r]][at % COLUMN];
            }
        }
    }
}

// Text with a white rim, so it can be read over the scenery.
static void rimmed_text(uint8_t *fb, int x, int y, const char *s) {
    for (int dx = -1; dx <= 1; dx++) {
        for (int dy = -1; dy <= 1; dy++) {
            text(fb, x + dx, y + dy, 1, 1, false, s);
        }
    }
    text(fb, x, y, 1, 1, true, s);
}

// Black everywhere but a circle.
static void draw_wipe(uint8_t *fb, int cx, int cy, int radius) {
    for (int x = 0; x < SCREEN_W; x++) {
        int d = radius * radius - (x - cx) * (x - cx);
        int half = d > 0 ? root(d) : 0;
        fill(fb, x, 0, 1, cy - half, true);
        fill(fb, x, cy + half, 1, SCREEN_H - cy - half, true);
    }
}

static void draw_card(uint8_t *fb) {
    char line[16];

    memset(fb, 0xff, FB_SIZE);
    snprintf(line, sizeof(line), "%u-%u", scenes[g.scene].world, scenes[g.scene].part);
    text_center(fb, 32, 1, 1, false, "STAGE");
    text_center(fb, 44, 1, 1, false, line);
    text_center(fb, 62, 1, 1, false, scenes[g.scene].name);
    draw_sprite(fb, SCREEN_W / 2, 104, &spr_mappy_run[g.frame / 4 % 2], false);
    draw_sprite(fb, 18, 132, &spr_cheese[0], false);
    snprintf(line, sizeof(line), "%3u", g.cheese);
    text(fb, 30, 120, 1, 1, false, line);
}

void game_draw(uint8_t *fb, bool linked) {
    const struct scene *s = &scenes[g.scene];

    if (g.mode == CARD) {
        draw_card(fb);
        return;
    }

    int camera = mappy.x - CAMERA_X;
    camera = camera < 0 ? 0 : camera > s->width - SCREEN_W ? s->width - SCREEN_W : camera;
    memcpy(fb, s->pixels + camera * FB_STRIDE, FB_SIZE);

    draw_floors(fb, camera);
    for (int i = 0; i < g.plan->shafts; i++) {
        for (int f = 0; f < FLOORS; f++) {
            if (g.plan->shaft[i].mats >> f & 1) {
                draw_mat(fb, i, f, camera);
            }
        }
    }
    for (int i = 0; i < g.plan->cheeses; i++) {
        const struct spot *c = &g.plan->cheese[i];
        if (!(g.eaten[i / 8] >> i % 8 & 1)) {
            draw_sprite(fb, c->x - camera, c->y, &spr_cheese[0], true);
        }
    }
    for (int i = 2; i >= 0; i--) { // Mappy in front
        const struct actor *a = &g.actors[i];
        const bool hops = a->state == HOP_ON || a->state == HOP_OFF ||
                          (a->state == LEAP && a->to_y == a->from_y);
        const struct sprite *pose;

        if (a->hop && hops) {
            pose = a->hop;
        } else if (a->state == HANG) {
            pose = &a->jump[0];
        } else if (a->state != RUN && a->state != CLIMB) {
            pose = &a->jump[(g.frame / 4 + i) % a->jump_frames];
        } else if (a->moving) {
            pose = &a->run[(g.frame / 4 + i) % a->run_frames];
        } else {
            pose = i ? &a->run[0] : &spr_mappy_idle[0];
        }
        draw_sprite(fb, a->x - camera, a->y, pose, a->state == RUN);
    }

    if (g.popup.t) {
        rimmed_text(fb, g.popup.x - camera - 12, g.popup.y - (POPUP_FRAMES - g.popup.t) / 2, "100");
    }
    if (!linked) {
        fill(fb, 4, 8, SCREEN_W - 8, 14, false);
        frame(fb, 4, 8, SCREEN_W - 8, 14, true);
        text_center(fb, 11, 1, 1, true, "NO LINK");
    }
    if (g.mode != PLAY) {
        int t = g.mode == WIPE_OUT ? WIPE_FRAMES - g.t : g.t;
        int x = mappy.x - camera;
        x = x < 10 ? 10 : x > SCREEN_W - 10 ? SCREEN_W - 10 : x;
        draw_wipe(fb, x, mappy.y - 10, t * t * 170 / (WIPE_FRAMES * WIPE_FRAMES));
    }
}
