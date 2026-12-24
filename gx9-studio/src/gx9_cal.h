#pragma once
#include "../sdk/gx9.h"
#ifdef GX9_EXPERIMENT
#define GX9_VERSION "v15.4.1"
#else
#define GX9_VERSION "v15.4.1 STD"
#endif
#define CAL_ITEM_COUNT 15
#define CAL_LIM        50
#define CAL_PHOTO_MAX_W 240u
#define CAL_PHOTO_MAX_H 240u
#define CAL_PHOTO_MAX_Y 19200u
#define CAL_PHOTO_MAX_C 9600u
typedef struct {
    u16 w, h, src_w, src_h;
    u8  valid, orient, pad[2];
    u32 seq;
    u8  y[CAL_PHOTO_MAX_Y];
    signed char c[CAL_PHOTO_MAX_C];
} gx9_cal_photo_t;
typedef struct {
    signed char v[CAL_ITEM_COUNT];
    u8 row, scroll, patch, original, zoom, live, photo;
    signed char initial[5], last[5];
} gx9_cal_t;
extern const u8 g_cc24_rgb[24][3];
static inline int cal_limit(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline u32 cal_rgb(const gx9_cal_t *s, int r, int g, int b) {
    int y = (77 * r + 150 * g + 29 * b + 128) >> 8;
    int c[3] = { r, g, b };
    u32 col = 0;
    for (int j = 0; j < 3; j++) {
        int v = c[j];
        if (!s->original && !s->live) {
            int temp = s->v[3];
            int tint = s->v[4];
            int gain = s->v[6 + j * 3];
            int offs = s->v[7 + j * 3];
            int csat = s->v[8 + j * 3];
            v += ((v - y) * s->v[2]) / 40;
            v += ((v - 128) * s->v[1]) / 50;
            v += s->v[0] * 2 + (j == 0 ? temp : j == 1 ? (temp / 2 + tint) : (-temp)) + (j == 1 ? 0 : -(tint / 2));
            v = cal_limit(v, 0, 255);
            v += (v * (255 - v) * s->v[5]) / 2048;
            v = cal_limit(v, 0, 255);
            v += (v * gain) / 50 + offs + ((v - y) * csat) / 40;
        }
        col = (col << 8) | (u32)cal_limit(v, 0, 255);
    }
    return (col << 8) | 255u;
}
static inline void cal_reset(gx9_cal_t *s) {
    for (int j = 0; j < CAL_ITEM_COUNT; j++) s->v[j] = 0;
    s->original = 0;
}
