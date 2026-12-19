// Left half: Bluetooth and battery status, and telling the right half when
// keys are typed here.

#include <zephyr/kernel.h>

#include <zmk/battery.h>
#include <zmk/ble.h>
#include <zmk/display.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/split/central.h>
#include <zmk/split/transport/central.h>

#include "screen.h"

#define TYPING_SIGNAL_MS 300
#define BEAT_MS 280

static atomic_t beat;

static bool right_half_connected(void) {
    STRUCT_SECTION_FOREACH(zmk_split_transport_central, t) {
        if (t->api->get_status && t->api->get_status().connections !=
                                      ZMK_SPLIT_TRANSPORT_CONNECTIONS_STATUS_DISCONNECTED) {
            return true;
        }
    }
    return false;
}

static struct status_view get_status(const zmk_event_t *eh) {
    // Only trust levels reported over the current connection: ZMK reports 0
    // for a half that has just disconnected.
    static uint8_t right_level = BATTERY_UNKNOWN;
    const struct zmk_peripheral_battery_state_changed *right =
        eh ? as_zmk_peripheral_battery_state_changed(eh) : NULL;

    if (!right_half_connected()) {
        right_level = BATTERY_UNKNOWN;
    } else if (right) {
        right_level = right->state_of_charge;
    }

    struct status_view v = {
        .usb_output = zmk_endpoints_selected().transport == ZMK_TRANSPORT_USB,
        .profile = zmk_ble_active_profile_index(),
        .beat = atomic_get(&beat),
        .battery_left = zmk_battery_state_of_charge(),
        .battery_right = right_level,
        .layer = zmk_keymap_layer_name(
            zmk_keymap_layer_index_to_id(zmk_keymap_highest_layer_active())),
    };
    for (int i = 0; i < MIN(STATUS_PROFILES, ZMK_BLE_PROFILE_COUNT); i++) {
        v.bonded[i] = !zmk_ble_profile_is_open(i);
        v.connected[i] = zmk_ble_profile_is_connected(i);
    }
    return v;
}

static void show_status(struct status_view v) {
    render_status(screen_fb(), &v);
    screen_show();
}

ZMK_DISPLAY_WIDGET_LISTENER(mappy_status, struct status_view, show_status, get_status)
ZMK_SUBSCRIPTION(mappy_status, zmk_battery_state_changed);
ZMK_SUBSCRIPTION(mappy_status, zmk_peripheral_battery_state_changed);
ZMK_SUBSCRIPTION(mappy_status, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(mappy_status, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(mappy_status, zmk_layer_state_changed);

void screen_start(void) {
    render_status(screen_fb(), &(struct status_view){.battery_right = BATTERY_UNKNOWN});
    mappy_status_init();
}

// The right half sees its own keys but not ours, so pass on a signal, at most
// a few times a second to keep radio use low.
static int typing_listener(const zmk_event_t *eh) {
    static int64_t last_sent = -TYPING_SIGNAL_MS, last_beat;
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);

    if (ev && ev->state && ev->source == ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL &&
        k_uptime_get() - last_sent >= TYPING_SIGNAL_MS && right_half_connected()) {
        struct zmk_behavior_binding binding = {
            .behavior_dev = DEVICE_DT_NAME(DT_NODELABEL(mappy)),
        };
        struct zmk_behavior_binding_event event = {.timestamp = ev->timestamp};

        last_sent = k_uptime_get();
        zmk_split_central_invoke_behavior(0, &binding, event, true);
    }
    // Keys from both halves arrive here: march to the typing.
    if (ev && ev->state && zmk_display_is_initialized() &&
        k_uptime_get() - last_beat >= BEAT_MS) {
        last_beat = k_uptime_get();
        atomic_inc(&beat);
        mappy_status_refresh_state(NULL);
        k_work_submit_to_queue(zmk_display_work_q(), &mappy_status_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(mappy_typing, typing_listener);
ZMK_SUBSCRIPTION(mappy_typing, zmk_position_state_changed);
