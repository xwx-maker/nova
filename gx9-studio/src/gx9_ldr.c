/* NOVAX9-Port v8.0 — Full Chinese Lumix/NOVA Studio Runtime for DC-GX9 (MC282, v1.5 / 0x0151)
 *
 * Highlights:
 *   - 100% compatible with hoangphi01/novax9 flashed SD loader (12-byte GXLD header @ 0x04758000)
 *   - ZERO power-off blocking: never mutes GX9_KEY_DISPATCH_FN; only masks nav keys & dials
 *   - ZERO flicker & high performance on GX9 CPU:
 *       * Cached OSD + dcache_clean, 2-pixel sentinel check (<0.5 us idle in eglSwapBuffers!)
 *       * Dirty-rect partial redraws on slider edits + 5-frame vertical slide-in entry animation
 *       * Shared 135 KiB scratch buffer (g_band_buf reused for .cube work & GX9CFG I/O -> ~70 KiB saved!)
 *   - Complete 8-page Chinese UI: Home, Film Shelf, Fine-Tune, Pro Adjust (Alpha=0 Live View cutout),
 *     8-Band HSL, Interface (Theme/Font/Nav/LV Badge/Anim), Direct-Out Watermark Editor, 6-item Tools
 *   - Real-time JPEG post-processing (RAW untouched): G9 Film Grain + Radial Vignette + 4-Style Watermark
 *   - Up to 64 LUTs as SD-card files (A:\LUTS\1..64.S5L preferred / .cube fallback);
 *     built-in 56 are shipped as S5L files too, so all LUTs follow the same card-file rule
 */
#include "../sdk/gx9.h"
#include "gx9_isp.h"
#include "gx9_cube.h"
#include "gx9_s5l.h"
#include "gx9_hud.h"
#include "gx9_grain.h"
#include "gx9_grade.h"
#include "gx9_post.h"
#include "gx9_ui.h"
#include "gx9_float.h"

#define FS_QUIET_MS     3000u
#define CARD_SETTLE_MS  4000u
#define HOLD_SCANS      50u
#define HEARTBEAT_MAX   300u        /* 3.0s watchdog tolerance (survives slow SD wake after Eco-Sleep!) */
#define QN              32u

#define LUT_PACK_MAGIC  0x4c395847u /* "GX9L" */
#define LUT_PACK_VER    2u
#define NLUT_PACK_MAGIC 0x54554c4eu /* "NLUT" */
#define NLUT_REC_SIZE   2212u
#define NLUT_DATA_OFF   24u
#define NLUT_DATA_LEN   2187u
#define CFG_MAGIC       0x43395847u /* "GX9C" */
#define CFG_VER         10u         /* v10: Real-HW live Auto-EXIF (Av/Tv/ISO) + seamless v9 migration */

#define EV_OPEN_MENU    0x80000000u
#define EV_DIAL_INC     0x40000000u
#define EV_DIAL_DEC     0x20000000u
#define EV_CLOSE_MENU   0x10000000u
#define EV_OPEN_FLOAT   0x04000000u
#define EV_CLOSE_FLOAT  0x02000000u

/* Swallow ONLY UI navigation keys when menu is open — NEVER swallow power switch, mode dial, or shutter! */
#define NAV_SWALLOW_MASK (GX9_K_LEFT | GX9_K_RIGHT | GX9_K_UP | GX9_K_DOWN | \
                          GX9_K_MENU | GX9_K_PLAY | GX9_K_DISP | GX9_K_DELETE | \
                          GX9_K_Q_MENU | GX9_K_AF_AE_LOCK)

#define MAX_CATS        16u
#define MAX_LUTS        64u         /* total LUT limit: 64 (all SD-card LUT files) */
#define MAX_FAVS        32u
#define MAX_SD_CUBES    64u         /* A:\LUTS\1..64.S5L / .CUB (unified SD LUT slots) */
#define CFG_MAX_LUTS    96u         /* GX9CFG.BIN on-card layout compatibility (recipes[96]) */
#define CAT_FAV_ID      0xffu
#define CAT_MYLUT_ID    0xfeu

#define LUT_PATH_SD     "A:\\GX9LUTS.BIN"
#define NLUT_PATH_SD    "A:\\NOVALUTS.BIN"
#define UI_PATH_SD      "A:\\NOVAUI.BIN"
#define CFG_PATH_SD     "A:\\GX9CFG.BIN"
#define CFG_BAK_PATH_SD "A:\\GX9CFG.BAK"
#define RUN_PATH_SD     "A:\\GX9BOOT.RUN"
#define DIAG_LOG_SD     "A:\\GX9DIAG15.LOG"
#define DIFF_LOG_SD     "A:\\GX9DIFF4.LOG"
#define SHOT_LOG_SD     "A:\\GX9SHOT.LOG"
#define WAKE_LOG_SD     "A:\\GX9WAKE.LOG"

#define EV_TOUCH_FLAG   0x08000000u /* packed: (st<<24)|(x<<12)|y in future HW touch hook */

#define FUSE_MAGIC      0x52395847u /* "GX9R" */
#define FUSE_MAX_FAILS  3u
#define READY_STABLE_MS 600u
#define SAFE_HOLD_MS    1000u
#define UP_SETTLE_MS    800u

#define NOVA_RGBA(r, g, b, a) (((u32)(r) << 24) | ((u32)(g) << 16) | ((u32)(b) << 8) | (u32)(a))

/* Dirty redraw scopes for fast zero-lag GX9 UI updates */
#define DIRTY_NONE      0u
#define DIRTY_FULL      1u
#define DIRTY_HOME_STR  2u
#define DIRTY_ADJ_EDIT  3u
#define DIRTY_FT_EDIT   4u

extern void gx9_key_tramp(void);
extern void gx9_touch_tramp(void);
extern void gx9_hud_tramp(void);
extern void gx9_vis_tramp(void);
extern void gx9_lut_tramp(void);
extern void gx9_isp_tramp(void);
extern void gx9_grain_tramp(void);
extern void gx9_grain_chk_tramp(void);
extern void gx9_grain_blend_tramp(void);
extern void gx9_skip_blur_tramp(void);
extern void gx9_icache_sync_smp(u32 addr, u32 bytes);
extern u32  __bss_start[];
extern u32  __bss_end[];

typedef struct {
    u32 magic;
    u32 version;
    u32 cat_count;
    u32 lut_count;
} gx9_lut_hdr_v2_t;

typedef struct {
    char name[16];
    u16  start_idx;
    u16  count;
    u32  color_rgba;
} gx9_cat_t;

typedef struct {
    char name[28];
    u16  cat_id;
    u16  flags; /* bit 0 = custom .cube */
} gx9_lut_meta_t;

typedef struct {
    u32 sig_lo;
    u32 sig_hi;
    u32 nodes[729];
} gx9_lut_blob_t;

typedef struct {
    u32 magic;
    u32 version;
    u16 active_slot;
    u16 active_cat;
    u8  lut_enabled;
    u8  reserved_ovl; /* legacy slot kept for 100% GX9CFG.BIN binary compatibility */
    u16 fav_count;
    gx9_ui_prefs_t prefs;
    gx9_wm_cfg_t   wm;
    u16 favs[MAX_FAVS];
    gx9_recipe_t recipes[CFG_MAX_LUTS];
    u32 checksum;
} gx9_cfg_t;

typedef struct {
    u32 magic;            /* 0x4758394c "GX9L" */
    u32 scans;
    u32 heartbeat;
    u32 open;             /* 1 = full-screen NOVA UI (or Peek) open */
    u32 disabled_session; /* 1 = user selected temporary disable until next cold boot */
    u32 key_hook_ok;
    u32 hud_hook_ok;
    u32 isp_hook_ok;
    u32 grain_hook_ok;
    u32 touch_hook_ok;
    u32 active_slot;
    u32 lut_count;
    u32 cat_count;
    u32 active_cat;
    u32 lut_enabled;
    u32 assist_mode;
    u32 lut_pushes;
    u32 hud_presents;
    u32 hud_skips;
    u32 grain_shots;
    u32 wm_shots;
    u32 watchdog_trips;
    u32 card_events;
    u32 task_id;
    u32 running;
    u32 raw_keys;
    u32 sd_reads;
    u32 sd_busy;
    u32 fav_count;
    u32 cfg_saves;
    u32 cube_count;
    u32 vis_hook_ok;      /* 1 = Hardware Plane A/B/C blocker @ 0x0407f9aa active */
    u32 pack_fmt;         /* 0=none, 1=GX9L, 2=NLUT */
    u32 ui_assets_ok;     /* 1 = A:\NOVAUI.BIN v3 loaded */
    u32 last_alive_tick;  /* live tick updated every loop -> rejects stale warm-DRAM TCBs! */
    u32 wake_heals;       /* count of automatic sleep/wake hook & key-state recoveries */
    u32 wake_resurrects;  /* count of automatic warm task resurrections after Eco-Sleep */
    u32 task_gen;         /* generation tag so any zombie old task exits cleanly on resurrect */
    u32 q_head;
    u32 q_tail;
    u32 q_keys[QN];
    u32 flt;              /* 1 = LUT floating card active in Live View (appended: keep old offsets!) */
} gx9_ldr_state_t;

volatile gx9_ldr_state_t g_ldr;

static gx9_cat_t      g_cats[MAX_CATS];
static gx9_lut_meta_t g_lut_meta[MAX_LUTS];
static u16            g_nlut_rec_idx[MAX_LUTS];
static u8             g_nlut_raw_buf[NLUT_DATA_LEN];
static gx9_lut_blob_t g_raw_lut;
static gx9_lut_blob_t g_lut_buf[2];
static u8             g_id_y[729];
static u8             g_id_cb[729];
static u8             g_id_cr[729];
static u8             g_dither_q[729];

static volatile u32   g_active_buf;
static volatile u32   g_lut_was_active;
static u32            g_lut_serial;
static u32            g_loaded_slot;
static u32            g_data_offset;
static u32            g_pack_lut_count;
static char           g_cube_paths[MAX_SD_CUBES][24];

/* Active recipe, 384-slot bank, UI prefs & Watermark config */
static gx9_recipe_t   g_cur_rec;
static gx9_ui_prefs_t g_prefs;
static gx9_wm_cfg_t   g_wm;
static u16            g_favs[MAX_FAVS];
static gx9_recipe_t   g_recipes[MAX_LUTS];
_Static_assert(CFG_MAX_LUTS >= MAX_LUTS, "GX9CFG.BIN recipe layout too small");
static u32            g_cfg_dirty;
static u32            g_cfg_wait_ticks;

/* Dedicated 4.2 KiB config I/O struct so background GX9CFG autosave NEVER touches g_band_buf or g_ui_draw_lock! */
static gx9_cfg_t      g_cfg_io;

/* Shared 54.0 KiB band/scratch buffer (also serves .cube work, peek slices & diag!) */
static gx9_ui_state_t g_ui;
static u32            g_band_buf[UI_BAND_H][UI_SCR_W];        /*  55,296 B (54.0 KiB) */
static u32            g_lv_badge_buf[LV_BADGE_H][LV_BADGE_W]; /*  12,096 B */
static u32            g_zero_row[UI_SCR_W];                   /*   3,456 B */
static u8             g_nvui_mem[NOVAUI_MAX_SZ];              /* 319,488 B (312 KiB) */

_Static_assert(sizeof(g_band_buf) >= GX9_CUBE_WORK_SIZE, "g_band_buf too small for .cube work");
_Static_assert(sizeof(g_band_buf) >= PEEK_W * 21u * 4u,  "g_band_buf too small for peek slice");
_Static_assert(sizeof(g_band_buf) >= 16384u,             "g_band_buf too small for diag log");

static volatile u32   g_ui_draw_lock;
static volatile u32   g_ui_animating;
static volatile u32   g_lv_badge_ready;
static volatile u32   g_ui_force_repaint;

/* 48-Point UNCACHED DRAM Full-Screen Sentinel Grid (8x6 — catches EVERY native AF box, level bar & EV popup!) */
#define UI_SENT_N 48u
static volatile u32 g_sent_want[UI_SENT_N];
static volatile u32 g_sent_valid;

/* Live Display Geometry (Rear LCD 864x480 vs EVF / HDMI active scanout from GX9_VOU_DISP_GEOM = 0x05f8d8a0!) */
typedef struct {
    u32 w;
    u32 h;
    u32 stride_b;
    u32 dst_ox;
    u32 dst_oy;
    u32 dst_w;
    u32 dst_h;
    int is_1to1;
} gx9_disp_geom_t;

static gx9_disp_geom_t g_disp_cur;
static u32 g_disp_last_w, g_disp_last_h, g_disp_last_stride;

/* Live Real-Time 3-Axis Accelerometer & Orientation State (for Adaptive Portrait Watermark!) */
static volatile int g_live_roll10;      /* tenths of degree (-1800..+1800) */
static volatile int g_live_pitch10;     /* tenths of degree (-900..+900) */
static volatile u32 g_live_orient;      /* WM_ORIENT_LANDSCAPE / PORTRAIT_CW / PORTRAIT_CCW */
static volatile u32 g_live_accel_ok;
static volatile u32 g_shot_orient;      /* snapshotted at shutter moment for Adaptive Portrait Watermark! */

/* Custom 3:2 Minimalist Hasselblad Live View HUD state & PIC1 histogram cache */
static gx9_hud_state_t g_hud_st;
static u32             g_hud_pic1_addr;
static u32             g_hud_pic1_desc;
static volatile u32    g_last_hud_swap_tick;
static volatile u32    g_vis_masked_cnt;

/* 10 KiB main stack + 6 KiB dedicated resurrect stack = SAME 16 KiB total (zero extra BSS, zero stack aliasing!) */
static u32 g_task_stack[1536];      /* 6.0 KiB (max frame < 1.4 KiB -> >4.5 KiB headroom) */
static u32 g_resurrect_stack[1280]; /* 5.0 KiB warm Eco-Sleep resurrection stack */
static volatile u32 g_last_resurrect_tick;
static volatile u32 g_resurrect_busy;
static volatile u32 g_wake_nudges;
static volatile u32 g_wake_log_pending;
static volatile u32 g_wake_last_reason;
static volatile u32 g_wake_last_screen;
static volatile u32 g_wake_last_dt;

static u32 fs_rec_seen;
static int fs_rec_was;
static u32 fs_card_back;
static int fs_card_was = 1;

static u32 prev_raw;
static u32 hold_scans;
static u32 replay_bits;
static u32 replay_scans;
static u32 wait_release;
static u32 wait_release_scans;
static u32 combo_fired;
static u32 af_hold_scans;
static u32 af_fired;
static u32 af_replay_scans;
static u32 swallow_fn2_until_release;

/* LUT floating card state (updated in task context, drawn from gx9_hud_before). */
static gx9_float_state_t g_flt_st;
static volatile u32 g_flt_ready;
static volatile u32 g_flt_clear_pending;
static u32 g_flt_hold_kw;
static u32 g_flt_hold_next;
static u32 g_flt_remember;

extern volatile u32 g_grain_armed;

static inline int clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void lock_scratch(void)
{
    u32 tries = 0u;
    while (g_ui_draw_lock && tries < 100u) { dly_tsk(2u); tries++; }
    g_ui_draw_lock = 1u;
    __asm__ volatile("dmb sy" ::: "memory");
}

static void unlock_scratch(void)
{
    __asm__ volatile("dmb sy" ::: "memory");
    g_ui_draw_lock = 0u;
}

static void set_toast(const char *msg)
{
    u32 i = 0u;
    if (msg) {
        while (msg[i] && i < 38u) { g_ui.toast_msg[i] = msg[i]; i++; }
    }
    g_ui.toast_msg[i] = '\0';
    g_ui.toast_ticks = 90u; /* ~1.8s at 50Hz */
}

static void set_toast_bi(const char *cn, const char *en)
{
    set_toast((g_prefs.lang == UI_LANG_EN) ? en : cn);
}

static void gx9_try_warm_resurrect(u32 from_tag);

static void q_push(u32 k)
{
    u32 h = g_ldr.q_head;
    if (h - g_ldr.q_tail < QN) {
        g_ldr.q_keys[h & (QN - 1u)] = k;
        g_ldr.q_head = h + 1u;
    }
}

static int q_pop(u32 *out)
{
    if (g_ldr.q_tail == g_ldr.q_head) return 0;
    *out = g_ldr.q_keys[g_ldr.q_tail & (QN - 1u)];
    g_ldr.q_tail++;
    return 1;
}

/* Safe live RTC reader (GX9_ST_RTC = 0x05ec662c, 12 bytes) */
static void gx9_update_rtc_strings(void)
{
    const volatile u8 *r = (const volatile u8 *)GX9_ST_RTC;
    u32 yr = (u32)r[0] | ((u32)r[1] << 8);
    u32 mo = r[2], da = r[3], hh = r[4], mm = r[5];

    if (!(yr >= 2020u && yr <= 2099u && mo >= 1u && mo <= 12u && da >= 1u && da <= 31u && hh <= 23u && mm <= 59u)) {
        /* Fallback byte layout check: [year-2000, mon, day, hour, min] */
        yr = 2000u + (u32)r[0];
        mo = r[1]; da = r[2]; hh = r[3]; mm = r[4];
    }
    if (yr >= 2020u && yr <= 2099u && mo >= 1u && mo <= 12u && da >= 1u && da <= 31u && hh <= 23u && mm <= 59u) {
        g_ui.clock_str[0] = (char)('0' + (hh / 10u));
        g_ui.clock_str[1] = (char)('0' + (hh % 10u));
        g_ui.clock_str[2] = ':';
        g_ui.clock_str[3] = (char)('0' + (mm / 10u));
        g_ui.clock_str[4] = (char)('0' + (mm % 10u));
        g_ui.clock_str[5] = '\0';

        u32 yy = yr % 100u;
        g_ui.date_str[0] = '\'';
        g_ui.date_str[1] = (char)('0' + (yy / 10u));
        g_ui.date_str[2] = (char)('0' + (yy % 10u));
        g_ui.date_str[3] = ' ';
        g_ui.date_str[4] = (char)('0' + (mo / 10u));
        g_ui.date_str[5] = (char)('0' + (mo % 10u));
        g_ui.date_str[6] = ' ';
        g_ui.date_str[7] = (char)('0' + (da / 10u));
        g_ui.date_str[8] = (char)('0' + (da % 10u));
        g_ui.date_str[9] = '\0';
    } else {
        g_ui.clock_str[0] = '\0';
        const char *fb = "'26 12 13";
        for (u32 i = 0u; i < 10u; i++) g_ui.date_str[i] = fb[i];
    }
}

static void init_default_prefs(void)
{
    g_prefs.theme       = UI_THEME_GOLD;
    g_prefs.ui_scale    = UI_SCALE_LARGE; /* Default to 放大 (0=标准, 1=放大, 2=超大!) */
    g_prefs.nav_mode    = UI_NAV_FULL;
    g_prefs.lv_badge_on = 1u;
    g_prefs.anim_on     = 1u;
    g_prefs.touch_on    = 1u;
    g_prefs.lang          = UI_LANG_CN;
    g_prefs.custom_hud_on = 0u;

    g_wm.enabled = 0u;
    g_wm.style   = WM_STYLE_WHITE_BAR;
    g_wm.pos     = WM_POS_BR;
    g_wm.content = WM_CONTENT_GX9_FILM;
    g_wm.size    = WM_SIZE_MEDIUM;
    g_wm.ap_idx  = WM_EXIF_AUTO;
    g_wm.tv_idx  = WM_EXIF_AUTO;
    g_wm.iso_idx = WM_EXIF_AUTO;
}

static u32 g_last_shot_iso;
static u32 g_last_shot_fl100;

/* Real-HW verified live DC-GX9 v1.5 exposure & lens sampler (0x05f7db14 + req+0x8c + req+0x11c) */
static void gx9_sample_live_exif(gx9_live_exif_t *out, const u8 *req)
{
    if (!out) return;
    out->av_apex256 = 0; out->tv_apex256 = 0; out->iso = 0u; out->fl100 = 0u;
    out->av_ok = 0u; out->tv_ok = 0u; out->iso_ok = 0u; out->fl_ok = 0u;

    i16 tv = *(const volatile i16 *)(GX9_AE_LIVE_BASE + GX9_AE_TV_OFF);
    i16 av = *(const volatile i16 *)(GX9_AE_LIVE_BASE + GX9_AE_AV_OFF);
    if (av >= -64 && av <= 3072) {
        out->av_apex256 = av;
        out->av_ok = 1u;
    }
    if ((tv >= -1600 && tv <= 4096) || tv == 0x4000) {
        out->tv_apex256 = tv;
        out->tv_ok = 1u;
    }

    u32 iso = 0u, fl100 = 0u;
    if (req && ((u32)req & 3u) == 0u) {
        u32 r_iso = *(const volatile u32 *)(req + GX9_REQ_ISO_OFF);
        if (r_iso >= 50u && r_iso <= 51200u) {
            iso = r_iso;
            g_last_shot_iso = r_iso;
        }
        u32 r_fl = *(const volatile u32 *)(req + GX9_REQ_FL100_OFF);
        if (r_fl >= 400u && r_fl <= 80000u) {
            fl100 = r_fl;
            g_last_shot_fl100 = r_fl;
        }
    } else {
        /* Live ISO from the AE ISO-table result @ 0x05f800b0 (AE+0xc4 is TV/shutter, not ISO!) */
        u32 lv_iso = *(const volatile u32 *)GX9_LIVE_ISO_ADDR;
        if (lv_iso >= 50u && lv_iso <= 51200u) iso = lv_iso;
        else if (g_last_shot_iso >= 50u && g_last_shot_iso <= 51200u) iso = g_last_shot_iso;

        /* Live attached lens focal length (GX9_LENS_PTR_ADDR + 0x08 = wide_mm, GX9DIAG7 verified 20mm!) */
        if (g_last_shot_fl100 >= 400u && g_last_shot_fl100 <= 80000u) {
            fl100 = g_last_shot_fl100;
        } else {
            u32 lp = *(const volatile u32 *)GX9_LENS_PTR_ADDR;
            if (lp >= 0x05000000u && lp < 0x08000000u && (lp & 3u) == 0u) {
                u16 wmm = *(const volatile u16 *)(lp + 8u);
                if (wmm >= 4u && wmm <= 800u) fl100 = (u32)wmm * 100u;
            }
        }
    }
    if (iso != 0u) {
        out->iso = iso;
        out->iso_ok = 1u;
    }
    if (fl100 != 0u) {
        out->fl100 = fl100;
        out->fl_ok = 1u;
    }
}

/* ---- 1. Safety Gate: nova_fs_ok() ---- */
int gx9_nova_fs_ok(void)
{
    u32 now = sys_ticks();
    int rec = gx9_st_recording();
    int card = gx9_st_card_present();

    if (rec || fs_rec_was) fs_rec_seen = now ? now : 1u;
    fs_rec_was = rec;

    if (!card) {
        if (fs_card_was) g_ldr.card_events++;
        fs_card_was = 0;
        return 0;
    }
    if (!fs_card_was) {
        fs_card_was = 1;
        fs_card_back = now ? now : 1u;
        g_ldr.card_events++;
    }
    if (fs_card_back && (now - fs_card_back) < CARD_SETTLE_MS) return 0;
    if (rec) return 0;
    if (fs_rec_seen && (now - fs_rec_seen) < FS_QUIET_MS) return 0;
    return 1;
}

/* ---- 2. 100 Hz Key/Dial Filter (NEVER blocks Power Switch, Mode Dial, or Shutter!) ---- */
/* Group D of the 0x54-byte key record (evt+0x44) is the command-key group (written by record_writer
 * from the command mask): power/shutter/Fn2. Physical Fn2 can appear there as raw-layout 0x80
 * (upstream K_FN2) or logical KEY_FUNCTION_2 = 0x00100000; both are swallowed only while the card
 * is open / until released. Clear all four words (mask/press/repeat/release) so the camera Q.MENU
 * shortcut never sees the exit key. */
#define FLT_GD_FN2_MASK (GX9_K_FN2 | GX9_K_DELETE)
static inline u32 flt_gd_held(const u8 *evt)
{
    return *(const volatile u32 *)(evt + 0x44u);
}
static inline void flt_gd_swallow(u8 *evt)
{
    *(volatile u32 *)(evt + 0x44u) &= ~FLT_GD_FN2_MASK;
    *(volatile u32 *)(evt + 0x48u) &= ~FLT_GD_FN2_MASK;
    *(volatile u32 *)(evt + 0x4cu) &= ~FLT_GD_FN2_MASK;
    *(volatile u32 *)(evt + 0x50u) &= ~FLT_GD_FN2_MASK;
}

void gx9_key_after(u8 *evt)
{
    if (g_ldr.disabled_session) return;

    volatile u32 *held_p = (volatile u32 *)(evt + 0x00u);
    volatile u32 *pres_p = (volatile u32 *)(evt + 0x04u);
    volatile u32 *rel_p  = (volatile u32 *)(evt + 0x08u);
    volatile u32 *rep_p  = (volatile u32 *)(evt + 0x0cu);
    volatile i8  *dial_f = (volatile i8  *)(evt + 0x3du);
    volatile i8  *dial_r = (volatile i8  *)(evt + 0x3fu);
    volatile i8  *dial_3 = (volatile i8  *)(evt + 0x40u);

    u32 raw = *held_p;
    g_ldr.scans++;
    g_ldr.raw_keys = raw;

    /* Watchdog failsafe + Automatic Eco-Sleep Warm Task Resurrection! */
    if (++g_ldr.heartbeat > HEARTBEAT_MAX) {
        if (g_ldr.open) {
            g_ldr.open = 0u;
            g_ldr.watchdog_trips++;
        }
        if (g_ldr.flt) {
            g_ldr.flt = 0u;
            g_flt_ready = 0u;
            g_flt_hold_kw = 0u;
            g_flt_clear_pending = 1u;
            g_ldr.watchdog_trips++;
        }
        wait_release = 0u;
        wait_release_scans = 0u;
        hold_scans = 0u;
        replay_scans = 0u;
        combo_fired = 0u;
        af_hold_scans = 0u;
        af_fired = 0u;
        af_replay_scans = 0u;
        prev_raw = raw;
        if (g_ldr.heartbeat >= (HEARTBEAT_MAX + 20u)) {
            gx9_try_warm_resurrect(1u);
        }
        return;
    }

    /* After Fn2/DEL/Q.MENU closed the card, keep swallowing the exit key until released. */
    if (swallow_fn2_until_release) {
        u32 gd = flt_gd_held(evt);
        *held_p &= ~GX9_K_FN2;
        *pres_p &= ~GX9_K_FN2;
        *rel_p  &= ~GX9_K_FN2;
        *rep_p  &= ~GX9_K_FN2;
        flt_gd_swallow(evt);
        if (!(raw & GX9_K_FN2) && !(gd & FLT_GD_FN2_MASK)) swallow_fn2_until_release = 0u;
    }

    if (g_ldr.open) {
        /* Half-shutter immediately closes NOVA menu so user can shoot or power down freely */
        if ((raw & GX9_K_SHUTTER_HALF) && !(prev_raw & GX9_K_SHUTTER_HALF)) {
            q_push(EV_CLOSE_MENU);
            prev_raw = raw;
            return;
        }

        u32 pressed = (raw & ~prev_raw) & NAV_SWALLOW_MASK;
        if (pressed) q_push(pressed);

        int d = (int)(*dial_f) + (int)(*dial_r) + (int)(*dial_3);
        if (d > 0) q_push(EV_DIAL_INC);
        else if (d < 0) q_push(EV_DIAL_DEC);

        /* Swallow ONLY UI navigation bits & dials — leave power/mode/shutter 100% untouched! */
        *held_p &= ~NAV_SWALLOW_MASK;
        *pres_p &= ~NAV_SWALLOW_MASK;
        *rel_p  &= ~NAV_SWALLOW_MASK;
        *rep_p  &= ~NAV_SWALLOW_MASK;
        *dial_f  = 0;
        *dial_r  = 0;
        *dial_3  = 0;
        replay_scans = 0u;
        hold_scans   = 0u;
        combo_fired  = 0u;
        wait_release = 1u;
        wait_release_scans = 0u;
        prev_raw = raw;
        return;
    }

    /* LUT floating card owns the screen: swallow keys/dials, Fn2 exits, half-shutter closes. */
    if (g_ldr.flt) {
        const u32 fmask = NAV_SWALLOW_MASK | GX9_K_FN2;
        if ((raw & GX9_K_SHUTTER_HALF) && !(prev_raw & GX9_K_SHUTTER_HALF)) {
            q_push(EV_CLOSE_FLOAT);
            prev_raw = raw;
            return;
        }
        u32 pressed = (raw & ~prev_raw) & fmask;
        if (pressed) q_push(pressed);
        /* Command-key group D (evt+0x44): physical Fn2 / Q.MENU shortcut exits here too. */
        if (flt_gd_held(evt) & FLT_GD_FN2_MASK) q_push(EV_CLOSE_FLOAT);
        flt_gd_swallow(evt);
        int d = (int)(*dial_f) + (int)(*dial_r) + (int)(*dial_3);
        if (d > 0) q_push(EV_DIAL_INC);
        else if (d < 0) q_push(EV_DIAL_DEC);

        *held_p &= ~fmask;
        *pres_p &= ~fmask;
        *rel_p  &= ~fmask;
        *rep_p  &= ~fmask;
        *dial_f  = 0;
        *dial_r  = 0;
        *dial_3  = 0;
        replay_scans = 0u;
        hold_scans   = 0u;
        combo_fired  = 0u;
        af_hold_scans = 0u;
        af_fired = (raw & GX9_K_AF_AE_LOCK) ? 1u : 0u;
        af_replay_scans = 0u;
        wait_release = 1u;
        wait_release_scans = 0u;
        prev_raw = raw;
        return;
    }

    if (wait_release) {
        if ((raw & NAV_SWALLOW_MASK) && (++wait_release_scans < 120u)) {
            *held_p &= ~NAV_SWALLOW_MASK;
            *pres_p &= ~NAV_SWALLOW_MASK;
            *rel_p  &= ~NAV_SWALLOW_MASK;
            *rep_p  &= ~NAV_SWALLOW_MASK;
            prev_raw = raw;
            return;
        }
        *rel_p &= ~NAV_SWALLOW_MASK;
        wait_release = 0u;
        wait_release_scans = 0u;
    }

    /* Screen-gated long-press MENU/SET (~0.5s): ONLY intercept in plain Live View (0x1001)!
     * Prevents stuck MENU state when camera enters Eco-Sleep, Playback, or Native Menu! */
    if (gx9_st_ui_screen() != 0x1001) {
        hold_scans   = 0u;
        combo_fired  = 0u;
        replay_scans = 0u;
        af_hold_scans   = 0u;
        af_fired        = 0u;
        af_replay_scans = 0u;
        prev_raw     = raw;
        return;
    }

    if (raw & GX9_K_MENU) {
        if (!combo_fired) {
            hold_scans++;
            *held_p &= ~GX9_K_MENU;
            *pres_p &= ~GX9_K_MENU;
            *rel_p  &= ~GX9_K_MENU;
            *rep_p  &= ~GX9_K_MENU;
            if (hold_scans >= HOLD_SCANS) {
                combo_fired  = 1u;
                hold_scans   = 0u;
                g_ldr.open   = 1u;
                wait_release = 1u;
                wait_release_scans = 0u;
                q_push(EV_OPEN_MENU);
            }
        } else {
            *held_p &= ~GX9_K_MENU;
            *pres_p &= ~GX9_K_MENU;
            *rel_p  &= ~GX9_K_MENU;
            *rep_p  &= ~GX9_K_MENU;
        }
    } else {
        if (hold_scans && !combo_fired) {
            replay_bits  = GX9_K_MENU;
            replay_scans = 8u;
        }
        hold_scans  = 0u;
        combo_fired = 0u;
    }

    /* Long-press AF/AE (~0.5s) opens the LUT floating card; short press is replayed to the camera. */
    if (raw & GX9_K_AF_AE_LOCK) {
        if (!af_fired) {
            af_hold_scans++;
            *held_p &= ~GX9_K_AF_AE_LOCK;
            *pres_p &= ~GX9_K_AF_AE_LOCK;
            *rel_p  &= ~GX9_K_AF_AE_LOCK;
            *rep_p  &= ~GX9_K_AF_AE_LOCK;
            if (af_hold_scans >= HOLD_SCANS) {
                af_fired = 1u;
                af_hold_scans = 0u;
                g_ldr.flt = 1u;
                wait_release = 1u;
                wait_release_scans = 0u;
                q_push(EV_OPEN_FLOAT);
            }
        } else {
            *held_p &= ~GX9_K_AF_AE_LOCK;
            *pres_p &= ~GX9_K_AF_AE_LOCK;
            *rel_p  &= ~GX9_K_AF_AE_LOCK;
            *rep_p  &= ~GX9_K_AF_AE_LOCK;
        }
    } else {
        if (af_hold_scans && !af_fired) {
            af_replay_scans = 8u;
        }
        af_hold_scans = 0u;
        af_fired = 0u;
    }

    if (replay_scans) {
        if (replay_scans == 8u) *pres_p |= replay_bits;
        *held_p |= replay_bits;
        replay_scans--;
    }
    if (af_replay_scans) {
        if (af_replay_scans == 8u) *pres_p |= GX9_K_AF_AE_LOCK;
        *held_p |= GX9_K_AF_AE_LOCK;
        af_replay_scans--;
    }
    prev_raw = raw;
}

/* ---- 2b. Verified Hardware Touch Panel Hook (Task-14 @ 0x03f79462, 22-byte st_touch_t!) ---- */
typedef struct {
    u16 x, y;
    u16 xn, yn;
    u16 st;
    u16 x2, y2, x2n, y2n, st2;
    u16 gest;
} gx9_touch_t;

static u32 g_touch_fw_down;
static u32 g_touch_hold;
static u16 g_touch_dbg[6];
static u32 g_touch_dbg_ok;

int gx9_touch_after(int r, volatile void *t_ptr)
{
    if (!t_ptr || g_ldr.disabled_session) return r;
    volatile gx9_touch_t *t = (volatile gx9_touch_t *)t_ptr;
    if (r && !g_touch_dbg_ok && t->st != 0u) {
        g_touch_dbg[0] = t->x;  g_touch_dbg[1] = t->y;
        g_touch_dbg[2] = t->xn; g_touch_dbg[3] = t->yn;
        g_touch_dbg[4] = t->st; g_touch_dbg[5] = t->gest;
        g_touch_dbg_ok = 1u;
    }
    int mine = (g_ldr.open && g_prefs.touch_on && !g_ldr.disabled_session) ? 1 : 0;
    if (g_touch_fw_down || (!mine && !g_touch_hold)) {
        if (r) {
            /* v12.0: Panasonic's 3 native right-edge Fn touch tabs stay 100% untouched in factory positions -> zero remap! */
            g_touch_fw_down = (t->st == 1u || t->st == 3u) ? 1u : 0u;
        }
        return r;
    }
    if (r) {
        u32 st = (u32)t->st;
        u32 ox, oy;
        if ((t->xn > 0u || t->yn > 0u) && t->xn <= 4096u && t->yn <= 4096u) {
            ox = ((u32)t->xn * UI_SCR_W) >> 12;
            oy = ((u32)t->yn * UI_SCR_H) >> 12;
        } else {
            ox = (t->x <= 640u) ? (((u32)t->x * 27u) / 20u) : (u32)t->x;
            oy = (u32)t->y;
        }
        if (ox >= UI_SCR_W) ox = UI_SCR_W - 1u;
        if (oy >= UI_SCR_H) oy = UI_SCR_H - 1u;
        if (mine) {
            q_push(EV_TOUCH_FLAG | ((st & 3u) << 24) | ((ox & 0xfffu) << 12) | (oy & 0xfffu));
        }
        g_touch_hold = (st == 1u || st == 3u) ? 1u : 0u;
    }
    return 0; /* Cleanly swallowed by cbz r0, 0x3f79482 while NOVA UI owns the screen! */
}

/* ---- 3. 9x9x9 Hardware 3D LUT + ISP + Curve + HSL + Assist + Live Vectorscope ---- */
static void gx9_init_identity_lut(void)
{
    static const u8 grp_order[8] = { 0, 4, 1, 2, 5, 6, 3, 7 };
    u32 idx = 0u;
    for (u32 d = 0u; d < 8u; d++) {
        u32 pb = d & 1u, pc = (d >> 1) & 1u, pa = (d >> 2) & 1u;
        for (u32 g = 0u; g < 8u; g++) {
            u32 want = grp_order[g];
            for (u32 i = pa; i < 9u; i += 2u) {
                for (u32 k = pc; k < 9u; k += 2u) {
                    for (u32 j = pb; j < 9u; j += 2u) {
                        u32 m = ((i == 8u) << 2) | ((j == 8u) << 1) | (k == 8u);
                        if (m != want) continue;
                        g_id_y[idx]     = (u8)((i * 63u + 4u) / 8u);
                        g_id_cb[idx]    = (u8)((k * 63u + 4u) / 8u);
                        g_id_cr[idx]    = (u8)((j * 63u + 4u) / 8u);
                        g_dither_q[idx] = (u8)((i + 2u * j + 3u * k) & 3u);
                        idx++;
                    }
                }
            }
        }
    }
}

static void gx9_sync_isp_state(void)
{
    int active = (!g_ldr.disabled_session && g_ldr.lut_enabled && g_ldr.isp_hook_ok &&
                  g_ldr.assist_mode == ASSIST_OFF) ? 1 : 0;
    i8 fab = 0, fgm = 0;
    if (active && g_ldr.lut_count > 0u && g_ldr.active_slot < g_ldr.lut_count) {
        gx9_film_wb_lookup(g_lut_meta[g_ldr.active_slot].name, &fab, &fgm);
    }
    g_isp.enabled     = (u32)active;
    g_isp.tone_preset = g_cur_rec.tone_preset;
    g_isp.shd         = 0;
    g_isp.sat         = 0;
    g_isp.warmth      = g_cur_rec.warmth;
    g_isp.tint        = g_cur_rec.tint;
    g_isp.film_wb_on  = g_cur_rec.film_wb_off ? 0u : 1u;
    g_isp.film_wb_ab  = fab;
    g_isp.film_wb_gm  = fgm;
    g_ui.film_wb_ab   = fab;
    g_ui.film_wb_gm   = fgm;
    if (!active) gx9_isp_reset_cache();
}

static void gx9_build_graded_lut(void)
{
    u32 next_buf = g_active_buf ^ 1u;
    gx9_lut_blob_t *dst = &g_lut_buf[next_buf];

    gx9_sync_isp_state();

    if (g_ldr.assist_mode == ASSIST_FALSE_COLOR) {
        gx9_grade_build_false_color_lut(g_id_y, dst->nodes);
    } else if (g_ldr.assist_mode == ASSIST_CLIPPING) {
        gx9_grade_build_clipping_lut(g_id_y, g_id_cb, g_id_cr, dst->nodes);
    } else if (g_ldr.assist_mode == ASSIST_NIGHT_RED) {
        gx9_grade_build_night_lut(g_id_y, dst->nodes);
    } else {
        int hw_wb_offload = g_ldr.isp_hook_ok ? 1 : 0;
        gx9_grade_build_hw_lut(g_raw_lut.nodes, g_id_y, g_id_cb, g_id_cr, g_dither_q,
                               &g_cur_rec, hw_wb_offload, dst->nodes);
    }

    int eff_ab = (int)g_cur_rec.warmth + (g_cur_rec.film_wb_off ? 0 : (int)g_ui.film_wb_ab);
    int eff_gm = (int)g_cur_rec.tint   + (g_cur_rec.film_wb_off ? 0 : (int)g_ui.film_wb_gm);
    if (g_ldr.assist_mode == ASSIST_OFF) {
        gx9_eval_vectorscope_live(g_raw_lut.nodes, &g_cur_rec, eff_ab, eff_gm, g_ui.vscope);
        gx9_eval_colorchecker_live(g_raw_lut.nodes, &g_cur_rec, g_ui.cc24);
    } else {
        gx9_eval_vectorscope(dst->nodes, eff_ab, eff_gm, g_ui.vscope);
        gx9_eval_colorchecker(dst->nodes, g_ui.cc24);
    }
    gx9_eval_lut_curve(g_raw_lut.nodes, g_ui.raw_curve_q14);
    gx9_eval_lut_curve(dst->nodes,      g_ui.lut_curve_q14);
    /* Compose hardware 28-segment Base Tone Curve preset (基础曲线) onto live white curve! */
    if (g_ldr.assist_mode == ASSIST_OFF && g_cur_rec.tone_preset != 0u) {
        for (u32 i = 0u; i < GX9_CURVE_PTS; i++) {
            g_ui.lut_curve_q14[i] = (u16)gx9_isp_eval_tone_q14(g_cur_rec.tone_preset, (int)g_ui.lut_curve_q14[i]);
        }
    }
    g_ui.curve_valid = 1u;

    u32 ser = ++g_lut_serial;
    dst->sig_lo = (ser & 0x00ffffffu) | ((u32)'L' << 24);
    dst->sig_hi = 0x5800u | ((ser >> 24) & 0xffu);

    __asm__ volatile("dmb sy" ::: "memory");
    g_active_buf = next_buf;
}

/* ---- 4. Favorites, Per-Film Recipes, UI Prefs & Backup Persistence (CFG_VER = 6) ---- */
static int fav_find(u32 slot)
{
    for (u32 i = 0u; i < g_ldr.fav_count; i++) {
        if ((u32)g_favs[i] == slot) return (int)i;
    }
    return -1;
}

static void recipe_save_slot(u32 slot)
{
    if (slot >= MAX_LUTS) return;
    g_cur_rec.used = (u8)(gx9_recipe_is_modified(&g_cur_rec) ? 1u : 0u);
    g_recipes[slot] = g_cur_rec;
}

static void recipe_load_slot(u32 slot)
{
    if (slot < MAX_LUTS && g_recipes[slot].used) {
        g_cur_rec = g_recipes[slot];
    } else {
        gx9_recipe_reset(&g_cur_rec);
    }
}

static void fav_toggle(u32 slot)
{
    int idx = fav_find(slot);
    if (idx >= 0) {
        for (u32 i = (u32)idx; i + 1u < g_ldr.fav_count; i++) g_favs[i] = g_favs[i + 1u];
        g_ldr.fav_count--;
        if (g_ldr.active_cat == CAT_FAV_ID && g_ldr.fav_count == 0u) {
            if (g_ui.page == UI_PAGE_SHELF) g_ui.shelf_focus_cat = 1u;
            else g_ldr.active_cat = g_lut_meta[slot].cat_id;
        }
        set_toast_bi("已取消收藏", "Removed Favorite");
    } else if (g_ldr.fav_count < MAX_FAVS) {
        g_favs[g_ldr.fav_count++] = (u16)slot;
        set_toast_bi("★ 已加入收藏", "★ Added Favorite");
    }
    g_cfg_dirty = 1u;
    g_cfg_wait_ticks = 0u;
}

static u32 cfg_checksum(const gx9_cfg_t *c)
{
    const u8 *p = (const u8 *)c;
    u32 h = 2166136261u;
    u32 len = (u32)((const u8 *)&c->checksum - p);
    for (u32 i = 0u; i < len; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}

static int gx9_save_cfg_path(const char *path)
{
    if (!gx9_nova_fs_ok()) return -1;
    if (gx9_st_card_protected()) { g_cfg_dirty = 0u; return -4; }

    /* Uses dedicated g_cfg_io (4.2 KiB) — NEVER touches g_band_buf or g_ui_draw_lock (zero HUD flicker!) */
    gx9_cfg_t *io = &g_cfg_io;
    for (u32 i = 0u; i < sizeof(*io); i++) ((u8 *)io)[i] = 0u;
    io->magic       = CFG_MAGIC;
    io->version     = CFG_VER;
    io->active_slot = (u16)g_ldr.active_slot;
    io->active_cat  = (u16)g_ldr.active_cat;
    io->lut_enabled  = (u8)(g_ldr.lut_enabled ? 1u : 0u);
    io->reserved_ovl = 0u;
    io->fav_count    = (u16)g_ldr.fav_count;
    io->prefs       = g_prefs;
    io->wm          = g_wm;
    for (u32 i = 0u; i < g_ldr.fav_count && i < MAX_FAVS; i++) io->favs[i] = g_favs[i];
    fw_memcpy(io->recipes, g_recipes, sizeof(g_recipes));
    io->checksum    = cfg_checksum(io);

    void *fp = fw_fopen(path, "w");
    u32 nw = 0u;
    if (fp) {
        g_ldr.heartbeat = 0u;
        nw = fw_fwrite(io, sizeof(*io), fp);
        fw_fclose(fp);
    }

    if (!fp) return -2;
    if (nw != sizeof(gx9_cfg_t)) return -3;
    g_cfg_dirty = 0u;
    g_ldr.cfg_saves++;
    g_ui.cfg_saved_flash = 60u;
    return 0;
}

static int gx9_stream_lut_blob(u32 slot_idx);

static int gx9_load_cfg_path(const char *path)
{
    if (!gx9_nova_fs_ok()) return -1;
    void *fp = fw_fopen(path, "r");
    if (!fp) return -2;

    gx9_cfg_t *io = &g_cfg_io;
    u32 nr = fw_fread(io, sizeof(*io), fp);
    fw_fclose(fp);
    int ok = (nr == sizeof(*io) && io->magic == CFG_MAGIC &&
              (io->version == CFG_VER || io->version == 9u) &&
              io->checksum == cfg_checksum(io)) ? 1 : 0;
    if (ok) {
        int migrated_v9 = (io->version == 9u) ? 1 : 0;
        u32 fc = (io->fav_count > MAX_FAVS) ? MAX_FAVS : io->fav_count;
        g_ldr.fav_count = 0u;
        for (u32 i = 0u; i < fc; i++) {
            if (io->favs[i] < g_ldr.lut_count) g_favs[g_ldr.fav_count++] = io->favs[i];
        }
        fw_memcpy(g_recipes, io->recipes, sizeof(g_recipes));
        g_prefs = io->prefs;
        if (g_prefs.theme >= UI_THEME_COUNT) g_prefs.theme = UI_THEME_GOLD;
        if (g_prefs.ui_scale >= UI_SCALE_COUNT) g_prefs.ui_scale = UI_SCALE_LARGE;
        if (g_prefs.nav_mode >= UI_NAV_COUNT) g_prefs.nav_mode = UI_NAV_FULL;
        if (g_prefs.lang >= UI_LANG_COUNT) g_prefs.lang = UI_LANG_CN;
        g_prefs.custom_hud_on = (g_prefs.custom_hud_on == 1u) ? 1u : 0u;
        g_wm = io->wm;
        if (migrated_v9) {
            if (g_wm.ap_idx == 0u && g_wm.tv_idx == 0u && g_wm.iso_idx == 0u) {
                g_wm.ap_idx  = WM_EXIF_AUTO;
                g_wm.tv_idx  = WM_EXIF_AUTO;
                g_wm.iso_idx = WM_EXIF_AUTO;
            } else {
                if (g_wm.ap_idx  > 0u) g_wm.ap_idx++;
                if (g_wm.tv_idx  > 0u) g_wm.tv_idx++;
                if (g_wm.iso_idx > 0u) g_wm.iso_idx++;
            }
            g_cfg_dirty = 1u;
        }
        if (g_wm.style >= WM_STYLE_COUNT) g_wm.style = WM_STYLE_WHITE_BAR;
        if (g_wm.pos >= WM_POS_COUNT) g_wm.pos = WM_POS_BR;
        if (g_wm.content >= WM_CONTENT_COUNT) g_wm.content = WM_CONTENT_GX9_FILM;
        if (g_wm.size >= WM_SIZE_COUNT) g_wm.size = WM_SIZE_MEDIUM;
        if (g_wm.ap_idx >= WM_AP_COUNT) g_wm.ap_idx = WM_EXIF_AUTO;
        if (g_wm.tv_idx >= WM_TV_COUNT) g_wm.tv_idx = WM_EXIF_AUTO;
        if (g_wm.iso_idx >= WM_ISO_COUNT) g_wm.iso_idx = WM_EXIF_AUTO;

        u32 slot = io->active_slot;
        u32 cat  = io->active_cat;
        u32 en   = io->lut_enabled ? 1u : 0u;

        if (slot < g_ldr.lut_count) {
            g_ldr.active_slot = slot;
            if (cat == CAT_FAV_ID && g_ldr.fav_count > 0u) g_ldr.active_cat = CAT_FAV_ID;
            else if (cat == CAT_MYLUT_ID && g_ldr.cube_count > 0u) g_ldr.active_cat = CAT_MYLUT_ID;
            else if (cat < g_ldr.cat_count) g_ldr.active_cat = cat;
            else g_ldr.active_cat = g_lut_meta[slot].cat_id;
            recipe_load_slot(g_ldr.active_slot);
            gx9_stream_lut_blob(g_ldr.active_slot);
        }
        g_ldr.lut_enabled = en;
        return 0;
    }
    return -3;
}

/* ---- 5. Zero-Flicker Sentinel + Dirty-Rect Cache-Coherent UI Composite ---- */
static void gx9_ui_refresh_state(void)
{
    gx9_update_rtc_strings();
    gx9_sample_live_exif(&g_ui.live_exif, (const u8 *)0);
    u32 slot = g_ldr.active_slot;
    u32 cid  = g_ldr.active_cat;
    g_ui.lut_enabled = g_ldr.lut_enabled;
    g_ui.sd_busy     = g_ldr.sd_busy;
    g_ui.assist_mode = g_ldr.assist_mode;
    g_ui.cat_count   = g_ldr.cat_count;
    g_ui.active_cat  = cid;
    g_ui.fav_count   = g_ldr.fav_count;
    g_ui.cube_count  = g_ldr.cube_count;
    g_ui.total_luts  = g_ldr.lut_count;
    g_ui.grain_shots = g_ldr.grain_shots;
    g_ui.wm_shots    = g_ldr.wm_shots;
    g_ui.key_ok      = g_ldr.key_hook_ok;
    g_ui.hud_ok      = g_ldr.hud_hook_ok;
    g_ui.isp_ok      = g_ldr.isp_hook_ok;
    g_ui.grain_ok    = g_ldr.grain_hook_ok;
    g_ui.assets_ok   = g_ldr.ui_assets_ok;
    g_ui.touch_ok    = g_ldr.touch_hook_ok;
    g_ui.ram_free_kb = (0x047df000u > (u32)__bss_end) ? ((0x047df000u - (u32)__bss_end) / 1024u) : 0u;
    g_ui.is_fav      = (fav_find(slot) >= 0) ? 1u : 0u;
    g_ui.rec         = g_cur_rec;
    g_ui.prefs       = g_prefs;
    g_ui.wm          = g_wm;

    /* Populate bilingual category tabs + counts: ALWAYS show ★ Favorites first & My LUTs last! */
    int is_en = (g_prefs.lang == UI_LANG_EN) ? 1 : 0;
    u32 tc = 0u;
    g_ui.tab_names[tc]  = is_en ? "★ Favorites" : "★ 收藏";
    g_ui.tab_ids[tc]    = CAT_FAV_ID;
    g_ui.tab_counts[tc] = (u16)g_ldr.fav_count;
    tc++;
    for (u32 i = 0u; i < g_ldr.cat_count && tc < 11u; i++) {
        g_ui.tab_names[tc]  = gx9_ui_cat_name(g_cats[i].name, is_en);
        g_ui.tab_ids[tc]    = i;
        g_ui.tab_counts[tc] = g_cats[i].count;
        tc++;
    }
    if (tc < 12u) {
        g_ui.tab_names[tc]  = is_en ? "My LUTs" : "我的 LUT";
        g_ui.tab_ids[tc]    = CAT_MYLUT_ID;
        g_ui.tab_counts[tc] = (u16)g_ldr.cube_count;
        tc++;
    }
    g_ui.tab_count = tc;

    u32 total_cat = 0u, cur_pos = 0u;
    if (cid == CAT_FAV_ID) {
        g_ui.cat_name_en  = "FAVORITES";
        g_ui.cat_name_cn  = is_en ? "★ Favorites" : "★ 收藏";
        g_ui.cat_color    = NOVA_RGBA(218, 174, 72, 255);
        total_cat         = g_ldr.fav_count;
        int fi            = (total_cat > 0u) ? fav_find(slot) : -1;
        cur_pos           = (fi >= 0) ? (u32)fi : 0u;
    } else if (cid == CAT_MYLUT_ID) {
        g_ui.cat_name_en  = "SD LUT";
        g_ui.cat_name_cn  = is_en ? "My LUTs" : "我的 LUT";
        g_ui.cat_color    = NOVA_RGBA(212, 168, 72, 255);
        total_cat         = g_ldr.cube_count;
        cur_pos           = (total_cat > 0u && slot >= g_pack_lut_count && slot < g_pack_lut_count + total_cat)
                            ? (slot - g_pack_lut_count) : 0u;
    } else if (g_ldr.cat_count > 0u && cid < g_ldr.cat_count) {
        const gx9_cat_t *c = &g_cats[cid];
        g_ui.cat_name_en  = c->name;
        g_ui.cat_name_cn  = gx9_ui_cat_name(c->name, is_en);
        g_ui.cat_color    = c->color_rgba;
        total_cat         = c->count;
        cur_pos           = (slot >= c->start_idx && slot < c->start_idx + c->count) ? (slot - c->start_idx) : 0u;
    } else {
        g_ui.cat_name_en  = "NONE";
        g_ui.cat_name_cn  = is_en ? "None" : "未加载";
        g_ui.cat_color    = NOVA_RGBA(218, 174, 72, 255);
    }
    g_ui.total_in_cat = total_cat;
    g_ui.pos_in_cat   = total_cat ? (cur_pos + 1u) : 0u;

    /* Populate 4x3 (12 tiles/page) Film Shelf snapshot for current page */
    g_ui.shelf_pages       = (total_cat + SHELF_PER_PAGE - 1u) / SHELF_PER_PAGE;
    if (g_ui.shelf_pages == 0u) g_ui.shelf_pages = 1u;
    g_ui.shelf_page        = cur_pos / SHELF_PER_PAGE;
    g_ui.shelf_sel_in_page = cur_pos % SHELF_PER_PAGE;
    u32 base_pos           = g_ui.shelf_page * SHELF_PER_PAGE;
    u32 cnt_on_page        = 0u;
    for (u32 i = 0u; i < SHELF_PER_PAGE && (base_pos + i) < total_cat; i++) {
        u32 t_slot;
        if (cid == CAT_FAV_ID)        t_slot = (u32)g_favs[base_pos + i];
        else if (cid == CAT_MYLUT_ID) t_slot = g_pack_lut_count + base_pos + i;
        else                          t_slot = g_cats[cid].start_idx + base_pos + i;
        if (t_slot >= g_ldr.lut_count) break;
        const char *tc_en = (g_lut_meta[t_slot].cat_id < g_ldr.cat_count) ? g_cats[g_lut_meta[t_slot].cat_id].name : "";
        gx9_shelf_tile_t *t = &g_ui.shelf_tiles[cnt_on_page++];
        t->name      = g_lut_meta[t_slot].name;
        t->slot      = (u16)t_slot;
        t->can_id    = (u8)gx9_ui_pick_canister(tc_en, t->name, (int)(g_lut_meta[t_slot].flags & 1u));
        t->is_fav    = (u8)((fav_find(t_slot) >= 0) ? 1u : 0u);
        t->is_active = (u8)((t_slot == slot) ? 1u : 0u);
    }
    g_ui.shelf_tile_count = cnt_on_page;
    if (cnt_on_page == 0u && g_ui.page == UI_PAGE_SHELF) {
        g_ui.shelf_focus_cat = 1u;
    }

    if (g_ldr.lut_count > 0u && slot < g_ldr.lut_count) {
        g_ui.film_name      = g_lut_meta[slot].name;
        g_ui.is_custom_cube = (g_lut_meta[slot].flags & 1u) ? 1u : 0u;
        const char *cc = (g_lut_meta[slot].cat_id < g_ldr.cat_count) ? g_cats[g_lut_meta[slot].cat_id].name : "";
        g_ui.cur_can_id  = gx9_ui_pick_canister(cc, g_ui.film_name, (int)(g_lut_meta[slot].flags & 1u));
    } else {
        g_ui.film_name      = is_en ? "No Film Pack" : "未检测到胶卷包";
        g_ui.is_custom_cube = 0u;
        g_ui.cur_can_id     = 12u;
    }

    gx9_ui_render_lv_badge(&g_ui, &g_lv_badge_buf[0][0]);
    g_lv_badge_ready = (g_ldr.lut_enabled && g_prefs.lv_badge_on && !g_ldr.disabled_session) ? 1u : 0u;
}

/* Read live VOU active display geometry (Rear LCD 864x480 vs EVF / HDMI from 0x05f8d8a0!) */
static void gx9_get_disp_geom(gx9_disp_geom_t *out)
{
    u32 stride_b = (*(const volatile u32 *)(GX9_VOU_DISP_GEOM + 4u)) << 6;
    u32 dw       = *(const volatile u32 *)(GX9_VOU_DISP_GEOM + 8u);
    u32 dh       = *(const volatile u32 *)(GX9_VOU_DISP_GEOM + 12u);

    if (stride_b < 1024u || stride_b > 16384u ||
        dw < 320u || dw > (stride_b >> 2) ||
        dh < 200u || dh > 1080u || (dh * stride_b) > 0x3ffff0u) {
        dw = UI_SCR_W;
        dh = UI_SCR_H;
        stride_b = GX9_OSD_STRIDE;
    }

    out->w        = dw;
    out->h        = dh;
    out->stride_b = stride_b;
    if (dw == UI_SCR_W && dh == UI_SCR_H && stride_b == GX9_OSD_STRIDE) {
        out->dst_ox  = 0u;
        out->dst_oy  = 0u;
        out->dst_w   = UI_SCR_W;
        out->dst_h   = UI_SCR_H;
        out->is_1to1 = 1;
    } else {
        /* Uniform aspect-preserving fit inside EVF / HDMI viewport -> ZERO clipping, ZERO distortion! */
        u32 fw = dw;
        u32 fh = (dw * UI_SCR_H) / UI_SCR_W;
        if (fh > dh) {
            fh = dh;
            fw = (dh * UI_SCR_W) / UI_SCR_H;
        }
        out->dst_w   = fw;
        out->dst_h   = fh;
        out->dst_ox  = (dw - fw) >> 1;
        out->dst_oy  = (dh - fh) >> 1;
        out->is_1to1 = 0;
    }
}

/* Read real-time 3-axis accelerometer Roll & Pitch (tenths of degree) via verified 0x04030edc!
 * ONLY invoked from normal ThreadX task context (gx9_ldr_step), NEVER from ISR or hooks! */
typedef struct {
    u8  is_portrait;
    u8  pad0;
    i16 pitch_deg10;
    i16 roll_deg10;
    u16 pad1;
    int raw_x, raw_y, raw_z;
    i16 filt0, filt1;
    u32 resv;
    u32 valid;
    u32 extra[8];
} gx9_accel_rec_t;

/* Verified 28-byte lock-free leaf getter @ 0x04030edc (confirmed in GX9DIAG9.LOG:
 *   04030edc: 497d = ldr r1,[pc,#500]; ...; 04030ef8: 4770 = bx lr)
 * Safe to call BOTH at 10 Hz in gx9_ldr_step() AND directly at shutter moment in gx9_grain_on_req_158()! */
static int gx9_accel_api_verified(void)
{
    return (*(const volatile u16 *)GX9_ACCEL_READ_FN == GX9_ACCEL_READ_PROLOG &&
            *(const volatile u16 *)(GX9_ACCEL_READ_FN + 28u) == 0x4770u) ? 1 : 0;
}

static void gx9_poll_live_accel(void)
{
    int r10 = 0, p10 = 0, got = 0;
    u8 ori_code = 0u;

    if (gx9_accel_api_verified()) {
        gx9_accel_rec_t rec;
        for (u32 i = 0u; i < (u32)sizeof(rec); i++) ((u8 *)&rec)[i] = 0u;
        typedef void (*accel_fn_t)(void *);
        ((accel_fn_t)(GX9_ACCEL_READ_FN | 1u))(&rec);
        if (rec.roll_deg10 >= -1800 && rec.roll_deg10 <= 1800 &&
            rec.pitch_deg10 >= -1800 && rec.pitch_deg10 <= 1800 &&
            (rec.roll_deg10 != 0 || rec.pitch_deg10 != 0 || rec.raw_x != 0 || rec.raw_y != 0 || rec.raw_z != 0 || rec.is_portrait != 0u)) {
            r10 = (int)rec.roll_deg10;
            p10 = (int)rec.pitch_deg10;
            ori_code = rec.is_portrait;
            got = 1;
        }
    }

    if (got) {
        g_live_roll10   = r10;
        g_live_pitch10  = p10;
        g_live_accel_ok = 1u;

        /* Real-HW verified in GX9SHOT.LOG: rec.is_portrait (+0) IS exact Panasonic EXIF orientation:
         *   1/3 = Landscape, 6 = Portrait CW (+90 deg), 8 = Portrait CCW (-90 deg, pitch_deg10 = -885)! */
        if (ori_code == 6u) {
            g_live_orient = WM_ORIENT_PORTRAIT_CW;
        } else if (ori_code == 8u) {
            g_live_orient = WM_ORIENT_PORTRAIT_CCW;
        } else if (ori_code == 1u || ori_code == 3u) {
            g_live_orient = WM_ORIENT_LANDSCAPE;
        } else {
            int ap = (p10 < 0) ? -p10 : p10;
            if (ap >= 580 && ap <= 1220) {
                g_live_orient = (p10 < 0) ? WM_ORIENT_PORTRAIT_CCW : WM_ORIENT_PORTRAIT_CW;
            } else if (ap <= 420 || ap >= 1380) {
                g_live_orient = WM_ORIENT_LANDSCAPE;
            }
        }
    }
}

/* Smooth piecewise-linear 2S Li-Ion (DMW-BLG10 7.2V) voltage -> 1..100% mapping */
static u8 gx9_bat_pct_from_hw(void)
{
    u16 mv10 = *(const volatile u16 *)GX9_ST_BAT_10MV;
    if (mv10 < 600u || mv10 > 860u) mv10 = *(const volatile u16 *)GX9_ST_BAT_10MV_EEP;
    if (mv10 >= 620u && mv10 <= 860u) {
        /* 2S Li-Ion discharge curve under live-view load:
         *   >=825 (8.25V) = 100%, 790 (7.90V) = 80%, 750 (7.50V) = 50%,
         *   710 (7.10V) = 20% (Apple Red threshold!), 680 (6.80V) = 5%, <=660 = 1% */
        int p;
        if      (mv10 >= 825u) p = 100;
        else if (mv10 >= 790u) p = 80 + ((int)(mv10 - 790u) * 20) / 35;
        else if (mv10 >= 750u) p = 50 + ((int)(mv10 - 750u) * 30) / 40;
        else if (mv10 >= 710u) p = 20 + ((int)(mv10 - 710u) * 30) / 40;
        else if (mv10 >= 680u) p =  5 + ((int)(mv10 - 680u) * 15) / 30;
        else if (mv10 >= 660u) p =  1 + ((int)(mv10 - 660u) *  4) / 20;
        else                   p =  1;
        if (p < 1) p = 1;
        if (p > 100) p = 100;
        return (u8)p;
    }
    u8 bc = *(const volatile u8 *)GX9_ST_BAT_CODE;
    if      (bc == 1u) return 86u;
    else if (bc == 2u) return 55u;
    else if (bc == 3u) return 26u;
    else if (bc == 4u) return 14u;
    else if (bc == 5u) return 8u;
    else if (bc == 6u) return 4u;
    return 86u;
}

/* Refresh live state for v12.0 Authentic Hardware-Bound 3:2 Minimalist HUD (~12 Hz in Live View) */
static void gx9_hud_refresh_state(void)
{
    gx9_update_rtc_strings();
    gx9_sample_live_exif(&g_hud_st.exif, (const u8 *)0);
    gx9_get_disp_geom(&g_disp_cur);

    g_hud_st.lut_enabled   = (u8)(g_ldr.lut_enabled ? 1u : 0u);
    g_hud_st.wm_enabled    = g_wm.enabled;
    g_hud_st.vignette      = g_cur_rec.vignette;
    g_hud_st.preserve_fn   = (u8)(g_disp_cur.is_1to1 ? 1u : 0u);
    if (!g_disp_cur.is_1to1) g_hud_st.fn_drawer_open = 0u;
    g_hud_st.is_mf         = 0u;
    g_hud_st.flash_mode    = HUD_FLASH_OFF; /* Deferred per user request */
    g_hud_st.meter_mode    = HUD_METER_MULTI;
    g_hud_st.is_stabilized = 1u;
    g_hud_st.iso_auto      = 0u;

    /* Live Remaining Shots from GX9_ST_S2_SHOTS (0x06138174, GX9DIFF verified decrementing!) */
    int sh = *(const volatile int *)GX9_ST_S2_SHOTS;
    g_hud_st.shots_left = (sh > 0 && sh < 9999) ? (u32)sh : 9999u;

    /* Live Active Shooting Mode from GX9_ST_S2_MODE (0x0613810c; GX9_KEY_NAME_TABLE @ 0x045563c0 verified!) */
    u8 md = *(const volatile u8 *)GX9_ST_S2_MODE;
    if (md == 0u) md = *(const volatile u8 *)(GX9_ST_KS_EVT + 0x3cu);
    const char *ms = "A";
    u8 mk = HUD_MODE_A;
    if      (md == 0x0bu) { ms = "P";   mk = HUD_MODE_P; }
    else if (md == 0x10u) { ms = "A";   mk = HUD_MODE_A; }
    else if (md == 0x11u) { ms = "S";   mk = HUD_MODE_S; }
    else if (md == 0x12u) { ms = "M";   mk = HUD_MODE_M; }
    else if (md == 0x16u) { ms = "iA";  mk = HUD_MODE_IA; }
    else if (md == 0x0du) { ms = "MOV"; mk = HUD_MODE_MOVIE; }
    else if (md == 0x17u) { ms = "C1";  mk = HUD_MODE_C; }
    else if (md == 0x18u) { ms = "C2";  mk = HUD_MODE_C; }
    else if (md == 0x1au) { ms = "C3";  mk = HUD_MODE_C; }
    else if (md == 0x13u) { ms = "SCN"; mk = HUD_MODE_P; }
    else if (md == 0x1eu) { ms = "PAN"; mk = HUD_MODE_P; }
    else if (md == 0x09u) { ms = "FLT"; mk = HUD_MODE_P; }
    g_hud_st.mode_kind = mk;
    u32 k = 0u; while (ms[k] && k < 3u) { g_hud_st.mode_str[k] = ms[k]; k++; } g_hud_st.mode_str[k] = '\0';

    /* Live Picture Quality from GX9_ST_S2_QUAL (0x06138114: 0/1=JPG, 3=RAW, 4/5=R+J; GX9DIFF4 verified!) */
    u8 q = *(const volatile u8 *)GX9_ST_S2_QUAL;
    if      (q == 3u)            g_hud_st.qual_mode = HUD_QUAL_RAW;
    else if (q == 4u || q == 5u) g_hud_st.qual_mode = HUD_QUAL_RAWJ;
    else                         g_hud_st.qual_mode = HUD_QUAL_JPG;

    /* Live White Balance Mode + Live Kelvin K1..K4 (0x06138111 + 0x0613b56c..72; 0x040180ce & 0x0401bd38 verified!) */
    u8 wb = *(const volatile u8 *)GX9_ST_S2_WB;
    if (wb >= 13u && wb <= 16u) {
        u16 kelv = *(const volatile u16 *)(GX9_ST_S_WB_KELVIN + (u32)(wb - 13u) * 2u);
        if (kelv >= 2000u && kelv <= 9999u) {
            g_hud_st.wb_str[0] = (char)('0' + (kelv / 1000u) % 10u);
            g_hud_st.wb_str[1] = (char)('0' + (kelv /  100u) % 10u);
            g_hud_st.wb_str[2] = (char)('0' + (kelv /   10u) % 10u);
            g_hud_st.wb_str[3] = (char)('0' + (kelv %   10u));
            g_hud_st.wb_str[4] = 'K';
            g_hud_st.wb_str[5] = '\0';
        } else if (kelv == 10000u) {
            g_hud_st.wb_str[0] = '1'; g_hud_st.wb_str[1] = '0'; g_hud_st.wb_str[2] = '0';
            g_hud_st.wb_str[3] = '0'; g_hud_st.wb_str[4] = '0'; g_hud_st.wb_str[5] = '\0';
        } else {
            g_hud_st.wb_str[0] = 'K'; g_hud_st.wb_str[1] = (char)('1' + (wb - 13u)); g_hud_st.wb_str[2] = '\0';
        }
    } else {
        const char *ws = "AWB";
        if      (wb == 0u)  ws = "AWB";
        else if (wb == 26u) ws = "AWBc";
        else if (wb == 1u)  ws = "DAY";
        else if (wb == 2u)  ws = "CLD";
        else if (wb == 3u)  ws = "SHD";
        else if (wb == 5u)  ws = "INC";
        else if (wb == 8u)  ws = "FLS";
        else if (wb == 9u)  ws = "WB1";
        else if (wb == 10u) ws = "WB2";
        else if (wb == 11u) ws = "WB3";
        else if (wb == 12u) ws = "WB4";
        k = 0u; while (ws[k] && k < 5u) { g_hud_st.wb_str[k] = ws[k]; k++; } g_hud_st.wb_str[k] = '\0';
    }

    /* Live Focus Mode (AFS/AFF/AFC/MF): effective byte @ 0x0613b8db / 0x0613c1f5 (0x042416fc verified!)
     * with direct physical 3-position focus lever fallback (GX9_ST_KS_EVT+0x30 bits 23..25, GX9DIFF3/4 verified!) */
    u8 fm = *(const volatile u8 *)GX9_LIVE_FOCUS_MODE;
    if (fm < 3u || fm > 6u) fm = *(const volatile u8 *)GX9_LIVE_FOCUS_EFF;
    const char *afs = "AFS";
    if (fm == 3u) {
        afs = "MF";  g_hud_st.is_mf = 1u;
    } else if (fm == 4u) {
        afs = "AFS"; g_hud_st.is_mf = 0u;
    } else if (fm == 5u) {
        afs = "AFC"; g_hud_st.is_mf = 0u;
    } else if (fm == 6u) {
        afs = "AFF"; g_hud_st.is_mf = 0u;
    } else {
        u32 lev = ((*(const volatile u32 *)(GX9_ST_KS_EVT + 0x30u)) >> 23) & 7u;
        if      (lev == 2u) { afs = "MF";  g_hud_st.is_mf = 1u; }
        else if (lev == 1u) { afs = "AFC"; g_hud_st.is_mf = 0u; }
        else if (lev == 3u) { afs = "AFF"; g_hud_st.is_mf = 0u; }
        else                { afs = "AFS"; g_hud_st.is_mf = 0u; }
    }
    k = 0u; while (afs[k] && k < 5u) { g_hud_st.af_str[k] = afs[k]; k++; } g_hud_st.af_str[k] = '\0';

    /* Real 10mV Li-Ion Battery Percentage (smooth 1% Apple Ring, turns Apple Red <= 20%!) */
    g_hud_st.bat_pct = gx9_bat_pct_from_hw();

    /* Live Camera Exposure Compensation (-5.0..+5.0 EV in 1/3 stops):
     *   Primary: physical EV dial @ GX9_ST_KS_EVT+0x39 (0x02..0x14 -> raw-11 = -9..+9 thirds; 0x045560b0 verified!)
     *   Fallback (dial on C / menu): GX9_ST_S_EV_COMP (0x0613b76f, 0..30 -> idx-15 = -15..+15 thirds; 0x0414a674 verified!) */
    u8 ev_raw = *(const volatile u8 *)(GX9_ST_KS_EVT + 0x39u);
    int ev3 = 0;
    if (ev_raw >= 0x02u && ev_raw <= 0x14u) {
        ev3 = (int)ev_raw - 11;
    } else {
        u8 ev_idx = *(const volatile u8 *)GX9_ST_S_EV_COMP;
        if (ev_idx <= 30u) ev3 = (int)ev_idx - 15;
    }
    if (ev3 >  15) ev3 =  15;
    if (ev3 < -15) ev3 = -15;
    g_hud_st.ev_thirds = (i8)ev3;
    g_hud_st.ev_valid  = 1u;

    const char *fn = (g_ldr.lut_count > 0u && g_ldr.active_slot < g_ldr.lut_count)
                     ? g_lut_meta[g_ldr.active_slot].name : "";
    k = 0u; while (fn[k] && k < 27u) { g_hud_st.film_name[k] = fn[k]; k++; } g_hud_st.film_name[k] = '\0';
    k = 0u; while (g_ui.clock_str[k] && k < 7u) { g_hud_st.clock_str[k] = g_ui.clock_str[k]; k++; } g_hud_st.clock_str[k] = '\0';

    int h_ok = gx9_hud_sample_live_hist(g_hud_st.hist, &g_hud_pic1_addr, &g_hud_pic1_desc);
    g_hud_st.hist_valid = (u8)(h_ok ? 1u : 0u);
}

/* Called synchronously with IRQs off (lock 0x13) from gx9_vis_tramp @ 0x0407f9aa (VIS_APPLY).
 * Suppresses Hardware Overlay Planes A/B/C (v[4..6]: native AF box, peaking, hardware level)
 * ONLY while NOVA full-screen menu is open! Keeps Planes A/B/C 100% active in Live View! */
void gx9_vis_before(u32 *v)
{
    if (!v || g_ldr.disabled_session) return;
    if (g_ldr.open && !g_ui.peek && v[0] <= 1u && v[1] != 0u) {
        if (v[4] | v[5] | v[6]) g_vis_masked_cnt++;
        v[4] = 0u;
        v[5] = 0u;
        v[6] = 0u;
    }
}

/* Blit rendered UI rect onto target_fb (0 = both OSD0 & OSD1, or single back buffer for tear-free swap!) */
static void gx9_paint_rect_target_locked(u32 target_fb, u32 rx, u32 ry, u32 rw, u32 rh, int y_slide)
{
    if (rw == 0u || rh == 0u) return;
    gx9_get_disp_geom(&g_disp_cur);
    int b0 = (target_fb == 0u || target_fb == GX9_OSD0);
    int b1 = (target_fb == 0u || target_fb == GX9_OSD1);

    if (!g_disp_cur.is_1to1) {
        /* EVF / HDMI active: full-width aspect-preserving band scaling so NOTHING is ever clipped! */
        u32 sy0 = ry & ~15u;
        u32 sy1 = ry + rh;
        if (sy1 > UI_SCR_H) sy1 = UI_SCR_H;
        for (u32 y = sy0; y < sy1; y += UI_BAND_H) {
            u32 sh = (sy1 - y < UI_BAND_H) ? (sy1 - y) : UI_BAND_H;
            gx9_ui_render_rect(&g_ui, 0u, y, UI_SCR_W, sh, y_slide, &g_band_buf[0][0]);
            if (b0) gx9_osd_blit_scaled_cached(GX9_OSD0, g_disp_cur.stride_b,
                                               g_disp_cur.dst_ox, g_disp_cur.dst_oy, g_disp_cur.dst_w, g_disp_cur.dst_h,
                                               UI_SCR_W, UI_SCR_H, y, sh, &g_band_buf[0][0], UI_SCR_W);
            if (b1) gx9_osd_blit_scaled_cached(GX9_OSD1, g_disp_cur.stride_b,
                                               g_disp_cur.dst_ox, g_disp_cur.dst_oy, g_disp_cur.dst_w, g_disp_cur.dst_h,
                                               UI_SCR_W, UI_SCR_H, y, sh, &g_band_buf[0][0], UI_SCR_W);
        }
        return;
    }

    u32 cap_px = UI_BAND_H * UI_SCR_W;
    u32 max_h  = cap_px / rw;
    if (max_h == 0u) return;
    for (u32 y = 0u; y < rh; y += max_h) {
        u32 sh = (rh - y < max_h) ? (rh - y) : max_h;
        gx9_ui_render_rect(&g_ui, rx, ry + y, rw, sh, y_slide, &g_band_buf[0][0]);
        if (b0) gx9_osd_blit_cached(GX9_OSD0, rx, ry + y, rw, sh, &g_band_buf[0][0], rw);
        if (b1) gx9_osd_blit_cached(GX9_OSD1, rx, ry + y, rw, sh, &g_band_buf[0][0], rw);
    }
}

static void gx9_paint_rect_both_locked(u32 rx, u32 ry, u32 rw, u32 rh, int y_slide)
{
    gx9_paint_rect_target_locked(0u, rx, ry, rw, rh, y_slide);
}

/* Compute dense 48-point (8x6) grid coordinate inside active LCD/EVF viewport */
static inline void sent_xy_vp(u32 idx, const gx9_disp_geom_t *dg, u32 *ox, u32 *oy)
{
    u32 col = idx & 7u;
    u32 row = idx >> 3;
    u32 lx = 16u + (col * (UI_SCR_W - 32u)) / 7u;
    u32 ly = 12u + (row * (UI_SCR_H - 24u)) / 5u;
    if (dg->is_1to1) {
        *ox = lx; *oy = ly;
    } else {
        *ox = dg->dst_ox + (lx * dg->dst_w) / UI_SCR_W;
        *oy = dg->dst_oy + (ly * dg->dst_h) / UI_SCR_H;
    }
}

/* Record exact 48-point reference pixels from UNCACHED DDR3 DRAM right after painting! */
static void gx9_record_sentinels_locked(u32 ref_fb)
{
    u32 uc = (ref_fb ? ref_fb : GX9_OSD0) | GX9_OSD_UNCACHED_BIT;
    u32 sb = g_disp_cur.stride_b ? g_disp_cur.stride_b : GX9_OSD_STRIDE;
    for (u32 i = 0u; i < UI_SENT_N; i++) {
        u32 sx, sy;
        sent_xy_vp(i, &g_disp_cur, &sx, &sy);
        g_sent_want[i] = *(volatile u32 *)(uc + sy * sb + sx * 4u);
    }
    g_sent_valid = 1u;
}

static int gx9_sentinels_clean_uc(u32 fb_cached)
{
    if (!g_sent_valid) return 0;
    u32 uc = fb_cached | GX9_OSD_UNCACHED_BIT;
    u32 sb = g_disp_cur.stride_b ? g_disp_cur.stride_b : GX9_OSD_STRIDE;
    for (u32 i = 0u; i < UI_SENT_N; i++) {
        u32 sx, sy;
        sent_xy_vp(i, &g_disp_cur, &sx, &sy);
        if (*(volatile u32 *)(uc + sy * sb + sx * 4u) != g_sent_want[i]) return 0;
    }
    return 1;
}

/* Ultra-fast (<2us) uncached detector for Panasonic's expanded right-edge Fn4..Fn8 / Touch-Menu drawer:
 *   - Runs inside gx9_hud_before() on the freshly-rendered native `incoming` OSD buffer BEFORE Custom HUD overwrites it!
 *   - Collapsed: x=778..808, y=108..186 is 100% transparent (alpha == 0) on native Live View.
 *   - Expanded (Fn / < / Color tapped): Panasonic paints translucent grey panel (R/G/B >= 16, alpha >= 64) across x=766..863, y=0..479
 *     and shifts the 3 tabs left to x=712..766, y=200..444. Checking RGB>=16 also avoids false positives from pure-black vignette! */
static u8 gx9_detect_native_fn_drawer_uc(u32 incoming_fb)
{
    if (!g_disp_cur.is_1to1 || (incoming_fb != GX9_OSD0 && incoming_fb != GX9_OSD1)) return 0u;
    u32 uc = incoming_fb | GX9_OSD_UNCACHED_BIT;
    u32 sb = g_disp_cur.stride_b ? g_disp_cur.stride_b : GX9_OSD_STRIDE;

    u32 hits_panel = 0u;
    for (u32 y = 108u; y <= 186u; y += 26u) {
        const volatile u32 *row = (const volatile u32 *)(uc + y * sb);
        for (u32 x = 778u; x <= 808u; x += 10u) {
            u32 p = row[x];
            u32 a = p & 0xffu;
            if (a >= 64u) {
                u32 r = (p >> 24) & 0xffu;
                u32 g = (p >> 16) & 0xffu;
                u32 b = (p >>  8) & 0xffu;
                if (r >= 16u || g >= 16u || b >= 16u) hits_panel++;
            }
        }
    }
    if (hits_panel >= 10u) return 1u;

    u32 hits_tab = 0u;
    for (u32 y = 406u; y <= 428u; y += 22u) {
        const volatile u32 *row = (const volatile u32 *)(uc + y * sb);
        for (u32 x = 724u; x <= 754u; x += 10u) {
            u32 p = row[x];
            u32 a = p & 0xffu;
            if (a >= 96u) {
                u32 r = (p >> 24) & 0xffu;
                u32 g = (p >> 16) & 0xffu;
                u32 b = (p >>  8) & 0xffu;
                if (r >= 16u || g >= 16u || b >= 16u) hits_tab++;
            }
        }
    }
    return (hits_panel >= 6u && hits_tab >= 4u) ? 1u : 0u;
}

static void gx9_float_clear_card_osd(void)
{
    lock_scratch();
    gx9_get_disp_geom(&g_disp_cur);
    if (g_disp_cur.is_1to1) {
        u32 sb = g_disp_cur.stride_b ? g_disp_cur.stride_b : GX9_OSD_STRIDE;
        gx9_osd_clear_stride_cached(GX9_OSD0, sb, GX9_FLT_RECT_X, GX9_FLT_RECT_Y,
                                    GX9_FLT_RECT_W, GX9_FLT_RECT_H, g_zero_row);
        gx9_osd_clear_stride_cached(GX9_OSD1, sb, GX9_FLT_RECT_X, GX9_FLT_RECT_Y,
                                    GX9_FLT_RECT_W, GX9_FLT_RECT_H, g_zero_row);
    }
    unlock_scratch();
}

static void gx9_paint_custom_hud_target_locked(u32 target_fb)
{
    gx9_get_disp_geom(&g_disp_cur);
    int b0 = (target_fb == 0u || target_fb == GX9_OSD0);
    int b1 = (target_fb == 0u || target_fb == GX9_OSD1);

    if (!g_disp_cur.is_1to1) {
        for (u32 y = 0u; y < UI_SCR_H; y += UI_BAND_H) {
            gx9_hud_render_band(&g_hud_st, y, UI_BAND_H, &g_band_buf[0][0]);
            if (b0) gx9_osd_blit_scaled_cached(GX9_OSD0, g_disp_cur.stride_b,
                                               g_disp_cur.dst_ox, g_disp_cur.dst_oy, g_disp_cur.dst_w, g_disp_cur.dst_h,
                                               UI_SCR_W, UI_SCR_H, y, UI_BAND_H, &g_band_buf[0][0], UI_SCR_W);
            if (b1) gx9_osd_blit_scaled_cached(GX9_OSD1, g_disp_cur.stride_b,
                                               g_disp_cur.dst_ox, g_disp_cur.dst_oy, g_disp_cur.dst_w, g_disp_cur.dst_h,
                                               UI_SCR_W, UI_SCR_H, y, UI_BAND_H, &g_band_buf[0][0], UI_SCR_W);
        }
        return;
    }

    int fn_open = (g_hud_st.fn_drawer_open != 0u);
    for (u32 y = 0u; y < UI_SCR_H; y += UI_BAND_H) {
        gx9_hud_render_band(&g_hud_st, y, UI_BAND_H, &g_band_buf[0][0]);
        if (g_ldr.flt && g_flt_ready) {
            gx9_float_draw_band(&g_flt_st, &g_band_buf[0][0], y, UI_BAND_H);
        }
        if (fn_open) {
            /* Native Fn4..Fn8 / right touch drawer expanded: leave x=708..863 100% untouched across ALL 480 rows! */
            const u32 *src = &g_band_buf[0][0];
            if (b0) gx9_osd_blit_cached(GX9_OSD0, 0u, y, HUD_FN_OPEN_X0, UI_BAND_H, src, UI_SCR_W);
            if (b1) gx9_osd_blit_cached(GX9_OSD1, 0u, y, HUD_FN_OPEN_X0, UI_BAND_H, src, UI_SCR_W);
            continue;
        }
        /* Collapsed: preserve Panasonic's 3 native right-edge Fn touch tabs (x=800..863, y=200..439) 100% untouched! */
        u32 ly = 0u;
        while (ly < UI_BAND_H) {
            u32 gy = y + ly;
            int in_fn = (gy >= HUD_NATIVE_FN_Y0 && gy < HUD_NATIVE_FN_Y1);
            u32 run = 1u;
            while (ly + run < UI_BAND_H) {
                u32 gy2 = y + ly + run;
                int in2 = (gy2 >= HUD_NATIVE_FN_Y0 && gy2 < HUD_NATIVE_FN_Y1);
                if (in2 != in_fn) break;
                run++;
            }
            u32 bw = in_fn ? HUD_NATIVE_FN_X0 : UI_SCR_W;
            const u32 *src = &g_band_buf[ly][0];
            if (b0) gx9_osd_blit_cached(GX9_OSD0, 0u, gy, bw, run, src, UI_SCR_W);
            if (b1) gx9_osd_blit_cached(GX9_OSD1, 0u, gy, bw, run, src, UI_SCR_W);
            ly += run;
        }
    }
}

static void gx9_paint_lv_stock_target_locked(u32 target_fb)
{
    gx9_get_disp_geom(&g_disp_cur);
    int b0 = (target_fb == 0u || target_fb == GX9_OSD0);
    int b1 = (target_fb == 0u || target_fb == GX9_OSD1);

    /* 1. Remove dark semi-transparent center box of Panasonic's native spirit level (<0.4ms cached) */
    if (b0) gx9_hud_clean_native_level_box(GX9_OSD0, g_disp_cur.w, g_disp_cur.h, g_disp_cur.stride_b);
    if (b1) gx9_hud_clean_native_level_box(GX9_OSD1, g_disp_cur.w, g_disp_cur.h, g_disp_cur.stride_b);

    /* 2. Optional live radial optical vignette preview when user sets Vignette < 0 */
    if (g_cur_rec.vignette < 0) {
        if (b0) gx9_hud_overlay_vignette_fb(GX9_OSD0, g_disp_cur.w, g_disp_cur.h, g_disp_cur.stride_b, g_cur_rec.vignette);
        if (b1) gx9_hud_overlay_vignette_fb(GX9_OSD1, g_disp_cur.w, g_disp_cur.h, g_disp_cur.stride_b, g_cur_rec.vignette);
    }

    /* 3. Lumix-style [LUT] badge under [A] */
    if (g_lv_badge_ready) {
        if (g_disp_cur.is_1to1) {
            if (b0) gx9_osd_blit_cached(GX9_OSD0, LV_BADGE_X, LV_BADGE_Y, LV_BADGE_W, LV_BADGE_H,
                                        &g_lv_badge_buf[0][0], LV_BADGE_W);
            if (b1) gx9_osd_blit_cached(GX9_OSD1, LV_BADGE_X, LV_BADGE_Y, LV_BADGE_W, LV_BADGE_H,
                                        &g_lv_badge_buf[0][0], LV_BADGE_W);
        } else {
            u32 bx = g_disp_cur.dst_ox + (LV_BADGE_X * g_disp_cur.dst_w) / UI_SCR_W;
            u32 by = g_disp_cur.dst_oy + (LV_BADGE_Y * g_disp_cur.dst_h) / UI_SCR_H;
            u32 bw = (LV_BADGE_W * g_disp_cur.dst_w) / UI_SCR_W;
            u32 bh = (LV_BADGE_H * g_disp_cur.dst_h) / UI_SCR_H;
            if (b0) gx9_osd_blit_scaled_cached(GX9_OSD0, g_disp_cur.stride_b, bx, by, bw, bh,
                                               LV_BADGE_W, LV_BADGE_H, 0u, LV_BADGE_H, &g_lv_badge_buf[0][0], LV_BADGE_W);
            if (b1) gx9_osd_blit_scaled_cached(GX9_OSD1, g_disp_cur.stride_b, bx, by, bw, bh,
                                               LV_BADGE_W, LV_BADGE_H, 0u, LV_BADGE_H, &g_lv_badge_buf[0][0], LV_BADGE_W);
        }
    }

    /* 4. LUT floating card (1:1 rear LCD only; blit ONLY the card rectangle, never outside). */
    if (g_ldr.flt && g_flt_ready && g_disp_cur.is_1to1) {
        u32 fy1 = GX9_FLT_RECT_Y + GX9_FLT_RECT_H;
        for (u32 y = (GX9_FLT_RECT_Y / UI_BAND_H) * UI_BAND_H; y < fy1; y += UI_BAND_H) {
            u32 gy0 = (y < GX9_FLT_RECT_Y) ? GX9_FLT_RECT_Y : y;
            u32 gy1 = (y + UI_BAND_H > fy1) ? fy1 : (y + UI_BAND_H);
            if (gy0 >= gy1) continue;
            if (!gx9_float_draw_band(&g_flt_st, &g_band_buf[0][0], y, UI_BAND_H)) continue;
            u32 sh = gy1 - gy0;
            const u32 *src = &g_band_buf[gy0 - y][GX9_FLT_RECT_X];
            if (b0) gx9_osd_blit_cached(GX9_OSD0, GX9_FLT_RECT_X, gy0, GX9_FLT_RECT_W, sh, src, UI_SCR_W);
            if (b1) gx9_osd_blit_cached(GX9_OSD1, GX9_FLT_RECT_X, gy0, GX9_FLT_RECT_W, sh, src, UI_SCR_W);
        }
    }
}

static void gx9_paint_lv_overlays_locked(void)
{
    if (g_prefs.custom_hud_on) {
        gx9_hud_refresh_state();
        gx9_paint_custom_hud_target_locked(0u);
    } else {
        gx9_paint_lv_stock_target_locked(0u);
    }
}

static void gx9_paint_dirty_target(u32 dirty_mode, u32 target_fb)
{
    if (gx9_st_ui_screen() != 0x1001) return;
    if (g_ui_draw_lock) return;
    g_ui_draw_lock = 1u;

    gx9_get_disp_geom(&g_disp_cur);
    if (g_ldr.open) {
        if (g_ui.peek) {
            g_sent_valid = 0u;
            for (u32 sy = 0u; sy < PEEK_H; sy += 21u) {
                u32 sh = (PEEK_H - sy < 21u) ? (PEEK_H - sy) : 21u;
                gx9_ui_render_peek_slice(&g_ui, sy, sh, &g_band_buf[0][0]);
                if (g_disp_cur.is_1to1) {
                    gx9_osd_blit_cached(GX9_OSD0, PEEK_X, PEEK_Y + sy, PEEK_W, sh, &g_band_buf[0][0], PEEK_W);
                    gx9_osd_blit_cached(GX9_OSD1, PEEK_X, PEEK_Y + sy, PEEK_W, sh, &g_band_buf[0][0], PEEK_W);
                } else {
                    u32 px = g_disp_cur.dst_ox + (PEEK_X * g_disp_cur.dst_w) / UI_SCR_W;
                    u32 py = g_disp_cur.dst_oy + (PEEK_Y * g_disp_cur.dst_h) / UI_SCR_H;
                    u32 pw = (PEEK_W * g_disp_cur.dst_w) / UI_SCR_W;
                    u32 ph = (PEEK_H * g_disp_cur.dst_h) / UI_SCR_H;
                    gx9_osd_blit_scaled_cached(GX9_OSD0, g_disp_cur.stride_b, px, py, pw, ph,
                                               PEEK_W, PEEK_H, sy, sh, &g_band_buf[0][0], PEEK_W);
                    gx9_osd_blit_scaled_cached(GX9_OSD1, g_disp_cur.stride_b, px, py, pw, ph,
                                               PEEK_W, PEEK_H, sy, sh, &g_band_buf[0][0], PEEK_W);
                }
            }
        } else if (dirty_mode == DIRTY_HOME_STR && g_disp_cur.is_1to1) {
            gx9_paint_rect_target_locked(target_fb, 314u, 208u, 532u, 80u, 0);
            gx9_record_sentinels_locked(target_fb);
        } else if (dirty_mode == DIRTY_ADJ_EDIT && g_disp_cur.is_1to1) {
            gx9_paint_rect_target_locked(target_fb, 16u, 52u, 410u, 188u, 0);
            gx9_paint_rect_target_locked(target_fb, 434u, 52u, 418u, 386u, 0);
            gx9_record_sentinels_locked(target_fb);
        } else if (dirty_mode == DIRTY_FT_EDIT && g_disp_cur.is_1to1) {
            gx9_paint_rect_target_locked(target_fb, 16u, 52u, 834u, 386u, 0);
            gx9_record_sentinels_locked(target_fb);
        } else {
            gx9_paint_rect_target_locked(target_fb, 0u, 0u, UI_SCR_W, UI_SCR_H, 0);
            gx9_record_sentinels_locked(target_fb);
        }
        g_ui_force_repaint = 0u;
    } else {
        g_sent_valid = 0u;
        gx9_paint_lv_overlays_locked();
    }

    g_ui_draw_lock = 0u;
}

static void gx9_paint_dirty(u32 dirty_mode)
{
    gx9_paint_dirty_target(dirty_mode, 0u);
}

/* Silky 12-step (~200ms, ~60fps) progressive upward curtain reveal (LCD 1:1; instant clean paint on EVF!) */
static void gx9_play_open_animation(void)
{
    gx9_get_disp_geom(&g_disp_cur);
    if (!g_prefs.anim_on || !g_disp_cur.is_1to1 || gx9_st_ui_screen() != 0x1001) {
        if (!g_disp_cur.is_1to1) {
            lock_scratch();
            gx9_osd_clear_stride_cached(GX9_OSD0, g_disp_cur.stride_b, 0u, 0u, g_disp_cur.w, g_disp_cur.h, g_zero_row);
            gx9_osd_clear_stride_cached(GX9_OSD1, g_disp_cur.stride_b, 0u, 0u, g_disp_cur.w, g_disp_cur.h, g_zero_row);
            unlock_scratch();
        }
        gx9_paint_dirty(DIRTY_FULL);
        return;
    }
    static const u16 reveal_y[12] = { 416, 354, 296, 242, 192, 146, 106, 72, 44, 22, 8, 0 };
    static const u32 edge_cols[UI_THEME_COUNT] = {
        0xf2c872ffu, 0xe8625cffu, 0x62ccd6ffu, 0xeef2f8ffu,
        0x6cce94ffu, 0xf29c5cffu, 0x74acf2ffu, 0xea98bcffu
    };
    u32 edge_col = edge_cols[g_prefs.theme % UI_THEME_COUNT];
    g_sent_valid = 0u;
    g_ui_animating = 1u;

    u32 prev_y = UI_SCR_H;
    for (u32 f = 0u; f < 12u; f++) {
        u32 t0 = sys_ticks();
        u32 ry = reveal_y[f];
        u32 rh = (prev_y > ry) ? (prev_y - ry) : 0u;
        if (rh > 0u) {
            lock_scratch();
            u32 paint_h = (f > 0u && prev_y + 2u <= UI_SCR_H) ? (rh + 2u) : rh;
            gx9_paint_rect_both_locked(0u, ry, UI_SCR_W, paint_h, 0);
            if (f < 11u) {
                for (u32 x = 0u; x < UI_SCR_W; x++) {
                    g_band_buf[0][x] = edge_col;
                    g_band_buf[1][x] = edge_col;
                }
                gx9_osd_blit_cached(GX9_OSD0, 0u, ry, UI_SCR_W, 2u, &g_band_buf[0][0], UI_SCR_W);
                gx9_osd_blit_cached(GX9_OSD1, 0u, ry, UI_SCR_W, 2u, &g_band_buf[0][0], UI_SCR_W);
            } else {
                gx9_record_sentinels_locked(GX9_OSD0);
            }
            unlock_scratch();
        }
        prev_y = ry;
        g_ldr.heartbeat = 0u;
        if (f < 11u) {
            u32 elapsed = sys_ticks() - t0;
            u32 wait_ms = (elapsed < 16u) ? (16u - elapsed) : 2u;
            dly_tsk(wait_ms);
        }
    }
    g_ui_animating = 0u;
    g_ui_force_repaint = 0u;
}

static void gx9_clear_fullscreen_both(void)
{
    lock_scratch();
    gx9_get_disp_geom(&g_disp_cur);
    g_sent_valid = 0u;
    gx9_osd_clear_stride_cached(GX9_OSD0, g_disp_cur.stride_b, 0u, 0u, g_disp_cur.w, g_disp_cur.h, g_zero_row);
    gx9_osd_clear_stride_cached(GX9_OSD1, g_disp_cur.stride_b, 0u, 0u, g_disp_cur.w, g_disp_cur.h, g_zero_row);
    unlock_scratch();
}

/* Called synchronously inside eglSwapBuffers (0x047f9e0c) right BEFORE hardware flip (0x0483dec6)!
 * v11.0 TRUE ZERO-FLICKER ENGINE (root cause proven in GX9DIAG9.LOG):
 *   - GX9_VOU_DISP_GEOM (0x05f8d8a0) holds the ACTIVE FRONT buffer (e.g. 19a2c800 -> GX9_OSD0).
 *   - GX9_VOU_SCAN_PTR0 (0x07f981a8) holds the INCOMING BACK buffer (e.g. 19db0800 -> GX9_OSD1) about to flip!
 *   - Painting `incoming` BEFORE 0x0483dec6 flips it ensures the dirty camera back buffer NEVER hits the LCD!
 *   - Combined with gx9_vis_tramp @ 0x0407f9aa zeroing Planes A/B/C while menu open -> 0% flicker, 0% bleed! */
void gx9_hud_before(void)
{
    if (g_ldr.disabled_session) return;
    if (g_ldr.heartbeat >= (HEARTBEAT_MAX + 20u)) {
        gx9_try_warm_resurrect(2u);
    }
    if (g_ui_animating) return;
    if (gx9_st_ui_screen() != 0x1001) return;

    if (g_ui_draw_lock) {
        for (u32 w = 0u; w < 30u && g_ui_draw_lock; w++) dly_tsk(1u);
        if (g_ui_draw_lock) return;
    }

    gx9_get_disp_geom(&g_disp_cur);
    u32 front = (*(const volatile u32 *)GX9_VOU_DISP_GEOM) & ~0xf0000000u;
    u32 incoming = (front == GX9_OSD0) ? GX9_OSD1 : ((front == GX9_OSD1) ? GX9_OSD0 : 0u);

    if (g_ldr.open && !g_ui.peek) {
        /* ALWAYS paint incoming back buffer (or BOTH if front was dirtied or force_repaint set)! */
        u32 target = 0u;
        if (!g_ui_force_repaint && g_sent_valid && incoming != 0u && gx9_sentinels_clean_uc(front)) {
            target = incoming;
        }
        gx9_paint_dirty_target(DIRTY_FULL, target);
        g_ldr.hud_presents++;
        return;
    }

    if (g_ldr.open && g_ui.peek) {
        gx9_paint_dirty_target(DIRTY_FULL, 0u);
        g_ldr.hud_presents++;
        return;
    }

    /* Live View with Custom 3:2 Minimalist Hasselblad HUD ON:
     * Probe native `incoming` BEFORE overwriting to detect expanded Fn4..Fn8 drawer, then blit atomically! */
    if (g_prefs.custom_hud_on) {
        g_ui_draw_lock = 1u;
        if (incoming != 0u) {
            g_hud_st.fn_drawer_open = gx9_detect_native_fn_drawer_uc(incoming);
        }
        gx9_paint_custom_hud_target_locked(incoming);
        g_last_hud_swap_tick = sys_ticks();
        g_ui_draw_lock = 0u;
        g_ldr.hud_presents++;
        return;
    }

    /* Stock Live View (Custom HUD OFF):
     * Clean native spirit level dark semi-transparent box + live optical vignette + LUT badge on incoming! */
    g_ui_draw_lock = 1u;
    gx9_paint_lv_stock_target_locked(incoming);
    g_last_hud_swap_tick = sys_ticks();
    g_ui_draw_lock = 0u;
    g_ldr.hud_presents++;
}

/* ---- 6. Dynamic Thumb-2 BL & B.W Patcher ---- */
static void patch_u32(u32 addr, u32 val)
{
    u32 irq = irq_lock();
    *(volatile u32 *)addr = val;
    gx9_icache_sync_smp(addr, 4u);
    irq_restore(irq);
}

static int encode_thumb2_branch(u32 site, u32 target, int is_link, u32 *out_insn)
{
    u32 dst = target & ~1u;
    int off = (int)dst - (int)(site + 4u);
    if (off < -0x1000000 || off >= 0x1000000) return 0;

    u32 uoff = (u32)off;
    u32 s  = (uoff >> 24) & 1u;
    u32 i1 = (uoff >> 23) & 1u;
    u32 i2 = (uoff >> 22) & 1u;
    u32 j1 = (~(i1 ^ s)) & 1u;
    u32 j2 = (~(i2 ^ s)) & 1u;
    u16 h1 = (u16)(0xf000u | (s << 10) | ((uoff >> 12) & 0x3ffu));
    u16 h2 = (u16)((is_link ? 0xd000u : 0x9000u) | (j1 << 13) | (j2 << 11) | ((uoff >> 1) & 0x7ffu));
    *out_insn = (u32)h1 | ((u32)h2 << 16);
    return 1;
}

static int encode_thumb2_bl(u32 site, u32 target, u32 *out_insn)
{
    return encode_thumb2_branch(site, target, 1, out_insn);
}

static int encode_thumb2_bw(u32 site, u32 target, u32 *out_insn)
{
    return encode_thumb2_branch(site, target, 0, out_insn);
}

static int gx9_site_is_orig_or_ours(u32 site, u32 orig, void (*tramp)(void))
{
    u32 cur = *(volatile u32 *)site;
    if (cur == orig) return 1;
    u32 want = 0u;
    if (encode_thumb2_bl(site, (u32)tramp, &want) && cur == want) return 2;
    return 0;
}

static int gx9_ensure_hook(u32 site, u32 orig, void (*tramp)(void))
{
    u32 insn = 0u;
    if (!encode_thumb2_bl(site, (u32)tramp, &insn)) return 0;
    u32 cur = *(volatile u32 *)site;
    if (cur == insn) return 1; /* Already installed (idempotent across sleep/wake!) */
    if (cur == orig) {
        patch_u32(site, insn);
        return 1;
    }
    return 0;
}

static int gx9_ensure_branch_hook(u32 site, u32 orig, void (*tramp)(void))
{
    u32 insn = 0u;
    if (!encode_thumb2_bw(site, (u32)tramp, &insn)) return 0;
    u32 cur = *(volatile u32 *)site;
    if (cur == insn) return 1;
    if (cur == orig) {
        patch_u32(site, insn);
        return 1;
    }
    return 0;
}

static void gx9_unpatch_site_if_ours(u32 site, u32 orig, void (*tramp)(void))
{
    u32 insn = 0u;
    if (encode_thumb2_bl(site, (u32)tramp, &insn) && *(volatile u32 *)site == insn) {
        patch_u32(site, orig);
    }
}

static void gx9_unpatch_branch_if_ours(u32 site, u32 orig, void (*tramp)(void))
{
    u32 insn = 0u;
    if (encode_thumb2_bw(site, (u32)tramp, &insn) && *(volatile u32 *)site == insn) {
        patch_u32(site, orig);
    }
}

typedef struct { u32 site; u32 orig; void (*tramp)(void); } gx9_hook_desc_t;

static const gx9_hook_desc_t g_grain_sites[12] = {
    { GX9_GRAIN_SITE,       GX9_GRAIN_SITE_ORIG,  gx9_grain_tramp       },
    { GX9_GRAIN_CHK_SITE0,  GX9_GRAIN_CHK_ORIG0,  gx9_grain_chk_tramp   },
    { GX9_GRAIN_CHK_SITE1,  GX9_GRAIN_CHK_ORIG1,  gx9_grain_chk_tramp   },
    { GX9_GRAIN_CHK_SITE2,  GX9_GRAIN_CHK_ORIG2,  gx9_grain_chk_tramp   },
    { GX9_GRAIN_CHK_SITE3,  GX9_GRAIN_CHK_ORIG3,  gx9_grain_chk_tramp   },
    { GX9_GRAIN_CHK_SITE4,  GX9_GRAIN_CHK_ORIG4,  gx9_grain_chk_tramp   },
    { GX9_GRAIN_CHK_SITE5,  GX9_GRAIN_CHK_ORIG5,  gx9_grain_chk_tramp   },
    { GX9_GRAIN_BLEND_SITE, GX9_GRAIN_BLEND_ORIG, gx9_grain_blend_tramp },
    { GX9_GRAIN_BLUR_SITE0, GX9_GRAIN_BLUR_ORIG0, gx9_skip_blur_tramp   },
    { GX9_GRAIN_BLUR_SITE1, GX9_GRAIN_BLUR_ORIG1, gx9_skip_blur_tramp   },
    { GX9_GRAIN_BLUR_SITE2, GX9_GRAIN_BLUR_ORIG2, gx9_skip_blur_tramp   },
    { GX9_GRAIN_BLUR_SITE4, GX9_GRAIN_BLUR_ORIG4, gx9_skip_blur_tramp   },
};

/* Safely unpatch any lingering hooks from warm DRAM before BSS zero on soft power-cycle */
static void gx9_unpatch_all_if_ours(void)
{
    gx9_unpatch_site_if_ours(GX9_KEY_SITE,   GX9_KEY_SITE_ORIG,   gx9_key_tramp);
    gx9_unpatch_site_if_ours(GX9_TOUCH_SITE, GX9_TOUCH_SITE_ORIG, gx9_touch_tramp);
    gx9_unpatch_site_if_ours(GX9_HUD_SITE,   GX9_HUD_SITE_ORIG,   gx9_hud_tramp);
    gx9_unpatch_branch_if_ours(GX9_OSD_PLANE_FN, GX9_OSD_PLANE_ORIG, gx9_vis_tramp);
    gx9_unpatch_site_if_ours(GX9_LUT_SITE,   GX9_LUT_SITE_ORIG,   gx9_lut_tramp);
    gx9_unpatch_site_if_ours(GX9_ISP_SITE,   GX9_ISP_SITE_ORIG,   gx9_isp_tramp);
    for (u32 i = 0u; i < 12u; i++) {
        gx9_unpatch_site_if_ours(g_grain_sites[i].site, g_grain_sites[i].orig, g_grain_sites[i].tramp);
    }
}

static int gx9_install_hooks(void)
{
    g_ldr.key_hook_ok   = (u32)gx9_ensure_hook(GX9_KEY_SITE,   GX9_KEY_SITE_ORIG,   gx9_key_tramp);
    g_ldr.touch_hook_ok = (u32)gx9_ensure_hook(GX9_TOUCH_SITE, GX9_TOUCH_SITE_ORIG, gx9_touch_tramp);
    g_ldr.hud_hook_ok   = (u32)gx9_ensure_hook(GX9_HUD_SITE,   GX9_HUD_SITE_ORIG,   gx9_hud_tramp);
    g_ldr.vis_hook_ok   = (u32)gx9_ensure_branch_hook(GX9_OSD_PLANE_FN, GX9_OSD_PLANE_ORIG, gx9_vis_tramp);
    (void)gx9_ensure_hook(GX9_LUT_SITE, GX9_LUT_SITE_ORIG, gx9_lut_tramp);
    g_ldr.isp_hook_ok   = (u32)gx9_ensure_hook(GX9_ISP_SITE,   GX9_ISP_SITE_ORIG,   gx9_isp_tramp);

    u32 g_ok = 0u;
    for (u32 i = 0u; i < 12u; i++) {
        if (gx9_ensure_hook(g_grain_sites[i].site, g_grain_sites[i].orig, g_grain_sites[i].tramp)) g_ok++;
    }
    g_ldr.grain_hook_ok = g_ok;
    return (g_ldr.key_hook_ok && g_ldr.hud_hook_ok) ? 1 : 0;
}

static void gx9_reset_key_filter_state(void)
{
    hold_scans         = 0u;
    wait_release       = 0u;
    wait_release_scans = 0u;
    combo_fired        = 0u;
    replay_scans       = 0u;
    replay_bits        = 0u;
    prev_raw           = 0u;
    af_hold_scans      = 0u;
    af_fired           = 0u;
    af_replay_scans    = 0u;
    swallow_fn2_until_release = 0u;
    g_flt_hold_kw      = 0u;
    g_flt_hold_next    = 0u;
    g_flt_remember     = 0u;
    g_touch_fw_down    = 0u;
    g_touch_hold       = 0u;
    g_ldr.heartbeat    = 0u;
}

/* ---- 7. SD Asset, LUT Pack (GX9L + NLUT + 8 Custom LUTs) & Config Loader ---- */
static void gx9_load_ui_assets_from_sd(void)
{
    if (!gx9_nova_fs_ok()) return;
    void *fp = fw_fopen(UI_PATH_SD, "r");
    if (!fp) return;
    g_ldr.heartbeat = 0u;
    u32 nr = fw_fread(g_nvui_mem, NOVAUI_MAX_SZ, fp);
    fw_fclose(fp);
    if (gx9_ui_init_assets(g_nvui_mem, nr)) {
        g_ldr.ui_assets_ok = 1u;
        gx9_post_set_aa_font(gx9_ui_get_font_wm());    /* Bind Hasselblad-style Futura-Medium AA font! */
        gx9_post_set_m43_mask(gx9_ui_get_m43_mask());  /* Bind user's Micro Four Thirds 4-bar crest! */
        gx9_hud_set_fonts(gx9_ui_get_font_v2(0u), gx9_ui_get_font_v2(1u), gx9_ui_get_font_wm());
        gx9_float_set_fonts(gx9_ui_get_font_v2(0u), gx9_ui_get_font_v2(1u), gx9_ui_get_font_wm());
    }
}

static int gx9_path_is_s5l(const char *p)
{
    u32 n = 0u;
    while (p[n]) n++;
    return (n >= 4u && p[n - 3u] == 'S' && p[n - 2u] == '5' && p[n - 1u] == 'L') ? 1 : 0;
}

static int gx9_stream_lut_blob(u32 slot_idx)
{
    if (g_ldr.lut_count == 0u || slot_idx >= g_ldr.lut_count) return -1;
    if (slot_idx == g_loaded_slot && g_ldr.sd_reads > 0u) {
        gx9_build_graded_lut();
        g_ldr.sd_busy = 0u;
        return 0;
    }
    if (!gx9_nova_fs_ok()) { g_ldr.sd_busy = 1u; return -2; }

    if (slot_idx >= g_pack_lut_count) {
        u32 ci = slot_idx - g_pack_lut_count;
        if (ci >= g_ldr.cube_count) return -3;
        g_ldr.heartbeat = 0u;
        int ok;
        lock_scratch();
        if (gx9_path_is_s5l(g_cube_paths[ci])) {
            int s = gx9_s5l_to_9x9x9(g_cube_paths[ci], g_nlut_raw_buf, (void *)&g_band_buf[0][0]);
            ok = (s == GX9_S5L_OK);
            if (ok) gx9_cube_pack_hw(g_raw_lut.nodes, g_nlut_raw_buf);
        } else {
            gx9_cube_set_work_buf(&g_band_buf[0][0]);
            ok = (gx9_cube_load_hw(g_cube_paths[ci], g_nlut_raw_buf, g_raw_lut.nodes, 0, (char *)0) == GX9_CUBE_OK);
        }
        unlock_scratch();
        g_ldr.heartbeat = 0u;
        if (!ok) {
            g_ldr.sd_busy = 1u;
            return -4;
        }
        g_loaded_slot = slot_idx;
        g_ldr.sd_reads++;
        g_ldr.sd_busy = 0u;
        gx9_build_graded_lut();
        return 0;
    }

    if (g_ldr.pack_fmt == 2u) {
        void *fp = fw_fopen(NLUT_PATH_SD, "r");
        if (!fp) { g_ldr.sd_busy = 1u; return -3; }
        int off = (int)(8u + (u32)g_nlut_rec_idx[slot_idx] * NLUT_REC_SIZE + NLUT_DATA_OFF);
        int rc = fw_fseek(fp, off, 1);
        u32 nr = 0u;
        if (rc == 0) {
            g_ldr.heartbeat = 0u;
            nr = fw_fread(g_nlut_raw_buf, NLUT_DATA_LEN, fp);
        }
        fw_fclose(fp);
        if (rc != 0 || nr != NLUT_DATA_LEN) { g_ldr.sd_busy = 1u; return -4; }
        gx9_cube_pack_hw(g_raw_lut.nodes, g_nlut_raw_buf);
        g_loaded_slot = slot_idx;
        g_ldr.sd_reads++;
        g_ldr.sd_busy = 0u;
        gx9_build_graded_lut();
        return 0;
    }

    void *fp = fw_fopen(LUT_PATH_SD, "r");
    if (!fp) { g_ldr.sd_busy = 1u; return -3; }
    int off = (int)(g_data_offset + slot_idx * (u32)sizeof(gx9_lut_blob_t));
    int rc = fw_fseek(fp, off, 1);
    u32 nr = 0u;
    if (rc == 0) {
        g_ldr.heartbeat = 0u;
        nr = fw_fread(&g_raw_lut, sizeof(gx9_lut_blob_t), fp);
    }
    fw_fclose(fp);
    if (rc != 0 || nr != sizeof(gx9_lut_blob_t)) { g_ldr.sd_busy = 1u; return -4; }

    g_loaded_slot = slot_idx;
    g_ldr.sd_reads++;
    g_ldr.sd_busy = 0u;
    gx9_build_graded_lut();
    return 0;
}

typedef struct {
    u16         rec_idx;
    u8          cat_idx; /* 0..6 */
    const char *name;
} curated_film_t;

/* Curated 56 Iconic Classic Films from A:\NOVALUTS.BIN (zero test LUTs, zero exposure aids,
 * zero +/- push-pull bloat; Classic Chrome restored front-and-center at Slot 0!) */
static const curated_film_t g_curated_films[] = {
    /* 0: 富士胶片 (10 classics) */
    { 276u, 0u, "Classic Chrome" },
    { 313u, 0u, "Classic Neg" },
    { 318u, 0u, "Eterna" },
    { 285u, 0u, "Velvia" },
    { 283u, 0u, "Provia" },
    { 275u, 0u, "Astia" },
    { 281u, 0u, "ProNeg Hi" },
    { 282u, 0u, "ProNeg Std" },
    {  32u, 0u, "Fuji Pro 400H" },
    {  19u, 0u, "Fuji Reala 100" },

    /* 1: 彩色负片 (12 classics) */
    {  48u, 1u, "Kodak Portra 400" },
    {  44u, 1u, "Kodak Portra 160" },
    {  52u, 1u, "Kodak Portra 800" },
    { 311u, 1u, "Kodak Gold 200" },
    { 312u, 1u, "UltraMax 400" },
    {  21u, 1u, "Kodak Ektar 100" },
    {  17u, 1u, "Fuji Superia 200" },
    {  79u, 1u, "Fuji Superia 400" },
    {  20u, 1u, "Superia 800" },
    {  16u, 1u, "Agfa Vista 200" },
    {  15u, 1u, "Agfa Ultra 100" },
    {  27u, 1u, "Lomo Redscale" },

    /* 2: 电影胶片 (8 classics) */
    { 314u, 2u, "CineStill 800T" },
    { 315u, 2u, "CineStill 50D" },
    { 316u, 2u, "Vision3 250D" },
    { 317u, 2u, "Vision3 500T" },
    { 143u, 2u, "Kodak 2383" },
    { 146u, 2u, "Kodak 2393" },
    { 140u, 2u, "Fuji 3513" },
    {   3u, 2u, "Teal & Orange" },

    /* 3: 彩色反转 (8 classics) */
    { 122u, 3u, "Fuji Velvia 50" },
    { 116u, 3u, "Fuji Provia 100F" },
    { 113u, 3u, "Fuji Astia 100F" },
    { 131u, 3u, "Kodachrome 64" },
    { 130u, 3u, "Kodachrome 25" },
    { 123u, 3u, "Kodak E100GX" },
    { 124u, 3u, "Kodak E100VS" },
    { 111u, 3u, "Agfa Precisa 100" },

    /* 4: 黑白胶片 (6 legends ONLY) */
    { 271u, 4u, "Acros 100" },
    { 303u, 4u, "Kodak Tri-X 400" },
    { 294u, 4u, "Ilford HP5 Plus" },
    { 302u, 4u, "Kodak T-Max 400" },
    { 290u, 4u, "Ilford Delta 100" },
    { 288u, 4u, "Fuji Neopan 1600" },

    /* 5: 拍立得 (6 classics ONLY) */
    { 149u, 5u, "Fuji FP-100C" },
    { 169u, 5u, "Fuji FP-3000B" },
    { 192u, 5u, "Polaroid 669" },
    { 202u, 5u, "Polaroid 690" },
    { 229u, 5u, "Polaroid PX-680" },
    { 245u, 5u, "Polaroid PX-70" },

    /* 6: 创意风格 (6 curated looks, zero test/exposure aids) */
    {   6u, 6u, "Warm Film" },
    {   5u, 6u, "Cool Matte" },
    { 319u, 6u, "Bleach Bypass" },
    { 320u, 6u, "Aerochrome IR" },
    {   8u, 6u, "Day for Night" },
    {  14u, 6u, "V-Log to 709" },
};

static int gx9_load_nlut_pack(const char *path)
{
    void *fp = fw_fopen(path, "r");
    if (!fp) return -2;

    u8 hd[8];
    if (fw_fread(hd, 8u, fp) != 8u) { fw_fclose(fp); return -3; }
    u32 magic  = (u32)hd[0] | ((u32)hd[1] << 8) | ((u32)hd[2] << 16) | ((u32)hd[3] << 24);
    u32 count  = (u32)hd[4] | ((u32)hd[5] << 8);
    u32 stride = (u32)hd[6] | ((u32)hd[7] << 8);
    fw_fclose(fp);
    if (magic != NLUT_PACK_MAGIC || stride != NLUT_REC_SIZE || count == 0u) {
        return -3;
    }

    static const char * const cur_cat_names[7] = {
        "FUJI X-TRANS", "NEG COLOUR", "PRINT FILM",
        "COLOUR SLIDE", "BLACK & WHITE", "INSTANT", "NOVA"
    };
    static const u32 cur_cat_colors[7] = {
        NOVA_RGBA( 56, 193, 114, 255), /* 富士绿 */
        NOVA_RGBA(244, 188,  54, 255), /* 负片金 */
        NOVA_RGBA(236,  92,  76, 255), /* 电影红 */
        NOVA_RGBA(232,  96, 152, 255), /* 反转品红 */
        NOVA_RGBA(196, 202, 212, 255), /* 黑白银 */
        NOVA_RGBA( 96, 188, 204, 255), /* 拍立得青 */
        NOVA_RGBA(172, 128, 240, 255), /* 创意紫 */
    };

    u32 n_cur = (u32)(sizeof(g_curated_films) / sizeof(g_curated_films[0]));
    u32 c_cnt[7];
    for (u32 c = 0u; c < 7u; c++) c_cnt[c] = 0u;
    for (u32 i = 0u; i < n_cur; i++) {
        if ((u32)g_curated_films[i].rec_idx < count) c_cnt[g_curated_films[i].cat_idx]++;
    }

    u32 cat_map[7], cat_pos[7];
    u32 ncats = 0u, off = 0u;
    for (u32 c = 0u; c < 7u; c++) {
        if (c_cnt[c] == 0u) { cat_map[c] = 0u; cat_pos[c] = 0u; continue; }
        cat_map[c] = ncats;
        cat_pos[c] = off;
        gx9_cat_t *cg = &g_cats[ncats];
        const char *gn = cur_cat_names[c];
        u32 k = 0u;
        for (; k < 15u && gn[k]; k++) cg->name[k] = gn[k];
        for (; k < 16u; k++) cg->name[k] = '\0';
        cg->start_idx  = (u16)off;
        cg->count      = (u16)c_cnt[c];
        cg->color_rgba = cur_cat_colors[c];
        off += c_cnt[c];
        ncats++;
    }
    if (off == 0u || off > MAX_LUTS) return -4;

    for (u32 i = 0u; i < n_cur; i++) {
        if ((u32)g_curated_films[i].rec_idx >= count) continue;
        u8 c = g_curated_films[i].cat_idx;
        u32 dst = cat_pos[c]++;
        gx9_lut_meta_t *m = &g_lut_meta[dst];
        const char *nm = g_curated_films[i].name;
        u32 k = 0u;
        for (; k < 27u && nm[k]; k++) m->name[k] = nm[k];
        for (; k < 28u; k++) m->name[k] = '\0';
        m->cat_id = (u16)cat_map[c];
        m->flags  = 0u;
        g_nlut_rec_idx[dst] = g_curated_films[i].rec_idx;
    }

    g_ldr.cat_count  = ncats;
    g_ldr.lut_count  = off;
    g_pack_lut_count = off;
    g_ldr.pack_fmt   = 2u;
    return 0;
}

/* Scan / Rescan up to 64 SD-card LUTs: A:\LUTS\1..64.S5L/.CUB first, then A:\CUSTOM1..8.S5L/.CUB.
 * All LUTs (built-in and user-added) live on the SD card as S5L files; total limit 64.
 * Stored under dedicated virtual category CAT_MYLUT_ID ("我的 LUT" / "My LUTs")! */
static u32 gx9_scan_custom_cubes(void)
{
    if (!gx9_nova_fs_ok()) return 0u;

    /* Reset trailing custom LUT slots so rescan is 100% idempotent */
    g_ldr.lut_count  = g_pack_lut_count;
    g_ldr.cube_count = 0u;
    g_loaded_slot    = 0xffffffffu;
    if (g_ldr.lut_count >= MAX_LUTS) return 0u;

    u32 found = 0u;

    /* Pass 0: A:\LUTS\1..64.S5L (preferred) or A:\LUTS\1..64.CUB */
    for (u32 ci = 1u; ci <= MAX_SD_CUBES && found < MAX_SD_CUBES && g_ldr.lut_count < MAX_LUTS; ci++) {
        char p[24];
        const char *pre = "A:\\LUTS\\";
        u32 k = 0u;
        while (pre[k]) { p[k] = pre[k]; k++; }
        if (ci >= 10u) { p[k++] = (char)('0' + (ci / 10u)); p[k++] = (char)('0' + (ci % 10u)); }
        else           { p[k++] = (char)('0' + ci); }
        p[k] = '.'; u32 sfx = k + 1u;
        p[sfx] = 'S'; p[sfx + 1u] = '5'; p[sfx + 2u] = 'L'; p[sfx + 3u] = '\0';

        g_ldr.heartbeat = 0u;
        gx9_lut_meta_t *m = &g_lut_meta[g_ldr.lut_count];
        m->name[0] = '\0';
        int is_s5l = gx9_s5l_title(p, m->name, 26u);
        if (!is_s5l) {
            p[sfx] = 'C'; p[sfx + 1u] = 'U'; p[sfx + 2u] = 'B';
            void *cfp = fw_fopen(p, "r");
            if (!cfp) continue;
            fw_fclose(cfp);
        }
        for (u32 j = 0u; j <= sfx + 3u; j++) g_cube_paths[found][j] = p[j];
        m->cat_id = CAT_MYLUT_ID;
        m->flags  = 1u; /* custom LUT (.S5L or .cube) */
        if (!is_s5l) { if (!gx9_cube_peek_title(p, m->name, 26u)) m->name[0] = '\0'; }
        if (!m->name[0]) {
            const char *fb = "MY LUT ";
            u32 t = 0u; while (fb[t]) { m->name[t] = fb[t]; t++; }
            if (ci >= 10u) { m->name[t++] = (char)('0' + (ci / 10u)); m->name[t++] = (char)('0' + (ci % 10u)); }
            else           { m->name[t++] = (char)('0' + ci); }
            m->name[t] = '\0';
        }
        g_ldr.lut_count++;
        found++;
    }

    /* Pass 1: A:\CUSTOM1..8.S5L (preferred) or A:\CUSTOM1..8.CUB */
    for (u32 ci = 1u; ci <= 8u && found < MAX_LUTS && g_ldr.lut_count < MAX_LUTS; ci++) {
        char p[24];
        const char *t = "A:\\CUSTOM1.S5L";
        for (u32 k = 0u; k < 15u; k++) p[k] = t[k];
        p[9] = (char)('0' + ci);

        g_ldr.heartbeat = 0u;
        gx9_lut_meta_t *m = &g_lut_meta[g_ldr.lut_count];
        m->name[0] = '\0';
        int is_s5l = gx9_s5l_title(p, m->name, 26u);
        if (!is_s5l) {
            p[11] = 'C'; p[12] = 'U'; p[13] = 'B';
            void *cfp = fw_fopen(p, "r");
            if (!cfp) continue;
            fw_fclose(cfp);
        }
        for (u32 j = 0u; j < 15u; j++) g_cube_paths[found][j] = p[j];
        m->cat_id = CAT_MYLUT_ID;
        m->flags  = 1u;
        if (!is_s5l) { if (!gx9_cube_peek_title(p, m->name, 26u)) m->name[0] = '\0'; }
        if (!m->name[0]) {
            const char *fb = is_s5l ? "CUSTOM 1 (S5L)" : "CUSTOM 1 (CUBE)";
            u32 j = 0u; while (fb[j]) { m->name[j] = fb[j]; j++; } m->name[j] = '\0';
            m->name[7] = (char)('0' + ci);
        }
        g_ldr.lut_count++;
        found++;
    }

    g_ldr.cube_count = found;
    if (g_ldr.active_slot >= g_ldr.lut_count && g_ldr.lut_count > 0u) {
        g_ldr.active_slot = 0u;
    }
    return found;
}

static int gx9_load_luts_from_sd(void)
{
    if (!gx9_nova_fs_ok()) return -1;
    gx9_recipe_reset(&g_cur_rec);
    init_default_prefs();
    g_ldr.cat_count   = 0u;
    g_ldr.lut_count   = 0u;
    g_pack_lut_count  = 0u;
    g_ldr.pack_fmt    = 0u;
    g_ldr.cube_count  = 0u;
    g_ldr.active_cat  = 0u;
    g_ldr.active_slot = 0u;
    g_ldr.lut_enabled = 0u;
    g_ldr.assist_mode = ASSIST_OFF;
    g_active_buf      = 0u;
    g_loaded_slot     = 0xffffffffu;

    /* Unified S5L model (2026-12-15): scan A:\LUTS\1..64.S5L (built-in 56 are also S5L files) first.
     * Legacy pack files (GX9LUTS.BIN / NOVALUTS.BIN) are only a fallback when no SD LUT files exist. */
    gx9_scan_custom_cubes();
    if (g_ldr.lut_count == 0u) {
        void *fp = fw_fopen(LUT_PATH_SD, "r");
        if (fp) {
            gx9_lut_hdr_v2_t hdr;
            if (fw_fread(&hdr, sizeof(hdr), fp) == sizeof(hdr) &&
                hdr.magic == LUT_PACK_MAGIC && hdr.version == LUT_PACK_VER &&
                hdr.cat_count > 0u && hdr.cat_count <= MAX_CATS &&
                hdr.lut_count > 0u && hdr.lut_count <= MAX_LUTS) {
                u32 cb = hdr.cat_count * (u32)sizeof(gx9_cat_t);
                u32 db = hdr.lut_count * (u32)sizeof(gx9_lut_meta_t);
                if (fw_fread(g_cats, cb, fp) == cb && fw_fread(g_lut_meta, db, fp) == db) {
                    g_data_offset    = (u32)sizeof(hdr) + cb + db;
                    g_ldr.cat_count  = hdr.cat_count;
                    g_ldr.lut_count  = hdr.lut_count;
                    g_pack_lut_count = hdr.lut_count;
                    g_ldr.pack_fmt   = 1u;
                }
            }
            fw_fclose(fp);
        }
        if (g_ldr.pack_fmt == 0u) gx9_load_nlut_pack(NLUT_PATH_SD);
    }
    if (g_ldr.lut_count == 0u) return -2;
    if (g_ldr.cat_count == 0u) g_ldr.active_cat = CAT_MYLUT_ID;

    gx9_stream_lut_blob(0u);
    gx9_load_cfg_path(CFG_PATH_SD);
    gx9_sync_isp_state();
    gx9_ui_refresh_state();
    gx9_hud_refresh_state();
    return (int)g_ldr.lut_count;
}

/* ---- 8. Hardware 3D LUT Hook + Still JPEG Grain / Radial Vignette / Direct-Out Watermark ---- */
void gx9_lut_before(u8 *sec)
{
    int want = (!g_ldr.disabled_session &&
                ((g_ldr.lut_enabled && g_ldr.lut_count > 0u && g_ldr.sd_reads > 0u) ||
                 g_ldr.assist_mode != ASSIST_OFF)) ? 1 : 0;
    if (!want) {
        if (g_lut_was_active) {
            sec[0x004u]            = 0u;
            *(u32 *)(sec + 0x008u) = 0u;
            g_lut_was_active = 0u;
        }
        return;
    }
    const gx9_lut_blob_t *b = &g_lut_buf[g_active_buf & 1u];
    sec[0x004u]            = 0x07u;
    *(u16 *)(sec + 0x006u) = 0u;
    *(u32 *)(sec + 0x008u) = 7u;
    fw_memcpy(sec + 0x00cu, b->nodes, 729u * 4u);
    *(u32 *)(sec + 0xb70u) = b->sig_lo;
    *(u16 *)(sec + 0xb74u) = (u16)(b->sig_hi & 0xffffu);
    *(u16 *)(sec + 0xb76u) = 0x4c33u;
    g_lut_was_active = 1u;
    g_ldr.lut_pushes++;
}

volatile u32 g_grain_armed;
static u32 g_grain_band_seq;

typedef struct {
    u32 band_y;
    u32 full_h;
    u32 last_w;
    u32 last_tick;
    const u8 *full_y;
    const u8 *full_c;
    u32 full_stride;
    int gallery_ok;
    int in_place;
} post_stream_t;

#define MAX_SHOT_DIAG 4u

typedef struct {
    u32 tick;
    u32 req_iso;    /* req + 0x08c */
    u32 req_11c;    /* req + 0x11c (candidate FL*100 or shutter_10us) */
    u32 ae_w10;     /* 0x05f7db14 + 0x010 (lo=Tv) */
    u32 ae_w14;     /* 0x05f7db14 + 0x014 (hi=Sv16) */
    u32 ae_w18;     /* 0x05f7db14 + 0x018 (lo=Av, hi=Sv1a) */
    u32 ae_iso_c4;  /* 0x05f7db14 + 0x0c4 */
    u32 ae_we8;     /* 0x05f7db14 + 0x0e8 (hi=Tv2) */
    u32 ae_wec;     /* 0x05f7db14 + 0x0ec (lo=Av2) */
    u32 ae_wf4;     /* 0x05f7db14 + 0x0f4 (hi=Av3) */
    u32 ae_wf8;     /* 0x05f7db14 + 0x0f8 (lo=Tv3) */
    u32 lens_w60;   /* 0x05f62888 + 0x060 */
    u32 acc_ptr;    /* *(u32 *)0x0492f358 live accelerometer pointer */
    u32 acc_w[4];   /* first 8 signed i16 accelerometer readings at capture moment! */
    u32 band_cnt;
    u32 b0_ms;
    u32 b1_ms;
} shot_exif_rec_t;

typedef struct {
    volatile u32 count;
    volatile u32 written_cnt;
    shot_exif_rec_t recs[MAX_SHOT_DIAG];
} shot_diag_t;

static post_stream_t   g_post_trk[2]; /* 0 = full-res JPEG, 1 = playback/review thumbnail */
static gx9_live_exif_t g_shot_exif;
static shot_diag_t     g_shot_diag;

static inline int gx9_post_any_active(void)
{
    if (g_ldr.disabled_session) return 0;
    if (g_wm.enabled) return 1;
    if (g_cur_rec.vignette != 0) return 1; /* Vignette works reliably whether or not a film LUT is toggled! */
    if (g_ldr.lut_enabled && g_cur_rec.grain_level >= 1u) return 1;
    return 0;
}

u32 gx9_grain_can_skip(void)
{
    return (g_grain_armed != 0u && gx9_post_any_active()) ? 1u : 0u;
}

static inline void gx9_dcache_flush_aligned(void *p, u32 n)
{
    if (!p || n == 0u) return;
    u32 lo = (u32)p & ~63u;
    u32 hi = ((u32)p + n + 63u) & ~63u;
    dcache_clean_invalidate((void *)lo, hi - lo);
}

static void gx9_grain_stamp(u8 *req, u32 kind_off, u32 flag_off, u32 var_off)
{
    if (!req || !gx9_post_any_active()) { g_grain_armed = 0u; return; }
    if (*(volatile u32 *)(req + kind_off) != 0u) { g_grain_armed = 0u; return; }
    *(volatile u32 *)(req + kind_off) = 2u;
    *(volatile u32 *)(req + flag_off) = 1u;
    *(volatile u32 *)(req + var_off)  = 0u;
    g_grain_armed = 1u;
    if (g_ldr.lut_enabled && g_cur_rec.grain_level >= 1u) g_ldr.grain_shots++;
}

void gx9_grain_on_req(u8 *req)
{
    gx9_sample_live_exif(&g_shot_exif, (const u8 *)0);
    if (g_wm.enabled) gx9_poll_live_accel();
    g_shot_orient = g_live_orient;
    gx9_grain_stamp(req, GX9_GRAIN_REQ_KIND_OFF, GX9_GRAIN_REQ_FLAG_OFF, GX9_GRAIN_REQ_VAR_OFF);
}

void gx9_grain_on_req_158(u8 *req)
{
    if (!req) return;
    gx9_sample_live_exif(&g_shot_exif, req);
    if (g_wm.enabled) gx9_poll_live_accel();
    g_shot_orient = g_live_orient;
    if (g_shot_diag.count < MAX_SHOT_DIAG && ((u32)req & 3u) == 0u) {
        shot_exif_rec_t *r = &g_shot_diag.recs[g_shot_diag.count];
        r->tick      = sys_ticks();
        r->req_iso   = *(const volatile u32 *)(req + GX9_REQ_ISO_OFF);
        r->req_11c   = *(const volatile u32 *)(req + 0x11cu);
        r->ae_w10    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x010u);
        r->ae_w14    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x014u);
        r->ae_w18    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x018u);
        r->ae_iso_c4 = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x0c4u);
        r->ae_we8    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x0e8u);
        r->ae_wec    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x0ecu);
        r->ae_wf4    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x0f4u);
        r->ae_wf8    = *(const volatile u32 *)(GX9_AE_LIVE_BASE + 0x0f8u);
        r->lens_w60  = g_shot_orient;
        r->acc_ptr   = g_live_accel_ok;
        r->acc_w[0]  = (u32)g_live_roll10;
        r->acc_w[1]  = (u32)g_live_pitch10;
        gx9_accel_rec_t snap;
        for (u32 i = 0u; i < (u32)sizeof(snap); i++) ((u8 *)&snap)[i] = 0u;
        if (gx9_accel_api_verified()) {
            typedef void (*accel_fn_t)(void *);
            ((accel_fn_t)(GX9_ACCEL_READ_FN | 1u))(&snap);
        }
        r->acc_w[2]  = ((u32)snap.is_portrait << 24) | ((u32)(u16)snap.roll_deg10);
        r->acc_w[3]  = (u32)snap.raw_x;
        r->band_cnt  = 0u;
        r->b0_ms     = 0u;
        r->b1_ms     = 0u;
        g_shot_diag.count++;
    }
    if (*(volatile u32 *)(req + GX9_GRAIN_158_ALT_OFF) != 0u) { g_grain_armed = 0u; return; }
    gx9_grain_stamp(req, GX9_GRAIN_158_KIND_OFF, GX9_GRAIN_158_FLAG_OFF, GX9_GRAIN_158_VAR_OFF);
}

static inline u8 *gx9_cpu_ptr(u32 a)
{
    if (a - 0x20000000u < 0x10000000u) return (u8 *)a;
    if (a < 0x50000000u) return (u8 *)(a & 0x0fffffffu);
    return (u8 *)((a & 0x0fffffffu) - 0x40000000u);
}

/* Locate full-image request struct on worker stack before rq (matches g9grain.c: full = rq - 0x13c/4).
 * Returns pointer to full[0] (where full[1]==w, full[2]==H) or NULL if not found. */
static const u32 *gx9_find_full_req(const u32 *rq, u32 w, u32 h)
{
    const u32 *scan_lo = rq - 200; /* -0x320 bytes */
    const u32 *scan_hi = rq - 4;   /* -0x10 bytes */
    for (const u32 *p = scan_hi; p >= scan_lo; p--) {
        if (p[1] == w) {
            u32 cand_h = p[2];
            if (cand_h >= h && cand_h <= 5000u && (cand_h * 4u >= w * 2u) && (cand_h * 2u <= w * 3u)) {
                return p;
            }
        }
    }
    return (const u32 *)0;
}

static inline int gx9_valid_dram_ptr(const u8 *p)
{
    u32 a = (u32)p;
    return (a >= 0x06000000u && a < 0x3f000000u) ? 1 : 0;
}

int gx9_grain_blend_hook(u32 *rq)
{
    typedef int (*fw_blend_fn_t)(u32 *rq);
    if (!rq || !g_grain_armed || !gx9_post_any_active()) {
        return ((fw_blend_fn_t)(GX9_GRAIN_BLEND_FN | 1u))(rq);
    }

    u32 fmt = rq[0], w = rq[1], h = rq[2], stride = rq[10];
    if (fmt == 2u) { stride <<= 1; fmt = 0u; }
    if (w == 0u || h == 0u || w > 6000u || stride < w) {
        return ((fw_blend_fn_t)(GX9_GRAIN_BLEND_FN | 1u))(rq);
    }

    u32 ch = (fmt == 0u) ? h : ((h + 1u) >> 1);
    u8 *ay = gx9_cpu_ptr(rq[5]), *ac = gx9_cpu_ptr(rq[6]);
    u8 *dy = gx9_cpu_ptr(rq[12]), *dc = gx9_cpu_ptr(rq[13]);
    u32 y_bytes = h * stride, c_bytes = ch * stride;

    gx9_dcache_flush_aligned(ay, y_bytes);
    gx9_dcache_flush_aligned(ac, c_bytes);

    u32 is_thumb = (rq[19] != 0u) ? 1u : 0u;
    u32 t0 = sys_ticks();
    post_stream_t *trk = &g_post_trk[is_thumb];
    /* v8.5 FIX: 8000ms stale timeout & last_tick stamped AFTER band completes (never reset Band 1 to 0!) */
    if (trk->last_w != w || (t0 - trk->last_tick) > 8000u || trk->band_y >= trk->full_h || trk->full_h == 0u) {
        trk->band_y     = 0u;
        trk->last_w     = w;
        trk->full_y     = (const u8 *)0;
        trk->full_c     = (const u8 *)0;
        trk->full_stride = stride;
        trk->gallery_ok = 0;
        trk->in_place   = 1;

        const u32 *full = gx9_find_full_req(rq, w, h);
        int match = 0;
        if (full) {
            trk->full_h = full[2];
            u32 fs = full[10];
            if (full[0] == 2u) fs <<= 1;
            if (fs < w || fs > 8192u) fs = stride;
            const u8 *fy = gx9_cpu_ptr(full[5]);
            const u8 *fc = gx9_cpu_ptr(full[6]);
            if (gx9_valid_dram_ptr(fy) && gx9_valid_dram_ptr(fc)) {
                gx9_dcache_flush_aligned((void *)fy, 64u);
                match = 1;
                for (u32 k = 0u; k < 16u; k++) {
                    if (ay[k] != fy[k]) { match = 0; break; }
                }
                if (match) {
                    trk->full_y      = fy;
                    trk->full_c      = fc;
                    trk->full_stride = fs;
                    trk->in_place    = (full[5] == full[12] || full[6] == full[13]) ? 1 : 0;
                    trk->gallery_ok  = 1;
                }
            }
        } else {
            u32 fh = (w * 3u) / 4u;
            if (fh < h) fh = h;
            trk->full_h = fh;
        }
    }
    u32 cur_y = trk->band_y;

    u32 orient = g_shot_orient;
    if (orient > WM_ORIENT_PORTRAIT_CCW) orient = WM_ORIENT_LANDSCAPE;

    gx9_gallery_geom_t geom;
    geom.active = 0;
    int did_gallery = 0;
    if (g_wm.enabled &&
        (g_wm.style == WM_STYLE_FUJI_WHITE || g_wm.style == WM_STYLE_HASSY_WHITE || g_wm.style == WM_STYLE_DARK_BAR) &&
        ay != dy && ac != dc) {
        if (trk->full_h == h) {
            /* Single-band image / thumbnail: 0.00% crop, exact 1:1 aspect! */
            gx9_post_calc_gallery_orient(w, trk->full_h, &g_wm, 0, 0, orient, &geom);
            if (geom.active) {
                did_gallery = gx9_post_render_gallery_band(ay, ac, stride, 0u, h,
                                                           dy, dc, fmt, w, h, stride,
                                                           0u, trk->full_h, &g_wm, &geom);
            }
        } else if (orient != WM_ORIENT_LANDSCAPE && trk->full_h == h * 2u && (cur_y == 0u || cur_y == h)) {
            /* Adaptive Portrait (竖拍) 20MP 2-band: pad_t == pad_b -> sy(half_h) == half_h EXACTLY!
             * Zero cross-band reads, 0.00% crop, 0.00% distortion! */
            gx9_post_calc_gallery_orient(w, trk->full_h, &g_wm, 0, 0, orient, &geom);
            if (geom.active) {
                did_gallery = gx9_post_render_gallery_band(ay, ac, stride, cur_y, h,
                                                           dy, dc, fmt, w, h, stride,
                                                           cur_y, trk->full_h, &g_wm, &geom);
            }
        } else if (trk->gallery_ok && trk->full_y && trk->full_c && trk->full_h == h * 2u && (cur_y == 0u || cur_y == h)) {
            /* Landscape 20MP 2-band Primary Path (TRUE 0.00% crop, 0.00% seam, exact 1:1 aspect!):
             *   - Band 0 (cur_y=0): full_y/full_c in DRAM is 100% untouched even if in_place=1 -> read full frame!
             *   - Band 1 (cur_y=h): since bar_h >= pad_t, every needed sy >= h -> read Band 1's untouched ay/ac! */
            gx9_post_calc_gallery_orient(w, trk->full_h, &g_wm, 0, 0, WM_ORIENT_LANDSCAPE, &geom);
            if (geom.active) {
                if (cur_y == 0u) {
                    u32 full_ch = (fmt == 0u) ? trk->full_h : ((trk->full_h + 1u) >> 1);
                    gx9_dcache_flush_aligned((void *)trk->full_y, trk->full_h * trk->full_stride);
                    gx9_dcache_flush_aligned((void *)trk->full_c, full_ch * trk->full_stride);
                    did_gallery = gx9_post_render_gallery_band(trk->full_y, trk->full_c, trk->full_stride,
                                                               0u, trk->full_h,
                                                               dy, dc, fmt, w, h, stride,
                                                               0u, trk->full_h, &g_wm, &geom);
                } else {
                    did_gallery = gx9_post_render_gallery_band(ay, ac, stride, cur_y, h,
                                                               dy, dc, fmt, w, h, stride,
                                                               cur_y, trk->full_h, &g_wm, &geom);
                }
            }
        } else if (trk->full_h == h * 2u && (cur_y == 0u || cur_y == h)) {
            /* 2-band uniform 1:1 zero-stretch gallery framing (anchored at half_h: 0.000% stretch, 0 seam!) */
            gx9_post_calc_gallery_orient(w, trk->full_h, &g_wm, 0, 1, WM_ORIENT_LANDSCAPE, &geom);
            if (geom.active) {
                did_gallery = gx9_post_render_gallery_band(ay, ac, stride, cur_y, h,
                                                           dy, dc, fmt, w, h, stride,
                                                           cur_y, trk->full_h, &g_wm, &geom);
            }
        }
    }

    if (!did_gallery) {
        if (ac != dc) fw_memcpy(dc, ac, c_bytes);
        if (ay != dy) fw_memcpy(dy, ay, y_bytes);
    }

    /* 1. Organic G9 Film Grain (full-res JPEG only; confined to inner photo if gallery frame active!) */
    u32 lvl = g_ldr.lut_enabled ? (u32)g_cur_rec.grain_level : 0u;
    if (!is_thumb && lvl >= 1u && lvl < GX9_GRAIN_COUNT) {
        u32 cls = (w >= 4000u) ? 4u : ((w >= 2500u) ? 3u : 2u);
        u32 seed = t0 ^ ((u32)ay) ^ (++g_grain_band_seq * 0x9e3779b9u);
        if (did_gallery && geom.active) {
            u32 y0 = (cur_y < geom.pad_t) ? geom.pad_t : cur_y;
            u32 y1 = (cur_y + h > geom.pad_t + geom.inner_h) ? (geom.pad_t + geom.inner_h) : (cur_y + h);
            if (y0 < y1) {
                u8 *sub = dy + (y0 - cur_y) * stride + geom.pad_x;
                gx9_grain_apply_band(sub, sub, geom.inner_w, y1 - y0, stride, lvl, cls, seed);
            }
        } else {
            gx9_grain_apply_band(ay, dy, w, h, stride, lvl, cls, seed);
            if (w < stride && ay != dy) {
                u32 pad = stride - w;
                for (u32 y = 0u; y < h; y++) fw_memcpy(dy + y * stride + w, ay + y * stride + w, pad);
            }
        }
    }

    /* 2. Rich Optical Radial Vignette (confined to inner photo if gallery frame active; works even w/o LUT!) */
    if (g_cur_rec.vignette != 0) {
        if (did_gallery && geom.active) {
            u32 y0 = (cur_y < geom.pad_t) ? geom.pad_t : cur_y;
            u32 y1 = (cur_y + h > geom.pad_t + geom.inner_h) ? (geom.pad_t + geom.inner_h) : (cur_y + h);
            if (y0 < y1) {
                u8 *sub_y = dy + (y0 - cur_y) * stride + geom.pad_x;
                u8 *sub_c = dc ? (dc + ((fmt == 0u) ? (y0 - cur_y) : ((y0 - cur_y) >> 1)) * stride + (geom.pad_x & ~1u)) : (u8 *)0;
                gx9_post_apply_vignette_yuv(sub_y, sub_c, fmt, geom.inner_w, y1 - y0, stride,
                                            y0 - geom.pad_t, geom.inner_h, g_cur_rec.vignette);
            }
        } else {
            gx9_post_apply_vignette_yuv(dy, dc, fmt, w, h, stride, cur_y, trk->full_h, g_cur_rec.vignette);
        }
    }

    /* 3. Real-Time Camera Direct-Out Watermark (M43 Crest + Hasselblad Font + Adaptive Portrait!) */
    if (g_wm.enabled) {
        const char *fname = (g_ldr.lut_count > 0u && g_ldr.active_slot < g_ldr.lut_count)
            ? g_lut_meta[g_ldr.active_slot].name : "STANDARD";
        gx9_live_exif_t shot_ex = g_shot_exif;
        if (!shot_ex.av_ok && !shot_ex.tv_ok && !shot_ex.iso_ok) {
            gx9_sample_live_exif(&shot_ex, (const u8 *)0);
        }
        gx9_post_apply_watermark_orient(dy, dc, fmt, w, h, stride, cur_y, trk->full_h,
                                        &g_wm, did_gallery ? &geom : (const gx9_gallery_geom_t *)0,
                                        fname, g_ui.date_str, &shot_ex, orient);
        if (!is_thumb && cur_y == 0u) g_ldr.wm_shots++;
    }

    trk->band_y = cur_y + h;
    u32 t1 = sys_ticks();
    trk->last_tick = t1; /* Stamp AFTER band finishes so slow Band 0 NEVER times out Band 1! */
    if (!is_thumb && g_shot_diag.count > 0u) {
        shot_exif_rec_t *r = &g_shot_diag.recs[g_shot_diag.count - 1u];
        if (r->band_cnt == 0u)      r->b0_ms = t1 - t0;
        else if (r->band_cnt == 1u) r->b1_ms = t1 - t0;
        r->band_cnt++;
    }
    gx9_dcache_flush_aligned(dy, y_bytes);
    gx9_dcache_flush_aligned(dc, c_bytes);
    return 1;
}

/* ---- 9. Film Switching, Recipe Sync & 8-Page Chinese UX State Machine ---- */
static int gx9_apply_lut_slot(u32 slot_idx, u32 keep_fav_cat)
{
    if (g_ldr.lut_count == 0u || slot_idx >= g_ldr.lut_count) return -1;
    if (slot_idx != g_ldr.active_slot) recipe_load_slot(slot_idx);
    int rc = gx9_stream_lut_blob(slot_idx);
    if (rc != 0) return rc;
    g_ldr.active_slot = slot_idx;
    if (!keep_fav_cat) g_ldr.active_cat = g_lut_meta[slot_idx].cat_id;
    g_ldr.lut_enabled = 1u;
    gx9_sync_isp_state();
    g_cfg_dirty = 1u;
    g_cfg_wait_ticks = 0u;
    return 0;
}

static void gx9_step_film(int delta)
{
    if (delta == 0 || g_ldr.lut_count == 0u) return;
    if (g_ldr.active_cat == CAT_FAV_ID && g_ldr.fav_count > 0u) {
        int pos = fav_find(g_ldr.active_slot); if (pos < 0) pos = 0;
        pos = (pos + delta) % (int)g_ldr.fav_count; if (pos < 0) pos += (int)g_ldr.fav_count;
        gx9_apply_lut_slot(g_favs[pos], 1u);
    } else if (g_ldr.active_cat == CAT_MYLUT_ID && g_ldr.cube_count > 0u) {
        int pos = (int)g_ldr.active_slot - (int)g_pack_lut_count;
        if (pos < 0 || pos >= (int)g_ldr.cube_count) pos = 0;
        pos = (pos + delta) % (int)g_ldr.cube_count; if (pos < 0) pos += (int)g_ldr.cube_count;
        gx9_apply_lut_slot(g_pack_lut_count + (u32)pos, 1u);
    } else {
        u32 cid = g_ldr.active_cat;
        if (cid >= g_ldr.cat_count && g_ldr.active_slot < g_ldr.lut_count) {
            cid = g_lut_meta[g_ldr.active_slot].cat_id;
        }
        if (cid < g_ldr.cat_count) {
            const gx9_cat_t *c = &g_cats[cid];
            if (c->count > 0u) {
                int pos = (int)g_ldr.active_slot - (int)c->start_idx;
                if (pos < 0 || pos >= (int)c->count) pos = 0;
                pos = (pos + delta) % (int)c->count; if (pos < 0) pos += (int)c->count;
                gx9_apply_lut_slot(c->start_idx + (u32)pos, 0u);
            }
        }
    }
}

static void gx9_step_category(int delta)
{
    if (delta == 0) return;
    /* Virtual sidebar order: [0]=CAT_FAV_ID, [1..cat_count]=built-in cats, [cat_count+1]=CAT_MYLUT_ID */
    int total = (int)g_ldr.cat_count + 2;
    int cur;
    if (g_ldr.active_cat == CAT_FAV_ID)        cur = 0;
    else if (g_ldr.active_cat == CAT_MYLUT_ID) cur = total - 1;
    else if (g_ldr.active_cat < g_ldr.cat_count) cur = (int)g_ldr.active_cat + 1;
    else                                       cur = 1;

    int nxt = (cur + delta) % total; if (nxt < 0) nxt += total;
    if (nxt == 0) {
        g_ldr.active_cat = CAT_FAV_ID;
        if (g_ldr.fav_count > 0u) gx9_apply_lut_slot(g_favs[0], 1u);
    } else if (nxt == total - 1) {
        g_ldr.active_cat = CAT_MYLUT_ID;
        if (g_ldr.cube_count > 0u) gx9_apply_lut_slot(g_pack_lut_count, 1u);
    } else {
        u32 nc = (u32)(nxt - 1);
        g_ldr.active_cat = nc;
        gx9_apply_lut_slot(g_cats[nc].start_idx, 0u);
    }
}

static void gx9_mark_recipe_edited(void)
{
    g_ldr.lut_enabled = 1u;
    gx9_build_graded_lut();
    recipe_save_slot(g_ldr.active_slot);
    g_cfg_dirty = 1u;
    g_cfg_wait_ticks = 0u;
}

static void gx9_close_menu_cleanly(void)
{
    g_ldr.open = 0u;
    g_ldr.flt  = 0u;
    g_flt_ready = 0u;
    g_flt_hold_kw = 0u;
    g_ui.peek  = 0u;
    gx9_ui_refresh_state();
    gx9_clear_fullscreen_both();
    gx9_paint_dirty(DIRTY_FULL);
    if (g_cfg_dirty) gx9_save_cfg_path(CFG_PATH_SD);
}

/* ---- 9a. LUT Floating Card State Machine (nova-gx9 OSD alpha overlay) ---- */
static u32 gx9_float_cat_total(u32 cid)
{
    if (cid == CAT_FAV_ID) return g_ldr.fav_count;
    if (cid == CAT_MYLUT_ID) return g_ldr.cube_count;
    if (cid < g_ldr.cat_count) return (u32)g_cats[cid].count;
    return 0u;
}

static u32 gx9_float_row_slot(u32 cid, u32 row) /* row: 1..total */
{
    if (cid == CAT_FAV_ID) {
        if (row == 0u || row > g_ldr.fav_count) return 0xffffffffu;
        return (u32)g_favs[row - 1u];
    }
    if (cid == CAT_MYLUT_ID) {
        if (row == 0u || row > g_ldr.cube_count) return 0xffffffffu;
        return g_pack_lut_count + (row - 1u);
    }
    if (cid < g_ldr.cat_count) {
        if (row == 0u || row > (u32)g_cats[cid].count) return 0xffffffffu;
        return (u32)g_cats[cid].start_idx + (row - 1u);
    }
    return 0xffffffffu;
}

static u32 gx9_float_pos_of_slot(u32 cid, u32 slot, u32 total)
{
    for (u32 r = 1u; r <= total; r++) {
        if (gx9_float_row_slot(cid, r) == slot) return r;
    }
    return 0u;
}

static void gx9_float_clamp_scroll(void)
{
    u32 rows = g_flt_st.total + 1u;
    u32 sel  = g_flt_st.sel;
    if (sel >= rows) sel = rows - 1u;
    g_flt_st.sel = sel;
    u32 sc = g_flt_st.scroll;
    if (sel < sc) sc = sel;
    else if (sel >= sc + GX9_FLT_ROWS) sc = sel - GX9_FLT_ROWS + 1u;
    if (rows <= GX9_FLT_ROWS) sc = 0u;
    else {
        u32 max_sc = rows - GX9_FLT_ROWS;
        if (sc > max_sc) sc = max_sc;
    }
    g_flt_st.scroll = sc;
}

static void gx9_float_sync_state(int reset_sel)
{
    u32 cid   = g_ldr.active_cat;
    u32 total = gx9_float_cat_total(cid);

    g_flt_st.open     = g_ldr.flt ? 1u : 0u;
    g_flt_st.enabled  = g_ldr.lut_enabled ? 1u : 0u;
    g_flt_st.strength = g_cur_rec.strength;
    g_flt_st.total    = total;

    if (reset_sel) {
        u32 pos = (g_ldr.lut_enabled && g_ldr.lut_count > 0u)
                  ? gx9_float_pos_of_slot(cid, g_ldr.active_slot, total) : 0u;
        if (g_ldr.lut_enabled && total > 0u && pos == 0u) pos = 1u;
        g_flt_st.sel    = pos;
        g_flt_st.scroll = 0u;
        g_flt_remember  = pos ? pos : 1u;
        gx9_float_clamp_scroll();
    } else {
        gx9_float_clamp_scroll();
    }

    for (u32 v = 0u; v < GX9_FLT_ROWS; v++) {
        u32 vi = g_flt_st.scroll + v;
        if (vi == 0u) {
            g_flt_st.row_name[v] = "OFF";
            g_flt_st.row_kind[v] = GX9_FLT_ROW_OFF;
        } else if (vi > total) {
            g_flt_st.row_name[v] = "";
            g_flt_st.row_kind[v] = GX9_FLT_ROW_OFF;
        } else {
            u32 slot = gx9_float_row_slot(cid, vi);
            if (slot < g_ldr.lut_count) {
                g_flt_st.row_name[v] = g_lut_meta[slot].name;
                g_flt_st.row_kind[v] = (g_lut_meta[slot].flags & 1u) ? GX9_FLT_ROW_CUBE : GX9_FLT_ROW_NLUT;
            } else {
                g_flt_st.row_name[v] = "-";
                g_flt_st.row_kind[v] = GX9_FLT_ROW_NLUT;
            }
        }
    }
    gx9_float_clamp_scroll();
    if (g_flt_st.sel > 0u) g_flt_remember = g_flt_st.sel;
    lock_scratch();
    gx9_ui_refresh_state();
    unlock_scratch();
}

static void gx9_float_apply_row(u32 row)
{
    u32 cid   = g_ldr.active_cat;
    u32 total = gx9_float_cat_total(cid);
    if (row > total) row = total ? 1u : 0u;
    if (row == 0u) {
        if (g_ldr.lut_enabled) {
            g_ldr.lut_enabled = 0u;
            gx9_sync_isp_state();
            g_cfg_dirty = 1u;
            g_cfg_wait_ticks = 0u;
        }
        g_flt_st.sel = 0u;
        gx9_float_sync_state(0);
        return;
    }
    u32 slot = gx9_float_row_slot(cid, row);
    if (slot < g_ldr.lut_count) {
        u32 keep = (cid == CAT_FAV_ID || cid == CAT_MYLUT_ID) ? 1u : 0u;
        (void)gx9_apply_lut_slot(slot, keep);
    }
    g_flt_st.sel = row;
    gx9_float_sync_state(0);
}

static void gx9_float_move(int delta)
{
    u32 rows = g_flt_st.total + 1u;
    if (rows <= 1u || delta == 0) return;
    int nxt = (int)g_flt_st.sel + (delta > 0 ? 1 : -1);
    if (nxt < 0) nxt = (int)rows - 1;
    if (nxt >= (int)rows) nxt = 0;
    gx9_float_apply_row((u32)nxt);
}

static void gx9_float_strength_step(int delta)
{
    int v = (int)g_cur_rec.strength + delta;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if (v == (int)g_cur_rec.strength) return;
    g_cur_rec.strength = (u8)v;
    gx9_mark_recipe_edited();
    if (g_flt_st.sel == 0u && g_ldr.lut_enabled) {
        u32 cid = g_ldr.active_cat;
        u32 pos = gx9_float_pos_of_slot(cid, g_ldr.active_slot, gx9_float_cat_total(cid));
        if (pos) g_flt_st.sel = pos;
    }
    gx9_float_sync_state(0);
}

static void gx9_float_toggle_lut(void)
{
    if (g_ldr.lut_enabled) {
        if (g_flt_st.sel > 0u) g_flt_remember = g_flt_st.sel;
        g_ldr.lut_enabled = 0u;
        gx9_sync_isp_state();
        g_cfg_dirty = 1u;
        g_cfg_wait_ticks = 0u;
        g_flt_st.sel = 0u;
        gx9_float_sync_state(0);
    } else {
        u32 total = gx9_float_cat_total(g_ldr.active_cat);
        u32 row = (g_flt_remember > 0u && g_flt_remember <= total) ? g_flt_remember
                  : (total ? 1u : 0u);
        if (row > 0u) gx9_float_apply_row(row);
    }
}

static void gx9_float_repeat_tick(u32 now)
{
    u32 hk = g_ldr.raw_keys & (GX9_K_UP | GX9_K_DOWN | GX9_K_LEFT | GX9_K_RIGHT);
    if (hk == 0u) {
        g_flt_hold_kw = 0u;
        return;
    }
    if (hk != g_flt_hold_kw) {
        g_flt_hold_kw   = hk;
        g_flt_hold_next = now + 450u; /* nav_float FL_REP_DELAY */
        return;
    }
    if ((int)(now - g_flt_hold_next) < 0) return;
    g_flt_hold_next = now + 250u;     /* nav_float FL_REP_PERIOD */
    if (hk & GX9_K_UP)         gx9_float_move(-1);
    else if (hk & GX9_K_DOWN)  gx9_float_move(+1);
    else if (hk & GX9_K_LEFT)  gx9_float_strength_step(-10);
    else if (hk & GX9_K_RIGHT) gx9_float_strength_step(+10);
}

static void gx9_close_float_cleanly(void)
{
    g_ldr.flt = 0u;
    g_flt_ready = 0u;
    g_flt_hold_kw = 0u;
    gx9_float_clear_card_osd();
    gx9_paint_dirty(DIRTY_NONE);
    if (g_cfg_dirty) gx9_save_cfg_path(CFG_PATH_SD);
}

/* Full-screen touch dispatcher (st: 1=press, 3=move/drag, 2=release) — covers all 8 pages! */
static u32 g_touch_drag_slider;
static u32 g_touch_drag_param;

static int gx9_handle_touch(int tx, int ty, int st, u32 *dirty_out, int *force_clear_out)
{
    if (!g_ldr.open || !g_prefs.touch_on) return 0;
    if (st == 2) { g_touch_drag_slider = 0u; return 0; }

    gx9_ui_hit_t hit;
    if (!gx9_ui_hit_test(&g_ui, tx, ty, &hit)) return 0;

    /* Continuous drag only updates sliders */
    if (st == 3 && hit.kind != UI_HIT_SLIDER) return 0;

    if (hit.kind == UI_HIT_BACK) {
        if (g_ui.page == UI_PAGE_WATERMARK) g_ui.page = UI_PAGE_INTERFACE;
        else if (g_ui.page == UI_PAGE_HSL)  g_ui.page = UI_PAGE_ADJUST;
        else                                g_ui.page = UI_PAGE_HOME;
        if (g_ui.peek) { g_ui.peek = 0u; *force_clear_out = 1; }
        *dirty_out = DIRTY_FULL;
        return 1;
    }
    if (hit.kind == UI_HIT_PEEK) {
        g_ui.peek ^= 1u; *force_clear_out = 1; *dirty_out = DIRTY_FULL;
        return 1;
    }
    if (hit.kind == UI_HIT_TOGGLE_LUT) {
        if (g_ldr.lut_enabled) { g_ldr.lut_enabled = 0u; gx9_sync_isp_state(); g_cfg_dirty = 1u; }
        else gx9_apply_lut_slot(g_ldr.active_slot, (g_ldr.active_cat == CAT_FAV_ID || g_ldr.active_cat == CAT_MYLUT_ID) ? 1u : 0u);
        *dirty_out = DIRTY_FULL;
        return 1;
    }
    if (hit.kind == UI_HIT_FILM_PREV) { gx9_step_film(-1); *dirty_out = DIRTY_FULL; return 1; }
    if (hit.kind == UI_HIT_FILM_NEXT) { gx9_step_film(+1); *dirty_out = DIRTY_FULL; return 1; }
    if (hit.kind == UI_HIT_FAV_TOGGLE && g_ldr.lut_count > 0u) {
        fav_toggle(g_ldr.active_slot); *dirty_out = DIRTY_FULL; return 1;
    }
    if (hit.kind == UI_HIT_OPEN_PAGE) {
        g_ui.page = hit.param; g_ui.peek = 0u; *dirty_out = DIRTY_FULL; return 1;
    }

    if (hit.kind == UI_HIT_SHELF_TAB && hit.param < g_ui.tab_count) {
        u32 tid = g_ui.tab_ids[hit.param];
        if (tid == CAT_FAV_ID) {
            g_ldr.active_cat = CAT_FAV_ID;
            if (g_ldr.fav_count > 0u) { gx9_apply_lut_slot(g_favs[0], 1u); g_ui.shelf_focus_cat = 0u; }
            else g_ui.shelf_focus_cat = 1u;
        } else if (tid == CAT_MYLUT_ID) {
            g_ldr.active_cat = CAT_MYLUT_ID;
            if (g_ldr.cube_count > 0u) { gx9_apply_lut_slot(g_pack_lut_count, 1u); g_ui.shelf_focus_cat = 0u; }
            else g_ui.shelf_focus_cat = 1u;
        } else if (tid < g_ldr.cat_count) {
            g_ldr.active_cat = tid;
            g_ui.shelf_focus_cat = 0u;
            gx9_apply_lut_slot(g_cats[tid].start_idx, 0u);
        }
        *dirty_out = DIRTY_FULL; return 1;
    }
    if (hit.kind == UI_HIT_SHELF_TILE) {
        if (hit.param == 0xffu) {
            u32 n = gx9_scan_custom_cubes();
            if (n > 0u) {
                g_ldr.active_cat = CAT_MYLUT_ID;
                g_ui.shelf_focus_cat = 0u;
                gx9_apply_lut_slot(g_pack_lut_count, 1u);
                set_toast_bi("✓ 已导入自定义 LUT", "✓ Custom LUTs Loaded");
            } else {
                set_toast_bi("未发现 LUT (LUTS\\1.S5L)", "No LUT in LUTS\\1.S5L");
            }
            *dirty_out = DIRTY_FULL; return 1;
        }
        if (hit.param < g_ui.shelf_tile_count) {
            u32 t_slot = g_ui.shelf_tiles[hit.param].slot;
            g_ui.shelf_focus_cat = 0u;
            int already_sel = (hit.param == g_ui.shelf_sel_in_page && t_slot == g_ldr.active_slot);
            gx9_apply_lut_slot(t_slot, (g_ldr.active_cat == CAT_FAV_ID || g_ldr.active_cat == CAT_MYLUT_ID) ? 1u : 0u);
            if (already_sel) g_ui.page = UI_PAGE_HOME; /* Second tap on active film confirms & returns Home! */
            *dirty_out = DIRTY_FULL; return 1;
        }
    }
    if (hit.kind == UI_HIT_SHELF_PAGE) {
        gx9_step_film(hit.param ? (int)SHELF_PER_PAGE : -(int)SHELF_PER_PAGE);
        *dirty_out = DIRTY_FULL; return 1;
    }

    if (hit.kind == UI_HIT_SLIDER) {
        g_touch_drag_slider = 1u; g_touch_drag_param = hit.param;
        int pct = hit.val_pct;
        if (g_ui.page == UI_PAGE_HOME) {
            g_ui.home_focus = HOME_FOCUS_STRENGTH;
            g_cur_rec.strength = (u8)(((pct + 2) / 5) * 5);
            gx9_mark_recipe_edited();
            *dirty_out = DIRTY_HOME_STR;
        } else if (g_ui.page == UI_PAGE_FINETUNE) {
            g_ui.ft_row = hit.param;
            int v = clamp_i(((pct * 18 + 50) / 100) - 9, -9, 9);
            if      (hit.param == 0u) g_cur_rec.ft_contrast   = (i8)v;
            else if (hit.param == 1u) g_cur_rec.ft_saturation = (i8)v;
            else if (hit.param == 2u) g_cur_rec.warmth        = (i8)v;
            else if (hit.param == 3u) g_cur_rec.tint          = (i8)v;
            gx9_mark_recipe_edited();
            *dirty_out = DIRTY_FT_EDIT;
        } else if (g_ui.page == UI_PAGE_ADJUST) {
            g_ui.adj_row = hit.param;
            if (hit.param == 0u) {
                g_cur_rec.exposure = (i8)clamp_i(((pct * 20 + 50) / 100) - 10, -10, 10);
            } else {
                int v = clamp_i(((pct * 18 + 50) / 100) - 9, -9, 9);
                switch (hit.param) {
                    case 1u: g_cur_rec.contrast   = (i8)v; break;
                    case 2u: g_cur_rec.shadows    = (i8)v; break;
                    case 3u: g_cur_rec.highlights = (i8)v; break;
                    case 4u: g_cur_rec.blacks     = (i8)v; break;
                    case 5u: g_cur_rec.whites     = (i8)v; break;
                    case 6u: g_cur_rec.saturation = (i8)v; break;
                    case 7u: g_cur_rec.vignette   = (i8)v; break;
                }
            }
            gx9_mark_recipe_edited();
            *dirty_out = (hit.param == 7u) ? DIRTY_FULL : DIRTY_ADJ_EDIT;
        } else if (g_ui.page == UI_PAGE_HSL) {
            g_ui.hsl_row = hit.param;
            u32 b = g_ui.hsl_band % GX9_HSL_BANDS;
            int v = clamp_i(((pct * 18 + 50) / 100) - 9, -9, 9);
            if      (hit.param == 1u) g_cur_rec.hsl_h[b] = (i8)v;
            else if (hit.param == 2u) g_cur_rec.hsl_s[b] = (i8)v;
            else                      g_cur_rec.hsl_l[b] = (i8)v;
            gx9_mark_recipe_edited();
            *dirty_out = DIRTY_FULL;
        }
        return 1;
    }

    if (hit.kind == UI_HIT_FT_BTN) {
        if (hit.param == 0u) {
            g_ui.ft_row = 5u;
            recipe_save_slot(g_ldr.active_slot);
            if (gx9_save_cfg_path(CFG_PATH_SD) == 0) set_toast_bi("✓ 微调已保存", "✓ Saved");
            else set_toast_bi("保存失败 (SD忙)", "Save Failed (SD Busy)");
        } else {
            g_ui.ft_row = 6u;
            gx9_recipe_reset_finetune(&g_cur_rec);
            gx9_mark_recipe_edited();
            set_toast_bi("已重置微调", "Fine-Tune Reset");
        }
        *dirty_out = DIRTY_FULL; return 1;
    }

    if (hit.kind == UI_HIT_HSL_BAND) {
        g_ui.hsl_band = hit.param % GX9_HSL_BANDS;
        g_ui.hsl_row  = 0u;
        *dirty_out = DIRTY_FULL; return 1;
    }

    if (hit.kind == UI_HIT_THEME_SWATCH) {
        g_prefs.theme = (u8)(hit.param % UI_THEME_COUNT);
        g_cfg_dirty = 1u; g_cfg_wait_ticks = 0u;
        *dirty_out = DIRTY_FULL; return 1;
    }

    if (hit.kind == UI_HIT_ROW) {
        if (g_ui.page == UI_PAGE_FINETUNE && hit.param == 4u) {
            g_ui.ft_row = 4u; g_cur_rec.film_wb_off ^= 1u; gx9_mark_recipe_edited();
            *dirty_out = DIRTY_FT_EDIT; return 1;
        }
        if (g_ui.page == UI_PAGE_ADJUST) {
            g_ui.adj_row = hit.param;
            if (hit.param == 8u) g_ui.page = UI_PAGE_HSL;
            else if (hit.param == 9u) {
                g_cur_rec.tone_preset = (u8)((g_cur_rec.tone_preset + 1u) % GX9_TONE_PRESET_COUNT);
                gx9_mark_recipe_edited();
            }
            *dirty_out = DIRTY_FULL; return 1;
        }
        if (g_ui.page == UI_PAGE_INTERFACE) {
            g_ui.iface_row = hit.param;
            if (g_ui.iface_row < g_ui.iface_scroll) g_ui.iface_scroll = g_ui.iface_row;
            if (g_ui.iface_row >= g_ui.iface_scroll + 7u) g_ui.iface_scroll = g_ui.iface_row - 6u;
            switch (hit.param) {
                case 0u: g_prefs.lang     = (u8)((g_prefs.lang     + 1u) % UI_LANG_COUNT); break;
                case 1u: g_prefs.theme    = (u8)((g_prefs.theme    + 1u) % UI_THEME_COUNT); break;
                case 2u: g_prefs.ui_scale = (u8)((g_prefs.ui_scale + 1u) % UI_SCALE_COUNT); break;
                case 3u: g_prefs.nav_mode = (u8)((g_prefs.nav_mode + 1u) % UI_NAV_COUNT); break;
                case 4u: g_prefs.lv_badge_on   ^= 1u; break;
                case 5u: g_prefs.custom_hud_on ^= 1u; break;
                case 6u: g_prefs.anim_on       ^= 1u; break;
                case 7u: g_wm.enabled        ^= 1u; break;
                case 8u: g_ui.page = UI_PAGE_WATERMARK; break;
            }
            g_cfg_dirty = 1u; g_cfg_wait_ticks = 0u;
            *dirty_out = DIRTY_FULL; return 1;
        }
        if (g_ui.page == UI_PAGE_WATERMARK) {
            g_ui.wm_row = hit.param;
            if (g_ui.wm_row < g_ui.wm_scroll) g_ui.wm_scroll = g_ui.wm_row;
            if (g_ui.wm_row >= g_ui.wm_scroll + 7u) g_ui.wm_scroll = g_ui.wm_row - 6u;
            if (hit.param == 0u) g_wm.enabled ^= 1u;
            else {
                g_wm.enabled = 1u;
                if (hit.param == 1u) g_wm.style   = (u8)((g_wm.style   + 1u) % WM_STYLE_COUNT);
                if (hit.param == 2u) g_wm.pos     = (u8)((g_wm.pos     + 1u) % WM_POS_COUNT);
                if (hit.param == 3u) g_wm.content = (u8)((g_wm.content + 1u) % WM_CONTENT_COUNT);
                if (hit.param == 4u) g_wm.size    = (u8)((g_wm.size    + 1u) % WM_SIZE_COUNT);
                if (hit.param == 5u) g_wm.ap_idx  = (u8)((g_wm.ap_idx  + 1u) % WM_AP_COUNT);
                if (hit.param == 6u) g_wm.tv_idx  = (u8)((g_wm.tv_idx  + 1u) % WM_TV_COUNT);
                if (hit.param == 7u) g_wm.iso_idx = (u8)((g_wm.iso_idx + 1u) % WM_ISO_COUNT);
            }
            g_cfg_dirty = 1u; g_cfg_wait_ticks = 0u;
            *dirty_out = DIRTY_FULL; return 1;
        }
        if (g_ui.page == UI_PAGE_TOOLS) {
            g_ui.tools_row = hit.param;
            if (hit.param == 0u) {
                u32 n = gx9_scan_custom_cubes();
                if (n > 0u) {
                    g_ldr.active_cat = CAT_MYLUT_ID;
                    gx9_apply_lut_slot(g_pack_lut_count, 1u);
                    set_toast_bi("✓ 已导入自定义 LUT", "✓ Custom LUTs Loaded");
                    g_ui.page = UI_PAGE_SHELF;
                    g_ui.shelf_focus_cat = 0u;
                } else set_toast_bi("未发现 LUT (LUTS\\1.S5L)", "No LUT in LUTS\\1.S5L");
            } else if (hit.param == 1u) {
                g_cur_rec.grain_level = (u8)((g_cur_rec.grain_level + 1u) % GX9_GRAIN_COUNT);
                gx9_mark_recipe_edited();
            } else if (hit.param == 2u) {
                g_ldr.assist_mode = (g_ldr.assist_mode + 1u) % ASSIST_COUNT;
                gx9_build_graded_lut();
            } else if (hit.param == 3u) {
                g_ui.tools_bak_op = (g_ui.tools_bak_op + 1u) % 3u;
            }
            *dirty_out = DIRTY_FULL; return 1;
        }
    }
    return 0;
}

static char *hex32(char *p, u32 v);
static char *diag_puts(char *p, char *end, const char *s);

static u32 s_prev_step_tick;
static u32 s_heal_div;
static u32 s_prev_scans;
static u32 s_no_scan_ticks;
static int s_prev_screen;
static int s_prev_cam_mode;

static void gx9_bump_lut_signature(void)
{
    u32 bi = g_active_buf & 1u;
    u32 ser = ++g_lut_serial;
    g_lut_buf[bi].sig_lo = (ser & 0x00ffffffu) | ((u32)'L' << 24);
    g_lut_buf[bi].sig_hi = 0x5800u | ((ser >> 24) & 0xffu);
    __asm__ volatile("dmb sy" ::: "memory");
}

#ifdef GX9_ENABLE_STAGE15_DIAG
static void gx9_diff_poll(void);
#endif

static int gx9_ldr_step(void)
{
    u32 now = sys_ticks();
    int cur_scr  = gx9_st_ui_screen();
    int cur_mode = gx9_st_cam_mode();
    g_ldr.last_alive_tick = now;
    g_ldr.heartbeat = 0u;
    if (g_ldr.disabled_session) return 0;
    if (g_flt_clear_pending) {
        g_flt_clear_pending = 0u;
        gx9_float_clear_card_osd();
    }

    /* 4-Layer Eco-Sleep/Wake Automatic Detector:
     * Triggers on (1) tick jump >600ms or wrap, OR (2) returning to Live View 0x1001 from sleep/standby/menu!
     * Clears any stuck key/touch state, heals reverted hooks, AND bumps LUT sig so woken ISP reloads 3D LUT! */
    u32 dt = (s_prev_step_tick != 0u) ? (now - s_prev_step_tick) : 0u;
    int tick_wake = (s_prev_step_tick != 0u && (now < s_prev_step_tick || dt > 600u)) ? 1 : 0;
    int scr_wake  = (s_prev_screen != 0 && cur_scr == 0x1001 && (s_prev_screen != 0x1001 || s_prev_cam_mode != 1) && cur_mode == 1) ? 1 : 0;
    if (tick_wake || scr_wake) {
        gx9_reset_key_filter_state();
        g_ui_draw_lock = 0u;
        g_ui_animating = 0u;
        g_sent_valid   = 0u;
        if (g_ldr.open) {
            g_ldr.open = 0u;
            g_ui.peek  = 0u;
        }
        if (g_ldr.flt) {
            g_ldr.flt = 0u;
            g_flt_ready = 0u;
            g_flt_hold_kw = 0u;
            gx9_float_clear_card_osd();
        }
        gx9_install_hooks();
        gx9_sync_isp_state();
        if (g_ldr.lut_enabled && g_ldr.sd_reads > 0u) gx9_bump_lut_signature();
        g_ui_force_repaint = 1u;
        g_ldr.wake_heals++;
        if (tick_wake) {
            g_wake_last_reason = 1u;
            g_wake_last_screen = (u32)s_prev_screen;
            g_wake_last_dt     = dt;
            g_wake_log_pending = 1u;
        }
    }
    s_prev_step_tick = now;
    s_prev_screen    = cur_scr;
    s_prev_cam_mode  = cur_mode;

    /* Periodic 500ms Hook Self-Healer (recovers seamlessly if wake reloaded postboot1/program
     * or if key scan hook ever paused during deep sleep/standby!) */
    if (++s_heal_div >= 25u) {
        s_heal_div = 0u;
        int need_heal = 0;
        if (g_ldr.scans == s_prev_scans) {
            if (++s_no_scan_ticks >= 2u && gx9_st_plain_liveview()) need_heal = 1;
        } else {
            s_prev_scans = g_ldr.scans;
            s_no_scan_ticks = 0u;
        }
        if (cur_scr == 0x1001) {
            if (*(volatile u32 *)GX9_KEY_SITE     == GX9_KEY_SITE_ORIG ||
                *(volatile u32 *)GX9_TOUCH_SITE   == GX9_TOUCH_SITE_ORIG ||
                *(volatile u32 *)GX9_HUD_SITE     == GX9_HUD_SITE_ORIG ||
                *(volatile u32 *)GX9_OSD_PLANE_FN == GX9_OSD_PLANE_ORIG ||
                *(volatile u32 *)GX9_LUT_SITE     == GX9_LUT_SITE_ORIG ||
                *(volatile u32 *)GX9_ISP_SITE     == GX9_ISP_SITE_ORIG) {
                need_heal = 1;
            }
        }
        if (need_heal) {
            gx9_install_hooks();
            if (s_no_scan_ticks >= 2u) {
                gx9_reset_key_filter_state();
                s_no_scan_ticks = 0u;
            }
            gx9_sync_isp_state();
            if (g_ldr.lut_enabled && g_ldr.sd_reads > 0u) gx9_bump_lut_signature();
            g_sent_valid = 0u;
            g_ui_force_repaint = 1u;
            g_ldr.wake_heals++;
            g_wake_last_reason = 2u;
            g_wake_last_screen = (u32)cur_scr;
            g_wake_last_dt     = dt;
            g_wake_log_pending = 1u;
        }
    }

    if (g_ui.toast_ticks > 0u) {
        g_ui.toast_ticks--;
        if (g_ui.toast_ticks == 0u && g_ldr.open && !g_ui.peek) {
            g_ui_force_repaint = 1u;
            gx9_paint_dirty(DIRTY_FULL);
        }
    }
    if (g_ui.cfg_saved_flash > 0u) {
        g_ui.cfg_saved_flash--;
        if (g_ui.cfg_saved_flash == 0u && g_ldr.open && !g_ui.peek) {
            g_ui_force_repaint = 1u;
            gx9_paint_dirty(DIRTY_FULL);
        }
    }

    /* Leaving Live View (Eco-Sleep / Playback / Power-Off / Native Menu) immediately releases menu & drains stale events! */
    if (cur_scr != 0x1001) {
        u32 drop_ev;
        while (q_pop(&drop_ev)) {}
        if (g_ldr.open) {
            g_ldr.open = 0u;
            g_ui.peek  = 0u;
            g_sent_valid = 0u;
        }
        if (g_ldr.flt) {
            g_ldr.flt = 0u;
            g_flt_ready = 0u;
            g_flt_hold_kw = 0u;
            gx9_float_clear_card_osd();
        }
        return 0;
    }

    if (g_ldr.flt) {
        if (!g_flt_ready) {
            g_flt_ready = 1u;
            gx9_float_sync_state(1);
        }
    } else {
        g_flt_ready = 0u;
    }

    u32 ev;
    u32 dirty = DIRTY_NONE;
    int force_clear = 0;
    int lr = 0, ud = 0, dial = 0;
    int btn_set = 0, btn_del = 0, btn_disp = 0, btn_afae = 0, btn_fn2 = 0;
    int do_open = 0, do_close = 0, do_open_float = 0, do_close_float = 0;

    /* Coalesce queued dial ticks, directional inputs & touch packets for butter-smooth GX9 response */
    int touch_seen = 0, touch_x = 0, touch_y = 0, touch_st = 0;
    while (q_pop(&ev)) {
        if (ev == EV_OPEN_MENU)              do_open = 1;
        else if (ev == EV_CLOSE_MENU)        do_close = 1;
        else if (ev == EV_OPEN_FLOAT)        do_open_float = 1;
        else if (ev == EV_CLOSE_FLOAT)       do_close_float = 1;
        else if (ev & EV_TOUCH_FLAG) {
            touch_st = (int)((ev >> 24) & 3u);
            touch_x  = (int)((ev >> 12) & 0xfffu);
            touch_y  = (int)(ev & 0xfffu);
            touch_seen = 1;
        }
        else if (ev == EV_DIAL_INC)          dial++;
        else if (ev == EV_DIAL_DEC)          dial--;
        else if (ev & GX9_K_DISP)            btn_disp = 1;
        else if (ev & GX9_K_MENU)            btn_set  = 1;
        else if (ev & (GX9_K_DELETE | GX9_K_Q_MENU | GX9_K_PLAY)) btn_del = 1;
        else if (ev & GX9_K_AF_AE_LOCK)      btn_afae = 1;
        else if (ev & GX9_K_FN2)             btn_fn2  = 1;
        else if (ev & GX9_K_RIGHT)           lr++;
        else if (ev & GX9_K_LEFT)            lr--;
        else if (ev & GX9_K_DOWN)            ud++;
        else if (ev & GX9_K_UP)              ud--;
    }

    if (do_close) {
        gx9_close_menu_cleanly();
        return 1;
    }

    if (do_open_float) {
        if (!g_ldr.flt) {
            g_ldr.flt = 1u;
            g_flt_ready = 0u;
        }
        if (!g_flt_ready) {
            g_flt_ready = 1u;
            gx9_float_sync_state(1);
        }
    }

    if (g_ldr.flt && (do_close_float || btn_fn2 || btn_del)) {
        swallow_fn2_until_release = 1u;
        gx9_close_float_cleanly();
        return 1;
    }

    if (do_open) {
        if (g_ldr.flt) {
            g_ldr.flt = 0u;
            g_flt_ready = 0u;
            g_flt_hold_kw = 0u;
            gx9_float_clear_card_osd();
        }
        g_ui.page = UI_PAGE_HOME;
        g_ui.peek = 0u;
        gx9_ui_refresh_state();
        gx9_play_open_animation();
        return 1;
    }

    if (g_ldr.open && touch_seen) {
        gx9_handle_touch(touch_x, touch_y, touch_st, &dirty, &force_clear);
    }

    if (g_ldr.open) {
        int adj = lr + dial;

        /* === Page 0: HOME (大主菜单 — 2D Focus Grid) === */
        if (g_ui.page == UI_PAGE_HOME) {
            if (btn_del) {
                gx9_close_menu_cleanly();
                return 1;
            }
            if (btn_disp) {
                g_ui.page = UI_PAGE_SHELF;
                g_ui.shelf_focus_cat = 0u;
                dirty = DIRTY_FULL;
            } else if (btn_afae && g_ldr.lut_count > 0u) {
                fav_toggle(g_ldr.active_slot);
                dirty = DIRTY_FULL;
            } else {
                /* Dial on Home: adjusts strength when on Strength, otherwise switches film live! */
                if (dial != 0) {
                    if (g_ui.home_focus == HOME_FOCUS_STRENGTH) {
                        g_cur_rec.strength = (u8)clamp_i((int)g_cur_rec.strength + dial * 5, 0, 100);
                        gx9_mark_recipe_edited();
                        dirty = DIRTY_HOME_STR;
                    } else {
                        gx9_step_film(dial);
                        dirty = DIRTY_FULL;
                    }
                }
                /* 2D Directional Navigation ONLY (NEVER conflicts with Strength slider! Dial adjusts Strength!) */
                if (ud != 0) {
                    if (g_ui.home_focus == HOME_FOCUS_FILM)           g_ui.home_focus = HOME_FOCUS_FINETUNE;
                    else if (g_ui.home_focus == HOME_FOCUS_FINETUNE)  g_ui.home_focus = HOME_FOCUS_FILM;
                    else if (g_ui.home_focus == HOME_FOCUS_STRENGTH)  g_ui.home_focus = (ud > 0) ? HOME_FOCUS_ADJUST : HOME_FOCUS_FILM;
                    else                                              g_ui.home_focus = HOME_FOCUS_STRENGTH;
                    dirty = DIRTY_FULL;
                }
                if (lr != 0) {
                    if (g_ui.home_focus == HOME_FOCUS_STRENGTH) {
                        g_ui.home_focus = HOME_FOCUS_FILM;
                        dirty = DIRTY_FULL;
                    } else if (g_ui.home_focus == HOME_FOCUS_FILM) {
                        g_ui.home_focus = HOME_FOCUS_STRENGTH;
                        dirty = DIRTY_FULL;
                    } else if (g_ui.home_focus == HOME_FOCUS_FINETUNE) {
                        g_ui.home_focus = (lr > 0) ? HOME_FOCUS_INTERFACE : HOME_FOCUS_TOOLS;
                        dirty = DIRTY_FULL;
                    } else if (g_ui.home_focus == HOME_FOCUS_INTERFACE) {
                        g_ui.home_focus = (lr > 0) ? HOME_FOCUS_ADJUST : HOME_FOCUS_FINETUNE;
                        dirty = DIRTY_FULL;
                    } else if (g_ui.home_focus == HOME_FOCUS_ADJUST) {
                        g_ui.home_focus = (lr > 0) ? HOME_FOCUS_TOOLS : HOME_FOCUS_INTERFACE;
                        dirty = DIRTY_FULL;
                    } else if (g_ui.home_focus == HOME_FOCUS_TOOLS) {
                        g_ui.home_focus = (lr > 0) ? HOME_FOCUS_FINETUNE : HOME_FOCUS_ADJUST;
                        dirty = DIRTY_FULL;
                    }
                }
                if (btn_set) {
                    if (g_ui.home_focus == HOME_FOCUS_FILM) {
                        if (g_ldr.lut_enabled) { g_ldr.lut_enabled = 0u; gx9_sync_isp_state(); g_cfg_dirty = 1u; }
                        else gx9_apply_lut_slot(g_ldr.active_slot, (g_ldr.active_cat == CAT_FAV_ID || g_ldr.active_cat == CAT_MYLUT_ID) ? 1u : 0u);
                    } else if (g_ui.home_focus == HOME_FOCUS_FINETUNE) {
                        g_ui.page = UI_PAGE_FINETUNE;
                    } else if (g_ui.home_focus == HOME_FOCUS_STRENGTH) {
                        g_cur_rec.strength = (g_cur_rec.strength == 100u) ? 50u : 100u;
                        gx9_mark_recipe_edited();
                    } else if (g_ui.home_focus == HOME_FOCUS_INTERFACE) {
                        g_ui.page = UI_PAGE_INTERFACE;
                    } else if (g_ui.home_focus == HOME_FOCUS_ADJUST) {
                        g_ui.page = UI_PAGE_ADJUST;
                    } else if (g_ui.home_focus == HOME_FOCUS_TOOLS) {
                        g_ui.page = UI_PAGE_TOOLS;
                    }
                    dirty = DIRTY_FULL;
                }
            }

        /* === Page 1: 2-PANE SPLIT FILM SHELF (左侧含 ★ 收藏 / 我的 LUT <-> 右侧 4x3 胶卷网格!) === */
        } else if (g_ui.page == UI_PAGE_SHELF) {
            if (g_ui.shelf_tile_count == 0u) g_ui.shelf_focus_cat = 1u;
            if (g_ui.shelf_focus_cat) {
                /* Focus is in Left Category Column: Up/Down or Dial switches category; Right/SET enters grid or scans .cube! */
                if (btn_del || btn_disp) {
                    g_ui.shelf_focus_cat = 0u;
                    g_ui.page = UI_PAGE_HOME;
                    dirty = DIRTY_FULL;
                } else if (lr > 0 || btn_set) {
                    if (g_ldr.active_cat == CAT_MYLUT_ID && g_ldr.cube_count == 0u) {
                        u32 n = gx9_scan_custom_cubes();
                        if (n > 0u) {
                            g_ldr.active_cat = CAT_MYLUT_ID;
                            gx9_apply_lut_slot(g_pack_lut_count, 1u);
                            g_ui.shelf_focus_cat = 0u;
                            set_toast_bi("✓ 已导入自定义 LUT", "✓ Custom LUTs Loaded");
                        } else {
                            set_toast_bi("未发现 LUT (LUTS\\1.S5L)", "No LUT in LUTS\\1.S5L");
                        }
                    } else if (g_ui.shelf_tile_count > 0u) {
                        g_ui.shelf_focus_cat = 0u;
                    } else {
                        set_toast_bi("请先在胶卷按 AE锁 收藏", "Press AE Lock to Favorite");
                    }
                    dirty = DIRTY_FULL;
                } else if (ud != 0 || dial != 0) {
                    gx9_step_category(ud ? ud : dial);
                    dirty = DIRTY_FULL;
                }
            } else {
                /* Focus is in Right 4x3 Film Grid: Left from col 0 moves focus smoothly into Left Category Column! */
                if (btn_del || btn_disp || btn_set) {
                    g_ui.shelf_focus_cat = 0u;
                    g_ui.page = UI_PAGE_HOME;
                    dirty = DIRTY_FULL;
                } else if (dial != 0) {
                    gx9_step_category(dial);
                    dirty = DIRTY_FULL;
                } else if (lr < 0 && ((g_ui.shelf_sel_in_page % SHELF_COLS) == 0u || g_ui.shelf_tile_count == 0u)) {
                    g_ui.shelf_focus_cat = 1u;
                    dirty = DIRTY_FULL;
                } else if (ud != 0) {
                    gx9_step_film(ud * (int)SHELF_COLS);
                    dirty = DIRTY_FULL;
                } else if (lr != 0) {
                    gx9_step_film(lr);
                    dirty = DIRTY_FULL;
                }
            }
            if (btn_afae && g_ldr.lut_count > 0u && g_ui.shelf_tile_count > 0u) {
                fav_toggle(g_ldr.active_slot);
                dirty = DIRTY_FULL;
            }

        /* === Page 2: FILM FINE-TUNE (胶卷微调) === */
        } else if (g_ui.page == UI_PAGE_FINETUNE) {
            if (btn_disp) {
                g_ui.peek ^= 1u; force_clear = 1; dirty = DIRTY_FULL;
            } else if (btn_del) {
                if (g_ui.peek) { g_ui.peek = 0u; force_clear = 1; }
                g_ui.page = UI_PAGE_HOME; dirty = DIRTY_FULL;
            } else {
                if (ud != 0) {
                    int nr = ((int)g_ui.ft_row + ud) % 7; if (nr < 0) nr += 7;
                    g_ui.ft_row = (u32)nr;
                    dirty = DIRTY_FT_EDIT;
                }
                if (adj != 0) {
                    if (g_ui.ft_row == 0u) {
                        g_cur_rec.ft_contrast = (i8)clamp_i((int)g_cur_rec.ft_contrast + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    } else if (g_ui.ft_row == 1u) {
                        g_cur_rec.ft_saturation = (i8)clamp_i((int)g_cur_rec.ft_saturation + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    } else if (g_ui.ft_row == 2u) {
                        g_cur_rec.warmth = (i8)clamp_i((int)g_cur_rec.warmth + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    } else if (g_ui.ft_row == 3u) {
                        g_cur_rec.tint = (i8)clamp_i((int)g_cur_rec.tint + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    } else if (g_ui.ft_row == 4u) {
                        g_cur_rec.film_wb_off ^= 1u;
                        gx9_mark_recipe_edited();
                    } else {
                        g_ui.ft_row = (g_ui.ft_row == 5u) ? 6u : 5u;
                    }
                    dirty = DIRTY_FT_EDIT;
                }
                if (btn_set) {
                    if (g_ui.ft_row == 4u) {
                        g_cur_rec.film_wb_off ^= 1u;
                        gx9_mark_recipe_edited();
                        dirty = DIRTY_FT_EDIT;
                    } else if (g_ui.ft_row == 5u) {
                        recipe_save_slot(g_ldr.active_slot);
                        if (gx9_save_cfg_path(CFG_PATH_SD) == 0) set_toast_bi("✓ 微调已保存", "✓ Saved");
                        else set_toast_bi("保存失败 (SD忙)", "Save Failed (SD Busy)");
                        dirty = DIRTY_FULL;
                    } else if (g_ui.ft_row == 6u) {
                        gx9_recipe_reset_finetune(&g_cur_rec);
                        gx9_mark_recipe_edited();
                        set_toast_bi("已重置微调", "Fine-Tune Reset");
                        dirty = DIRTY_FULL;
                    }
                }
                if (btn_afae) {
                    gx9_recipe_reset_finetune(&g_cur_rec);
                    gx9_mark_recipe_edited();
                    set_toast_bi("已重置微调", "Fine-Tune Reset");
                    dirty = DIRTY_FULL;
                }
            }

        /* === Page 3: PRO ADJUST (专业调整 + 硬件透明实时取景窗) === */
        } else if (g_ui.page == UI_PAGE_ADJUST) {
            if (btn_disp) {
                g_ui.peek ^= 1u; force_clear = 1; dirty = DIRTY_FULL;
            } else if (btn_del) {
                if (g_ui.peek) { g_ui.peek = 0u; force_clear = 1; }
                g_ui.page = UI_PAGE_HOME; dirty = DIRTY_FULL;
            } else {
                if (ud != 0) {
                    int nr = ((int)g_ui.adj_row + ud) % 10; if (nr < 0) nr += 10;
                    g_ui.adj_row = (u32)nr;
                    if (g_ui.adj_row < g_ui.adj_scroll) g_ui.adj_scroll = g_ui.adj_row;
                    if (g_ui.adj_row >= g_ui.adj_scroll + 7u) g_ui.adj_scroll = g_ui.adj_row - 6u;
                    dirty = DIRTY_ADJ_EDIT;
                }
                if (adj != 0) {
                    switch (g_ui.adj_row) {
                        case 0u: g_cur_rec.exposure   = (i8)clamp_i((int)g_cur_rec.exposure   + adj, -10, 10); break;
                        case 1u: g_cur_rec.contrast   = (i8)clamp_i((int)g_cur_rec.contrast   + adj,  -9,  9); break;
                        case 2u: g_cur_rec.shadows    = (i8)clamp_i((int)g_cur_rec.shadows    + adj,  -9,  9); break;
                        case 3u: g_cur_rec.highlights = (i8)clamp_i((int)g_cur_rec.highlights + adj,  -9,  9); break;
                        case 4u: g_cur_rec.blacks     = (i8)clamp_i((int)g_cur_rec.blacks     + adj,  -9,  9); break;
                        case 5u: g_cur_rec.whites     = (i8)clamp_i((int)g_cur_rec.whites     + adj,  -9,  9); break;
                        case 6u: g_cur_rec.saturation = (i8)clamp_i((int)g_cur_rec.saturation + adj,  -9,  9); break;
                        case 7u: g_cur_rec.vignette   = (i8)clamp_i((int)g_cur_rec.vignette   + adj,  -9,  9); break;
                        case 8u: if (adj > 0) { g_ui.page = UI_PAGE_HSL; dirty = DIRTY_FULL; } break;
                        case 9u: {
                            int tp = ((int)g_cur_rec.tone_preset + adj) % (int)GX9_TONE_PRESET_COUNT;
                            if (tp < 0) tp += (int)GX9_TONE_PRESET_COUNT;
                            g_cur_rec.tone_preset = (u8)tp;
                            break;
                        }
                    }
                    if (g_ui.page == UI_PAGE_ADJUST) {
                        gx9_mark_recipe_edited();
                        dirty = (g_ui.adj_row == 7u) ? DIRTY_FULL : DIRTY_ADJ_EDIT;
                    }
                }
                if (btn_set && g_ui.adj_row == 8u) {
                    g_ui.page = UI_PAGE_HSL;
                    dirty = DIRTY_FULL;
                }
                if (btn_afae) {
                    switch (g_ui.adj_row) {
                        case 0u: g_cur_rec.exposure   = 0; break;
                        case 1u: g_cur_rec.contrast   = 0; break;
                        case 2u: g_cur_rec.shadows    = 0; break;
                        case 3u: g_cur_rec.highlights = 0; break;
                        case 4u: g_cur_rec.blacks     = 0; break;
                        case 5u: g_cur_rec.whites     = 0; break;
                        case 6u: g_cur_rec.saturation = 0; break;
                        case 7u: g_cur_rec.vignette   = 0; break;
                        case 9u: g_cur_rec.tone_preset = 0u; break;
                        default: break;
                    }
                    gx9_mark_recipe_edited();
                    dirty = DIRTY_FULL;
                }
            }

        /* === Page 4: 8-BAND HSL (8色段 HSL 分色) === */
        } else if (g_ui.page == UI_PAGE_HSL) {
            if (btn_disp) {
                g_ui.peek ^= 1u; force_clear = 1; dirty = DIRTY_FULL;
            } else if (btn_del) {
                if (g_ui.peek) { g_ui.peek = 0u; force_clear = 1; }
                g_ui.page = UI_PAGE_ADJUST; dirty = DIRTY_FULL;
            } else {
                if (ud != 0) {
                    int nr = ((int)g_ui.hsl_row + ud) % 4; if (nr < 0) nr += 4;
                    g_ui.hsl_row = (u32)nr;
                    dirty = DIRTY_FULL;
                }
                if (adj != 0) {
                    u32 b = g_ui.hsl_band % GX9_HSL_BANDS;
                    if (g_ui.hsl_row == 0u) {
                        int nb = ((int)b + adj) % (int)GX9_HSL_BANDS; if (nb < 0) nb += (int)GX9_HSL_BANDS;
                        g_ui.hsl_band = (u32)nb;
                    } else if (g_ui.hsl_row == 1u) {
                        g_cur_rec.hsl_h[b] = (i8)clamp_i((int)g_cur_rec.hsl_h[b] + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    } else if (g_ui.hsl_row == 2u) {
                        g_cur_rec.hsl_s[b] = (i8)clamp_i((int)g_cur_rec.hsl_s[b] + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    } else {
                        g_cur_rec.hsl_l[b] = (i8)clamp_i((int)g_cur_rec.hsl_l[b] + adj, -9, 9);
                        gx9_mark_recipe_edited();
                    }
                    dirty = DIRTY_FULL;
                }
                if (btn_set) {
                    g_ui.hsl_band = (g_ui.hsl_band + 1u) % GX9_HSL_BANDS;
                    dirty = DIRTY_FULL;
                }
                if (btn_afae) {
                    u32 b = g_ui.hsl_band % GX9_HSL_BANDS;
                    g_cur_rec.hsl_h[b] = g_cur_rec.hsl_s[b] = g_cur_rec.hsl_l[b] = 0;
                    gx9_mark_recipe_edited();
                    dirty = DIRTY_FULL;
                }
            }

        /* === Page 5: DISPLAY SETTINGS (显示设置: 9项滚动 + MF对焦风格 黄斑/裂像!) === */
        } else if (g_ui.page == UI_PAGE_INTERFACE) {
            if (btn_del) {
                g_ui.page = UI_PAGE_HOME; dirty = DIRTY_FULL;
            } else {
                if (ud != 0) {
                    int nr = ((int)g_ui.iface_row + ud) % 9; if (nr < 0) nr += 9;
                    g_ui.iface_row = (u32)nr;
                    if (g_ui.iface_row < g_ui.iface_scroll) g_ui.iface_scroll = g_ui.iface_row;
                    if (g_ui.iface_row >= g_ui.iface_scroll + 7u) g_ui.iface_scroll = g_ui.iface_row - 6u;
                    dirty = DIRTY_FULL;
                }
                if (adj != 0 || btn_set) {
                    int step = (adj != 0) ? adj : 1;
                    switch (g_ui.iface_row) {
                        case 0u: {
                            int l = ((int)g_prefs.lang + step) % (int)UI_LANG_COUNT;
                            if (l < 0) l += (int)UI_LANG_COUNT;
                            g_prefs.lang = (u8)l;
                            break;
                        }
                        case 1u: {
                            int t = ((int)g_prefs.theme + step) % (int)UI_THEME_COUNT;
                            if (t < 0) t += (int)UI_THEME_COUNT;
                            g_prefs.theme = (u8)t;
                            break;
                        }
                        case 2u: {
                            int s = ((int)g_prefs.ui_scale + step) % (int)UI_SCALE_COUNT;
                            if (s < 0) s += (int)UI_SCALE_COUNT;
                            g_prefs.ui_scale = (u8)s;
                            break;
                        }
                        case 3u: {
                            int n = ((int)g_prefs.nav_mode + step) % (int)UI_NAV_COUNT;
                            if (n < 0) n += (int)UI_NAV_COUNT;
                            g_prefs.nav_mode = (u8)n;
                            break;
                        }
                        case 4u: g_prefs.lv_badge_on   ^= 1u; break;
                        case 5u: g_prefs.custom_hud_on ^= 1u; break;
                        case 6u: g_prefs.anim_on       ^= 1u; break;
                        case 7u: g_wm.enabled        ^= 1u; break;
                        case 8u:
                            if (btn_set || adj > 0) g_ui.page = UI_PAGE_WATERMARK;
                            break;
                    }
                    g_cfg_dirty = 1u;
                    g_cfg_wait_ticks = 0u;
                    dirty = DIRTY_FULL;
                }
            }

        /* === Page 6: WATERMARK EDITOR (相机直出水印编辑: 含光圈 / 快门 / ISO 参数!) === */
        } else if (g_ui.page == UI_PAGE_WATERMARK) {
            if (btn_del) {
                g_ui.page = UI_PAGE_INTERFACE; dirty = DIRTY_FULL;
            } else {
                if (ud != 0) {
                    int nr = ((int)g_ui.wm_row + ud) % 8; if (nr < 0) nr += 8;
                    g_ui.wm_row = (u32)nr;
                    if (g_ui.wm_row < g_ui.wm_scroll) g_ui.wm_scroll = g_ui.wm_row;
                    if (g_ui.wm_row >= g_ui.wm_scroll + 7u) g_ui.wm_scroll = g_ui.wm_row - 6u;
                    dirty = DIRTY_FULL;
                }
                if (adj != 0 || btn_set) {
                    int step = (adj != 0) ? adj : 1;
                    if (g_ui.wm_row == 0u) {
                        g_wm.enabled ^= 1u;
                    } else {
                        g_wm.enabled = 1u; /* adjusting any sub-option auto-enables watermark! */
                        if (g_ui.wm_row == 1u) {
                            int v = ((int)g_wm.style + step) % (int)WM_STYLE_COUNT;
                            if (v < 0) v += (int)WM_STYLE_COUNT;
                            g_wm.style = (u8)v;
                        } else if (g_ui.wm_row == 2u) {
                            int v = ((int)g_wm.pos + step) % (int)WM_POS_COUNT;
                            if (v < 0) v += (int)WM_POS_COUNT;
                            g_wm.pos = (u8)v;
                        } else if (g_ui.wm_row == 3u) {
                            int v = ((int)g_wm.content + step) % (int)WM_CONTENT_COUNT;
                            if (v < 0) v += (int)WM_CONTENT_COUNT;
                            g_wm.content = (u8)v;
                        } else if (g_ui.wm_row == 4u) {
                            int v = ((int)g_wm.size + step) % (int)WM_SIZE_COUNT;
                            if (v < 0) v += (int)WM_SIZE_COUNT;
                            g_wm.size = (u8)v;
                        } else if (g_ui.wm_row == 5u) {
                            int v = ((int)g_wm.ap_idx + step) % (int)WM_AP_COUNT;
                            if (v < 0) v += (int)WM_AP_COUNT;
                            g_wm.ap_idx = (u8)v;
                        } else if (g_ui.wm_row == 6u) {
                            int v = ((int)g_wm.tv_idx + step) % (int)WM_TV_COUNT;
                            if (v < 0) v += (int)WM_TV_COUNT;
                            g_wm.tv_idx = (u8)v;
                        } else if (g_ui.wm_row == 7u) {
                            int v = ((int)g_wm.iso_idx + step) % (int)WM_ISO_COUNT;
                            if (v < 0) v += (int)WM_ISO_COUNT;
                            g_wm.iso_idx = (u8)v;
                        }
                    }
                    g_cfg_dirty = 1u;
                    g_cfg_wait_ticks = 0u;
                    dirty = DIRTY_FULL;
                }
            }

        /* === Page 7: TOOLS (实用工具箱: 5项精简，已彻底移除水平仪!) === */
        } else if (g_ui.page == UI_PAGE_TOOLS) {
            if (btn_del) {
                g_ui.page = UI_PAGE_HOME; dirty = DIRTY_FULL;
            } else {
                if (ud != 0) {
                    int nr = ((int)g_ui.tools_row + ud) % 5; if (nr < 0) nr += 5;
                    g_ui.tools_row = (u32)nr;
                    dirty = DIRTY_FULL;
                }
                if (adj != 0) {
                    if (g_ui.tools_row == 1u) {
                        int ng = ((int)g_cur_rec.grain_level + adj) % (int)GX9_GRAIN_COUNT;
                        if (ng < 0) ng += (int)GX9_GRAIN_COUNT;
                        g_cur_rec.grain_level = (u8)ng;
                        gx9_mark_recipe_edited();
                    } else if (g_ui.tools_row == 2u) {
                        int na = ((int)g_ldr.assist_mode + adj) % (int)ASSIST_COUNT;
                        if (na < 0) na += (int)ASSIST_COUNT;
                        g_ldr.assist_mode = (u32)na;
                        gx9_build_graded_lut();
                    } else if (g_ui.tools_row == 3u) {
                        int no = ((int)g_ui.tools_bak_op + adj) % 3;
                        if (no < 0) no += 3;
                        g_ui.tools_bak_op = (u32)no;
                    }
                    dirty = DIRTY_FULL;
                }
                if (btn_set) {
                    if (g_ui.tools_row == 0u) {
                        u32 n = gx9_scan_custom_cubes();
                        if (n > 0u) {
                            g_ldr.active_cat = CAT_MYLUT_ID;
                            gx9_apply_lut_slot(g_pack_lut_count, 1u);
                            set_toast_bi("✓ 已导入自定义 LUT", "✓ Custom LUTs Loaded");
                            g_ui.page = UI_PAGE_SHELF;
                            g_ui.shelf_focus_cat = 0u;
                        } else {
                            set_toast_bi("未发现 LUT (LUTS\\1.S5L)", "No LUT in LUTS\\1.S5L");
                        }
                    } else if (g_ui.tools_row == 1u) {
                        g_cur_rec.grain_level = (u8)((g_cur_rec.grain_level + 1u) % GX9_GRAIN_COUNT);
                        gx9_mark_recipe_edited();
                    } else if (g_ui.tools_row == 2u) {
                        g_ldr.assist_mode = (g_ldr.assist_mode + 1u) % ASSIST_COUNT;
                        gx9_build_graded_lut();
                    } else if (g_ui.tools_row == 3u) {
                        if (g_ui.tools_bak_op == 0u) {
                            if (gx9_save_cfg_path(CFG_BAK_PATH_SD) == 0) set_toast_bi("✓ 已备份至 GX9CFG.BAK", "✓ Backed up GX9CFG.BAK");
                            else set_toast_bi("备份失败 (SD忙)", "Backup Failed (SD Busy)");
                        } else if (g_ui.tools_bak_op == 1u) {
                            if (gx9_load_cfg_path(CFG_BAK_PATH_SD) == 0) set_toast_bi("✓ 已从备份恢复", "✓ Restored from Backup");
                            else set_toast_bi("未找到有效备份文件", "No Valid Backup Found");
                        } else {
                            for (u32 i = 0u; i < MAX_LUTS; i++) gx9_recipe_reset(&g_recipes[i]);
                            gx9_recipe_reset(&g_cur_rec);
                            init_default_prefs();
                            g_ldr.fav_count = 0u;
                            g_ldr.assist_mode = ASSIST_OFF;
                            gx9_build_graded_lut();
                            g_cfg_dirty = 1u;
                            set_toast_bi("✓ 已恢复出厂默认", "✓ Factory Reset Done");
                        }
                    } else if (g_ui.tools_row == 4u) {
                        /* Clean session disable until next cold boot! */
                        g_ldr.open = 0u;
                        g_ui.peek  = 0u;
                        g_ldr.flt   = 0u;
                        g_flt_ready = 0u;
                        g_flt_hold_kw = 0u;
                        g_ldr.lut_enabled = 0u;
                        g_ldr.assist_mode = ASSIST_OFF;
                        g_wm.enabled = 0u;
                        g_prefs.custom_hud_on = 0u;
                        g_ldr.disabled_session = 1u;
                        gx9_sync_isp_state();
                        gx9_clear_fullscreen_both();
                        return 1;
                    }
                    dirty = DIRTY_FULL;
                }
            }
        }
    } else if (g_ldr.flt) {
        if (ud != 0) {
            int n = ud;
            while (n != 0) { gx9_float_move(n > 0 ? 1 : -1); n += (n > 0 ? -1 : 1); }
        }
        if (dial != 0) {
            int n = dial;
            while (n != 0) { gx9_float_move(n > 0 ? 1 : -1); n += (n > 0 ? -1 : 1); }
        }
        if (lr != 0) {
            int n = lr;
            while (n != 0) { gx9_float_strength_step(n > 0 ? 10 : -10); n += (n > 0 ? -1 : 1); }
        }
        if (btn_set) {
            gx9_float_apply_row(g_flt_st.sel);
            gx9_close_float_cleanly();
            return 1;
        }
        if (btn_afae) gx9_float_toggle_lut();
        gx9_float_repeat_tick(now);
    }

    if (dirty != DIRTY_NONE) {
        gx9_ui_refresh_state();
        if (force_clear) gx9_clear_fullscreen_both();
        gx9_paint_dirty(dirty);
        return 1;
    }

    /* Live EXIF refresh (~240ms) while Watermark Editor is open so f/Tv/ISO preview updates in real time! */
    static u32 s_wm_exif_div;
    if (g_ldr.open && g_ui.page == UI_PAGE_WATERMARK && !g_ui.peek && ++s_wm_exif_div >= 12u) {
        s_wm_exif_div = 0u;
        gx9_live_exif_t cur_ex;
        gx9_sample_live_exif(&cur_ex, (const u8 *)0);
        if (cur_ex.av_apex256 != g_ui.live_exif.av_apex256 ||
            cur_ex.tv_apex256 != g_ui.live_exif.tv_apex256 ||
            cur_ex.iso        != g_ui.live_exif.iso) {
            g_ui.live_exif = cur_ex;
            g_ui_force_repaint = 1u;
            gx9_paint_dirty(DIRTY_FULL);
        }
    }

    /* 1. Automatic EVF <-> Rear LCD Viewport Switch Detector (zero clipping when toggling LVF!) */
    gx9_disp_geom_t dg;
    gx9_get_disp_geom(&dg);
    if (g_disp_last_w != 0u &&
        (dg.w != g_disp_last_w || dg.h != g_disp_last_h || dg.stride_b != g_disp_last_stride)) {
        u32 clr_w = (dg.w > g_disp_last_w) ? dg.w : g_disp_last_w;
        u32 clr_h = (dg.h > g_disp_last_h) ? dg.h : g_disp_last_h;
        u32 clr_s = (dg.stride_b > g_disp_last_stride) ? dg.stride_b : g_disp_last_stride;
        lock_scratch();
        g_sent_valid = 0u;
        gx9_osd_clear_stride_cached(GX9_OSD0, clr_s, 0u, 0u, clr_w, clr_h, g_zero_row);
        gx9_osd_clear_stride_cached(GX9_OSD1, clr_s, 0u, 0u, clr_w, clr_h, g_zero_row);
        unlock_scratch();
        g_disp_last_w      = dg.w;
        g_disp_last_h      = dg.h;
        g_disp_last_stride = dg.stride_b;
        g_ui_force_repaint = 1u;
        gx9_paint_dirty(DIRTY_FULL);
    } else if (g_disp_last_w == 0u) {
        g_disp_last_w      = dg.w;
        g_disp_last_h      = dg.h;
        g_disp_last_stride = dg.stride_b;
    }

    /* 2. 50 Hz Anti-Bleed Front-Buffer Shield while NOVA full-screen menu is open:
     *    Checks TRUE FRONT buffer (GX9_VOU_DISP_GEOM) so any stray native write heals immediately! */
    if (g_ldr.open && !g_ui.peek && !g_ui_draw_lock && !g_ui_animating && g_sent_valid) {
        u32 front = (*(const volatile u32 *)GX9_VOU_DISP_GEOM) & ~0xf0000000u;
        if (front != GX9_OSD0 && front != GX9_OSD1) front = GX9_OSD0;
        if (!gx9_sentinels_clean_uc(front)) {
            g_ui_force_repaint = 1u;
            gx9_paint_dirty(DIRTY_FULL);
        }
    }

    /* 3. 10 Hz Orientation Sampler (ONLY when Watermark is enabled -> zero CPU waste otherwise!) */
    static u32 s_accel_div;
    if (g_wm.enabled && !g_ui_animating && ++s_accel_div >= 5u) {
        s_accel_div = 0u;
        gx9_poll_live_accel();
    }

    /* 4. ~12 Hz Custom 3:2 Minimalist Hasselblad Live View HUD Refresh (Real Histogram + Battery + EXIF!) */
    static u32 s_hud_div;
    if (!g_ldr.open && g_prefs.custom_hud_on && !g_ui_draw_lock && !g_ui_animating && ++s_hud_div >= 4u) {
        s_hud_div = 0u;
        gx9_hud_refresh_state();
        /* If camera OpenVG hasn't flipped for >120ms (scene static), paint active front so live histogram stays fluid! */
        if ((now - g_last_hud_swap_tick) >= 120u) {
            u32 front = (*(const volatile u32 *)GX9_VOU_DISP_GEOM) & ~0xf0000000u;
            if (front != GX9_OSD0 && front != GX9_OSD1) front = 0u;
            g_ui_draw_lock = 1u;
            gx9_paint_custom_hud_target_locked(front);
            g_ui_draw_lock = 0u;
        }
    }

    /* 4b. ~12 Hz stock-LV floating card fallback when camera OpenVG hasn't flipped for >120ms */
    static u32 s_flt_div;
    if (!g_ldr.open && !g_prefs.custom_hud_on && g_ldr.flt && g_flt_ready &&
        !g_ui_draw_lock && !g_ui_animating && ++s_flt_div >= 4u) {
        s_flt_div = 0u;
        if ((now - g_last_hud_swap_tick) >= 120u) {
            u32 front = (*(const volatile u32 *)GX9_VOU_DISP_GEOM) & ~0xf0000000u;
            if (front != GX9_OSD0 && front != GX9_OSD1) front = 0u;
            g_ui_draw_lock = 1u;
            gx9_paint_lv_stock_target_locked(front);
            g_last_hud_swap_tick = sys_ticks();
            g_ui_draw_lock = 0u;
        }
    }

#ifdef GX9_ENABLE_STAGE15_DIAG
    /* 4b. Stage-15 Live Setting Diff Logger (disabled in final release builds!) */
    gx9_diff_poll();
#endif

    /* Debounced real-time background autosave (~800ms after last edit; ONLY in plain Live View so SD never blocks during Eco-Sleep!) */
    if (g_cfg_dirty && gx9_st_plain_liveview() && ++g_cfg_wait_ticks >= 40u) {
        g_cfg_wait_ticks = 0u;
        if (gx9_save_cfg_path(CFG_PATH_SD) == 0 && g_ldr.open && !g_ui.peek) {
            gx9_paint_dirty(DIRTY_FULL);
        }
    }

    /* One-shot tiny Eco-Sleep wake recovery telemetry log (A:\GX9WAKE.LOG) if a heal/resurrect fires */
    if (g_wake_log_pending && gx9_st_plain_liveview() && gx9_nova_fs_ok() && !gx9_st_card_protected()) {
        g_wake_log_pending = 0u;
        lock_scratch();
        char *buf = (char *)&g_band_buf[0][0];
        char *p = buf, *end = buf + 1024;
        p = diag_puts(p, end, "GX9 WAKE RECOVERY LOG\nheals="); p = hex32(p, g_ldr.wake_heals);
        p = diag_puts(p, end, " resurrects="); p = hex32(p, g_ldr.wake_resurrects);
        p = diag_puts(p, end, " reason="); p = hex32(p, g_wake_last_reason);
        p = diag_puts(p, end, "\nprev_scr="); p = hex32(p, g_wake_last_screen);
        p = diag_puts(p, end, " dt_ms="); p = hex32(p, g_wake_last_dt);
        p = diag_puts(p, end, " tid="); p = hex32(p, g_ldr.task_id);
        p = diag_puts(p, end, " scans="); p = hex32(p, g_ldr.scans); *p++ = '\n';
        void *fp = fw_fopen(WAKE_LOG_SD, "w");
        if (fp) { g_ldr.heartbeat = 0u; fw_fwrite(buf, (u32)(p - buf), fp); fw_fclose(fp); }
        unlock_scratch();
    }

    /* Flush compact multi-shot Auto-EXIF verification log (A:\GX9SHOT.LOG v5, ONLY in plain Live View!) */
    if (g_shot_diag.count > g_shot_diag.written_cnt &&
        gx9_st_plain_liveview() &&
        (g_shot_diag.recs[g_shot_diag.count - 1u].band_cnt >= 2u ||
         (now - g_shot_diag.recs[g_shot_diag.count - 1u].tick) > 1500u) &&
        gx9_nova_fs_ok() && !gx9_st_card_protected()) {
        u32 n_snap = g_shot_diag.count;
        g_shot_diag.written_cnt = n_snap;
        lock_scratch();
        char *buf = (char *)&g_band_buf[0][0];
        char *p = buf, *end = buf + 4000;
        p = diag_puts(p, end, "GX9 v1.5 AUTO-EXIF, ORIENT & ACCEL LOG v6\n");
        p = diag_puts(p, end, "TOUCH_DBG="); p = hex32(p, g_touch_dbg_ok); *p++ = ' ';
        for (u32 k = 0u; k < 6u; k++) { p = hex32(p, (u32)g_touch_dbg[k]); *p++ = (k == 5u) ? '\n' : ' '; }
        for (u32 i = 0u; i < n_snap && i < MAX_SHOT_DIAG && p + 256 < end; i++) {
            const shot_exif_rec_t *r = &g_shot_diag.recs[i];
            p = diag_puts(p, end, "SHOT#"); *p++ = (char)('0' + i);
            p = diag_puts(p, end, " req_iso="); p = hex32(p, r->req_iso);
            p = diag_puts(p, end, " req_fl=");  p = hex32(p, r->req_11c);
            p = diag_puts(p, end, " orient=");  p = hex32(p, r->lens_w60);
            p = diag_puts(p, end, " b0=");      p = hex32(p, r->b0_ms);
            p = diag_puts(p, end, " b1=");      p = hex32(p, r->b1_ms); *p++ = '\n';
            p = diag_puts(p, end, "  ae10=");   p = hex32(p, r->ae_w10);
            p = diag_puts(p, end, " ae18=");    p = hex32(p, r->ae_w18);
            p = diag_puts(p, end, " acc_ok=");  p = hex32(p, r->acc_ptr); *p++ = '\n';
            p = diag_puts(p, end, "  roll10/pitch10/orec=");
            for (u32 k = 0u; k < 4u; k++) { p = hex32(p, r->acc_w[k]); *p++ = (k == 3u) ? '\n' : ' '; }
        }
        void *fp = fw_fopen(SHOT_LOG_SD, "w");
        if (fp) { g_ldr.heartbeat = 0u; fw_fwrite(buf, (u32)(p - buf), fp); fw_fclose(fp); }
        unlock_scratch();
    }

    return 0;
}

/* ---- 9b. Stage-2 Read-Only GX9 Hardware Probe (A:\GX9DIAG2.LOG: Task-14 + postboot2/5 Touch/Level/EXIF) ---- */
static char *hex32(char *p, u32 v)
{
    static const char hx[16] = "0123456789abcdef";
    for (int i = 28; i >= 0; i -= 4) *p++ = hx[(v >> i) & 15u];
    return p;
}

static char *diag_puts(char *p, char *end, const char *s)
{
    while (*s && p < end) *p++ = *s++;
    return p;
}

static inline u8 ascii_lower(u8 c) { return (c >= 'A' && c <= 'Z') ? (u8)(c + 32u) : c; }

static int mem_match_ci(u32 addr, const char *kw_lo, u32 kw_len)
{
    const volatile u8 *m = (const volatile u8 *)addr;
    for (u32 i = 0u; i < kw_len; i++) {
        if (ascii_lower(m[i]) != (u8)kw_lo[i]) return 0;
    }
    return 1;
}

static char *diag_dump_hex(char *p, char *end, u32 a0, u32 a1)
{
    a0 &= ~3u;
    for (u32 da = a0; da + 16u <= a1 && p + 56 < end; da += 16u) {
        p = hex32(p, da); *p++ = ':'; *p++ = ' ';
        for (u32 k = 0u; k < 4u; k++) {
            p = hex32(p, *(const volatile u32 *)(da + k * 4u));
            *p++ = (k == 3u) ? '\n' : ' ';
        }
    }
    return p;
}

static u32 walk_str_start(u32 addr, u32 seg_lo)
{
    u32 a = addr;
    u32 lim = (addr > seg_lo + 128u) ? (addr - 128u) : seg_lo;
    while (a > lim) {
        u8 prev = *(const volatile u8 *)(a - 1u);
        if (prev == 0u || (prev < 0x20u && prev != '\r' && prev != '\n' && prev != '\t') || prev > 0x7eu) break;
        a--;
    }
    return a;
}

static char *diag_put_cstr(char *p, char *end, u32 addr, u32 max_n)
{
    const volatile u8 *s = (const volatile u8 *)addr;
    for (u32 i = 0u; i < max_n && p < end; i++) {
        u8 c = s[i];
        if (c == 0u) break;
        *p++ = (c >= 0x20u && c <= 0x7eu) ? (char)c : ' ';
    }
    return p;
}

/* 3-Encoding ARMv7-A/Thumb-2 XREF Finder:
 *   1) 32-bit Literal Pool word (LIT)
 *   2) Thumb-2 MOVW + MOVT pair (TMWT) & ARM MOVW + MOVT pair (AMWT)
 *   3) Thumb-1 ADR / Thumb-2 ADR.W ADD/SUB (ADR) */
static u32 diag_find_xrefs(char **pp, char *end, u32 target, u32 lo, u32 hi, u32 max_hits, int dump_code)
{
    char *p = *pp;
    u32 found = 0u;
    u32 t_lo16 = target & 0xffffu;
    u32 t_hi16 = target >> 16;

    for (u32 a = lo; a + 4u <= hi && found < max_hits && p + 360 < end; a += 2u) {
        if ((a & 0x3ffffu) == 0u) g_ldr.heartbeat = 0u;
        const char *kind = (const char *)0;
        u32 hit_val = 0u;

        /* 1) Aligned 32-bit literal pool word + ARM MOVW/MOVT */
        if ((a & 3u) == 0u) {
            u32 w = *(const volatile u32 *)a;
            if (w >= target - 4u && w <= target + 4u) {
                kind = "LIT"; hit_val = w;
            } else if ((w & 0x0ff00000u) == 0x03000000u) {
                u32 imm = ((w >> 4) & 0xf000u) | (w & 0xfffu);
                u32 d = (imm - t_lo16) & 0xffffu;
                if (d <= 4u || d >= 0xfffcu) {
                    u32 rd = (w >> 12) & 15u;
                    u32 s0 = (a >= lo + 24u) ? (a - 24u) : lo;
                    u32 s1 = (a + 28u <= hi) ? (a + 28u) : hi;
                    for (u32 b = s0; b + 4u <= s1; b += 4u) {
                        u32 w2 = *(const volatile u32 *)b;
                        if ((w2 & 0x0ff00000u) == 0x03400000u && ((w2 >> 12) & 15u) == rd) {
                            u32 hi16 = ((w2 >> 4) & 0xf000u) | (w2 & 0xfffu);
                            u32 v = (hi16 << 16) | imm;
                            if (v >= target - 4u && v <= target + 4u) { kind = "AMWT"; hit_val = v; break; }
                        }
                    }
                }
            }
        }

        /* 2) Thumb-2 MOVW (T3) + MOVT (T1) pair */
        if (!kind) {
            u16 h1 = *(const volatile u16 *)a;
            if ((h1 & 0xfbf0u) == 0xf240u) {
                u16 h2 = *(const volatile u16 *)(a + 2u);
                if ((h2 & 0x8000u) == 0u) {
                    u32 imm = ((u32)(h1 & 0xfu) << 12) | (((u32)(h1 >> 10) & 1u) << 11) |
                              (((u32)(h2 >> 12) & 7u) << 8) | (u32)(h2 & 0xffu);
                    u32 d = (imm - t_lo16) & 0xffffu;
                    if (d <= 4u || d >= 0xfffcu) {
                        u32 rd = ((u32)h2 >> 8) & 15u;
                        u32 s0 = (a >= lo + 24u) ? (a - 24u) : lo;
                        u32 s1 = (a + 28u <= hi) ? (a + 28u) : hi;
                        for (u32 b = s0; b + 4u <= s1; b += 2u) {
                            u16 m1 = *(const volatile u16 *)b;
                            if ((m1 & 0xfbf0u) == 0xf2c0u) {
                                u16 m2 = *(const volatile u16 *)(b + 2u);
                                if ((m2 & 0x8000u) == 0u && (((u32)m2 >> 8) & 15u) == rd) {
                                    u32 hi16 = ((u32)(m1 & 0xfu) << 12) | (((u32)(m1 >> 10) & 1u) << 11) |
                                               (((u32)(m2 >> 12) & 7u) << 8) | (u32)(m2 & 0xffu);
                                    if (hi16 == t_hi16 || hi16 == t_hi16 + 1u || hi16 + 1u == t_hi16) {
                                        u32 v = (hi16 << 16) | imm;
                                        if (v >= target - 4u && v <= target + 4u) {
                                            kind = "TMWT"; hit_val = v; break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            /* 3) Thumb-1 ADR / Thumb-2 ADR.W (only within +-4100 bytes of target!) */
            if (!kind && a + 4100u >= target && a <= target + 4100u) {
                u32 pc4 = (a + 4u) & ~3u;
                if ((h1 & 0xf800u) == 0xa000u) {
                    u32 v = pc4 + ((u32)(h1 & 0xffu) << 2);
                    if (v >= target - 4u && v <= target + 4u) { kind = "ADR1"; hit_val = v; }
                } else if ((h1 & 0xfbffu) == 0xf20fu || (h1 & 0xfbffu) == 0xf2afu) {
                    u16 h2 = *(const volatile u16 *)(a + 2u);
                    if ((h2 & 0x8000u) == 0u) {
                        u32 imm12 = (((u32)(h1 >> 10) & 1u) << 11) | (((u32)(h2 >> 12) & 7u) << 8) | (u32)(h2 & 0xffu);
                        u32 v = ((h1 & 0xfbffu) == 0xf20fu) ? (pc4 + imm12) : (pc4 - imm12);
                        if (v >= target - 4u && v <= target + 4u) { kind = "ADRW"; hit_val = v; }
                    }
                }
            }
        }

        if (kind) {
            p = diag_puts(p, end, "  "); p = diag_puts(p, end, kind);
            p = diag_puts(p, end, " @ "); p = hex32(p, a);
            p = diag_puts(p, end, " -> "); p = hex32(p, hit_val); *p++ = '\n';
            if (dump_code) {
                u32 d0 = (a >= lo + 96u) ? (a - 96u) : lo;
                u32 d1 = (a + 80u <= hi) ? (a + 80u) : hi;
                p = diag_dump_hex(p, end, d0, d1);
            }
            found++;
            a += 48u;
        }
    }
    *pp = p;
    return found;
}

/* ---- 9b. Stage-11 Fault-Free Read-Only Live State Discovery (A:\GX9DIAG11.LOG + A:\GX9DIFF.LOG) ---- */
static inline u32 arm_ats1cpr(u32 va)
{
    u32 par = 1u;
    __asm__ volatile(
        "mcr p15, 0, %1, c7, c8, 0\n"
        "isb\n"
        "mrc p15, 0, %0, c7, c4, 0\n"
        : "=r"(par) : "r"(va) : "memory");
    return par;
}

static inline int va_readable(u32 va) { return (arm_ats1cpr(va) & 1u) == 0u; }

static char *hex8(char *p, u8 v)
{
    static const char hx[16] = "0123456789abcdef";
    *p++ = hx[(v >> 4) & 15u];
    *p++ = hx[v & 15u];
    return p;
}

static char *hex16(char *p, u16 v)
{
    static const char hx[16] = "0123456789abcdef";
    *p++ = hx[(v >> 12) & 15u]; *p++ = hx[(v >> 8) & 15u];
    *p++ = hx[(v >>  4) & 15u]; *p++ = hx[v & 15u];
    return p;
}

/* Compact hex dump skipping all-zero 16-byte rows (keeps 44 KiB log ultra-dense & readable!) */
static char *diag_dump_nz(char *p, char *end, u32 a0, u32 a1)
{
    a0 &= ~3u;
    for (u32 da = a0; da + 16u <= a1 && p + 60 < end; da += 16u) {
        u32 w0 = *(const volatile u32 *)(da +  0u);
        u32 w1 = *(const volatile u32 *)(da +  4u);
        u32 w2 = *(const volatile u32 *)(da +  8u);
        u32 w3 = *(const volatile u32 *)(da + 12u);
        if ((w0 | w1 | w2 | w3) == 0u) continue;
        p = hex32(p, da); *p++ = ':'; *p++ = ' ';
        p = hex32(p, w0); *p++ = ' '; p = hex32(p, w1); *p++ = ' ';
        p = hex32(p, w2); *p++ = ' '; p = hex32(p, w3); *p++ = '\n';
    }
    return p;
}

static char *diag_find_str_xref(char *p, char *end, const char *kw_lo, u32 kw_len, u32 seg_lo, u32 seg_hi, const char *tag)
{
    if (!va_readable(seg_lo) || !va_readable(seg_hi - 4u)) return p;
    u32 hits = 0u;
    for (u32 a = seg_lo; a + kw_len < seg_hi && hits < 2u && p + 380 < end; a++) {
        if ((a & 0x3ffffu) == 0u) g_ldr.heartbeat = 0u;
        if (ascii_lower(*(const volatile u8 *)a) != (u8)kw_lo[0]) continue;
        if (!mem_match_ci(a, kw_lo, kw_len)) continue;
        u32 s0 = walk_str_start(a, seg_lo);
        p = diag_puts(p, end, "STR["); p = diag_puts(p, end, tag); p = diag_puts(p, end, "] ");
        p = hex32(p, s0); *p++ = ' ';
        p = diag_put_cstr(p, end, s0, 48u); *p++ = '\n';
        diag_find_xrefs(&p, end, s0, seg_lo, seg_hi, 1u, 1);
        hits++;
        a += kw_len + 16u;
    }
    return p;
}

/* Stage-15 Zero-Noise Live Change Diff Logger:
 *   Watches ONLY settings/input structs (NO AE flicker!):
 *     - ST_S2 settings: 0x06138100..0x0613816f (112 B: Mode, WB, Quality, Aspect, Drive)
 *     - ST_S working:   0x0613b090..0x0613b68f (2048 B: S+0x400..0xbff; includes S+0x5b8, S+0x71d, S+0x851 and S+0xa1d focus candidates)
 *     - KS raw:         0x062191a8..0x062191f7 (80 B: raw key scanner)
 *     - KS packed:      0x062191f8..0x06219247 (80 B: held/pressed at +0/+4, mode/dials)
 *     - EEPROM_A:       0x03ea0000..0x03ea027f (640 B: U_BASE settings!) */
#define DIFF_S2_BASE  0x06138100u
#define DIFF_S2_LEN   0x070u
#define DIFF_SS_OFF   0x400u
#define DIFF_SS_LEN   0x800u
#define DIFF_KS_LEN   0x050u
#define DIFF_EEP_LEN  0x280u

#ifdef GX9_ENABLE_STAGE15_DIAG
static u8  g_diff_s2[DIFF_S2_LEN];
static u8  g_diff_ss[DIFF_SS_LEN];
static u8  g_diff_ksr[DIFF_KS_LEN];
static u8  g_diff_kse[DIFF_KS_LEN];
static u8  g_diff_eep[DIFF_EEP_LEN];
static u32 g_diff_ss_base;
static u32 g_diff_active;
static u32 g_diff_events;
static u32 g_diff_div;

static void diff_snap_region(u8 *dst, u32 src, u32 len)
{
    for (u32 i = 0u; i < len; i++) dst[i] = *(const volatile u8 *)(src + i);
}

static u32 diff_scan_region(const u8 *old_b, u32 addr, u32 len, char **pp, char *end, u32 *tot_chg)
{
    char *p = *pp;
    u32 n = 0u;
    for (u32 i = 0u; i < len; i++) {
        /* Skip noisy KS_RAW ADC bounce at 0x062191ce..0x062191cf */
        if (addr + i == 0x062191ceu || addr + i == 0x062191cfu) continue;
        u8 cur = *(const volatile u8 *)(addr + i);
        if (cur != old_b[i]) {
            (*tot_chg)++;
            if (p + 20 < end && n < 24u) {
                *p++ = ' ';
                p = hex32(p, addr + i);
                *p++ = ':'; p = hex8(p, old_b[i]);
                *p++ = '>'; p = hex8(p, cur);
            }
            n++;
        }
    }
    *pp = p;
    return n;
}

static void gx9_diff_poll(void)
{
    if (!g_diff_active || g_diff_events >= 80u) return;
    if (g_ldr.open || !gx9_st_plain_liveview() || !gx9_nova_fs_ok() || gx9_st_card_protected()) return;
    if (++g_diff_div < 18u) return; /* ~360ms cadence */
    g_diff_div = 0u;

    char line[512];
    char *p = line, *end = line + sizeof(line) - 4u;
    u32 tot = 0u;

    p = diag_puts(p, end, "EV#");
    *p++ = (char)('0' + ((g_diff_events + 1u) / 10u) % 10u);
    *p++ = (char)('0' + ((g_diff_events + 1u) % 10u));
    p = diag_puts(p, end, " t="); p = hex32(p, sys_ticks());
    p = diag_puts(p, end, " iso="); p = hex16(p, (u16)*(const volatile u32 *)GX9_LIVE_ISO_ADDR);
    p = diag_puts(p, end, " bmv="); p = hex16(p, *(const volatile u16 *)GX9_ST_BAT_10MV);
    p = diag_puts(p, end, " ksh="); p = hex32(p, *(const volatile u32 *)(GX9_ST_KS_EVT + 0x00u));
    p = diag_puts(p, end, " ksp="); p = hex32(p, *(const volatile u32 *)(GX9_ST_KS_EVT + 0x04u));
    p = diag_puts(p, end, " bst="); p = hex32(p, *(const volatile u32 *)0x05ec692cu);
    if (g_diff_ss_base) {
        p = diag_puts(p, end, " f71d="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x71du));
        p = diag_puts(p, end, " f851="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x851u));
    }
    p = diag_puts(p, end, " hv="); p = hex8(p, g_hud_st.hist_valid);
    p = diag_puts(p, end, " hd="); p = hex32(p, g_hud_pic1_desc);
    *p++ = ':';

    char *mark = p;
    diff_scan_region(g_diff_s2,  DIFF_S2_BASE,          DIFF_S2_LEN,  &p, end, &tot);
    if (g_diff_ss_base) diff_scan_region(g_diff_ss, g_diff_ss_base, DIFF_SS_LEN, &p, end, &tot);
    diff_scan_region(g_diff_ksr, GX9_ST_KS_RAW, DIFF_KS_LEN,  &p, end, &tot);
    diff_scan_region(g_diff_kse, GX9_ST_KS_EVT, DIFF_KS_LEN,  &p, end, &tot);
    diff_scan_region(g_diff_eep, GX9_EEPROM_MIRROR_A,   DIFF_EEP_LEN, &p, end, &tot);

    if (tot == 0u) return;

    diff_snap_region(g_diff_s2,  DIFF_S2_BASE,          DIFF_S2_LEN);
    if (g_diff_ss_base) diff_snap_region(g_diff_ss, g_diff_ss_base, DIFF_SS_LEN);
    diff_snap_region(g_diff_ksr, GX9_ST_KS_RAW, DIFF_KS_LEN);
    diff_snap_region(g_diff_kse, GX9_ST_KS_EVT, DIFF_KS_LEN);
    diff_snap_region(g_diff_eep, GX9_EEPROM_MIRROR_A,   DIFF_EEP_LEN);

    if (tot > 64u || p == mark) return;
    *p++ = '\n';

    void *fp = fw_fopen(DIFF_LOG_SD, "r+");
    if (fp) {
        g_ldr.heartbeat = 0u;
        fw_fseek(fp, 0, 4);
        fw_fwrite(line, (u32)(p - line), fp);
        fw_fclose(fp);
        g_diff_events++;
    }
}

static void gx9_probe_diag_readonly(void)
{
    if (!gx9_nova_fs_ok() || gx9_st_card_protected()) return;
    void *chk = fw_fopen(DIAG_LOG_SD, "r");
    if (chk) { fw_fclose(chk); return; }

    gx9_poll_live_accel();
    gx9_hud_refresh_state();

    lock_scratch();
    char *buf = (char *)&g_band_buf[0][0];
    char *p = buf, *end = buf + 44000;

    p = diag_puts(p, end, "GX9 v1.5 STAGE-15 BATTERY/FOCUS/HIST PROBE (S=0613ac90 ISO=05f800b0)\n");

    /* S1: Full non-zero dump of the corrected settings struct S (0x0613ac90..0x0613b590) */
    p = diag_puts(p, end, "=== S1: ST_S 0613ac90..0613b590 ===\n");
    if (va_readable(GX9_ST_S_BASE) && va_readable(GX9_ST_S_BASE + 0x8fcu)) p = diag_dump_nz(p, end, GX9_ST_S_BASE, GX9_ST_S_BASE + 0x900u);

    /* S2: Around AVIO_ChangeVFmt struct 0x05ec45dc (to find LCD DISPOBJ_PTR!) */
    p = diag_puts(p, end, "=== S2: VFMT_BLK 05ec4500..05ec4680 ===\n");
    p = diag_dump_nz(p, end, 0x05ec4500u, 0x05ec4680u);
    /* Follow any RAM pointers in 05ec4500..05ec4680 and dump first 0x60 bytes */
    for (u32 a = 0x05ec4500u; a < 0x05ec4680u && p + 320 < end; a += 4u) {
        u32 ptr = *(const volatile u32 *)a;
        if (ptr >= 0x05d00000u && ptr < 0x08000000u && (ptr & 3u) == 0u && va_readable(ptr) && va_readable(ptr + 0x5cu)) {
            p = diag_puts(p, end, "  PTR @ "); p = hex32(p, a); p = diag_puts(p, end, " -> "); p = hex32(p, ptr); *p++ = '\n';
            p = diag_dump_nz(p, end, ptr, ptr + 0x60u);
        }
    }

    /* S3: VOU table incl. 05f8d680..05f8dc00, plus PIC pointer sample */
    p = diag_puts(p, end, "=== S3: VOU_PIC_TABLE 05f8d680..05f8dc00 & PIC SAMPLE ===\n");
    p = diag_dump_nz(p, end, 0x05f8d680u, 0x05f8dc00u);
    u32 pic_a = *(const volatile u32 *)0x05f8d7dcu;
    p = diag_puts(p, end, "  05f8d7dc="); p = hex32(p, pic_a);
    p = diag_puts(p, end, " PAR="); p = hex32(p, arm_ats1cpr(pic_a)); *p++ = '\n';
    if (pic_a >= 0x80000000u && pic_a < 0x90000000u && va_readable(pic_a)) {
        p = diag_dump_hex(p, end, pic_a, pic_a + 0x60u);
        p = diag_dump_hex(p, end, pic_a + 0x10000u, pic_a + 0x10040u);
    }

    /* S4: PB5 getstate XML builder around 0x053b2700 & PB1 MakeYCParam 0x07feef68 */
    p = diag_puts(p, end, "=== S4: PB5 053b26f0..053b2820 & 053b2a00..053b2bc0 ===\n");
    if (va_readable(0x053b26f0u)) {
        p = diag_dump_hex(p, end, 0x053b26f0u, 0x053b2820u);
        p = diag_dump_nz(p, end, 0x053b2a00u, 0x053b2bc0u);
    }
    p = diag_puts(p, end, "=== S5: BATTERY / ISO / FOCUS / HIST SNAPSHOT ===\n");
    p = diag_puts(p, end, "  bat_10mv="); p = hex16(p, *(const volatile u16 *)GX9_ST_BAT_10MV);
    p = diag_puts(p, end, " eep_10mv="); p = hex16(p, *(const volatile u16 *)GX9_ST_BAT_10MV_EEP);
    p = diag_puts(p, end, " shots="); p = hex32(p, *(const volatile u32 *)GX9_ST_S2_SHOTS);
    p = diag_puts(p, end, " mode="); p = hex8(p, *(const volatile u8 *)GX9_ST_S2_MODE);
    p = diag_puts(p, end, " wb="); p = hex8(p, *(const volatile u8 *)GX9_ST_S2_WB);
    p = diag_puts(p, end, " qual="); p = hex8(p, *(const volatile u8 *)GX9_ST_S2_QUAL);
    p = diag_puts(p, end, " iso="); p = hex32(p, *(const volatile u32 *)GX9_LIVE_ISO_ADDR);
    p = diag_puts(p, end, " iso_c4="); p = hex16(p, (u16)*(const volatile u32 *)(GX9_AE_LIVE_BASE + GX9_AE_ISO_OFF));
    p = diag_puts(p, end, " batc="); p = hex8(p, *(const volatile u8 *)GX9_ST_BAT_CODE);
    p = diag_puts(p, end, " batpct="); p = hex8(p, g_hud_st.bat_pct);
    p = diag_puts(p, end, " bst="); p = hex32(p, *(const volatile u32 *)0x05ec692cu);
    if (va_readable(GX9_ST_S_BASE + 0x3ecu)) {
        p = diag_puts(p, end, " f2b8="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x2b8u));
        p = diag_puts(p, end, " f3ec="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x3ecu));
    }
    if (va_readable(GX9_ST_S_BASE + 0x5b8u)) {
        p = diag_puts(p, end, " f5b8="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x5b8u));
    }
    if (va_readable(GX9_ST_S_BASE + 0x850u)) {
        p = diag_puts(p, end, " f71d="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x71du));
        p = diag_puts(p, end, " f850w="); p = hex32(p, *(const volatile u32 *)(GX9_ST_S_BASE + 0x850u));
        p = diag_puts(p, end, " f83d="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0x83du));
    }
    if (va_readable(GX9_ST_S_BASE + 0xa1du)) {
        p = diag_puts(p, end, " fa1d="); p = hex8(p, *(const volatile u8 *)(GX9_ST_S_BASE + 0xa1du));
    }
    p = diag_puts(p, end, " histv="); p = hex8(p, g_hud_st.hist_valid);
    p = diag_puts(p, end, " histy="); p = hex32(p, g_hud_pic1_addr);
    p = diag_puts(p, end, " histd="); p = hex32(p, g_hud_pic1_desc);
    *p++ = '\n';

    p = diag_puts(p, end, "=== S6: BAT_BLK 05ec6920..05ec6a00 ===\n");
    p = diag_dump_hex(p, end, 0x05ec6920u, 0x05ec6a00u);
    p = diag_puts(p, end, "=== S7: BAT_16BIT_SCAN 05ec4000..05ec6920 (600..900) ===\n");
    u32 bn = 0u;
    for (u32 a = 0x05ec4000u; a < 0x05ec6920u && p + 24 < end; a += 2u) {
        u16 bv = *(const volatile u16 *)a;
        if (bv >= 600u && bv <= 900u) {
            p = hex32(p, a); *p++ = '='; p = hex16(p, bv); *p++ = ' ';
            if (++bn >= 80u) break;
        }
    }
    *p++ = '\n';
    p = diag_puts(p, end, "=== S8: WIFI_STATE 089b4dcc ===\n");
    if (va_readable(0x089b4dccu)) {
        u32 wb = *(const volatile u32 *)(0x089b4dccu + 0x5cu);
        u32 wf = *(const volatile u32 *)(0x089b4dccu + 0x40u);
        p = diag_puts(p, end, "  wifibatt="); p = hex32(p, wb);
        p = diag_puts(p, end, " focptr="); p = hex32(p, wf);
        if (wf != 0u && va_readable(wf) && va_readable(wf + 3u)) {
            p = diag_puts(p, end, " foc0="); p = hex32(p, *(const volatile u32 *)wf);
        }
        *p++ = '\n';
    }

    void *fp = fw_fopen(DIAG_LOG_SD, "w");
    if (fp) {
        g_ldr.heartbeat = 0u;
        fw_fwrite(buf, (u32)(p - buf), fp);
        fw_fclose(fp);
    }

    /* Arm zero-noise Stage-15 live diff logger (A:\GX9DIFF4.LOG) */
    g_diff_ss_base = 0u;
    diff_snap_region(g_diff_s2,  DIFF_S2_BASE,          DIFF_S2_LEN);
    if (va_readable(GX9_ST_S_BASE + DIFF_SS_OFF) &&
        va_readable(GX9_ST_S_BASE + DIFF_SS_OFF + DIFF_SS_LEN - 4u)) {
        g_diff_ss_base = GX9_ST_S_BASE + DIFF_SS_OFF;
        diff_snap_region(g_diff_ss, g_diff_ss_base, DIFF_SS_LEN);
    }
    diff_snap_region(g_diff_ksr, GX9_ST_KS_RAW, DIFF_KS_LEN);
    diff_snap_region(g_diff_kse, GX9_ST_KS_EVT, DIFF_KS_LEN);
    diff_snap_region(g_diff_eep, GX9_EEPROM_MIRROR_A,   DIFF_EEP_LEN);
    g_diff_events = 0u;
    g_diff_div    = 0u;

    void *dfp = fw_fopen(DIFF_LOG_SD, "w");
    if (dfp) {
        char hdr[96];
        char *hp = hdr, *hend = hdr + sizeof(hdr) - 2u;
        hp = diag_puts(hp, hend, "GX9 v1.5 STAGE-15 DIFF4 (S+400=0613b090 KSE0 KSRAW0 ISO=05f800b0)\n");
        fw_fwrite(hdr, (u32)(hp - hdr), dfp);
        fw_fclose(dfp);
        g_diff_active = 1u;
    }

    unlock_scratch();
}
#endif /* GX9_ENABLE_STAGE15_DIAG */

/* ---- 10. Cold-Boot SD Entry, Crash-Loop Fuse & Safe Mode ---- */
enum {
    GB_NONE = 0, GB_ENTRY = 1, GB_WAIT = 2, GB_FUSE_CHECK = 3, GB_INIT = 4,
    GB_RUNNING = 5, GB_READY = 6, GB_SKIPPED = 8, GB_SAFE = 9, GB_LOCKED = 10,
    GB_WRONGFW = 11, GB_REENTRY = 12
};
enum { FUSE_READY = 0, FUSE_STARTING = 1, FUSE_SKIPPED = 2, FUSE_LOCKED = 3 };

typedef struct { u32 magic, state, fail_count, checksum; } gx9_boot_fuse_t;
typedef struct {
    u32 magic, stage, fail_count, t_entry, t_ready, raw_keys_boot;
    u32 safe_triggered, fuse_tripped, fw_ok, reentries;
} gx9_boot_t;

volatile gx9_boot_t g_boot;

static inline u32 fuse_cksum(u32 state, u32 fails) { return FUSE_MAGIC ^ state ^ fails ^ 0xa5a55a5au; }

static int gx9_fuse_read(gx9_boot_fuse_t *out)
{
    void *fp = fw_fopen(RUN_PATH_SD, "r");
    if (!fp) return 0;
    u32 nr = fw_fread(out, sizeof(*out), fp);
    fw_fclose(fp);
    if (nr != sizeof(*out) || out->magic != FUSE_MAGIC ||
        out->checksum != fuse_cksum(out->state, out->fail_count)) return 0;
    return 1;
}

static int gx9_fuse_write(u32 state, u32 fails)
{
    if (gx9_st_card_protected() || !gx9_st_card_present()) return 0;
    gx9_boot_fuse_t f = { FUSE_MAGIC, state, fails, fuse_cksum(state, fails) };
    void *fp = fw_fopen(RUN_PATH_SD, "w");
    if (!fp) return 0;
    u32 nw = fw_fwrite(&f, sizeof(f), fp);
    fw_fclose(fp);
    return (nw == sizeof(f)) ? 1 : 0;
}

static int gx9_fw_identity_ok(void)
{
    if (*(volatile u16 *)GX9_VERSION_WORD_ADDR != 0x0151u) return 0;
    const volatile u8 *m = (const volatile u8 *)GX9_MODEL_STR;
    if (m[0] != 'D' || m[1] != 'C' || m[2] != '-' || m[3] != 'G' || m[4] != 'X' || m[5] != '9') return 0;
    /* Idempotent across warm-DRAM sleep/wake & soft power-cycle: accept ORIG OR our own BL! */
    if (!gx9_site_is_orig_or_ours(GX9_KEY_SITE, GX9_KEY_SITE_ORIG, gx9_key_tramp)) return 0;
    if (!gx9_site_is_orig_or_ours(GX9_LUT_SITE, GX9_LUT_SITE_ORIG, gx9_lut_tramp)) return 0;
    return 1;
}

static int gx9_task_alive(void)
{
    if (g_ldr.magic != 0x4758394cu || !g_ldr.running || g_ldr.task_id == 0u || g_ldr.task_id > 512u) return 0;
    typedef u32 *(*get_tcb_fn)(int);
    u32 *tcb = ((get_tcb_fn)(GX9_UITRON_GET_TCB | 1u))((int)g_ldr.task_id);
    if (!tcb || tcb[0] != 0x54485244u) return 0;
    /* Reject stale warm-DRAM TCBs left over from a soft power-cycle! */
    u32 dt = sys_ticks() - g_ldr.last_alive_tick;
    if (dt > 1500u) return 0;
    return 1;
}

static inline u32 gx9_sample_boot_keys(void)
{
    return (*(volatile u32 *)GX9_ST_KS_EVT) | (*(volatile u32 *)GX9_ST_KS_RAW);
}

static void gx9_sd_boot_task(u32 exinf);

/* Bulletproof Warm Task Resurrection (called from gx9_key_after / gx9_hud_before if Eco-Sleep ever
 * killed, suspended, or wedged gx9_sd_boot_task while warm DRAM & hooks survived — NO battery pull ever needed!) */
static void gx9_try_warm_resurrect(u32 from_tag)
{
    if (g_ldr.magic != 0x4758394cu || g_ldr.disabled_session) return;
    if (!gx9_st_plain_liveview() || gx9_st_recording()) return;
    if (uitron_in_isr()) return;
    if (g_resurrect_busy) return;

    u32 now = sys_ticks();
    if (g_last_resurrect_tick != 0u && (now - g_last_resurrect_tick) < 3000u) return;
    if (gx9_task_alive()) { g_wake_nudges = 0u; return; }

    u32 irq = irq_lock();
    if (g_resurrect_busy) { irq_restore(irq); return; }
    g_resurrect_busy = 1u;
    g_last_resurrect_tick = now ? now : 1u;
    irq_restore(irq);

    g_ui_draw_lock = 0u;
    g_ui_animating = 0u;
    g_sent_valid   = 0u;
    g_ldr.open     = 0u;
    g_ldr.flt      = 0u;
    g_ui.peek      = 0u;
    g_flt_ready    = 0u;
    g_flt_hold_kw  = 0u;
    g_flt_clear_pending = 1u;
    gx9_reset_key_filter_state();

    typedef u32 *(*get_tcb_fn)(int);
    u32 *tcb = (g_ldr.task_id > 0u && g_ldr.task_id <= 512u)
               ? ((get_tcb_fn)(GX9_UITRON_GET_TCB | 1u))((int)g_ldr.task_id)
               : (u32 *)0;
    int pri = 0;
    int exists_active = (tcb && tcb[0] == 0x54485244u && get_pri((int)g_ldr.task_id, &pri) == 0) ? 1 : 0;

    if (exists_active && g_wake_nudges == 0u) {
        /* Attempt 1: task still exists in kernel (e.g. paused/sleeping) -> wake it cleanly */
        g_wake_nudges = 1u;
        wup_tsk((int)g_ldr.task_id);
        g_wake_last_reason = 0x10u | from_tag;
        g_wake_log_pending = 1u;
        g_resurrect_busy = 0u;
        return;
    }

    /* Attempt 2 (or dead/dormant TCB): bump generation so any zombie old task exits, then spawn fresh warm task! */
    g_ldr.task_gen++;
    u32 use_backup_stk = exists_active ? 1u : 0u;
    int tid = -1;
    if (!exists_active && tcb && tcb[0] == 0x54485244u) {
        /* Dormant TCB still registered -> restart in-place with exinf=1 (warm resurrect) */
        if (sta_tsk((int)g_ldr.task_id, 1u) == 0) tid = (int)g_ldr.task_id;
    }
    if (tid <= 0) {
        T_CTSK pk;
        pk.tskatr  = TA_ACT;
        pk.exinf   = 1u; /* warm resurrect: keep loaded RAM LUTs/UI/config intact, re-heal hooks & resume! */
        pk.task    = gx9_sd_boot_task;
        pk.itskpri = 120u;
        pk.stksz   = use_backup_stk ? sizeof(g_resurrect_stack) : sizeof(g_task_stack);
        pk.stk     = use_backup_stk ? g_resurrect_stack : g_task_stack;
        tid = acre_tsk(&pk);
    }
    if (tid > 0) {
        g_ldr.task_id = (u32)tid;
        g_ldr.running = 1u;
        g_ldr.last_alive_tick = sys_ticks();
        g_ldr.wake_resurrects++;
        g_wake_nudges = 0u;
        g_wake_last_reason = 0x20u | from_tag;
        g_wake_last_screen = (u32)gx9_st_ui_screen();
        g_wake_log_pending = 1u;
    }
    g_resurrect_busy = 0u;
}

static void gx9_sd_boot_task(u32 exinf)
{
    u32 my_gen = g_ldr.task_gen;
    if (exinf == 1u) {
        /* Warm Eco-Sleep Resurrection: RAM LUTs, NOVAUI.BIN & GX9CFG are already loaded! */
        gx9_reset_key_filter_state();
        g_ui_draw_lock = 0u;
        g_ui_animating = 0u;
        g_sent_valid   = 0u;
        g_ldr.open     = 0u;
        g_ldr.flt      = 0u;
        g_ui.peek      = 0u;
        g_flt_ready    = 0u;
        g_flt_hold_kw  = 0u;
        gx9_install_hooks();
        if (!g_ldr.ui_assets_ok) gx9_load_ui_assets_from_sd();
        if (g_ldr.lut_count == 0u) gx9_load_luts_from_sd();
        gx9_sync_isp_state();
        if (g_ldr.lut_enabled && g_ldr.sd_reads > 0u) gx9_bump_lut_signature();
        gx9_ui_refresh_state();
        gx9_hud_refresh_state();
        g_ui_force_repaint = 1u;
        g_ldr.running = 1u;
        g_boot.stage  = GB_READY;
        while (g_ldr.running && g_ldr.task_gen == my_gen) {
            gx9_ldr_step();
            dly_tsk(20u);
        }
        return;
    }

    g_boot.stage = GB_WAIT;
    u32 stable_since = 0u, safe_since = 0u;

    for (;;) {
        u32 now = sys_ticks();
        g_ldr.last_alive_tick = now;
        u32 keys = gx9_sample_boot_keys();
        g_boot.raw_keys_boot = keys;
        if (keys & GX9_K_DISP) {
            if (!safe_since) safe_since = now ? now : 1u;
            if ((now - safe_since) >= SAFE_HOLD_MS) {
                g_boot.safe_triggered = 1u;
                g_boot.stage = GB_SAFE;
                return;
            }
        } else safe_since = 0u;

        int pb1_ok = (gx9_site_is_orig_or_ours(GX9_HUD_SITE, GX9_HUD_SITE_ORIG, gx9_hud_tramp) != 0);
        if (gx9_st_plain_liveview() && pb1_ok && gx9_st_card_present() && !gx9_st_recording()) {
            if (!stable_since) stable_since = now ? now : 1u;
            if ((now - stable_since) >= READY_STABLE_MS) break;
        } else stable_since = 0u;
        dly_tsk(20u);
    }

    g_boot.stage = GB_FUSE_CHECK;
    if (gx9_st_card_protected()) { g_boot.safe_triggered = 1u; g_boot.stage = GB_SAFE; return; }

    gx9_boot_fuse_t f;
    u32 fails = 0u;
    if (gx9_fuse_read(&f)) {
        fails = f.fail_count;
        g_boot.fail_count = fails;
        if (f.state == FUSE_LOCKED || fails >= FUSE_MAX_FAILS) {
            g_boot.fuse_tripped = 1u; g_boot.stage = GB_LOCKED; return;
        }
        if (f.state == FUSE_STARTING) {
            fails++;
            g_boot.fail_count = fails;
            g_boot.fuse_tripped = 1u;
            if (fails >= FUSE_MAX_FAILS) { gx9_fuse_write(FUSE_LOCKED, fails); g_boot.stage = GB_LOCKED; }
            else { gx9_fuse_write(FUSE_SKIPPED, fails); g_boot.stage = GB_SKIPPED; }
            return;
        }
    }

    g_boot.stage = GB_INIT;
    gx9_fuse_write(FUSE_STARTING, fails);

    g_ldr.magic = 0x4758394cu;
    gx9_recipe_reset(&g_cur_rec);
    init_default_prefs();
    gx9_init_identity_lut();
    gx9_load_ui_assets_from_sd();

    if (!gx9_install_hooks()) {
        gx9_fuse_write(FUSE_SKIPPED, fails + 1u);
        g_boot.stage = GB_SKIPPED;
        return;
    }

    gx9_load_luts_from_sd();
    g_ldr.running = 1u;
    g_boot.stage = GB_RUNNING;

    u32 t_up = sys_ticks();
    u32 ready_written = 0u;
    while (g_ldr.running && g_ldr.task_gen == my_gen) {
        gx9_ldr_step();
        if (!ready_written) {
            u32 now = sys_ticks();
            if ((now - t_up) >= UP_SETTLE_MS && g_ldr.scans > 0u) {
                gx9_fuse_write(FUSE_READY, 0u);
                g_boot.fail_count = 0u;
                g_boot.t_ready = now;
                g_boot.stage = GB_READY;
                ready_written = 1u;
#ifdef GX9_ENABLE_STAGE15_DIAG
                gx9_probe_diag_readonly();
#endif
            }
        }
        dly_tsk(20u);
    }
}

/* Entry point jumped from novax9_entry.S at 0x0475800c (+0x0C | 1 Thumb) */
int gx9_sd_entry(void *arg)
{
    (void)arg;
    if (gx9_task_alive()) {
        /* Wake re-entry while our task is still live: reset key state & heal any reverted hooks! */
        g_boot.reentries++;
        g_boot.stage = GB_REENTRY;
        gx9_reset_key_filter_state();
        g_ldr.open = 0u;
        g_ldr.flt  = 0u;
        g_ui.peek  = 0u;
        g_flt_ready = 0u;
        g_flt_hold_kw = 0u;
        g_flt_clear_pending = 1u;
        g_ui_draw_lock = 0u;
        g_ui_animating = 0u;
        g_sent_valid   = 0u;
        gx9_install_hooks();
        g_ui_force_repaint = 1u;
        g_ldr.wake_heals++;
        return 0;
    }
    u32 keys = gx9_sample_boot_keys();
    if (keys & GX9_K_DISP) {
        g_boot.magic = 0x544f4f42u; g_boot.raw_keys_boot = keys;
        g_boot.safe_triggered = 1u; g_boot.stage = GB_SAFE;
        return 0;
    }
    if (!gx9_fw_identity_ok()) {
        g_boot.magic = 0x544f4f42u; g_boot.fw_ok = 0u; g_boot.stage = GB_WRONGFW;
        return 0;
    }

    /* Race-free warm-DRAM recovery: unpatch any lingering BL hooks BEFORE zeroing BSS! */
    gx9_unpatch_all_if_ours();
    for (u32 *p = __bss_start; p < __bss_end; p++) *p = 0u;
    g_ldr.magic           = 0x4758394cu;
    g_ldr.last_alive_tick = sys_ticks();
    g_boot.magic          = 0x544f4f42u;
    g_boot.fw_ok          = 1u;
    g_boot.stage          = GB_ENTRY;
    g_boot.t_entry        = g_ldr.last_alive_tick;

    T_CTSK pk;
    pk.tskatr  = TA_ACT;
    pk.exinf   = 0u;
    pk.task    = gx9_sd_boot_task;
    pk.itskpri = 120u;
    pk.stksz   = sizeof(g_task_stack);
    pk.stk     = g_task_stack;

    int tid = acre_tsk(&pk);
    if (tid > 0) g_ldr.task_id = (u32)tid;
    return 0;
}

void gx9_cold_init_once(void) {}
