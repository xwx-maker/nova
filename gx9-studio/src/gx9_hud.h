/* NOVA GX9 v15 — Authentic Hardware-Bound 3:2 Minimalist Hasselblad Live View HUD (Zero-FPU!)
 *   - Exact 3:2 GX9 LCD layout (48px left bar + uncropped 4:3 center + 48px right bar)
 *   - Circular Mode Badge (aspect-corrected perfect circle on 3:2 LCD) + Mode-aware active underline (A/S/M)
 *   - Preserves Panasonic's 3 native right-edge touch tabs (Color Filter / < / Fn at x=800..863, y=200..439)
 *   - Preserves OEM Hardware Plane A (native histogram, AF box, spirit level) in Live View
 *   - Apple-style Circular Battery Ring (Green >20%, Red <=20%, rounded caps, centered %) + Vertical Mini EV above native tabs
 *   - Enlarged left-bar typography & vector icons, 2-line A/WB readout, and Fn-drawer yield
 */
#pragma once
#include "../sdk/gx9.h"
#include "gx9_post.h"

/* Protected rectangle on rear 864x480 LCD where Panasonic's 3 native right-edge Fn touch tabs live */
#define HUD_NATIVE_FN_X0 800u
#define HUD_NATIVE_FN_Y0 200u
#define HUD_NATIVE_FN_Y1 440u
/* Full-height expanded native Fn4..Fn8 / Touch-Menu drawer yield boundary (x=708..863 untouched!) */
#define HUD_FN_OPEN_X0   708u

enum {
    HUD_MODE_P     = 0,
    HUD_MODE_A     = 1,
    HUD_MODE_S     = 2,
    HUD_MODE_M     = 3,
    HUD_MODE_IA    = 4,
    HUD_MODE_C     = 5,
    HUD_MODE_MOVIE = 6
};

enum {
    HUD_QUAL_JPG   = 0,
    HUD_QUAL_RAW   = 1,
    HUD_QUAL_RAWJ  = 2
};

enum {
    HUD_FLASH_OFF  = 0,
    HUD_FLASH_AUTO = 1,
    HUD_FLASH_ON   = 2,
    HUD_FLASH_SLOW = 3
};

enum {
    HUD_METER_MULTI  = 0,
    HUD_METER_CENTER = 1,
    HUD_METER_SPOT   = 2
};

#ifndef GX9_GRID_DEFINED
#define GX9_GRID_DEFINED
#define HUD_GRID_OFF HUD_GRID_OFF
enum {
    HUD_GRID_OFF    = 0,
    HUD_GRID_THIRDS = 1, /* 三分法 */
    HUD_GRID_GRID16 = 2, /* 4x4 网格 */
    HUD_GRID_DIAG   = 3, /* 对角线 */
    HUD_GRID_GOLDEN = 4, /* 黄金分割 */
    HUD_GRID_COUNT  = 5
};
#endif

typedef struct {
    u8  lut_enabled;
    u8  wm_enabled;
    u8  bat_pct;        /* 0..100 (<=20 renders Apple Red ring, >20 renders Apple Green ring) */
    u8  ev_valid;
    i8  ev_thirds;      /* -15..+15 in 1/3 EV steps (0 = 0.0, +1 = +0.3, -2 = -0.7) */
    u8  show_lut_badge; /* Custom HUD only. */
    u8  mode_kind;      /* HUD_MODE_* (drives bottom active underline: A=Av, S=Tv, M=Both, P/iA=None) */
    u8  is_mf;          /* 0 = AF, 1 = MF (highlights MF badge) */
    u8  qual_mode;      /* HUD_QUAL_JPG / HUD_QUAL_RAW / HUD_QUAL_RAWJ */
    u8  flash_mode;     /* HUD_FLASH_OFF / AUTO / ON / SLOW */
    u8  meter_mode;     /* HUD_METER_MULTI / CENTER / SPOT */
    u8  is_stabilized;  /* 1 = IS active */
    u8  iso_auto;       /* 1 = Auto ISO active */
    u8  preserve_fn;    /* 1 = keep x=800..863, y=200..439 transparent for Panasonic's 3 native Fn tabs */
    u8  fn_drawer_open; /* 1 = native Fn4..Fn8 / right touch drawer expanded -> yield x=708..863 across y=0..479! */
    u8  level_ori;      /* EXIF orientation for HUD level: 1=land, 3=land180, 6=port CW, 8=port CCW */
    u8  hud_grid;       /* HUD_GRID_* composition grid overlay */
    u32 shots_left;     /* remaining shots (9999 = "9999+") */
    char mode_str[4];   /* "A", "M", "S", "P", "C", "iA" */
    char af_str[6];     /* "AFS", "AFF", "AFC", "MF" */
    char wb_str[8];     /* "AWB", "AWBc", "DAY", "CLD", "SHD", "INC", "FLS", "WB1..4", "5200K", "10000K" */
    char film_name[28]; /* active film name (e.g., "Classic Chrome") */
    char clock_str[8];  /* "20:16" */
    int level_valid;    /* 1 = draw minimalist edge spirit level, 0 = hidden */
    int roll10;         /* tenths of a degree (e.g. +15 = +1.5 deg) */
    int pitch10;        /* tenths of a degree (e.g. -10 = -1.0 deg) */
    gx9_live_exif_t exif;
} gx9_hud_state_t;

/* Bind 4-bit AA fonts from NOVAUI.BIN v4 (f0=16pt, f1=20pt, f_wm=Futura-Medium 30pt) */
void gx9_hud_set_fonts(const u8 *f0, const u8 *f1, const u8 *f_wm);

/* Render one horizontal band [ry .. ry+rh) of the Custom 3:2 Minimalist HUD (864x480 RGBA8888) */
void gx9_hud_render_band(const gx9_hud_state_t *st, u32 ry, u32 rh, u32 *out_buf);

/* Render ONLY the spirit level (+ intersecting composition grid) inside [rx..rx+rw) x [ry..ry+rh) */
void gx9_hud_render_level_rect(const gx9_hud_state_t *st, u32 rx, u32 ry, u32 rw, u32 rh, u32 *out_buf);

/* Compute bounding {x, y, w, h} rects for roll and pitch spirit-level axes (w==0 when axis hidden) */
int gx9_hud_level_axis_rects(const gx9_hud_state_t *st, u32 roll_rect[4], u32 pitch_rect[4]);

/* Full-frame render convenience wrapper (used by host simulator & tests) */
void gx9_hud_render_full(const gx9_hud_state_t *st, u32 *out_864x480);
