/* GX9 v8.0 Studio Grading & Vectorscope Engine (Zero-FPU, freestanding ARMv7-A)
 *   - Exposure, Contrast, Shadows, Highlights, Blacks, Whites, Saturation, WB, Vignette
 *   - 8-Band HSL Colour Mixer (Red/Org/Yel/Grn/Cyn/Blu/Pur/Mag)
 *   - Real-Time Color Vectorscope (YCbCr Cb/Cr polar projection) + 24-Patch ColorChecker
 */
#pragma once
#include "../sdk/gx9.h"

typedef signed char  i8;
typedef signed short i16;

#define GX9_HSL_BANDS   8u
#define GX9_VSCOPE_PTS  30u
#define GX9_CURVE_PTS   33u

/* Per-film controls stored after the legacy config checksum. */
enum { FX_ROLL, FX_DENSITY, FX_HDF, FX_DYNAMIC, FX_WHEEL, FX_CNR=10, FX_COUNT=11 };
typedef struct { i8 value[FX_COUNT]; } gx9_effects_t;
extern gx9_effects_t gx9_fx;
typedef struct {
    u8  strength;        /* 0..100 step 5 (default 100) */
    i8  exposure;        /* -10..+10 (-2.0..+2.0 EV, step 0.2 EV) */
    i8  contrast;        /* -9..+9 */
    i8  shadows;         /* -9..+9 */
    i8  highlights;      /* -9..+9 */
    i8  blacks;          /* -9..+9 */
    i8  whites;          /* -9..+9 */
    i8  saturation;      /* -9..+9 */
    i8  warmth;          /* -9..+9 (linear WB amber/blue) */
    i8  tint;            /* -9..+9 (linear WB green/magenta) */
    i8  vignette;        /* -9..+9 (negative = dark edges, positive = light edges) */
    u8  tone_preset;     /* 0..7: STOCK/FILMS/DEEP/MATTE/MNOD/CIND/CINV/VLOG */
    u8  film_wb_off;     /* 0 = auto Film WB ON, 1 = OFF */
    u8  grain_level;     /* 0..6: OFF / S-LO..S-HI / L-LO..L-HI */
    i8  hsl_h[GX9_HSL_BANDS]; /* -9..+9 Hue */
    i8  hsl_s[GX9_HSL_BANDS]; /* -9..+9 Saturation */
    i8  hsl_l[GX9_HSL_BANDS]; /* -9..+9 Luminance */
    u8  used;            /* 1 = customized by user */
    i8  ft_contrast;     /* -9..+9 (Independent Film Fine-Tune contrast; reuses pad[0] -> 100% CFG compat!) */
    i8  ft_saturation;   /* -9..+9 (Independent Film Fine-Tune saturation; reuses pad[1] -> 100% CFG compat!) */
    u8  halation;        /* 0..9: Film Halation glow intensity (reuses pad[2] -> 100% CFG compat!) */
    u8  pad[2];
} gx9_recipe_t;          /* 44 bytes exact */

typedef struct {
    i8  src_cb;          /* -64..+63 original Cb */
    i8  src_cr;          /* -64..+63 original Cr */
    i8  dst_cb;          /* -64..+63 graded Cb */
    i8  dst_cr;          /* -64..+63 graded Cr */
    u32 rgba;            /* display color of graded point */
} gx9_vscope_pt_t;

void gx9_recipe_reset(gx9_recipe_t *r);
void gx9_recipe_reset_finetune(gx9_recipe_t *r);
int  gx9_recipe_is_modified(const gx9_recipe_t *r);
int  gx9_recipe_curve_active(const gx9_recipe_t *r);
int  gx9_recipe_hsl_active(const gx9_recipe_t *r);

const char *gx9_hsl_band_name_cn(u32 band);
const char *gx9_hsl_band_name(u32 band);
u32  gx9_hsl_band_rgba(u32 band);
u8   gx9_hsl_band_angle(u32 band);
int  gx9_cc24_matches_band(u32 patch_idx, u32 hsl_band);

/* Evaluate full Q14 Tone Curve (Exposure + Contrast + Shadows + Highlights + Blacks + Whites) */
int  gx9_curve_eval_q14(const gx9_recipe_t *r, int y_q14);

/* Build graded 729-node hardware 3D LUT (Zero-FPU) */
void gx9_grade_build_hw_lut(const u32 *raw_nodes,
                            const u8 *id_y, const u8 *id_cb, const u8 *id_cr,
                            const u8 *dither_q,
                            const gx9_recipe_t *r,
                            int hw_wb_offload,
                            u32 *out_nodes);

/* Build shooting assist 3D LUTs (Tools -> 拍摄辅助视图: False Color / Highlight Clipping / Night Vision) */
void gx9_grade_build_false_color_lut(const u8 *id_y, u32 *out_nodes);
void gx9_grade_build_clipping_lut(const u8 *id_y, const u8 *id_cb, const u8 *id_cr, u32 *out_nodes);
void gx9_grade_build_night_lut(const u8 *id_y, u32 *out_nodes);

/* Continuous recipe-aware Vectorscope (12-pt hue ring + 6 mid spokes + 11 Macbeth + 1 WB center) & 24-patch ColorChecker */
void gx9_eval_vectorscope_live(const u32 *raw_hw_nodes, const gx9_recipe_t *r,
                               int wb_ab, int wb_gm,
                               gx9_vscope_pt_t out_pts[GX9_VSCOPE_PTS]);
void gx9_eval_colorchecker_live(const u32 *raw_hw_nodes, const gx9_recipe_t *r,
                                u32 out_rgba[24]);

/* Legacy direct-LUT wrappers */
void gx9_eval_vectorscope(const u32 *graded_hw_nodes, int wb_ab, int wb_gm,
                          gx9_vscope_pt_t out_pts[GX9_VSCOPE_PTS]);
void gx9_eval_colorchecker(const u32 *graded_hw_nodes, u32 out_rgba[24]);

/* Sample real 33-point neutral-gray luminance curve (Q14: 0..16384) directly from a 9x9x9 3D LUT! */
void gx9_eval_lut_curve(const u32 *hw_nodes, u16 out_q14[GX9_CURVE_PTS]);
