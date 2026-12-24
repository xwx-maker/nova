/* GX9 Still JPEG Post-Processing Engine v10.0 (Zero-FPU, JPEG-only, RAW untouched!)
 * Runs cleanly inside worker 0x0403b572 -> gx9_grain_blend_hook(rq) band-by-band:
 *   1. True 0.00%-Crop Uniform-Aspect Gallery Frame Rescaler (Landscape + Adaptive Portrait CW/CCW!)
 *   2. G9 Organic Film Grain (6 levels, applied only to inner photo, never noisy on gallery frame!)
 *   3. Rich Optical Radial Vignette (strong smooth lens falloff + natural dark-corner chroma rolloff)
 *   4. Hardware-Verified Signed-Chroma Direct-Out Watermark with:
 *        - User's Micro Four Thirds 4-Bar Crest (in WM_STYLE_HASSY_WHITE!)
 *        - Hasselblad-Style Geometric Wide-Tracked Font (Futura-Medium 4-bit AA)
 *        - Adaptive Portrait (竖拍) 90 deg Rotation (EXIF-6 CW & EXIF-8 CCW)
 *        - Real-Time Auto-EXIF (Aperture / Shutter / ISO / Focal Length)
 */
#pragma once
#include "../sdk/gx9.h"

typedef signed char  i8;
typedef signed short i16;

enum {
    WM_STYLE_FUJI_WHITE  = 0u, /* 极简白框 (无裁切白框 + 橙点极简底栏) */
    WM_STYLE_HASSY_WHITE = 1u, /* 居中白框 (M43 徽章 + 哈苏风格居中排版) */
    WM_STYLE_DARK_BAR    = 2u, /* 暗黑极简 (无裁切黑框 + 松下金点) */
    WM_STYLE_CORNER      = 3u, /* 极简透明角标 */
    WM_STYLE_DATE        = 4u, /* 复古胶片日期印 */
    WM_NEW_YEAR=5u, WM_XMAS=6u, WM_OVERLAY=7u, WM_STYLE_COUNT=8u,
    WM_STYLE_WHITE_BAR   = WM_STYLE_FUJI_WHITE,
};

enum {
    WM_POS_BR     = 0u, /* 右下角 */
    WM_POS_BL     = 1u, /* 左下角 */
    WM_POS_CENTER = 2u, /* 底部居中 */
    WM_POS_COUNT  = 3u,
};

enum {
    WM_CONTENT_GX9_FILM  = 0u, /* LUMIX DC-GX9 | <FILM> */
    WM_CONTENT_GX9_ONLY  = 1u, /* LUMIX DC-GX9 */
    WM_CONTENT_NOVA_FILM = 2u, /* NOVA FILM | <FILM> */
    WM_CONTENT_FILM_ONLY = 3u, /* <FILM> */
    WM_CONTENT_COUNT     = 4u,
};

enum {
    WM_SIZE_SMALL  = 0u,
    WM_SIZE_MEDIUM = 1u,
    WM_SIZE_LARGE  = 2u,
    WM_SIZE_COUNT  = 3u,
};

/* Camera orientation for Adaptive Portrait Watermarks */
enum {
    WM_ORIENT_LANDSCAPE    = 0u, /* Horizontal (normal) */
    WM_ORIENT_PORTRAIT_CW  = 1u, /* 90 deg CW / EXIF-6 (visual bottom = sensor left x=0) */
    WM_ORIENT_PORTRAIT_CCW = 2u, /* 90 deg CCW / EXIF-8 (visual bottom = sensor right x=w-1) */
};

#define WM_EXIF_OFF    0u
#define WM_EXIF_AUTO   1u
#define WM_AP_COUNT   14u /* 0=关闭, 1=自动, 2=f/1.4 .. 13=f/16 */
#define WM_TV_COUNT   11u /* 0=关闭, 1=自动, 2=1/15s .. 10=1/4000s */
#define WM_ISO_COUNT   9u /* 0=关闭, 1=自动, 2=ISO 100 .. 8=ISO 6400 */

typedef struct {
    u8 enabled;     /* 0=关, 1=开 */
    u8 style;       /* WM_STYLE_* */
    u8 pos;         /* WM_POS_* */
    u8 content;     /* WM_CONTENT_* */
    u8 size;        /* WM_SIZE_* */
    u8 ap_idx;      /* 0=关, 1=自动, 2..WM_AP_COUNT-1 */
    u8 tv_idx;      /* 0=关, 1=自动, 2..WM_TV_COUNT-1 */
    u8 iso_idx;     /* 0=关, 1=自动, 2..WM_ISO_COUNT-1 */
} gx9_wm_cfg_t;

typedef struct {
    i16 av_apex256; /* Live Aperture APEX*256 */
    i16 tv_apex256; /* Live Shutter  APEX*256 */
    u32 iso;        /* Live Integer ISO */
    u32 fl100;      /* Live Focal Length x 100 */
    u8  av_ok;
    u8  tv_ok;
    u8  iso_ok;
    u8  fl_ok;
} gx9_live_exif_t;

typedef struct {
    int active;        /* 1 = framed gallery layout active */
    u32 orient;        /* WM_ORIENT_* (0=landscape, 1=portrait CW, 2=portrait CCW) */
    u32 pad_x;         /* left photo offset in sensor X (px, even) */
    u32 pad_t;         /* top photo offset in sensor Y (px, even) */
    u32 inner_w;       /* scaled photo width in sensor X (px, even) */
    u32 inner_h;       /* scaled photo height in sensor Y (px, even) */
    u32 bar_h;         /* watermark chin thickness (px along visual bottom edge) */
    u32 src_x_off;     /* symmetric horizontal source center-crop offset (0 in landscape) */
    u32 src_y_off;     /* symmetric vertical source center-crop offset (0 in portrait) */
    u32 src_crop_w;    /* active source width sampled into inner_w (keeps exact 1:1 circles!) */
    u32 src_crop_h;    /* active source height sampled into inner_h (keeps exact 1:1 circles!) */
    u32 sym_two_band;  /* 1 = fallback independent 2-band mode when full_y unavailable */
    u32 y_step_q16;    /* Q16 vertical step (Band 0 or uniform) */
    u32 y_step_b1_q16; /* Q16 vertical step for Band 1 in fallback 2-band mode */
} gx9_gallery_geom_t;

/* Bind Hasselblad-style geometric AA font (Futura-Medium) and M43 4-bar crest alpha mask from NOVAUI.BIN */
void gx9_post_set_aa_font(const u8 *font_v2_block);
void gx9_post_set_m43_mask(const u8 *m43_mask_block);

/* Zero-FPU Panasonic APEX, ISO & Focal-Length formatters + option label helpers */
int         gx9_fmt_aperture(char *buf, int av_apex256);
int         gx9_fmt_shutter(char *buf, int tv_apex256);
int         gx9_fmt_iso(char *buf, u32 iso);
int         gx9_fmt_focal(char *buf, u32 fl100);
const char *gx9_wm_ap_label(u32 idx);
const char *gx9_wm_tv_label(u32 idx);
const char *gx9_wm_iso_label(u32 idx);
int         gx9_wm_format_exif(const gx9_wm_cfg_t *wm, const gx9_live_exif_t *live, char *out, u32 max_len);

/* Compute 0.00%-crop exact-aspect gallery border geometry for (W x H) and orientation */
void gx9_post_calc_gallery_orient(u32 w, u32 full_h, const gx9_wm_cfg_t *wm,
                                  int in_place, int two_band_sym, u32 orient,
                                  gx9_gallery_geom_t *out);
void gx9_post_calc_gallery(u32 w, u32 full_h, const gx9_wm_cfg_t *wm,
                           int in_place, int two_band_sym,
                           gx9_gallery_geom_t *out);

/* Render one horizontal band [band_y .. band_y+h) of an uncropped gallery frame */
int gx9_post_render_gallery_band(const u8 *src_y, const u8 *src_c, u32 src_stride,
                                 u32 src_y_base, u32 src_h,
                                 u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                 u32 band_y, u32 full_h, const gx9_wm_cfg_t *wm,
                                 const gx9_gallery_geom_t *geom);

/* Apply rich optical radial vignette + optional cool gray-cyan edge tint to a horizontal
 * YUV strip [band_y .. band_y+h) of (w x full_h).
 * vig: -9..+9 (negative darkens corners with smooth lens falloff + natural chroma rolloff).
 * cool_edge: 0..9 (tints vignette/frame edges cool gray-cyan; 0 = off). */
void gx9_post_apply_vignette_ex_yuv(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                     u32 band_y, u32 full_h, int vig, int cool_edge);
void gx9_post_apply_vignette_yuv(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                 u32 band_y, u32 full_h, int vig);
void gx9_post_apply_vignette(u8 *dy, u32 w, u32 h, u32 stride,
                             u32 band_y, u32 full_h, int vig);

/* Apply physically-inspired warm red-orange Cinema Film Halation (Zero-FPU, 2.6 KiB ring buffer, fast block-skip).
 * level: 0=OFF, 1..9 intensity. */
void gx9_post_apply_halation_yuv(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride, int level);

/* Render real-time direct-out watermark into YUV band (supports Landscape + Portrait CW/CCW!) */
void gx9_post_apply_watermark_orient(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                     u32 band_y, u32 full_h,
                                     const gx9_wm_cfg_t *wm,
                                     const gx9_gallery_geom_t *geom,
                                     const char *film_name,
                                     const char *date_str,
                                     const gx9_live_exif_t *live_exif,
                                     u32 orient);
void gx9_post_apply_watermark(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                              u32 band_y, u32 full_h,
                              const gx9_wm_cfg_t *wm,
                              const gx9_gallery_geom_t *geom,
                              const char *film_name,
                              const char *date_str,
                              const gx9_live_exif_t *live_exif);
