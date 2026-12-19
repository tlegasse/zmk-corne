#include <lvgl.h>
#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zmk/display.h>
#include <zmk/display/status_screen.h>

#include "screen.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

// Each animation frame is two pictures, which are shown equally long to make
// gray (see draw.h): 30 frames, 60 pictures a second.
#define FRAME_MS 33
#define SECOND_PICTURE_MS 16

// We send our picture straight to the panel rather than through LVGL and the
// display driver, in one go instead of line by line. That is fast enough for
// 60 pictures a second, and the processor can rest meanwhile. ZMK still needs
// an LVGL screen, so it gets an empty one.
static const struct spi_dt_spec panel =
    SPI_DT_SPEC_GET(DT_CHOSEN(zephyr_display),
                    SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_LSB | SPI_CS_ACTIVE_HIGH, 0);

#define WRITE_LINES 0x01 // the panel's command
#define LINE_BYTES (1 + FB_STRIDE + 1) // line number, pixels, a byte of padding

static uint8_t fb[FB_BYTES];
static atomic_t last_typed_ms, animating;
static bool ready;

static void show(int picture) {
    static uint8_t message[1 + SCREEN_W * LINE_BYTES + 1];
    const uint8_t *from = fb + picture * FB_SIZE;
    uint8_t *to = message;

    if (!ready) {
        return;
    }
    *to++ = WRITE_LINES;
    for (int line = 1; line <= SCREEN_W; line++) {
        *to++ = line;
        for (int i = 0; i < FB_STRIDE; i++) {
            // The panel wants the first pixel in bit 0, and 1 = white.
            uint8_t b = ~*from++;
            b = (b & 0xf0) >> 4 | (b & 0x0f) << 4;
            b = (b & 0xcc) >> 2 | (b & 0x33) << 2;
            *to++ = (b & 0xaa) >> 1 | (b & 0x55) << 1;
        }
        *to++ = 0;
    }
    *to = 0;

    const struct spi_buf buf = {.buf = message, .len = sizeof(message)};
    const struct spi_buf_set set = {.buffers = &buf, .count = 1};
    int err = spi_write_dt(&panel, &set);
    if (err) {
        LOG_ERR("Can't write to the display: %d", err);
    }
}

// Moving: show the first picture of the frame on time, the second one halfway,
// and use what is left of the frame to draw the next.
static void animate(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(animate_work, animate);
static bool second;
static int64_t frame_ms; // when this frame started

static bool typed_recently(void) {
    return k_uptime_get_32() - (uint32_t)atomic_get(&last_typed_ms) < screen_keep_moving_ms;
}

static void at(int64_t ms) {
    int64_t wait = ms - k_uptime_get();
    k_work_schedule_for_queue(zmk_display_work_q(), &animate_work, K_MSEC(MAX(wait, 0)));
}

static void animate(struct k_work *work) {
    if (!second) {
        show(0);
        second = true;
        at(frame_ms + SECOND_PICTURE_MS);
        return;
    }
    show(1);
    second = false;

    bool more = screen_step(typed_recently());
    screen_draw(fb);
    frame_ms += FRAME_MS;
    if (k_uptime_get() > frame_ms) { // running late: don't try to catch up
        frame_ms = k_uptime_get();
    }
    if (more) {
        at(frame_ms);
        return;
    }
    // All still. Leave the first picture up, so there is nothing to do until
    // the next key press.
    show(0);
    atomic_set(&animating, 0);
    if (typed_recently()) { // a key was pressed just as we stopped
        screen_wake();
    }
}

static void start_moving(struct k_work *work) {
    second = false;
    frame_ms = k_uptime_get();
    animate(work);
}
static K_WORK_DEFINE(start_work, start_moving);

void screen_wake(void) {
    atomic_set(&last_typed_ms, k_uptime_get_32());
    if (zmk_display_is_initialized() && ready && atomic_cas(&animating, 0, 1)) {
        k_work_submit_to_queue(zmk_display_work_q(), &start_work);
    }
}

static void redraw(struct k_work *work) {
    if (!atomic_get(&animating)) { // otherwise the next frame shows it
        screen_draw(fb);
        show(0);
    }
}
static K_WORK_DEFINE(redraw_work, redraw);

void screen_redraw(void) {
    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &redraw_work);
    }
}

// Runs once ZMK has loaded the empty screen. Let LVGL draw that now, so it has
// nothing left to draw over our picture later.
static void first_show(struct k_work *work) {
    lv_refr_now(NULL);
    ready = true;
    screen_draw(fb);
    show(0);
}
static K_WORK_DEFINE(first_show_work, first_show);

lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *screen = lv_obj_create(NULL);
    // LVGL black is white on this panel.
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    screen_start();
    k_work_submit_to_queue(zmk_display_work_q(), &first_show_work);
    return screen;
}
