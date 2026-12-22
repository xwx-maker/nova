/* NOVAX9-Port v15.2 — Live View 3x3 Translucent Control Center & Edge Gestures
 * Standalone header (Zero-FPU, Zero-Heap, no UI_PAGE_* enum consumed).
 *
 * Entry gestures & shortcuts (Live View 0x1001 only):
 *   - Long-press DISP OR swipe left from right Battery/EV strip (x>=780, y<=205) -> Control Center
 *   - Swipe down from top edge (y<=44, x=60..780) -> NOVA Home Menu
 *
 * Control Center layout (right 2/5 of 864x480 screen: x=516..859, w=344, h=456):
 *   Row 0: 0=胶卷 (Film),      1=浓度 (Strength), 2=水印 (Watermark)
 *   Row 1: 3=色彩密度 (Density), 4=对比度 (Contrast), 5=颗粒 (Grain)
 *   Row 2: 6=HDF (HDF),        7=高光滚降 (Rolloff), 8=暗角 (Vignette)
 *
 * Controls (GX9 hardware dial wiring: evt+0x40 = physical Front Dial, evt+0x3f = physical Rear Dial):
 *   - Both Front & Rear Dials (fdial + rdial): adjust active tile value
 *   - D-pad / Touch: select 3x3 tile; touch drag or bottom bar adjusts value; tap outside / footer X / swipe right closes
 */
#pragma once

#include "../sdk/gx9.h"
#include "gx9_ui.h"

#define CC_X             472u /* Flush against 48px right 4:3 pillarbox black bar (x=816..863; 472+344=816) */
#define CC_Y             12u
#define CC_W             344u /* ~2/5 of 864px screen */
#define CC_H             456u
#define CC_ITEMS         9u

#define CC_GRID_X0       12
#define CC_GRID_Y0       50
#define CC_TILE_W        102
#define CC_TILE_H        106
#define CC_GAP_X         7
#define CC_GAP_Y         8

#define CC_BAR_X         14
#define CC_BAR_Y         390
#define CC_BAR_W         316
#define CC_BAR_H         32

#define CC_ANIM_FRAMES   8u

enum {
    CC_ITEM_FILM      = 0u,
    CC_ITEM_STRENGTH  = 1u,
    CC_ITEM_WATERMARK = 2u,
    CC_ITEM_DENSITY   = 3u,
    CC_ITEM_CONTRAST  = 4u,
    CC_ITEM_GRAIN     = 5u,
    CC_ITEM_HDF       = 6u,
    CC_ITEM_ROLLOFF   = 7u,
    CC_ITEM_VIGNETTE  = 8u,
};

enum {
    CC_HIT_NONE     = 0u,
    CC_HIT_CLOSE    = 1u,
    CC_HIT_TILE     = 2u, /* param = 0..8 */
    CC_HIT_STEP_DEC = 3u,
    CC_HIT_STEP_INC = 4u,
    CC_HIT_SLIDER   = 5u, /* pct = 0..100 */
};

enum {
    GX9_GEST_NONE       = 0u,
    GX9_GEST_RIGHT_EDGE = 1u, /* Right Battery/EV strip -> swipe left opens Control Center */
    GX9_GEST_TOP_EDGE   = 2u, /* Top bezel strip        -> swipe down opens NOVA Home */
    GX9_GEST_LEFT_EDGE  = 3u, /* Left edge strip        -> swipe right opens Film Preview */
};

enum {
    GX9_GEST_TRIG_NONE = 0u,
    GX9_GEST_TRIG_CTRL = 1u,
    GX9_GEST_TRIG_NOVA = 2u,
    GX9_GEST_TRIG_PEEK = 3u,
};

typedef struct {
    u8  active;      /* 1 = Control Center overlay active (independent of UI_PAGE_*) */
    u8  sel;         /* 0..8 active tile */
    u8  drag_mode;   /* 0=idle, 1=tile horizontal drag, 2=bottom slider, 3=panel swipe-close */
    u8  drag_tile;   /* tile index where drag started */
    i16 drag_x0;     /* touch down x */
    i16 drag_y0;     /* touch down y */
    i16 drag_last_x; /* last stepped x for incremental drag */
    u8  drag_moved;  /* 1 = moved past tap threshold */
    u8  pad;
} gx9_ctrl_state_t;

typedef struct {
    u8  zone;        /* GX9_GEST_* */
    u8  fired;       /* 1 = already triggered during this finger down */
    i16 x0;
    i16 y0;
} gx9_lv_gest_t;

/* Real-time finger-following edge drag + release velocity/distance snap state (24 bytes, zero heap) */
typedef struct {
    volatile u8  active;     /* 0=idle, 1=finger dragging, 2=release snap pending */
    volatile u8  zone;       /* GX9_GEST_LEFT_EDGE / RIGHT_EDGE / TOP_EDGE */
    volatile u8  started;    /* 1=passed deadzone (>=8px) and visually following finger */
    volatile u8  snap_open;  /* decided on release: 1=expand, 0=retract */
    volatile u8  dirty;      /* 1=new finger position or release ready for 50Hz UI loop */
    volatile u8  swallow_st; /* 1=edge press swallowed from OEM firmware */
    volatile i16 x0, y0;
    volatile i16 cur_x, cur_y;
    volatile i16 vx, vy;     /* latest per-sample finger delta (px) */
    volatile u16 prog;       /* live drag distance 0..max_span */
    volatile u16 max_span;   /* PEEK_W (248) / CC_W (344) / UI_SCR_H (480) */
} gx9_drag_gest_t;

typedef struct {
    u8  kind;        /* CC_HIT_* */
    u8  param;       /* tile index 0..8 */
    i16 pct;         /* 0..100 for slider */
} gx9_ctrl_hit_t;

/* Right-to-left cubic ease-out slide offsets (px) & fade-in alpha (Q8: 0..256) */
static const u16 gx9_ctrl_slide_x[CC_ANIM_FRAMES] = {
    256u, 176u, 114u, 68u, 36u, 16u, 5u, 0u
};
static const u16 gx9_ctrl_alpha_q8[CC_ANIM_FRAMES] = {
    64u, 112u, 152u, 188u, 216u, 236u, 248u, 256u
};

/* Live View edge gesture tracker (called in Task-14 touch hook when neither NOVA nor CC is open).
 * Returns GX9_GEST_TRIG_* if a gesture fired, and sets *swallow_out=1 if touch should be hidden from OEM FW. */
static inline u32 gx9_lv_gest_feed(gx9_lv_gest_t *g, u32 st, int x, int y, int *swallow_out)
{
    *swallow_out = 0;
    if (st == 1u) {
        g->fired = 0u;
        /* Right Battery + EV strip (x=780..863, y=0..205): completely above Panasonic's native Fn tabs (y>=200) */
        if (x >= 780 && y <= 205) {
            g->zone = GX9_GEST_RIGHT_EDGE;
            g->x0 = (i16)x;
            g->y0 = (i16)y;
            if (x >= 796 && y <= 198) *swallow_out = 1;
            return GX9_GEST_TRIG_NONE;
        }
        /* Top bezel strip (y=0..44, x=60..780): swipe down enters NOVA */
        if (y <= 44 && x >= 60 && x <= 780) {
            g->zone = GX9_GEST_TOP_EDGE;
            g->x0 = (i16)x;
            g->y0 = (i16)y;
            *swallow_out = 1;
            return GX9_GEST_TRIG_NONE;
        }
        /* Left edge strip (x=0..44, y=48..432): swipe right enters Film Preview */
        if (x <= 44 && y >= 48 && y <= 432) {
            g->zone = GX9_GEST_LEFT_EDGE;
            g->x0 = (i16)x;
            g->y0 = (i16)y;
            if (x <= 40) *swallow_out = 1;
            return GX9_GEST_TRIG_NONE;
        }
        g->zone = GX9_GEST_NONE;
        return GX9_GEST_TRIG_NONE;
    }

    if (g->zone == GX9_GEST_NONE) return GX9_GEST_TRIG_NONE;

    if (g->zone == GX9_GEST_RIGHT_EDGE && g->x0 >= 796 && g->y0 <= 198) *swallow_out = 1;
    if (g->zone == GX9_GEST_TOP_EDGE) *swallow_out = 1;
    if (g->zone == GX9_GEST_LEFT_EDGE && g->x0 <= 40) *swallow_out = 1;

    u32 trig = GX9_GEST_TRIG_NONE;
    if (!g->fired && (st == 3u || st == 2u)) {
        int dx = x - (int)g->x0;
        int dy = y - (int)g->y0;
        int adx = (dx < 0) ? -dx : dx;
        int ady = (dy < 0) ? -dy : dy;
        if (g->zone == GX9_GEST_RIGHT_EDGE && (-dx) >= 52 && ady <= 88) {
            g->fired = 1u;
            *swallow_out = 1;
            trig = GX9_GEST_TRIG_CTRL;
        } else if (g->zone == GX9_GEST_TOP_EDGE && dy >= 56 && adx <= 96) {
            g->fired = 1u;
            *swallow_out = 1;
            trig = GX9_GEST_TRIG_NOVA;
        } else if (g->zone == GX9_GEST_LEFT_EDGE && dx >= 52 && ady <= 88) {
            g->fired = 1u;
            *swallow_out = 1;
            trig = GX9_GEST_TRIG_PEEK;
        }
    }
    if (st == 2u || st == 0u) {
        g->zone = GX9_GEST_NONE;
        g->fired = 0u;
    }
    return trig;
}

static inline u32 gx9_drag_alpha_q8(u32 prog, u32 max_span)
{
    if (max_span == 0u) return 256u;
    if (prog > max_span) prog = max_span;
    u32 a = 48u + (prog * 208u) / max_span;
    return (a > 256u) ? 256u : a;
}

static inline u32 gx9_drag_snap_step(u32 cur, u32 target)
{
    int diff = (int)target - (int)cur;
    if (diff >= -10 && diff <= 10) return target;
    int step = diff / 3;
    if (step == 0) step = (diff > 0) ? 1 : -1;
    int nxt = (int)cur + step;
    if (nxt < 0) nxt = 0;
    return (u32)nxt;
}

/* Interactive finger-following Live View edge gesture feeder (Task-14 non-blocking).
 * fn_open!=0 disables GX9_GEST_RIGHT_EDGE completely so Panasonic's expanded Fn4/Fn5 buttons are NEVER intercepted.
 * Returns 1 if an active drag or release snap requires 50Hz rendering, sets *swallow_out=1 to hide from OEM FW. */
static inline int gx9_drag_gest_feed_ex(volatile gx9_drag_gest_t *d, u32 st, int x, int y, int fn_open, int *swallow_out)
{
    *swallow_out = 0;
    if (st == 1u) {
        d->started = 0u;
        d->snap_open = 0u;
        d->dirty = 0u;
        d->vx = 0;
        d->vy = 0;
        d->prog = 0u;
        d->swallow_st = 0u;
        if (!fn_open && x >= 780 && y <= 198) {
            d->zone = GX9_GEST_RIGHT_EDGE;
            d->max_span = (u16)(UI_SCR_W - CC_X);
            d->swallow_st = 1u;
            *swallow_out = 1;
        } else if (y <= 44 && x >= 60 && x < 780) {
            d->zone = GX9_GEST_TOP_EDGE;
            d->max_span = (u16)UI_SCR_H;
            d->swallow_st = 1u;
            *swallow_out = 1;
        } else if (x <= 44 && y >= 48 && y <= 432) {
            d->zone = GX9_GEST_LEFT_EDGE;
            d->max_span = (u16)(PEEK_X + PEEK_W);
            d->swallow_st = 1u;
            *swallow_out = 1;
        } else {
            d->zone = GX9_GEST_NONE;
            d->active = 0u;
            return 0;
        }
        d->x0 = d->cur_x = (i16)x;
        d->y0 = d->cur_y = (i16)y;
        d->active = 1u;
        return 0;
    }

    if (d->active != 1u || d->zone == GX9_GEST_NONE) return 0;

    if (fn_open && d->zone == GX9_GEST_RIGHT_EDGE && !d->started) {
        d->active = 0u;
        d->zone = GX9_GEST_NONE;
        d->dirty = 0u;
        d->swallow_st = 0u;
        return 0;
    }

    if (d->swallow_st || d->started) *swallow_out = 1;

    if (st == 3u) {
        int vx = x - (int)d->cur_x;
        int vy = y - (int)d->cur_y;
        if (vx != 0 || vy != 0) {
            d->vx = (i16)vx;
            d->vy = (i16)vy;
        }
        d->cur_x = (i16)x;
        d->cur_y = (i16)y;

        int raw_p = 0;
        int cross = 0;
        if (d->zone == GX9_GEST_LEFT_EDGE) {
            raw_p = x - (int)d->x0;
            cross = y - (int)d->y0;
        } else if (d->zone == GX9_GEST_RIGHT_EDGE) {
            raw_p = (int)d->x0 - x;
            cross = y - (int)d->y0;
        } else {
            raw_p = y - (int)d->y0;
            cross = x - (int)d->x0;
        }
        if (cross < 0) cross = -cross;
        if (!d->started) {
            if (raw_p >= 10 && cross <= 64) {
                d->started = 1u;
                *swallow_out = 1;
            } else if (cross > 64) {
                d->active = 0u;
                d->zone = GX9_GEST_NONE;
                return 0;
            } else {
                return 0;
            }
        }
        if (raw_p < 0) raw_p = 0;
        if (raw_p > (int)d->max_span) raw_p = (int)d->max_span;
        d->prog = (u16)raw_p;
        d->dirty = 1u;
        *swallow_out = 1;
        return 1;
    }

    if (st == 2u || st == 0u) {
        if (!d->started) {
            if (st == 2u) {
                int raw_p = 0, cross = 0;
                if (d->zone == GX9_GEST_LEFT_EDGE) {
                    raw_p = x - (int)d->x0;
                    cross = y - (int)d->y0;
                } else if (d->zone == GX9_GEST_RIGHT_EDGE) {
                    raw_p = (int)d->x0 - x;
                    cross = y - (int)d->y0;
                } else {
                    raw_p = y - (int)d->y0;
                    cross = x - (int)d->x0;
                }
                if (cross < 0) cross = -cross;
                if (raw_p >= 48 && cross <= 88) {
                    if (raw_p > (int)d->max_span) raw_p = (int)d->max_span;
                    d->started = 1u;
                    d->prog = (u16)raw_p;
                    d->snap_open = 1u;
                    d->active = 2u;
                    d->dirty = 1u;
                    *swallow_out = 1;
                    return 1;
                }
            }
            d->active = 0u;
            d->zone = GX9_GEST_NONE;
            d->dirty = 0u;
            return 0;
        }
        u32 p = (u32)d->prog;
        int vx = (int)d->vx;
        int vy = (int)d->vy;
        int open = 0;
        if (d->zone == GX9_GEST_LEFT_EDGE) {
            open = (p >= 92u || (p >= 20u && vx >= 12)) ? 1 : 0;
            if (vx <= -10 && p < 180u) open = 0;
        } else if (d->zone == GX9_GEST_RIGHT_EDGE) {
            open = (p >= 112u || (p >= 20u && (-vx) >= 12)) ? 1 : 0;
            if (vx >= 10 && p < 240u) open = 0;
        } else if (d->zone == GX9_GEST_TOP_EDGE) {
            open = (p >= 140u || (p >= 24u && vy >= 14)) ? 1 : 0;
            if (vy <= -12 && p < 340u) open = 0;
        }
        d->snap_open = (u8)open;
        d->active = 2u; /* release snap pending */
        d->dirty = 1u;
        *swallow_out = 1;
        return 1;
    }
    return 0;
}

static inline int gx9_drag_gest_feed(volatile gx9_drag_gest_t *d, u32 st, int x, int y, int *swallow_out)
{
    return gx9_drag_gest_feed_ex(d, st, x, y, 0, swallow_out);
}

static inline int gx9_ctrl_hit_test(int tx, int ty, gx9_ctrl_hit_t *out)
{
    out->kind = CC_HIT_NONE;
    out->param = 0u;
    out->pct = 0;

    if (tx < (int)CC_X - 8) {
        out->kind = CC_HIT_CLOSE;
        return 1;
    }
    int lx = tx - (int)CC_X;
    int ly = ty - (int)CC_Y;
    if (lx < 0 || ly < 0 || lx >= (int)CC_W || ly >= (int)CC_H) return 0;

    /* 3x3 Tiles */
    for (u32 i = 0u; i < CC_ITEMS; i++) {
        int col = (int)(i % 3u);
        int row = (int)(i / 3u);
        int rx = CC_GRID_X0 + col * (CC_TILE_W + CC_GAP_X);
        int ry = CC_GRID_Y0 + row * (CC_TILE_H + CC_GAP_Y);
        if (lx >= rx && lx < rx + CC_TILE_W && ly >= ry && ly < ry + CC_TILE_H) {
            out->kind = CC_HIT_TILE;
            out->param = (u8)i;
            return 1;
        }
    }

    /* Bottom interactive adjustment strip: [-] [slider] [+] */
    if (ly >= CC_BAR_Y - 4 && ly < CC_BAR_Y + CC_BAR_H + 4 &&
        lx >= CC_BAR_X && lx < CC_BAR_X + CC_BAR_W) {
        int rel = lx - CC_BAR_X;
        if (rel < 46) {
            out->kind = CC_HIT_STEP_DEC;
            return 1;
        }
        if (rel >= CC_BAR_W - 46) {
            out->kind = CC_HIT_STEP_INC;
            return 1;
        }
        int sw = CC_BAR_W - 92;
        int p = ((rel - 46) * 100) / sw;
        if (p < 0) p = 0;
        if (p > 100) p = 100;
        out->kind = CC_HIT_SLIDER;
        out->pct = (i16)p;
        return 1;
    }

    /* Footer right-side close (X) icon tap */
    if (ly >= 426 && ly < (int)CC_H && lx >= 224) {
        out->kind = CC_HIT_CLOSE;
        return 1;
    }
    return 0;
}

/* Prototype implemented in gx9_ui.c via GX9_CTRL_UI_IMPL (reuses existing AA font & glass primitives) */
void gx9_ctrl_render_slice(const gx9_ui_state_t *st, u32 sel, u32 ly, u32 lh, u32 alpha_q8, u32 *buf_wxlh);

#ifdef GX9_CTRL_UI_IMPL
static void gx9_ctrl_fmt_tile(const gx9_ui_state_t *st, u32 idx, char *out, int *active_out, int *bar_pct_out, int *bipolar_out)
{
    int en = ui_is_en(st);
    char *p = out, *end = out + 14;
    *active_out = 0;
    *bar_pct_out = 0;
    *bipolar_out = 0;

    switch (idx) {
    case CC_ITEM_FILM: {
        *active_out = st->lut_enabled ? 1 : 0;
        *bar_pct_out = st->lut_enabled ? 100 : 0;
        if (!st->lut_enabled) {
            p = append_str(p, en ? "Off" : "关闭", end);
        } else {
            const char *fn = st->film_name ? st->film_name : "LUT";
            u32 k = 0u;
            while (fn[k] && k < 10u && p < end) *p++ = fn[k++];
        }
        *p = '\0';
        break;
    }
    case CC_ITEM_STRENGTH: {
        int v = (int)st->rec.strength;
        *active_out = (v != 100) ? 1 : 0;
        *bar_pct_out = v;
        p = append_int(p, v, 0, end);
        p = append_str(p, "%", end);
        *p = '\0';
        break;
    }
    case CC_ITEM_WATERMARK: {
        *active_out = st->wm.enabled ? 1 : 0;
        *bar_pct_out = st->wm.enabled ? 100 : 0;
        p = append_str(p, st->wm.enabled ? (en ? "On" : "开启") : (en ? "Off" : "关闭"), end);
        *p = '\0';
        break;
    }
    case CC_ITEM_DENSITY: {
        int v = (int)gx9_fx.value[FX_DENSITY];
        *active_out = (v != 0) ? 1 : 0;
        *bipolar_out = 1;
        *bar_pct_out = ((v + 9) * 100) / 18;
        p = append_int(p, v, 1, end);
        *p = '\0';
        break;
    }
    case CC_ITEM_CONTRAST: {
        int v = (int)st->rec.contrast;
        *active_out = (v != 0) ? 1 : 0;
        *bipolar_out = 1;
        *bar_pct_out = ((v + 9) * 100) / 18;
        p = append_int(p, v, 1, end);
        *p = '\0';
        break;
    }
    case CC_ITEM_GRAIN: {
        if (gx9_fx.value[FX_DYNAMIC]) {
            *active_out = 1;
            *bar_pct_out = 100;
            p = append_str(p, en ? "Dyn" : "动态", end);
        } else if (st->rec.grain_level > 0u) {
            static const char * const gcn[7] = { "关闭", "细弱", "细中", "细强", "粗弱", "粗中", "粗强" };
            static const char * const gen[7] = { "Off", "F-Lo", "F-Mid", "F-Hi", "C-Lo", "C-Mid", "C-Hi" };
            u32 gl = st->rec.grain_level % 7u;
            *active_out = 1;
            *bar_pct_out = (int)((gl * 100u) / 6u);
            p = append_str(p, en ? gen[gl] : gcn[gl], end);
        } else {
            p = append_str(p, en ? "Off" : "关闭", end);
        }
        *p = '\0';
        break;
    }
    case CC_ITEM_HDF: {
        int v = (int)gx9_fx.value[FX_HDF];
        *active_out = (v > 0) ? 1 : 0;
        *bar_pct_out = (v * 100) / 9;
        p = append_int(p, v, 0, end);
        *p = '\0';
        break;
    }
    case CC_ITEM_ROLLOFF: {
        int v = (int)gx9_fx.value[FX_ROLL];
        *active_out = (v > 0) ? 1 : 0;
        *bar_pct_out = (v * 100) / 9;
        p = append_int(p, v, 0, end);
        *p = '\0';
        break;
    }
    case CC_ITEM_VIGNETTE:
    default: {
        int v = (int)st->rec.vignette;
        *active_out = (v != 0) ? 1 : 0;
        *bipolar_out = 1;
        *bar_pct_out = ((v + 9) * 100) / 18;
        p = append_int(p, v, 1, end);
        *p = '\0';
        break;
    }
    }
}

static void gx9_ctrl_draw_footer_icons(cv_t *cv, u32 accent)
{
    const int cy = 440;
    const u32 c_ico = RGBA(214, 222, 236, 255);
    const u32 c_dim = RGBA(156, 166, 184, 255);

    /* 1) Left: D-Pad / 4-way navigation icon (cx = 72) */
    {
        int cx = 72;
        stroke_rrect(cv, cx - 14, cy - 10, 28, 20, 5, 1, RGBA(255, 255, 255, 58));
        /* Up / Down / Left / Right micro chevrons around center dot */
        fill_rect(cv, cx - 1, cy - 7, 2, 3, c_ico);
        fill_rect(cv, cx - 3, cy - 5, 6, 1, c_ico);
        fill_rect(cv, cx - 1, cy + 4, 2, 3, c_ico);
        fill_rect(cv, cx - 3, cy + 4, 6, 1, c_ico);
        fill_rect(cv, cx - 9, cy - 1, 3, 2, c_ico);
        fill_rect(cv, cx - 7, cy - 3, 1, 6, c_ico);
        fill_rect(cv, cx + 6, cy - 1, 3, 2, c_ico);
        fill_rect(cv, cx + 6, cy - 3, 1, 6, c_ico);
        fill_circle(cv, cx, cy, 1, accent);
    }

    /* Subtle dot separators */
    fill_circle(cv, 122, cy, 1, c_dim);
    fill_circle(cv, 222, cy, 1, c_dim);

    /* 2) Center: Knurled Rotary Dial icon + left/right arrows (cx = 172) */
    {
        int cx = 172;
        /* Left/right step triangles */
        fill_rect(cv, cx - 22, cy - 1, 2, 2, accent);
        fill_rect(cv, cx - 20, cy - 3, 2, 6, accent);
        fill_rect(cv, cx + 20, cy - 1, 2, 2, accent);
        fill_rect(cv, cx + 18, cy - 3, 2, 6, accent);
        /* Knurled dial wheel cylinder */
        stroke_rrect(cv, cx - 13, cy - 7, 26, 14, 4, 1, c_ico);
        for (int kx = -8; kx <= 8; kx += 4) {
            fill_rect(cv, cx + kx, cy - 5, 1, 10, (kx == 0) ? accent : c_dim);
        }
    }

    /* 3) Right: Rounded Close (X) icon (cx = 272) */
    {
        int cx = 272;
        stroke_rrect(cv, cx - 14, cy - 10, 28, 20, 5, 1, RGBA(255, 255, 255, 68));
        draw_line(cv, cx - 5, cy - 5, cx + 5, cy + 5, 2, c_ico);
        draw_line(cv, cx + 5, cy - 5, cx - 5, cy + 5, 2, c_ico);
    }
}

void gx9_ctrl_render_slice(const gx9_ui_state_t *st, u32 sel, u32 ly, u32 lh, u32 alpha_q8, u32 *buf_wxlh)
{
    for (u32 i = 0u; i < CC_W * lh; i++) buf_wxlh[i] = 0u;
    if (!st || lh == 0u) return;

    cv_t cv;
    cv.buf     = buf_wxlh;
    cv.rx      = 0;
    cv.ry      = (int)ly;
    cv.rw      = (int)CC_W;
    cv.rh      = (int)lh;
    cv.y_slide = 0;
    cv.accent  = g_theme_colors[st->prefs.theme % UI_THEME_COUNT];

    const u32 f_uni = 1u; /* Unified enlarged F1 typography across header & all 9 tiles */
    int fh = font_lh(f_uni);

    /* Deeper frosted obsidian glass backdrop */
    fill_rrect(&cv, 0, 0, (int)CC_W, (int)CC_H, 14, RGBA(10, 13, 18, 255));
    stroke_rrect(&cv, 0, 0, (int)CC_W, (int)CC_H, 14, 1, RGBA(255, 255, 255, 76));

    /* Top compact header (y=0..44, unified F1 font) */
    int hy = (44 - fh) / 2;
    fill_circle(&cv, 18, 22, 4, st->lut_enabled ? cv.accent : C_TXT_DIM);
    draw_text_clip(&cv, f_uni, 28, hy, 212, st->film_name ? st->film_name : "NOVA", C_TXT);
    draw_text_right(&cv, f_uni, (int)CC_W - 14, hy,
                    st->lut_enabled ? L(st, "LUT 开", "LUT ON") : L(st, "LUT 关", "LUT OFF"),
                    st->lut_enabled ? cv.accent : C_TXT_SUB);
    fill_rect(&cv, 12, 44, (int)CC_W - 24, 1, RGBA(255, 255, 255, 42));

    static const char * const lbl_cn[CC_ITEMS] = {
        "胶卷", "浓度", "水印",
        "色彩密度", "对比度", "颗粒",
        "HDF", "高光滚降", "暗角"
    };
    static const char * const lbl_en[CC_ITEMS] = {
        "Film", "Strength", "WM",
        "Density", "Contrast", "Grain",
        "HDF", "Rolloff", "Vignette"
    };

    int sel_bar_pct = 0, sel_bipolar = 0, sel_act = 0;

    /* 3x3 Grid Tiles (unified F1 labels & values) */
    for (u32 i = 0u; i < CC_ITEMS; i++) {
        int col = (int)(i % 3u);
        int row = (int)(i / 3u);
        int rx = CC_GRID_X0 + col * (CC_TILE_W + CC_GAP_X);
        int ry = CC_GRID_Y0 + row * (CC_TILE_H + CC_GAP_Y);
        int foc = (i == sel);

        char vbuf[16];
        int act = 0, pct = 0, bip = 0;
        gx9_ctrl_fmt_tile(st, i, vbuf, &act, &pct, &bip);
        if (foc) {
            sel_bar_pct = pct;
            sel_bipolar = bip;
            sel_act = act;
        }

        u32 bg = foc ? RGBA(38, 45, 60, 255) : RGBA(22, 26, 36, 255);
        u32 bd = foc ? cv.accent : (act ? RGBA(255, 255, 255, 76) : RGBA(255, 255, 255, 36));
        fill_rrect(&cv, rx, ry, CC_TILE_W, CC_TILE_H, 10, bg);
        stroke_rrect(&cv, rx, ry, CC_TILE_W, CC_TILE_H, 10, foc ? 2 : 1, bd);

        /* Label (row 1, unified F1) */
        draw_text_center(&cv, f_uni, rx + CC_TILE_W / 2, ry + 10, CC_TILE_W - 6,
                         L(st, lbl_cn[i], lbl_en[i]),
                         foc ? C_TXT : C_TXT_SUB);

        /* Value (row 2, unified F1) */
        u32 vcol = foc ? cv.accent : (act ? C_TXT : C_TXT_SUB);
        draw_text_center(&cv, f_uni, rx + CC_TILE_W / 2, ry + 44, CC_TILE_W - 8, vbuf, vcol);

        /* Minimalist progress bar (row 3) */
        int bx = rx + 12, by = ry + 86, bw = CC_TILE_W - 24;
        fill_rrect(&cv, bx, by, bw, 5, 2, RGBA(48, 55, 70, 255));
        u32 fcol = foc ? cv.accent : (act ? RGBA(226, 232, 244, 255) : RGBA(104, 114, 132, 255));
        if (bip) {
            int mid = bx + bw / 2;
            int pos = bx + (bw * pct) / 100;
            if (pos > mid) fill_rrect(&cv, mid, by, pos - mid, 5, 2, fcol);
            else if (pos < mid) fill_rrect(&cv, pos, by, mid - pos, 5, 2, fcol);
            fill_rect(&cv, mid, by - 1, 1, 7, RGBA(255, 255, 255, 118));
        } else if (pct > 0) {
            int fw = (bw * pct) / 100;
            if (fw < 5) fw = 5;
            fill_rrect(&cv, bx, by, fw, 5, 2, fcol);
        }
    }

    /* Bottom Touch Adjustment Bar (y=390..422): pure geometric [-]  [slider]  [+] icons */
    fill_rrect(&cv, CC_BAR_X, CC_BAR_Y, CC_BAR_W, CC_BAR_H, 9, RGBA(24, 29, 39, 255));
    stroke_rrect(&cv, CC_BAR_X, CC_BAR_Y, CC_BAR_W, CC_BAR_H, 9, 1, RGBA(255, 255, 255, 54));
    int bcy = CC_BAR_Y + CC_BAR_H / 2;
    /* Pure minus icon */
    fill_rect(&cv, CC_BAR_X + 16, bcy - 1, 12, 2, C_TXT);
    /* Pure plus icon */
    fill_rect(&cv, CC_BAR_X + CC_BAR_W - 28, bcy - 1, 12, 2, C_TXT);
    fill_rect(&cv, CC_BAR_X + CC_BAR_W - 23, bcy - 6, 2, 12, C_TXT);
    fill_rect(&cv, CC_BAR_X + 44, CC_BAR_Y + 6, 1, CC_BAR_H - 12, RGBA(255, 255, 255, 38));
    fill_rect(&cv, CC_BAR_X + CC_BAR_W - 45, CC_BAR_Y + 6, 1, CC_BAR_H - 12, RGBA(255, 255, 255, 38));

    /* Clean centered track + thumb inside middle of bottom bar (zero text clutter) */
    int sx = CC_BAR_X + 58, sw = CC_BAR_W - 116, sy = bcy - 2;
    fill_rrect(&cv, sx, sy, sw, 4, 2, RGBA(48, 55, 70, 255));
    int tpos = sx + (sw * sel_bar_pct) / 100;
    if (sel_bipolar) {
        int smid = sx + sw / 2;
        if (tpos > smid) fill_rrect(&cv, smid, sy, tpos - smid, 4, 2, cv.accent);
        else if (tpos < smid) fill_rrect(&cv, tpos, sy, smid - tpos, 4, 2, cv.accent);
        fill_rect(&cv, smid, sy - 2, 1, 8, RGBA(255, 255, 255, 130));
    } else if (sel_bar_pct > 0) {
        fill_rrect(&cv, sx, sy, tpos - sx, 4, 2, cv.accent);
    }
    fill_circle(&cv, tpos, bcy, 6, sel_act ? cv.accent : C_TXT);

    /* Footer pure-icon key legend (y=428..452: D-pad | Dial | Close X) */
    gx9_ctrl_draw_footer_icons(&cv, cv.accent);

    /* Post-pass: deepened frosted OSD alpha (~80% backdrop, ~88% tiles, ~96..100% text/icons) */
    if (alpha_q8 > 256u) alpha_q8 = 256u;
    for (u32 i = 0u; i < CC_W * lh; i++) {
        u32 p = buf_wxlh[i];
        if (p == 0u) continue;
        u32 r = (p >> 24) & 0xffu;
        u32 g = (p >> 16) & 0xffu;
        u32 b = (p >>  8) & 0xffu;
        u32 mx = (r > g) ? r : g;
        if (b > mx) mx = b;
        u32 a;
        if (mx <= 22u)      a = 204u;
        else if (mx <= 68u) a = 204u + ((mx - 22u) * 34u) / 46u;
        else                a = 238u + ((mx - 68u) * 17u) / 187u;
        a = (a * alpha_q8 + 128u) >> 8;
        if (a > 255u) a = 255u;
        buf_wxlh[i] = (p & 0xffffff00u) | a;
    }
}
#endif
