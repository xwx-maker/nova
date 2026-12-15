/* NOVA GX9 v12.0+ — LUT Floating Card Renderer (8 rows x 34 px, smoked glass, Zero-FPU)
 *
 * The card lives in the OSD overlay layer written by gx9_hud_before() (GX9_HUD_SITE,
 * right before eglSwapBuffers present). All pixels are 0xRRGGBBAA like the OSD buffer;
 * the low byte alpha is composited by the display layer, so the card does NOT freeze
 * or touch the live view pixels.
 *
 * Geometry follows port/gx9/navv4/nav_float.h (8 x 34 px list, 320x368 card, glass alpha
 * 148) shifted right of nova-gx9's 48 px left pillarbox: x=52..372, y=56..424. It stays
 * clear of the left/right HUD bars, the bottom readout (y>=439) and Panasonic's native
 * right-edge Fn area (x>=708 full-height yield / x=800..863 @ y=200..439).
 */
#pragma once
#include "../sdk/gx9.h"

#define GX9_FLT_X          52u
#define GX9_FLT_Y          56u
#define GX9_FLT_W         320u
#define GX9_FLT_H         368u
#define GX9_FLT_ROW_H      34u
#define GX9_FLT_ROWS        8u
#define GX9_FLT_LIST_Y     (GX9_FLT_Y + 53u)
#define GX9_FLT_FOOT_Y     (GX9_FLT_LIST_Y + GX9_FLT_ROWS * GX9_FLT_ROW_H + 5u)
#define GX9_FLT_BAR_Y      (GX9_FLT_FOOT_Y + 26u)
#define GX9_FLT_HEAD_Y     (GX9_FLT_Y + 46u)

/* The rectangle the card occupies INCLUDING the 1 px frosted border (nothing outside is written). */
#define GX9_FLT_RECT_X     (GX9_FLT_X - 1u)
#define GX9_FLT_RECT_Y     (GX9_FLT_Y - 1u)
#define GX9_FLT_RECT_W     (GX9_FLT_W + 2u)
#define GX9_FLT_RECT_H     (GX9_FLT_H + 2u)

#define GX9_FLT_GLASS_A    148u   /* 70% of the old 0xD4 (212) */

enum {
    GX9_FLT_ROW_OFF  = 0u,        /* virtual "OFF" row */
    GX9_FLT_ROW_NLUT = 1u,        /* NOVALUTS.BIN curated record */
    GX9_FLT_ROW_CUBE = 2u         /* custom .cube in My LUTs */
};

typedef struct {
    u32 open;                     /* 1 = card live */
    u32 enabled;                  /* g_ldr.lut_enabled */
    u32 strength;                 /* 0..100 (10 % steps in the card) */
    u32 total;                    /* catalog rows in current category, excluding OFF */
    u32 sel;                      /* 0 = OFF, 1..total = catalog row */
    u32 scroll;                   /* first visible row (row 0 = OFF) */
    const char *row_name[GX9_FLT_ROWS];
    u8          row_kind[GX9_FLT_ROWS]; /* GX9_FLT_ROW_* */
} gx9_float_state_t;

/* Bind the NOVAUI.BIN v4 font blocks (called from gx9_load_ui_assets_from_sd). */
void gx9_float_set_fonts(const u8 *f0, const u8 *f1, const u8 *fwm);

/* Draw/clear one horizontal band [ry, ry+rh) of the card into an 864-wide 0xRRGGBBAA
 * band buffer (same layout as gx9_hud_render_band / g_band_buf).
 * Only pixels inside GX9_FLT_RECT_X/Y/W/H are touched. Returns 1 if band intersects. */
int gx9_float_draw_band(const gx9_float_state_t *st, u32 *band_buf, u32 ry, u32 rh);

/* Compile-time geometry guards (nova-gx9 HUD protected areas). */
#if (GX9_FLT_RECT_X < 48u)
#error "LUT float card must stay right of the 48 px left HUD pillarbox"
#endif
#if ((GX9_FLT_RECT_X + GX9_FLT_RECT_W) > 708u)
#error "LUT float card must stay clear of HUD_FN_OPEN_X0 (708)"
#endif
#if ((GX9_FLT_RECT_Y + GX9_FLT_RECT_H) > 439u)
#error "LUT float card must stay above the bottom HUD readout (y=439)"
#endif
