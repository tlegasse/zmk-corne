// Right half: runs the game while either half is being typed on.

#define DT_DRV_COMPAT zmk_behavior_mappy_typing

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/split/bluetooth/peripheral.h>

#include "game.h"
#include "screen.h"

const uint32_t screen_keep_moving_ms = 30000;

void screen_start(void) { game_init(sys_rand32_get()); }

bool screen_step(bool typing) {
    game_step(typing);
    if (typing || !game_resting()) {
        return true;
    }
    game_seed(k_cycle_get_32());
    return false;
}

void screen_draw(uint8_t *fb) { game_draw(fb, zmk_split_bt_peripheral_is_connected()); }

static int chase_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *key = as_zmk_position_state_changed(eh);

    if (!key) {
        screen_redraw(); // connected to the left half, or lost it
    } else if (key->state) {
        screen_wake();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(mappy_chase, chase_listener);
ZMK_SUBSCRIPTION(mappy_chase, zmk_position_state_changed);
ZMK_SUBSCRIPTION(mappy_chase, zmk_split_peripheral_status_changed);

// Triggered by the left half; see typing_listener() in status.c.
static int on_typing_signal(struct zmk_behavior_binding *binding,
                            struct zmk_behavior_binding_event event) {
    screen_wake();
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api typing_api = {
    .binding_pressed = on_typing_signal,
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &typing_api);
