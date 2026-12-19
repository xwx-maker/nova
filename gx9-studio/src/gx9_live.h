#pragma once
#include "gx9_hud.h"

static inline int gx9_valid_pair(int av, int tv)
{
    return av >= -64 && av <= 3072 && tv >= -1600 && tv <= 4096 && (av || tv);
}

static inline int gx9_manual_ev(int ma, int mt, int ua, int ut,
                                const gx9_live_exif_t *ex, int fallback)
{
    if (!gx9_valid_pair(ma, mt)) return fallback;
    if (!gx9_valid_pair(ua, ut)) {
        if (!ex->av_ok || !ex->tv_ok) return fallback;
        ua = ex->av_apex256;
        ut = ex->tv_apex256;
        if (!gx9_valid_pair(ua, ut)) return fallback;
    }
    int d = (ma + mt) - (ua + ut);
    int v = (d * 3 + (d < 0 ? -128 : 128)) / 256;
    return v < -15 ? -15 : v > 15 ? 15 : v;
}

/* GX9 1.5 AE: 04001eee, 04001f86, 04001fb6 and 0400209a.
 * Scene Bv + effective Sv - actual Av - actual Tv, APEX256.
 * Validate on camera, especially Auto ISO. */
static inline int gx9_scene_ev(int bv,int sv,const gx9_live_exif_t *ex,int fallback)
{
    if (bv < -4096 || bv > 6144 || sv < 512 || sv > 4096 ||
        !ex->av_ok || !ex->tv_ok) return fallback;
    if (!gx9_valid_pair(ex->av_apex256,ex->tv_apex256)) return fallback;
    int d = bv + sv - ex->av_apex256 - ex->tv_apex256;
    int v = (d * 3 + (d < 0 ? -128 : 128)) / 256;
    return v < -15 ? -15 : v > 15 ? 15 : v;
}

static inline u8 gx9_flash_icon(u8 hw, u8 remap, u8 mode)
{
    if (!(hw & 4u) || mode >= 6u) return HUD_FLASH_OFF;
    /* 0x04018b60: nonzero selects the parity table, not a forced-off bit. */
    if (remap) mode &= 1u;
    return mode < 2 ? HUD_FLASH_AUTO : mode < 4 ? HUD_FLASH_ON : HUD_FLASH_SLOW;
}

static inline u8 gx9_meter_icon(u8 mode)
{
    return mode == 0 ? HUD_METER_SPOT : mode == 2 ? HUD_METER_CENTER : HUD_METER_MULTI;
}

static inline void gx9_read_dials(volatile u8 *evt, int *front, int *rear)
{
    *front = (i8)evt[0x3f];
    *rear = (i8)evt[0x40] + (i8)evt[0x3d];
    evt[0x3d] = evt[0x3f] = evt[0x40] = 0;
    for (unsigned i = 0x10; i <= 0x1c; i += 4)
        evt[i] &= (u8)~GX9_K_DIAL_BANK_MASK;
}

static inline u8 gx9_qmenu_visible(u32 upper, u32 lower, u8 recent)
{
    return (upper >= 12 && lower >= 10) || (recent && lower >= 8);
}

/* Only arm on a real Fn1 up/down press. No catch-up bursts after a delayed UI tick. */
typedef struct {
    u32 since, last;
    int direction;
} gx9_strength_hold_t;

static inline int gx9_strength_repeat(gx9_strength_hold_t *hold, u32 now,
                                      u32 keys, int edge, int active)
{
    u32 arrows = keys & (GX9_K_UP | GX9_K_DOWN);
    int dir = arrows == GX9_K_UP ? -1 : arrows == GX9_K_DOWN ? 1 : 0;
    if (!active || !dir || (keys & (GX9_K_SHUTTER_HALF | GX9_K_SHUTTER_FULL |
                                    GX9_K_LEFT | GX9_K_RIGHT))) {
        hold->direction = 0;
        return 0;
    }
    if (edge) {
        hold->direction = (dir == edge) ? dir : 0;
        hold->since = hold->last = now;
        return 0;
    }
    if (hold->direction != dir) {
        hold->direction = 0;
        return 0;
    }
    u32 elapsed = now - hold->since;
    if (elapsed < 350u || now - hold->last < (elapsed < 950u ? 90u : 50u)) return 0;
    hold->last = now;
    return dir;
}
