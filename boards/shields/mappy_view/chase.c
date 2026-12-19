// Right half: Mappy runs from the cat while either half is being typed on.

#define DT_DRV_COMPAT zmk_behavior_mappy_typing

#include <zephyr/device.h>
#include <zephyr/kernel.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/display.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/split/bluetooth/peripheral.h>

#include "screen.h"

#define FRAME_MS 40 // 25 frames a second
#define KEEP_RUNNING_MS 1000 // after the last key press

static atomic_t last_typed_ms;
static atomic_t animating;

static void frame_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(frame_work, frame_handler);

static uint32_t frame; // only used on the display queue

static void draw(bool running) {
    struct chase_view v = {
        .running = running,
        .linked = zmk_split_bt_peripheral_is_connected(),
        .frame = running ? ++frame : frame,
    };
    render_chase(screen_fb(), &v);
    screen_show();
}

static bool typed_recently(void) {
    return k_uptime_get_32() - (uint32_t)atomic_get(&last_typed_ms) < KEEP_RUNNING_MS;
}

static void frame_handler(struct k_work *work) {
    if (!atomic_get(&animating)) {
        draw(false);
        return;
    }
    // Finish any jump before standing still.
    if (typed_recently() || !chase_can_stop(frame)) {
        // Schedule first, so drawing time doesn't slow the frame rate.
        k_work_schedule_for_queue(zmk_display_work_q(), &frame_work, K_MSEC(FRAME_MS));
        draw(true);
        return;
    }
    // Stop, so nothing is redrawn until the next key press.
    atomic_set(&animating, 0);
    draw(false);
    // A key pressed just as we stopped would otherwise be missed.
    if (typed_recently() && atomic_cas(&animating, 0, 1)) {
        k_work_schedule_for_queue(zmk_display_work_q(), &frame_work, K_MSEC(FRAME_MS));
    }
}

static void typed(void) {
    atomic_set(&last_typed_ms, k_uptime_get_32());
    if (zmk_display_is_initialized() && atomic_cas(&animating, 0, 1)) {
        k_work_reschedule_for_queue(zmk_display_work_q(), &frame_work, K_NO_WAIT);
    }
}

void screen_start(void) {
    render_chase(screen_fb(), &(struct chase_view){.linked = true});
    k_work_schedule_for_queue(zmk_display_work_q(), &frame_work, K_NO_WAIT);
}

static int chase_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *key = as_zmk_position_state_changed(eh);

    if (key) {
        if (key->state) {
            typed();
        }
    } else if (zmk_display_is_initialized()) {
        // Connection to the left half changed: redraw.
        k_work_schedule_for_queue(zmk_display_work_q(), &frame_work, K_NO_WAIT);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(mappy_chase, chase_listener);
ZMK_SUBSCRIPTION(mappy_chase, zmk_position_state_changed);
ZMK_SUBSCRIPTION(mappy_chase, zmk_split_peripheral_status_changed);

// Triggered by the left half; see typing_listener() in status.c.
static int on_typing_signal(struct zmk_behavior_binding *binding,
                            struct zmk_behavior_binding_event event) {
    typed();
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api typing_api = {
    .binding_pressed = on_typing_signal,
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &typing_api);
