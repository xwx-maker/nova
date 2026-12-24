/* NOVAX9-Port v8.3 — Chinese Touch Studio UI Renderer (864x480, Zero-FPU)
 *   - 13 Film-Matched Nano Banana 3 35mm Canisters (NOVAUI.BIN v3)
 *   - Silky-Smooth 4-Bit (16-Level) Anti-Aliased Larger Chinese & Barlow Fonts
 *   - 2-Pane Film Shelf Navigation (Left Category Focus <-> Right 4x3 Film Grid Focus)
 *   - Real Active 9x9x9 Film LUT Characteristic Tone Curve (Raw Film Baseline + Live White Curve)
 */
#pragma once
#include "../sdk/gx9.h"
#include "gx9_grade.h"
#include "gx9_cal.h"
#include "gx9_groups.h"
#include "gx9_post.h"

#define UI_CLEAR_CHUNK 72u
#define UI_SCR_W       864u
#define UI_SCR_H       480u
#define UI_BAND_H       16u
#define UI_BANDS       (UI_SCR_H / UI_BAND_H) /* 30 bands -> 54.0 KiB shared scratch (>= 53.75 KiB cube & peek!) */

#define SHELF_COLS      4u
#define SHELF_ROWS      3u
#define SHELF_PER_PAGE 12u

/* Live View Lumix LUT icon: empty black pillarbox under [A] (zero native icon overlap!) */

/* Left Minimalist Semi-Transparent Vertical LUT List Peek Overlay (248x432, rendered in 16px slices <= 15.8 KiB) */
#define PEEK_X          48u /* Flush against 48px left 4:3 pillarbox black bar (x=0..47) */
#define PEEK_Y          24u
#define PEEK_W         248u
#define PEEK_H         432u
#define PEEK_VISIBLE     7u

/* Hardware OSD Alpha=0x00 transparent Live View window inside UI_PAGE_ADJUST (bottom-left 1/4) */
#define ADJ_LV_X        18u
#define ADJ_LV_Y       250u
#define ADJ_LV_W       406u
#define ADJ_LV_H       184u

#define NOVAUI_MAGIC     0x4955564eu /* "NVUI" */
#define NOVAUI_VER       4u
#define NOVAUI_CAN_COUNT 13u
#define NOVAUI_MAX_SZ    224256u     /* 216 KiB RAM ceiling for single-font 4-bit F2 NOVAUI.BIN v4 (frees >100 KiB RAM!) */

enum {
    UI_PAGE_HOME      = 0u,  /* 大主菜单 */
    UI_PAGE_SHELF     = 1u,  /* 左侧分类 + 右侧 4x3 胶卷架 */
    UI_PAGE_FINETUNE  = 2u,  /* 胶卷微调 */
    UI_PAGE_ADJUST    = 3u,  /* 专业调整 */
    UI_PAGE_HSL       = 4u,  /* 8色段 HSL 分色 */
    UI_PAGE_INTERFACE = 5u,  /* 显示设置 */
    UI_PAGE_WATERMARK = 6u,  /* 相机直出水印 */
    UI_PAGE_TOOLS     = 7u,  /* 实用工具箱 */
    UI_PAGE_CAL       = 8u,  /* 屏显校色 */
    UI_PAGE_RENAME    = 9u,  /* 重命名自定义 LUT */
    UI_PAGE_LUT_MGR   = 10u, /* LUT 管理 */
    UI_PAGE_STUDIO=12u, UI_PAGE_COLOR=13u,
    UI_PAGE_PERSONAL  = 11u, /* 个性化 (主题颜色/直出水印/水印编辑) */
    UI_PAGE_ASSIST    = 14u, /* 拍摄辅助 (辅助模式/水平仪/构图线) */
    UI_PAGE_BIND=16u, UI_PAGE_GRID      = 15u, /* 构图线子菜单 (关闭/三分法/4x4网格/对角线/黄金分割) */
};

#define RENAME_KEYS "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- "
#define RENAME_MAX  20u

typedef struct {
    u8   cube_idx;      /* 0..23 index into g_cube_paths */
    u8   key;           /* 0..39 keyboard cursor */
    char edit[22];      /* edited name (max 20 chars) */
    const char *orig;   /* original display name */
} gx9_rename_t;

enum {
    HOME_FOCUS_FILM      = 0u,
    HOME_FOCUS_FINETUNE  = 1u,
    HOME_FOCUS_SHELF     = 2u,
    HOME_FOCUS_PERSONAL  = 3u,
    HOME_FOCUS_ASSIST    = 4u,
    HOME_FOCUS_ADJUST    = 5u,
    HOME_FOCUS_TOOLS     = 6u,
    HOME_FOCUS_COUNT     = 7u,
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

enum {
    UI_THEME_GOLD   = 0u, /* 松下金 */
    UI_THEME_LEICA  = 1u, /* 徕卡红 */
    UI_THEME_CYAN   = 2u, /* 极光青 */
    UI_THEME_MONO   = 3u, /* 纯白极简 */
    UI_THEME_FUJI   = 4u, /* 富士绿 */
    UI_THEME_KODAK  = 5u, /* 柯达橙 */
    UI_THEME_HASSEL = 6u, /* 哈苏蓝 */
    UI_THEME_SAKURA = 7u, /* 樱花粉 */
    UI_THEME_COUNT  = 8u,
};

enum {
    UI_NAV_FULL  = 0u,
    UI_NAV_MINI  = 1u,
    UI_NAV_HIDE  = 2u,
    UI_NAV_COUNT = 3u,
};

enum {
    ASSIST_OFF         = 0u,
    ASSIST_FALSE_COLOR = 1u,
    ASSIST_CLIPPING    = 2u,
    ASSIST_NIGHT_RED   = 3u,
    ASSIST_COUNT       = 4u,
};

/* Full-screen touch hit action types (shared between gx9_ui.c hit-tester & gx9_ldr.c touch handler) */
enum {
    UI_HIT_NONE         = 0u,
    UI_HIT_BACK         = 1u,
    UI_HIT_TOGGLE_LUT   = 2u,
    UI_HIT_FILM_PREV    = 3u,
    UI_HIT_FILM_NEXT    = 4u,
    UI_HIT_OPEN_PAGE    = 5u,  /* param = UI_PAGE_* */
    UI_HIT_SLIDER       = 6u,  /* param = row/id, val_pct = 0..100 */
    UI_HIT_ROW          = 7u,  /* param = row index */
    UI_HIT_SHELF_TAB    = 8u,  /* param = tab index (0..tab_count-1) */
    UI_HIT_SHELF_TILE   = 9u,  /* param = tile index (0..11) */
    UI_HIT_SHELF_PAGE   = 10u, /* param = 0 (prev) / 1 (next) */
    UI_HIT_FT_BTN       = 11u, /* param = 0 (save) / 1 (reset) */
    UI_HIT_HSL_BAND     = 12u, /* param = 0..7 */
    UI_HIT_PEEK         = 13u, /* toggle live view peek */
    UI_HIT_FAV_TOGGLE   = 14u, /* toggle active film favorite star */
    UI_HIT_THEME_SWATCH = 15u, /* param = 0..7 direct theme swatch tap */
    UI_HIT_PEEK_ITEM    = 16u, /* param = 0..PEEK_VISIBLE-1 item tap in vertical peek list */
    UI_HIT_PEEK_CAT     = 17u, /* cycle category in peek list */
    UI_HIT_PEEK_FT      = 18u, /* open Fine-Tune from peek */
};

typedef struct {
    u32 kind;      /* UI_HIT_* */
    u32 param;     /* row / page / tile / tab / band */
    int val_pct;   /* 0..100 horizontal ratio for continuous slider drag */
} gx9_ui_hit_t;

typedef struct {
    const char *name;
    u16 slot;
    u8  can_id;
    u8  is_fav;
    u8  is_active;
    u8  pad[3];
} gx9_shelf_tile_t;

enum {
    UI_SCALE_STD   = 0u, /* 标准 */
    UI_SCALE_LARGE = 1u, /* 放大 */
    UI_SCALE_XL    = 2u, /* 超大 (比放大再大一号!) */
    UI_SCALE_COUNT = 3u,
};

enum {
    UI_LANG_CN    = 0u, /* 简体中文 */
    UI_LANG_EN    = 1u, /* English */
    UI_LANG_COUNT = 2u,
};

typedef struct {
    u8 theme;
    u8 ui_scale;   /* 0=标准, 1=放大, 2=超大 (default 1 = 放大!) */
    u8 nav_mode;
    u8 lv_badge_on;
    u8 anim_on;
    u8 touch_on;   /* 1 = enable touch interaction (when hardware touch hook ready) */
    u8 lang;       /* 0 = 简体中文, 1 = English (reuses old pad[0] -> 100% CFG binary compatible!) */
    u8 custom_hud_on; /* 0 = 原厂界面, 1 = 极简 3:2 哈苏风取景 HUD (reuses old pad -> 100% CFG binary compatible!) */
} gx9_ui_prefs_t;

typedef struct {
    u32 page;
    u32 peek;
    u32 lut_enabled;
    u32 sd_busy;
    u32 cfg_saved_flash;
    u32 assist_mode;
    u32 cat_count;
    u32 active_cat;
    u32 fav_count;
    const char *cat_name_en;
    const char *cat_name_cn;
    u32 cat_color;
    u32 pos_in_cat;          /* 1-based */
    u32 total_in_cat;
    const char *film_name;
    u32 is_custom_cube;
    u32 cur_can_id;
    u32 is_fav;

    /* Left-Category + Right-4x3 Tiled Film Shelf page snapshot */
    gx9_shelf_tile_t shelf_tiles[SHELF_PER_PAGE];
    u32 shelf_tile_count;    /* 0..12 tiles on current page */
    u32 shelf_page;          /* 0-based page index */
    u32 shelf_pages;         /* total pages in active category */
    u32 shelf_sel_in_page;   /* 0..11 highlighted tile index */
    u32 shelf_focus_cat;     /* 0 = Right 4x3 film grid focused, 1 = Left category column focused! */

    /* Per-page cursors */
    u32 home_focus;
    u32 ft_row;
    u32 ft_scroll;
    u32 studio_row, fx_row;
    u32 adj_row;
    u32 adj_scroll;
    u32 hsl_band;
    u32 hsl_row;
    u32 iface_row;
    u32 iface_scroll;
    u32 wm_row;
    u32 wm_scroll;
    u8 logo;
    u8 hud_level_on;      /* 1 = draw minimalist edge spirit level (default ON, persisted via reserved_ovl bit 0) */
    u8 bind_row,bind_map; u8 hud_grid;          /* HUD_GRID_* composition grid overlay */
    u8 cool_edge;         /* 0..9 cool gray-cyan edge tint for vignette (global texture setting) */
    gx9_rename_t rename;
    gx9_cal_t cal;
    const gx9_cal_photo_t *cal_photo;
    u32 tools_row;
    u32 tools_bak_op;
    u32 personal_row;
    u32 assist_row;
    u32 grid_row;

    /* Vertical Preview List (g_ui.peek) snapshot */
    const char *peek_names[PEEK_VISIBLE];
    u16 peek_slots[PEEK_VISIBLE];
    u32 peek_count;
    u32 peek_sel_vis;
    u32 peek_scroll;

    /* SD Card LUT Manager (UI_PAGE_LUT_MGR) snapshot */
    u32 lmgr_row;
    u32 lmgr_scroll;
    u32 lmgr_count;
    u32 lmgr_enabled_cnt;
    u32 lmgr_en_mask;
    u8  lmgr_target_n;    /* Target convert grid: 17 or 9 (0 defaults to 17) */
    u32 lmgr_hi_cnt;      /* Count of SD cubes with size > target */
    u8  lmgr_sizes[24];   /* Parsed LUT_3D_SIZE per SD cube (e.g. 33, 17, 9) */
    const char *lmgr_names[24];

    /* Active settings & diagnostics */
    u32 cube_count;
    u32 cube_enabled_count;
    int native_count;
    u32 total_luts;
    u32 grain_shots;
    u32 wm_shots;
    u32 key_ok, hud_ok, isp_ok, grain_ok, assets_ok, touch_ok;
    u32 ram_free_kb;
    u32 sd_free_mb;
    u32 sd_total_mb;
    char clock_str[8];
    char date_str[16];
    char toast_msg[40];
    u32  toast_ticks;

    i8  film_wb_ab;
    i8  film_wb_gm;
    gx9_recipe_t    rec;
    gx9_ui_prefs_t  prefs;
    gx9_wm_cfg_t    wm;
    gx9_live_exif_t live_exif;
    gx9_vscope_pt_t vscope[GX9_VSCOPE_PTS];
    u32 cc24[24];
    u16 raw_curve_q14[GX9_CURVE_PTS]; /* Active film LUT's intrinsic neutral-gray tone curve */
    u16 lut_curve_q14[GX9_CURVE_PTS]; /* Live combined curve (film LUT + fine-tune/adjust) */
    u32 curve_valid;                  /* 1 = plot real 9x9x9 LUT curves above */

    const char *tab_names[12];
    u32 tab_ids[12];
    u16 tab_counts[12];
    u32 tab_count;
} gx9_ui_state_t;

int gx9_ui_init_assets(const u8 *blob, u32 len);
const u8 *gx9_ui_get_font_v2(u32 font_idx);
const u8 *gx9_ui_get_font_wm(void);
const u8 *gx9_ui_get_m43_mask(void);

u32 gx9_ui_pick_canister(const char *cat_name, const char *film_name, int is_custom_cube);
const char *gx9_ui_cat_cn(const char *raw_cat);
const char *gx9_ui_cat_name(const char *raw_cat, int is_en);
const char *gx9_ui_film_desc_cn(const char *cat_name, const char *film_name, int is_custom_cube);
const char *gx9_ui_film_desc(const char *cat_name, const char *film_name, int is_custom_cube, int is_en);

/* Full-screen touch hit test (coordinates in 864x480 LCD pixel space) */
int gx9_ui_hit_test(const gx9_ui_state_t *st, int tx, int ty, gx9_ui_hit_t *out);

void gx9_ui_render_rect(const gx9_ui_state_t *st, u32 rx, u32 ry, u32 rw, u32 rh, int y_slide_px, u32 *out_buf);
static inline void gx9_ui_render_band(const gx9_ui_state_t *st, u32 band_y, u32 *band_buf)
{
    gx9_ui_render_rect(st, 0u, band_y, UI_SCR_W, UI_BAND_H, 0, band_buf);
}

void gx9_ui_render_peek_slice(const gx9_ui_state_t *st, u32 ly, u32 lh, u32 *buf_720xlh);
void gx9_ui_render_peek_slice_alpha(const gx9_ui_state_t *st, u32 ly, u32 lh, u32 alpha_q8, u32 *buf_720xlh);
void gx9_ui_render_peek_bar(const gx9_ui_state_t *st, u32 *buf_720x52);

/* Direct zero-scratch-RAM pure-black LUT conversion progress screen (zero flicker during CPU compute!) */
void gx9_ui_draw_cvt_fb(u32 *fb, u32 w, u32 h, u32 stride_px, u32 theme, int is_en,
                        u32 tgt_n, u32 cur_idx, u32 total, u32 permille);

void gx9_osd_blit_cached(u32 fb_cached, u32 bx, u32 by, u32 bw, u32 bh, const u32 *src, u32 src_stride_px);
void gx9_osd_blit_scaled_cached(u32 fb_cached, u32 disp_stride_b,
                                u32 dst_ox, u32 dst_oy, u32 dst_w, u32 dst_h,
                                u32 src_w, u32 src_h, u32 src_y0, u32 band_h,
                                const u32 *src_band, u32 src_stride_px);
void gx9_osd_clear_cached(u32 fb_cached, u32 bx, u32 by, u32 bw, u32 bh, u32 *zero_row);
void gx9_osd_clear_stride_cached(u32 fb_cached, u32 disp_stride_b, u32 bx, u32 by, u32 bw, u32 bh, u32 *zero_row);
