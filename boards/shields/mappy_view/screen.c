#include <lvgl.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>

#include <zmk/display.h>
#include <zmk/display/status_screen.h>

#include "screen.h"

// We send our bitmap straight to the panel rather than through LVGL, which is
// much faster. ZMK still needs an LVGL screen, so it gets an empty one.

static const struct device *const display = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

static uint8_t fb[FB_SIZE];
static uint8_t panel[FB_SIZE];
static bool ready;

uint8_t *screen_fb(void) { return fb; }

void screen_show(void) {
    static const struct display_buffer_descriptor desc = {
        .buf_size = FB_SIZE,
        .width = SCREEN_H, // the panel is mounted on its side
        .height = SCREEN_W,
        .pitch = SCREEN_H,
    };

    if (ready) {
        to_panel(fb, panel);
        display_write(display, 0, 0, &desc, panel);
    }
}

// Runs once ZMK has loaded the empty screen. Let LVGL draw that now, so it has
// nothing left to draw over our picture later.
static void first_show(struct k_work *work) {
    lv_refr_now(NULL);
    ready = true;
    screen_show();
}
static K_WORK_DEFINE(first_show_work, first_show);

lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *screen = lv_obj_create(NULL);
    // LVGL black is white on this panel.
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    k_work_submit_to_queue(zmk_display_work_q(), &first_show_work);
    screen_start();
    return screen;
}
