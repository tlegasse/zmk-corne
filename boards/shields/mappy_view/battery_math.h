// Battery smoothing. Plain C so it can be tested on a computer.
#pragma once

#include <stdint.h>

// Median of n values, n <= 16.
static inline int32_t median(const int32_t *values, int n) {
    int32_t v[16];
    for (int i = 0; i < n; i++) {
        int j = i;
        for (; j > 0 && v[j - 1] > values[i]; j--) {
            v[j] = v[j - 1];
        }
        v[j] = values[i];
    }
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

// Same curve ZMK uses: 3.45 V is empty, 4.2 V is full.
static inline int32_t battery_percent(int32_t mv) {
    return mv >= 4200 ? 100 : mv <= 3450 ? 0 : mv * 2 / 15 - 459;
}
