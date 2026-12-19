// Wraps the board's battery sensor to ignore brief voltage dips and spikes.
//
// ZMK takes one instant reading a minute. A tiny battery sags whenever the
// radio or display draws power, so those readings jump around. Here each
// report is the median of a burst of readings, then of the last few reports.

#define DT_DRV_COMPAT zmk_battery_smoothed

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>

#include "battery_math.h"

#define BURST 15
#define BURST_GAP_MS 7
#define HISTORY 5

static const struct device *const source = DEVICE_DT_GET(DT_INST_PHANDLE(0, source));

static int32_t history[HISTORY];
static int history_len, history_next;
static int32_t smoothed_mv;

static int smooth_fetch(const struct device *dev, enum sensor_channel chan) {
    int32_t burst[BURST];

    for (int i = 0; i < BURST; i++) {
        struct sensor_value v;
        int err = sensor_sample_fetch_chan(source, SENSOR_CHAN_GAUGE_VOLTAGE);
        if (!err) {
            err = sensor_channel_get(source, SENSOR_CHAN_GAUGE_VOLTAGE, &v);
        }
        if (err) {
            return err;
        }
        burst[i] = v.val1 * 1000 + v.val2 / 1000;
        k_msleep(BURST_GAP_MS);
    }

    history[history_next] = median(burst, BURST);
    history_next = (history_next + 1) % HISTORY;
    history_len = MIN(history_len + 1, HISTORY);
    smoothed_mv = median(history, history_len);
    return 0;
}

static int smooth_get(const struct device *dev, enum sensor_channel chan,
                      struct sensor_value *val) {
    switch (chan) {
    case SENSOR_CHAN_GAUGE_VOLTAGE:
        val->val1 = smoothed_mv / 1000;
        val->val2 = (smoothed_mv % 1000) * 1000;
        return 0;
    case SENSOR_CHAN_GAUGE_STATE_OF_CHARGE:
        val->val1 = battery_percent(smoothed_mv);
        val->val2 = 0;
        return 0;
    default:
        return -ENOTSUP;
    }
}

static const struct sensor_driver_api smooth_api = {
    .sample_fetch = smooth_fetch,
    .channel_get = smooth_get,
};

static int smooth_init(const struct device *dev) {
    return device_is_ready(source) ? 0 : -ENODEV;
}

// 99 = last, so the source sensor is ready first.
DEVICE_DT_INST_DEFINE(0, smooth_init, NULL, NULL, NULL, POST_KERNEL, 99, &smooth_api);
