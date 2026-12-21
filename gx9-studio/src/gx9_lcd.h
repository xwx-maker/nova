#pragma once
#include "gx9_cal.h"
/* Five native LCD controls mapped from 15 software calibration sliders.
 * Never write camera EEPROM/Flash/settings files. */
#ifdef GX9_EXPERIMENT
FW(void, gx9_monitor_set, 0x041f27d0u, u32, u32, u32);
#ifdef GX9_HOST_TEST
extern int lcd_values[5], lcd_output;
static int lcd_ready(void) { return lcd_output == 0; }
#else
#define lcd_values ((volatile int *)0x05f8d270u)
static int lcd_ready(void) {
    return *(volatile u16 *)GX9_VERSION_WORD_ADDR == 0x151 &&
        *(volatile u32 *)0x041f27d0u == 0x4604b570u &&
        *(volatile u32 *)0x041f2550u == 0x2802b570u &&
        *(volatile u32 *)0x041f28f0u == 0x05f8d270u &&
        *(volatile u16 *)0x041b46eeu == 0x483fu &&
        *(volatile u32 *)0x041b47ecu == 0x05ec45dcu &&
        *(volatile u32 *)0x05ec4650u == 0;
}
#endif
static inline int lcd_map_delta(const gx9_cal_t *c, int j) {
    int d = 0;
    if (j == 0) {
        d = c->v[0] + (c->v[7] * 3 + c->v[10] * 6 + c->v[13]) / 10
                    + (c->v[6] * 3 + c->v[9]  * 6 + c->v[12]) / 20;
    } else if (j == 1) {
        d = c->v[1] + (c->v[6] * 3 + c->v[9]  * 6 + c->v[12]) / 10
                    - (c->v[7] * 3 + c->v[10] * 6 + c->v[13]) / 20
                    + c->v[5] / 2;
    } else if (j == 2) {
        d = c->v[2] + (c->v[8] + c->v[11] + c->v[14]) / 3;
    } else if (j == 3) {
        d = c->v[3] + (c->v[6] + c->v[7] - c->v[12] - c->v[13]) / 2;
    } else {
        d = c->v[4] + (c->v[9] + c->v[10] - (c->v[6] + c->v[7] + c->v[12] + c->v[13]) / 2) / 2;
    }
    return (d + (d >= 0 ? 5 : -5)) / 10;
}
static int lcd_begin(gx9_cal_t *c) {
    if (!lcd_ready()) return 0;
    for (int j = 0; j < 5; j++) {
        int v = lcd_values[j];
        if (v < -5 || v > 5) return 0;
        c->initial[j] = c->last[j] = (signed char)v;
    }
    c->live = 1;
    return 1;
}
static int lcd_update(gx9_cal_t *c, int restore) {
    if (!c->live || !lcd_ready()) return 0;
    for (int j = 0; j < 5; j++) {
        if (lcd_values[j] != c->last[j]) {
            /* The native menu or a wake changed the monitor. Do not overwrite. */
            c->live = 0;
            cal_reset(c);
            return 0;
        }
    }
    for (int j = 0; j < 5; j++) {
        int delta = (restore || c->original) ? 0 : lcd_map_delta(c, j);
        int value = cal_limit(c->initial[j] + delta, -5, 5);
        if (value == c->last[j]) continue;
        if (!lcd_ready()) return 0;
        gx9_monitor_set(0u, (u32)j, (u32)(value + (j < 3 ? 6 : 10)));
        if (lcd_values[j] != value) {
            c->live = 0;
            cal_reset(c);
            return 0;
        }
        c->last[j] = (signed char)value;
    }
    if (restore) {
        c->live = 0;
        cal_reset(c);
    }
    return 1;
}
static int lcd_control(gx9_cal_t *c, int toggle) {
    if (toggle) return !c->live || lcd_update(c, 1);
    if (!c->live && !lcd_begin(c)) return 0;
    return lcd_update(c, 0);
}
#else
static int lcd_control(gx9_cal_t *c, int toggle) { (void)c; (void)toggle; return 1; }
#endif
