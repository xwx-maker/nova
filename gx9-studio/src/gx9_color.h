/* GX9 v16 Film Shoulder & Subtractive Color Density / 3-Way Wheels (Zero-FPU, <1KB) */
#pragma once
#include "../sdk/gx9.h"

typedef signed char i8;

static inline int gx9_color_clamp(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline int gx9_color_shr_sym(int v, int sh)
{
    int half = 1 << (sh - 1);
    return (v >= 0) ? ((v + half) >> sh) : -((-v + half) >> sh);
}

/* Smooth monotonic film highlight roll-off (Q14: 0..16384, level: 0..9).
 * Cubic highlight compression: f(0)=0, shadows untouched (<0.33% @ 25% luma),
 * strictly monotonic across y in 0..16384 and level in 0..9 (min slope 47/128 > 0). */
static int film_shoulder(int y, int level)
{
    y = gx9_color_clamp(y, 0, 16384);
    level = gx9_color_clamp(level, 0, 9);
    if (level == 0 || y == 0) return y;
    int y2 = (y * y) >> 14;
    int y3 = (y2 * y) >> 14;
    int drop = (y3 * level * 3) >> 7;
    return gx9_color_clamp(y - drop, 0, 16384);
}

/* Subtractive film color density (-9..9, chroma-weighted luma-only shift, neutral/endpoint safe) +
 * smooth Bernstein-overlapping 3-way color wheels (Shadow/Midtone/Highlight Cb,Cr in -9..9).
 * y: 0..255, cb/cr: -128..127. */
static void film_color(int *y, int *cb, int *cr, int density, const i8 *wheels)
{
    if (!y || !cb || !cr) return;
    int yv  = gx9_color_clamp(*y,   0, 255);
    int cbv = gx9_color_clamp(*cb, -128, 127);
    int crv = gx9_color_clamp(*cr, -128, 127);
    density = gx9_color_clamp(density, -9, 9);

    if (density != 0) {
        int acb = (cbv < 0) ? -cbv : cbv;
        int acr = (crv < 0) ? -crv : crv;
        int mx  = (acb > acr) ? acb : acr;
        int mn  = (acb < acr) ? acb : acr;
        int chroma = mx + ((mn * 3) >> 3);
        if (chroma > 0) {
            /* Parabolic luma envelope y*(255-y) preserves 0/255 endpoints and prevents clipping,
             * while leaving cbv/crv untouched so chroma and hue remain exact. */
            int env = yv * (255 - yv);
            yv -= gx9_color_shr_sym(chroma * density * env, 19);
        }
    }

    if (wheels) {
        int u  = gx9_color_clamp(yv, 0, 255);
        int v  = 255 - u;
        int w0 = v * v;
        int w1 = 2 * u * v;
        int w2 = u * u;
        int env = (u < v) ? u : v;
        if (env > 24) env = 24;

        int s_cb = gx9_color_clamp((int)wheels[0], -9, 9);
        int s_cr = gx9_color_clamp((int)wheels[1], -9, 9);
        int m_cb = gx9_color_clamp((int)wheels[2], -9, 9);
        int m_cr = gx9_color_clamp((int)wheels[3], -9, 9);
        int h_cb = gx9_color_clamp((int)wheels[4], -9, 9);
        int h_cr = gx9_color_clamp((int)wheels[5], -9, 9);

        int dcb = w0 * s_cb + w1 * m_cb + w2 * h_cb;
        int dcr = w0 * s_cr + w1 * m_cr + w2 * h_cr;
        cbv += gx9_color_shr_sym(dcb * env, 19);
        crv += gx9_color_shr_sym(dcr * env, 19);
    }

    *y  = gx9_color_clamp(yv,   0, 255);
    *cb = gx9_color_clamp(cbv, -128, 127);
    *cr = gx9_color_clamp(crv, -128, 127);
}
