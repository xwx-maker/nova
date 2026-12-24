#include <assert.h>
/* Host PC Simulator for NOVAX9-Port v8.2 Chinese Studio UI + Signed Venus Engine Direct-Out JPEG Watermark
 * Renders ALL 8 Chinese pages (放大 & 标准), 8 themes, Pure White Curve, 4x3 Split Shelf & Uncropped Gallery JPEG!
 */
#define GX9_HOST_TEST 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gx9_ui.h"
#include "../src/gx9_grade.h"
#include "../src/gx9_isp.h"
#include "../src/gx9_cube.h"
#include "../src/gx9_hud.h"
#include "../src/gx9_grain.h"
#include "../src/gx9_post.h"

void *fw_fopen(const char *p, const char *m) { return fopen(p, m); }
int   fw_fclose(void *fp) { return fclose((FILE *)fp); }
u32   fw_fread(void *b, u32 n, void *fp) { return (u32)fread(b, 1, n, (FILE *)fp); }
u32   fw_fwrite(const void *b, u32 n, void *fp) { return (u32)fwrite(b, 1, n, (FILE *)fp); }
int   fw_fsize(void *fp) { long c = ftell((FILE *)fp); fseek((FILE *)fp, 0, SEEK_END); long s = ftell((FILE *)fp); fseek((FILE *)fp, c, SEEK_SET); return (int)s; }

#include "../src/gx9_isp.c"
#include "../src/gx9_cube.c"
#include "../src/gx9_hud.c"
#include "../src/gx9_grain.c"
#include "../src/gx9_grade.c"
#include "../src/gx9_post.c"
#include "../src/gx9_ui.c"

static void save_ppm_rgba(const char *path, const u32 *fb, u32 w, u32 h, const u32 *bg_live)
{
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (u32 i = 0; i < w * h; i++) {
        u32 p = fb[i];
        u32 a = p & 0xffu;
        u32 r = (p >> 24) & 0xffu, g = (p >> 16) & 0xffu, b = (p >> 8) & 0xffu;
        if (bg_live && a < 255u) {
            u32 bg = bg_live[i];
            u32 inv = 255u - a;
            r = (r * a + ((bg >> 24) & 0xffu) * inv + 127u) / 255u;
            g = (g * a + ((bg >> 16) & 0xffu) * inv + 127u) / 255u;
            b = (b * a + ((bg >>  8) & 0xffu) * inv + 127u) / 255u;
        }
        u8 rgb[3] = { (u8)r, (u8)g, (u8)b };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void make_scenic_bg(u32 *bg, u32 w, u32 h)
{
    int horizon = (int)(h * 66 / 100);
    int sun_x   = (int)(w * 28 / 100);
    int sun_y   = (int)(h * 60 / 100);
    for (u32 y = 0; y < h; y++) {
        for (u32 x = 0; x < w; x++) {
            int ry = (int)y, rx = (int)x;
            int r, g, b;
            if (ry < horizon) {
                int t = (ry * 255) / horizon;
                r = 38 + (t * 204) / 255;
                g = 72 + (t * 114) / 255;
                b = 144 - (t * 62) / 255;
                int dx = rx - sun_x, dy = ry - sun_y;
                int d2 = dx * dx + dy * dy;
                int rad2 = (int)(w * w) / 48;
                if (d2 < rad2) {
                    int glow = ((rad2 - d2) * 140) / rad2;
                    r = clamp255(r + glow);
                    g = clamp255(g + glow * 78 / 100);
                    b = clamp255(b + glow * 28 / 100);
                }
                int p1 = rx - (int)(w * 15 / 100); if (p1 < 0) p1 = -p1;
                int m1 = (int)(h * 9 / 100) - (p1 * (int)(h * 9 / 100)) / (int)(w * 22 / 100);
                int p2 = rx - (int)(w * 42 / 100); if (p2 < 0) p2 = -p2;
                int m2 = (int)(h * 7 / 100) - (p2 * (int)(h * 7 / 100)) / (int)(w * 20 / 100);
                int p3 = rx - (int)(w * 78 / 100); if (p3 < 0) p3 = -p3;
                int m3 = (int)(h * 11 / 100) - (p3 * (int)(h * 11 / 100)) / (int)(w * 28 / 100);
                int mh = 4;
                if (m1 > mh) mh = m1;
                if (m2 > mh) mh = m2;
                if (m3 > mh) mh = m3;
                if (ry >= horizon - mh) { r = 42; g = 46; b = 64; }
            } else {
                int t = ((ry - horizon) * 255) / (int)(h - (u32)horizon);
                r = 88 - (t * 52) / 255;
                g = 76 - (t * 42) / 255;
                b = 88 - (t * 36) / 255;
                int dx = rx - sun_x; if (dx < 0) dx = -dx;
                int band = (int)(w / 32) + ((ry - horizon) / 3);
                if (dx < band && (((ry / 2) + (rx / 11)) % 5 < 2)) {
                    int boost = ((band - dx) * 160) / (band + 1);
                    r = clamp255(r + boost);
                    g = clamp255(g + boost * 72 / 100);
                    b = clamp255(b + boost * 22 / 100);
                }
            }
            bg[y * w + x] = RGBA(r, g, b, 255);
        }
    }
}

static void render_full(const gx9_ui_state_t *st, const char *out_ppm, const u32 *bg_live)
{
    static u32 fb[UI_SCR_W * UI_SCR_H];
    static u32 band[UI_SCR_W * UI_BAND_H];
    for (u32 b = 0; b < UI_BANDS; b++) {
        gx9_ui_render_band(st, b * UI_BAND_H, band);
        memcpy(fb + b * UI_BAND_H * UI_SCR_W, band, sizeof(band));
    }
    save_ppm_rgba(out_ppm, fb, UI_SCR_W, UI_SCR_H, bg_live);
}

/* Simulate EXACT real DC-GX9 2-Band NV16 (fmt=0) SIGNED [Cb, Cr] pipeline (Band 0=top 50%, Band 1=bot 50%)!
 * Includes 4-corner frame tick markers so 0.00% crop is visually indisputable, plus EXIF viewer rotation for Portrait! */
static void sim_jpeg_photo_orient(const char *out_ppm, const gx9_wm_cfg_t *wm, int vig, const char *film, u32 orient)
{
    u32 w = 1200, h = 900, bh = 450; /* Exact 2-band split like GX9 5184x3888 (1944+1944)! */
    u32 *rgb_bg = malloc(w * h * 4);
    u8  *src_y  = malloc(w * h);
    u8  *src_c  = malloc(w * h);
    u8  *y_buf  = malloc(w * h);
    u8  *c_buf  = malloc(w * h);
    make_scenic_bg(rgb_bg, w, h);

    /* Subtle bright golden corner registration L-ticks right along the exact photo perimeter (0% crop proof!) */
    for (u32 i = 4u; i < 44u; i++) {
        for (u32 t = 4u; t < 8u; t++) {
            u32 col = RGBA(255, 224, 96, 255);
            rgb_bg[t * w + i]                 = col; rgb_bg[i * w + t]                 = col; /* TL */
            rgb_bg[t * w + (w - 1u - i)]      = col; rgb_bg[i * w + (w - 1u - t)]      = col; /* TR */
            rgb_bg[(h - 1u - t) * w + i]      = col; rgb_bg[(h - 1u - i) * w + t]      = col; /* BL */
            rgb_bg[(h - 1u - t) * w + (w - 1u - i)] = col; rgb_bg[(h - 1u - i) * w + (w - 1u - t)] = col; /* BR */
        }
    }

    /* RGB -> Real Venus Engine SIGNED int8_t [Cb, Cr] NV16 (fmt=0, 0 = neutral!) */
    for (u32 y = 0; y < h; y++) {
        for (u32 x = 0; x < w; x++) {
            u32 p = rgb_bg[y * w + x];
            int r = (int)((p >> 24) & 0xffu), g = (int)((p >> 16) & 0xffu), b = (int)((p >> 8) & 0xffu);
            src_y[y * w + x] = (u8)clamp255((77 * r + 150 * g + 29 * b + 128) >> 8);
            if ((x & 1u) == 0u) {
                int cb_s = (-43 * r - 85 * g + 128 * b + 128) >> 8;
                int cr_s = (128 * r - 107 * g - 21 * b + 128) >> 8;
                src_c[y * w + x + 0] = (u8)clamp_i8(cb_s);
                src_c[y * w + x + 1] = (u8)clamp_i8(cr_s);
            }
        }
    }
    memcpy(y_buf, src_y, w * h);
    memcpy(c_buf, src_c, w * h);

    gx9_gallery_geom_t geom;
    gx9_post_calc_gallery_orient(w, h, wm, 0, 0, orient, &geom);

    for (u32 by = 0; by < h; by += bh) {
        u32 sh = (h - by < bh) ? (h - by) : bh;
        int did_g = 0;
        if (geom.active) {
            if (orient == WM_ORIENT_LANDSCAPE && by == 0u) {
                did_g = gx9_post_render_gallery_band(src_y, src_c, w, 0u, h,
                                                     y_buf, c_buf, 0,
                                                     w, sh, w, 0u, h, wm, &geom);
            } else {
                did_g = gx9_post_render_gallery_band(src_y + by * w, src_c + by * w, w, by, sh,
                                                     y_buf + by * w, c_buf + by * w, 0,
                                                     w, sh, w, by, h, wm, &geom);
            }
        }
        if (did_g) {
            u32 y0 = (by < geom.pad_t) ? geom.pad_t : by;
            u32 y1 = (by + sh > geom.pad_t + geom.inner_h) ? (geom.pad_t + geom.inner_h) : (by + sh);
            if (y0 < y1) {
                u8 *sub_y = y_buf + y0 * w + geom.pad_x;
                u8 *sub_c = c_buf + y0 * w + (geom.pad_x & ~1u);
                gx9_grain_apply_band(sub_y, sub_y, geom.inner_w, y1 - y0, w, GX9_GRAIN_S_LOW, 2, 0x20261214u ^ by);
                if (vig != 0) gx9_post_apply_vignette_yuv(sub_y, sub_c, 0, geom.inner_w, y1 - y0, w, y0 - geom.pad_t, geom.inner_h, vig);
            }
        } else {
            gx9_grain_apply_band(y_buf + by * w, y_buf + by * w, w, sh, w, GX9_GRAIN_S_LOW, 2, 0x20261214u ^ by);
            if (vig != 0) gx9_post_apply_vignette_yuv(y_buf + by * w, c_buf + by * w, 0, w, sh, w, by, h, vig);
        }
        gx9_live_exif_t sim_ex = { 597, 1366, 640u, 2000u, 1u, 1u, 1u, 1u }; /* f/2.2 1/40s ISO 640 20mm */
        gx9_post_apply_watermark_orient(y_buf + by * w, c_buf + by * w, 0, w, sh, w, by, h,
                                        wm, did_g ? &geom : 0, film, "'26 12 14", &sim_ex, orient);
    }

    /* Decode sensor NV16 -> RGB, applying viewer EXIF rotation for Portrait CW (90° CW) / CCW (90° CCW) */
    u32 out_w = (orient == WM_ORIENT_LANDSCAPE) ? w : h;
    u32 out_h = (orient == WM_ORIENT_LANDSCAPE) ? h : w;
    FILE *f = fopen(out_ppm, "wb");
    fprintf(f, "P6\n%u %u\n255\n", out_w, out_h);
    for (u32 vy = 0; vy < out_h; vy++) {
        for (u32 vx = 0; vx < out_w; vx++) {
            u32 sx, sy;
            if (orient == WM_ORIENT_PORTRAIT_CW) {
                /* EXIF-6 (90° CW): viewer (vx, vy) <- sensor (vy, h - 1 - vx) */
                sx = vy;
                sy = h - 1u - vx;
            } else if (orient == WM_ORIENT_PORTRAIT_CCW) {
                /* EXIF-8 (90° CCW): viewer (vx, vy) <- sensor (w - 1 - vy, vx) */
                sx = w - 1u - vy;
                sy = vx;
            } else {
                sx = vx;
                sy = vy;
            }
            int yv  = (int)y_buf[sy * w + sx];
            int cbv = (int)(i8)c_buf[sy * w + (sx & ~1u) + 0];
            int crv = (int)(i8)c_buf[sy * w + (sx & ~1u) + 1];
            u8 rgb[3] = {
                (u8)clamp255(yv + ((359 * crv + 128) >> 8)),
                (u8)clamp255(yv - ((88 * cbv + 183 * crv + 128) >> 8)),
                (u8)clamp255(yv + ((454 * cbv + 128) >> 8))
            };
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
    free(rgb_bg); free(src_y); free(src_c); free(y_buf); free(c_buf);
}

static void render_hud_preview(const char *out_ppm, const u32 *bg_live, const gx9_hud_state_t *hst)
{
    static u32 hud_fb[UI_SCR_W * UI_SCR_H];
    gx9_hud_render_full(hst, hud_fb);
    save_ppm_rgba(out_ppm, hud_fb, UI_SCR_W, UI_SCR_H, bg_live);
}

static int load_nlut_record(const char *nlut_path, u32 rec_idx, u32 out_nodes[729])
{
    FILE *f = fopen(nlut_path, "rb");
    if (!f) return 0;
    if (fseek(f, (long)(8u + rec_idx * 2212u + 24u), SEEK_SET) != 0) { fclose(f); return 0; }
    u8 raw[2187];
    if (fread(raw, 1, 2187, f) != 2187) { fclose(f); return 0; }
    fclose(f);
    gx9_cube_pack_hw(out_nodes, raw);
    return 1;
}

int main(int argc, char **argv)
{
    const char *ui_path   = (argc > 1) ? argv[1] : "out/NOVAUI.BIN";
    const char *nlut_path = (argc > 2) ? argv[2] : "/Volumes/LUMIX/NOVALUTS.BIN";
    FILE *f = fopen(ui_path, "rb");
    if (!f) { fprintf(stderr, "Cannot open %s\n", ui_path); return 1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    u8 *blob = malloc((size_t)sz);
    fread(blob, 1, (size_t)sz, f);
    fclose(f);
    if (!gx9_ui_init_assets(blob, (u32)sz)) { fprintf(stderr, "Invalid NOVAUI.BIN v4!\n"); return 1; }
    gx9_post_set_aa_font(gx9_ui_get_font_wm());
    gx9_post_set_m43_mask(gx9_ui_get_m43_mask());
    gx9_hud_set_fonts(gx9_ui_get_font_v2(0u), gx9_ui_get_font_v2(1u), gx9_ui_get_font_wm());
    printf("  [INFO] Loaded NOVAUI.BIN v4: font_wm=%s, m43_mask=%s\n",
           gx9_ui_get_font_wm() ? "YES (Futura-Medium)" : "NO",
           gx9_ui_get_m43_mask() ? "YES (96x56 M43)" : "NO");

    static const u8 grp_order[8] = { 0, 4, 1, 2, 5, 6, 3, 7 };
    u32 raw_nodes[729], graded[729];
    u8 id_y[729], id_cb[729], id_cr[729], dq[729];
    u32 idx = 0;
    for (u32 d = 0; d < 8; d++) {
        u32 pb = d & 1, pc = (d >> 1) & 1, pa = (d >> 2) & 1;
        for (u32 g = 0; g < 8; g++) {
            u32 want = grp_order[g];
            for (u32 i = pa; i < 9; i += 2)
                for (u32 k = pc; k < 9; k += 2)
                    for (u32 j = pb; j < 9; j += 2) {
                        u32 m = ((i == 8) << 2) | ((j == 8) << 1) | (k == 8);
                        if (m != want) continue;
                        id_y[idx]  = (u8)((i * 63 + 4) / 8);
                        id_cb[idx] = (u8)((k * 63 + 4) / 8);
                        id_cr[idx] = (u8)((j * 63 + 4) / 8);
                        dq[idx]    = (u8)((i + 2 * j + 3 * k) & 3);
                        raw_nodes[idx] = (u32)id_y[idx] | ((u32)id_cr[idx] << 16) | ((u32)id_cb[idx] << 22);
                        idx++;
                    }
        }
    }

    static u32 live_bg[UI_SCR_W * UI_SCR_H];
    make_scenic_bg(live_bg, UI_SCR_W, UI_SCR_H);

    gx9_ui_state_t st;
    memset(&st, 0, sizeof(st));
    gx9_recipe_reset(&st.rec);
    st.rec.strength    = 85;
    st.rec.exposure    = +2;
    st.rec.contrast    = +4;
    st.rec.shadows     = +3;
    st.rec.highlights  = -3;
    st.rec.blacks      = +2;
    st.rec.whites      = +1;
    st.rec.saturation  = +3;
    st.rec.warmth      = +3;
    st.rec.tint        = -1;
    st.rec.vignette    = -4;
    st.rec.tone_preset = 1;
    st.rec.grain_level = 2;
    st.rec.hsl_h[0]    = +3;
    st.rec.hsl_s[0]    = +4;
    st.rec.hsl_s[3]    = -3;
    st.rec.hsl_h[5]    = -2;

    st.prefs.theme       = UI_THEME_GOLD;
    st.prefs.ui_scale    = UI_SCALE_XL; /* Preview NEW 超大 (XL 30pt!) */
    st.prefs.nav_mode    = UI_NAV_FULL;
    st.prefs.lv_badge_on = 1;
    st.prefs.anim_on     = 1;

    st.wm.enabled = 1;
    st.wm.style   = WM_STYLE_WHITE_BAR;
    st.wm.pos     = WM_POS_BR;
    st.wm.content = WM_CONTENT_GX9_FILM;
    st.wm.size    = WM_SIZE_MEDIUM;
    st.wm.ap_idx  = WM_EXIF_AUTO;
    st.wm.tv_idx  = WM_EXIF_AUTO;
    st.wm.iso_idx = WM_EXIF_AUTO;
    st.live_exif.av_apex256 = 597;   /* f/2.2 */
    st.live_exif.tv_apex256 = 1366;  /* 1/40s */
    st.live_exif.iso        = 640u;  /* ISO 640 */
    st.live_exif.fl100      = 2000u; /* 20mm */
    st.live_exif.av_ok      = 1u;
    st.live_exif.tv_ok      = 1u;
    st.live_exif.iso_ok     = 1u;
    st.live_exif.fl_ok      = 1u;

    st.lut_enabled = 1;
    st.cat_name_en = "FUJI X-TRANS";
    st.cat_name_cn = "富士胶片";
    st.cat_color   = RGBA(56, 193, 114, 255);
    st.film_name   = "Classic Chrome";
    st.cur_can_id  = gx9_ui_pick_canister(st.cat_name_en, st.film_name, 0);
    st.pos_in_cat  = 1;
    st.total_in_cat = 10;
    st.is_fav      = 1;
    st.film_wb_ab  = +2;
    st.film_wb_gm  = 0;
    st.cube_count  = 4;
    st.total_luts  = 60;
    st.wm_shots    = 18;
    st.key_ok = 1; st.hud_ok = 1; st.isp_ok = 1; st.grain_ok = 12; st.assets_ok = 1; st.touch_ok = 0;
    st.ram_free_kb = 32;
    st.cfg_saved_flash = 30;
    strcpy(st.clock_str, "18:55");
    strcpy(st.date_str, "'26 12 13");

    const char *tabs[9] = { "★ 收藏", "富士胶片", "彩色负片", "电影胶片", "彩色反转", "黑白胶片", "拍立得", "创意风格", "我的 LUT" };
    const u32   tids[9] = { 0xffu, 0u, 1u, 2u, 3u, 4u, 5u, 6u, 0xfeu };
    const u16   tcnt[9] = { 4, 10, 12, 8, 8, 6, 6, 6, 0 };
    for (int i = 0; i < 9; i++) { st.tab_names[i] = tabs[i]; st.tab_ids[i] = tids[i]; st.tab_counts[i] = tcnt[i]; }
    st.tab_count = 9;
    st.active_cat = 0;

    static const struct { const char *name; u8 fav; } shelf10[10] = {
        { "Classic Chrome", 1 }, { "Classic Neg",   1 }, { "Eterna",        1 }, { "Velvia",       0 },
        { "Provia",         0 }, { "Astia",         0 }, { "ProNeg Hi",     0 }, { "ProNeg Std",   0 },
        { "Fuji Pro 400H",  1 }, { "Fuji Reala 100",0 },
    };
    for (u32 i = 0u; i < 10u; i++) {
        st.shelf_tiles[i].name      = shelf10[i].name;
        st.shelf_tiles[i].slot      = (u16)i;
        st.shelf_tiles[i].can_id    = (u8)gx9_ui_pick_canister("FUJI X-TRANS", shelf10[i].name, 0);
        st.shelf_tiles[i].is_fav    = shelf10[i].fav;
        st.shelf_tiles[i].is_active = (i == 0u) ? 1u : 0u;
    }
    st.shelf_tile_count  = 10u;
    st.shelf_page        = 0u;
    st.shelf_pages       = 1u;
    st.shelf_sel_in_page = 0u;
    st.shelf_focus_cat   = 0u;
    st.prefs.ui_scale    = UI_SCALE_LARGE;
    st.prefs.lang        = UI_LANG_CN;

    /* Load REAL Classic Chrome 9x9x9 3D LUT from NOVALUTS.BIN (rec 276) so tone curve is 100% authentic! */
    int loaded_real = load_nlut_record(nlut_path, 276u, raw_nodes);
    printf("  [INFO] Loaded real Classic Chrome LUT from %s: %s\n", nlut_path, loaded_real ? "YES" : "fallback identity");

    /* Strong HSL adjustments for v9.0 Broadcast Vectorscope + live 24-ColorChecker visual proof! */
    st.rec.hsl_h[0] = +7; st.rec.hsl_s[0] = +8; st.rec.hsl_l[0] = +3;
    st.rec.hsl_h[3] = -5; st.rec.hsl_s[3] = -6;
    st.rec.hsl_h[5] = +6; st.rec.hsl_s[5] = +7;

    gx9_grade_build_hw_lut(raw_nodes, id_y, id_cb, id_cr, dq, &st.rec, 1, graded);
    gx9_eval_vectorscope_live(raw_nodes, &st.rec, st.rec.warmth + st.film_wb_ab, st.rec.tint + st.film_wb_gm, st.vscope);
    gx9_eval_colorchecker_live(raw_nodes, &st.rec, st.cc24);
    gx9_eval_lut_curve(raw_nodes, st.raw_curve_q14);
    gx9_eval_lut_curve(graded,    st.lut_curve_q14);
    st.curve_valid = 1u;

    /* Verify touch hit-test on ALL v11.0 elements (9-row Display + Minimal HUD + clean 5-row Tools)! */
    gx9_ui_hit_t hit;
    st.page = UI_PAGE_SHELF;
    if (!gx9_ui_hit_test(&st, 80, 70, &hit) || hit.kind != UI_HIT_SHELF_TAB || hit.param != 0u) { fprintf(stderr, "Touch FAIL: left shelf fav tab 0\n"); return 2; }
    if (!gx9_ui_hit_test(&st, 300, 100, &hit) || hit.kind != UI_HIT_SHELF_TILE || hit.param != 0u) { fprintf(stderr, "Touch FAIL: 4x3 tile 0\n"); return 2; }
    st.page = UI_PAGE_INTERFACE;
    if (!gx9_ui_hit_test(&st, 450, 70, &hit) || hit.kind != UI_HIT_ROW || hit.param != 0u) { fprintf(stderr, "Touch FAIL: Display row 0 Language\n"); return 2; }
    if (!gx9_ui_hit_test(&st, 450, 54 + 3 * 64 + 20, &hit) || hit.kind != UI_HIT_ROW || hit.param != 3u) { fprintf(stderr, "Touch FAIL: Display row 3 Minimal HUD\n"); return 2; }
    for(unsigned j=0;j<6;j++)assert(gx9_ui_hit_test(&st,790,54+j*64+24,&hit) && hit.kind==UI_HIT_ROW && hit.param==j);
    st.page = UI_PAGE_PERSONAL;
    if (!gx9_ui_hit_test(&st, 450, 54 + 2 * 98 + 20, &hit) || hit.kind != UI_HIT_ROW || hit.param != 2u) { fprintf(stderr, "Touch FAIL: Personal row 2 WM Editor\n"); return 2; }
    if (!gx9_ui_hit_test(&st, 18 + 48 + 3 * 74, 54 + 82 + 56, &hit) || hit.kind != UI_HIT_THEME_SWATCH || hit.param != 7u) { fprintf(stderr, "Touch FAIL: theme swatch 7\n"); return 2; }
    st.page = UI_PAGE_TOOLS;
    for(int j=0;j<5;j++)assert(gx9_ui_hit_test(&st,500,54+j*78+22,&hit)&&hit.kind==UI_HIT_ROW&&hit.param==j);
    st.page=UI_PAGE_ASSIST;
    for(int g=0;g<2;g++){
     st.page=g?UI_PAGE_GRID:UI_PAGE_ASSIST;
     for(int j=0;j<5;j++)assert(gx9_ui_hit_test(&st,500,54+j*78+22,&hit)&&hit.kind==UI_HIT_ROW&&hit.param==j);
    }
    st.page=UI_PAGE_HOME;
    unsigned pages[]={UI_PAGE_FINETUNE,UI_PAGE_SHELF,UI_PAGE_PERSONAL,UI_PAGE_ASSIST,UI_PAGE_ADJUST,UI_PAGE_TOOLS};
    for(int i=0;i<6;i++)assert(gx9_ui_hit_test(&st,398+i%3*182,145+i/3*196,&hit)&&hit.kind==UI_HIT_OPEN_PAGE&&hit.param==pages[i]);
    st.page=UI_PAGE_FINETUNE;st.ft_scroll=2;
    assert(gx9_ui_hit_test(&st,790,350,&hit)&&hit.param==8&&hit.kind==UI_HIT_ROW);st.ft_scroll=0;
    st.page=UI_PAGE_CAL;
    if (!gx9_ui_hit_test(&st,825,412,&hit)||hit.param!=5||hit.val_pct!=100)return 22;
    if (!gx9_ui_hit_test(&st,406,317,&hit)||hit.param!=23)return 23;
    if(cal_rgb(&st.cal,115,82,68)!=0x735244ffu)return 24;
    st.peek = 1u;
    st.peek_count = 4u;
    if (!gx9_ui_hit_test(&st, (int)PEEK_X + 60,  (int)PEEK_Y + 20, &hit) || hit.kind != UI_HIT_PEEK_CAT) { fprintf(stderr, "Touch FAIL: peek cat\n"); return 2; }
    if (!gx9_ui_hit_test(&st, (int)PEEK_X + 60,  (int)PEEK_Y + 52 + 20, &hit) || hit.kind != UI_HIT_PEEK_ITEM) { fprintf(stderr, "Touch FAIL: peek item\n"); return 2; }
    if (!gx9_ui_hit_test(&st, 400, 200, &hit) || hit.kind != UI_HIT_PEEK) { fprintf(stderr, "Touch FAIL: peek return\n"); return 2; }
    st.peek = 0u;
    printf("  [PASS] v15.1 Full-screen touch hit-test verified (Display + Personal + Tools + Vertical Peek)!\n");

    /* === Render ALL v15.0 RC2 Visual Verification Previews === */
    static u32 live_bg_clean[UI_SCR_W * UI_SCR_H];
    memcpy(live_bg_clean, live_bg, sizeof(live_bg_clean));

    /* Simulate Panasonic's 3 real native right-edge touch tabs (Color Filter / < / Fn) in live_bg at x=814..863, y=206..434
     * so we visually prove ZERO overlap when preserve_fn=1 leaves them untouched! */
    for (u32 t = 0; t < 3u; t++) {
        u32 ty0 = 208u + t * 76u, ty1 = ty0 + 68u;
        for (u32 y = ty0; y < ty1; y++) {
            for (u32 x = 814u; x < 863u; x++) {
                int edge = (y == ty0 || y == ty1 - 1u || x == 814u);
                live_bg[y * UI_SCR_W + x] = edge ? 0x606670ffu : 0x16181effu;
            }
        }
    }

    /* 1. Custom 3:2 Minimalist Hasselblad Live View HUD (A / S / M modes + Circle Badge + Underlines + Native Fn Tabs!) */
    gx9_hud_state_t hst;
    memset(&hst, 0, sizeof(hst));
    hst.lut_enabled   = 1u;
    hst.wm_enabled    = 1u;
    hst.bat_pct       = 86u;
    hst.ev_valid      = 1u;
    hst.ev_thirds     = -2; /* -0.7 EV */
    hst.show_lut_badge = 1;
    hst.mode_kind     = HUD_MODE_A;
    hst.qual_mode     = HUD_QUAL_JPG;
    hst.flash_mode    = HUD_FLASH_OFF;
    hst.meter_mode    = HUD_METER_MULTI;
    hst.is_stabilized = 1u;
    hst.preserve_fn   = 1u;
    hst.shots_left    = 1842u;
    strcpy(hst.mode_str,  "A");
    strcpy(hst.af_str,    "AFS");
    strcpy(hst.wb_str,    "AWB");
    strcpy(hst.film_name, "Classic Chrome");
    strcpy(hst.clock_str, "20:16");
    hst.exif.av_apex256 = 512;   /* F2.0 */
    hst.exif.tv_apex256 = 1792;  /* 1/125 */
    hst.exif.iso        = 500u;  /* ISO 500 */
    hst.exif.fl100      = 2000u; /* 20mm */
    hst.exif.av_ok = hst.exif.tv_ok = hst.exif.iso_ok = hst.exif.fl_ok = 1u;

    render_hud_preview("out/v14_hud_normal.ppm", live_bg, &hst);

    {
        static u32 off[864*480],on[864*480];
        gx9_hud_state_t test=hst;
        int oris[]={1,3,6,8};static u32 tile[864*16];
        for(int o=0;o<4;o++)for(int f=0;f<2;f++)for(int g=0;g<5;g++){
            test.level_ori=oris[o];test.level_valid=1;test.hud_grid=g;test.fn_drawer_open=f;
            test.roll10=90;test.pitch10=-140;gx9_hud_render_full(&test,off);
            test.roll10=-90;test.pitch10=0;gx9_hud_render_full(&test,on);
            u32 r[2][4];assert(gx9_hud_level_axis_rects(&test,r[0],r[1]));
            for(int k=0;k<2;k++){
              u32 x=r[k][0],y=r[k][1],w=r[k][2],h=r[k][3];
              assert(w*h<=864*16&&x+w<=864&&y+h<=480);
              gx9_hud_render_level_rect(&test,x,y,w,h,tile);
              for(int j=0;j<h;j++)memcpy(off+(y+j)*864+x,tile+w*j,4*w);
            }
            for(int i=0;i<864*480;i++)if(off[i]!=on[i]){
              fprintf(stderr,"axis mismatch ori=%d fn=%d grid=%d pos=%d,%d %x %x\n",oris[o],f,g,i%864,i/864,off[i],on[i]);return 66;
            }
        }
        puts("PASS 40 HUD partial/full refresh comparisons");test=hst;
        for(int fn=0;fn<=1;fn++){
            test.fn_drawer_open=fn;test.level_valid=0;test.level_ori=1;
            gx9_hud_render_full(&test,off);
            test.level_valid=1;
            for(int t=-1800;t<=1800;t+=150){
                test.roll10=t;test.pitch10=-t;
                gx9_hud_render_full(&test,on);
                int bottom=0,right=0;
                for(int i=0;i<864*480;i++) if(off[i]!=on[i]){
                    int x=i%864,y=i/864;
                    if(x>=240&&x<=624&&y>=402&&y<=437)bottom++;
                    else if(!fn&&x>=752&&x<=796&&y>=50&&y<=347)right++;
                    else assert(0);
                }
                assert(bottom>100 && (fn?right==0:right>100));
            }
        }
        /* Portrait CCW (ori=8): vertical roll bar on LCD left (x=58..98, y=68..412) + horizontal pitch bar on LCD bottom */
        test.fn_drawer_open=0; test.level_valid=0; test.level_ori=8;
        gx9_hud_render_full(&test,off);
        test.level_valid=1; test.roll10=38; test.pitch10=-25;
        gx9_hud_render_full(&test,on);
        int p8_left=0, p8_bot=0;
        for(int i=0;i<864*480;i++) if(off[i]!=on[i]){
            int x=i%864,y=i/864;
            if(x>=56&&x<=100&&y>=66&&y<=414) p8_left++;
            else if(x>=240&&x<=624&&y>=402&&y<=437) p8_bot++;
            else assert(0);
        }
        assert(p8_left>100 && p8_bot>100);
        /* Portrait CW (ori=6): horizontal pitch bar on LCD top (y=40..76) + vertical roll bar on LCD right */
        test.fn_drawer_open=0; test.level_valid=0; test.level_ori=6;
        gx9_hud_render_full(&test,off);
        test.level_valid=1; test.roll10=-38; test.pitch10=25;
        gx9_hud_render_full(&test,on);
        int p6_top=0, p6_right=0;
        for(int i=0;i<864*480;i++) if(off[i]!=on[i]){
            int x=i%864,y=i/864;
            if(x>=240&&x<=624&&y>=40&&y<=76) p6_top++;
            else if(x>=752&&x<=796&&y>=50&&y<=347) p6_right++;
            else assert(0);
        }
        assert(p6_top>100 && p6_right>100);
        puts("PASS level confines, portrait orientations (ori=6/8) and Fn drawer");
    }
    hst.level_valid=1; hst.level_ori=1;
    render_hud_preview("out/level.ppm",live_bg,&hst);
    hst.roll10=-38;hst.pitch10=23;
    render_hud_preview("out/tilt.ppm",live_bg,&hst);
    hst.level_ori=8; hst.roll10=45; hst.pitch10=-30;
    render_hud_preview("out/level_port8.ppm",live_bg,&hst);
    hst.level_ori=6; hst.roll10=-45; hst.pitch10=30;
    render_hud_preview("out/level_port6.ppm",live_bg,&hst);
    hst.level_valid=0; hst.level_ori=0;
    /* S mode: Shutter ONLY underline + AFC + RAW + 5200K + Flash AUTO + Center metering + +1.0 EV + Vignette -5 */
    hst.mode_kind = HUD_MODE_S; strcpy(hst.mode_str, "S");
    strcpy(hst.af_str, "AFC"); hst.is_mf = 0u;
    hst.qual_mode = HUD_QUAL_RAW; strcpy(hst.wb_str, "5200K");
    hst.flash_mode = HUD_FLASH_AUTO; hst.meter_mode = HUD_METER_CENTER;
    hst.ev_thirds = 3; hst.bat_pct = 62u;
    render_hud_preview("out/v12_hud_S_afc.ppm", live_bg, &hst);
    /* M mode: BOTH Shutter & Aperture underlines + MF + R+J + CLD + Flash ON + Spot metering + 16% Red Battery */
    hst.mode_kind = HUD_MODE_M; strcpy(hst.mode_str, "M");
    strcpy(hst.af_str, "MF"); hst.is_mf = 1u;
    hst.qual_mode = HUD_QUAL_RAWJ; strcpy(hst.wb_str, "CLD");
    hst.flash_mode = HUD_FLASH_ON; hst.meter_mode = HUD_METER_SPOT;
    hst.ev_thirds = 5; hst.bat_pct = 16u; hst.shots_left = 9999;
    render_hud_preview("out/v14_hud_M.ppm", live_bg, &hst);
    for(int step=-6;step<=6;step++){
        char name[48];snprintf(name,sizeof name,"out/meter_%02d.ppm",step+6);
        hst.ev_thirds=step;
        render_hud_preview(name,live_bg,&hst);
    }

    /* Expanded native Fn4..Fn8 drawer auto-yield preview (right x=708..863 untouched, histogram shifts cleanly!) */
    static u32 live_bg_fn[UI_SCR_W * UI_SCR_H];
    memcpy(live_bg_fn, live_bg, sizeof(live_bg_fn));
    for (u32 y = 0; y < UI_SCR_H; y++) {
        for (u32 x = 766; x < UI_SCR_W; x++) {
            u32 bg = live_bg_fn[y * UI_SCR_W + x];
            u32 r = (((bg >> 24) & 255u) * 90u + 48u * 165u) >> 8;
            u32 g = (((bg >> 16) & 255u) * 90u + 52u * 165u) >> 8;
            u32 b = (((bg >>  8) & 255u) * 90u + 58u * 165u) >> 8;
            live_bg_fn[y * UI_SCR_W + x] = RGBA(r, g, b, 255);
        }
        if (y >= 200 && y < 440) {
            for (u32 x = 716; x < 766; x++) {
                live_bg_fn[y * UI_SCR_W + x] = (y >= 380) ? RGBA(72, 66, 36, 255) : RGBA(58, 62, 70, 255);
            }
        }
    }
    hst.mode_kind = HUD_MODE_A; strcpy(hst.mode_str, "A");
    strcpy(hst.af_str, "AFS"); hst.is_mf = 0u;
    hst.qual_mode = HUD_QUAL_JPG; strcpy(hst.wb_str, "AWB");
    hst.flash_mode = HUD_FLASH_OFF; hst.meter_mode = HUD_METER_MULTI;
    hst.ev_thirds = -2; hst.bat_pct = 93u; hst.fn_drawer_open = 1u;
    render_hud_preview("out/v14_hud_fn_open.ppm", live_bg_fn, &hst);
    hst.fn_drawer_open = 0u;

    /* 2. Direct-Out JPEG Watermarks: Equal 3-Side Narrow Borders + +1 Larger Futura Font + 0.000% Stretch 2-Band! */
    gx9_wm_cfg_t wm_hassy = { 1, WM_STYLE_HASSY_WHITE, WM_POS_BR, WM_CONTENT_GX9_FILM, WM_SIZE_MEDIUM,
                              WM_EXIF_AUTO, WM_EXIF_AUTO, WM_EXIF_AUTO };
    gx9_wm_cfg_t wm_slim  = { 1, WM_STYLE_FUJI_WHITE,  WM_POS_BR, WM_CONTENT_GX9_FILM, WM_SIZE_MEDIUM,
                              WM_EXIF_AUTO, WM_EXIF_AUTO, WM_EXIF_AUTO };
    sim_jpeg_photo_orient("out/v11_wm_hassy_land.ppm", &wm_hassy, -6, "Classic Chrome", WM_ORIENT_LANDSCAPE);
    sim_jpeg_photo_orient("out/v11_wm_hassy_port.ppm", &wm_hassy, -6, "Classic Chrome", WM_ORIENT_PORTRAIT_CW);
    sim_jpeg_photo_orient("out/v11_wm_fuji_land.ppm",  &wm_slim,  -5, "Classic Chrome", WM_ORIENT_LANDSCAPE);
    sim_jpeg_photo_orient("out/v11_wm_fuji_port.ppm",  &wm_slim,  -5, "Classic Chrome", WM_ORIENT_PORTRAIT_CCW);

    wm_hassy.pos=WM_POS_BL;
    sim_jpeg_photo_orient("out/v15lumix.ppm",&wm_hassy,0,"",WM_ORIENT_LANDSCAPE);
    sim_jpeg_photo_orient("out/v15portrait.ppm",&wm_hassy,0,"",WM_ORIENT_PORTRAIT_CCW);
    for(int k=5;k<8;k++){
        gx9_wm_cfg_t m=wm_hassy;m.style=k;m.size=1;
        char path[64];
        for(int j=0;j<3;j++){
            snprintf(path,sizeof path,"out/mark%d-%d.ppm",k,j);
            sim_jpeg_photo_orient(path,&m,0,"",j==0?0:j==1?WM_ORIENT_PORTRAIT_CW:WM_ORIENT_PORTRAIT_CCW);
        }
    }
    wm_hassy.pos=WM_POS_BR;
    {
        static u8 raster[1200*900],reference[450*360];
        gx9_live_exif_t ex={597,1366,640,2000,1,1,1,1};
        for(int k=5;k<8;k++)for(int sz=0;sz<3;sz++)for(int j=0;j<3;j++){
            gx9_wm_cfg_t m=wm_hassy;m.style=k;m.size=sz;
            memset(raster,80,sizeof raster);
            int ori=j==0?0:j==1?WM_ORIENT_PORTRAIT_CW:WM_ORIENT_PORTRAIT_CCW;
            for(int y=0;y<900;y+=100)gx9_post_apply_watermark_orient(raster+y*1200,0,0,1200,100,1200,y,900,&m,0,"","",&ex,ori);
            int ink=0;
            for(int y=0;y<360;y++)for(int x=0;x<450;x++){
                int u=(j?450:600)-225+x,v=(j?1200:900)-360+y;
                int pos=j==0?v*1200+u:j==1?(899-u)*1200+v:u*1200+1199-v;
                if(!j)reference[y*450+x]=raster[pos];
                if(reference[y*450+x]!=raster[pos]){fprintf(stderr,"mismatch %d %d %d %d %d %d %d\n",k,sz,j,x,y,reference[y*450+x],raster[pos]);exit(1);}
                ink+=raster[pos]!=80;
            }
            assert(ink>100);
        }
        puts("PASS all 27 stamp combinations, pixel-identical after rotation");
    }
    /* Explicit 2-band (two_band_sym=1) circle & grid aspect-ratio proof (exact real-camera 20MP band split!) */
    {
        u32 cw = 1200u, ch = 900u, half = ch >> 1;
        u8 *sy = malloc(cw * ch), *sc = malloc(cw * ch);
        u8 *dy = malloc(cw * ch), *dc = malloc(cw * ch);
        for (u32 y = 0; y < ch; y++) {
            for (u32 x = 0; x < cw; x++) {
                int dx = (int)x - (int)(cw / 2u), dyy = (int)y - (int)(ch / 2u);
                int r2 = dx * dx + dyy * dyy;
                u8 luma = 58u;
                if ((x % 100u) < 2u || (y % 100u) < 2u) luma = 96u;
                if (r2 >= 245 * 245 && r2 <= 260 * 260) luma = 235u;
                if (r2 >= 145 * 145 && r2 <= 155 * 155) luma = 195u;
                if (dx == dyy || dx == -dyy || dx == dyy + 1 || dx == -dyy + 1) luma = 220u;
                sy[y * cw + x] = luma;
                sc[y * cw + x] = 0u;
            }
        }
        gx9_gallery_geom_t g2;
        gx9_post_calc_gallery_orient(cw, ch, &wm_hassy, 0, 1, WM_ORIENT_LANDSCAPE, &g2);
        gx9_live_exif_t ex2 = { 597, 1366, 800u, 2000u, 1u, 1u, 1u, 1u };
        for (u32 by = 0u; by < ch; by += half) {
            gx9_post_render_gallery_band(sy + by * cw, sc + by * cw, cw, by, half,
                                         dy + by * cw, dc + by * cw, 0u, cw, half, cw, by, ch, &wm_hassy, &g2);
            gx9_post_apply_watermark_orient(dy + by * cw, dc + by * cw, 0u, cw, half, cw, by, ch,
                                            &wm_hassy, &g2, "Classic Chrome", "'26 12 15", &ex2, WM_ORIENT_LANDSCAPE);
        }
        FILE *fp = fopen("out/v12_wm_2band_circle.ppm", "wb");
        fprintf(fp, "P6\n%u %u\n255\n", cw, ch);
        for (u32 i = 0; i < cw * ch; i++) { u8 v = dy[i]; u8 rgb[3] = {v, v, v}; fwrite(rgb, 1, 3, fp); }
        fclose(fp);
        free(sy); free(sc); free(dy); free(dc);
    }

    /* 3. UI Page: Display Settings (6 rows without UI Scale; Row 4 = HUD 水平仪) */
    st.page = UI_PAGE_INTERFACE; st.hud_level_on=1; st.iface_row = 4u; st.iface_scroll = 0u;
    st.prefs.lang = UI_LANG_CN; st.prefs.custom_hud_on = 1u;
    render_full(&st, "out/v11_ui_display_hud.ppm", NULL);

    /* 4. UI Page: Clean 5-Row Tools (LUT Mgr / Assist / Backup / Temp Off / LCD Cal) */
    st.page = UI_PAGE_TOOLS; st.tools_row = 1u;
    render_full(&st, "out/v15tools.ppm", NULL);
    gx9_ui_hit_t ch;
    assert(gx9_ui_hit_test(&st,570,391,&ch) && ch.kind==UI_HIT_ROW && ch.param==4);
    st.page=UI_PAGE_CAL;st.cal.row=3;st.cal.patch=1;
    assert(gx9_ui_hit_test(&st,400,300,&ch) && ch.kind==UI_HIT_ROW && ch.param==23);
    assert(gx9_ui_hit_test(&st,830,390,&ch) && ch.kind==UI_HIT_SLIDER && ch.param==5 && ch.val_pct==100);
    assert(!gx9_ui_hit_test(&st,815,20,&ch));
#ifdef GX9_EXPERIMENT
    st.cal.live=1;
    assert(gx9_ui_hit_test(&st,830,390,&ch) && ch.param==5);
    render_full(&st,"out/v15lcd.ppm",NULL);
    st.cal.live=0;
#endif
    st.cal.v[3]=-17;st.cal.v[4]=12;
    render_full(&st,"out/v15cal.ppm",NULL);
    st.cal.scroll=9;st.cal.row=12;
    assert(gx9_ui_hit_test(&st,830,390,&ch) && ch.param==14);
    render_full(&st,"out/v15rgb.ppm",NULL);
    st.cal.scroll=0;st.cal.row=3;
    st.cal.zoom=1;st.cal.v[3]=7;
    render_full(&st,"out/v15zoom.ppm",NULL);

    st.page = UI_PAGE_RENAME;
    st.rename.cube_idx = 0u;
    st.rename.key = 39u;
    st.rename.orig = "Leica_M9_VIVID";
    strcpy(st.rename.edit, "LEICA M9");
    assert(gx9_ui_hit_test(&st, 810, 371, &ch) && ch.kind == UI_HIT_ROW && ch.param == 39u);
    render_full(&st, "out/v15_2_rename.ppm", NULL);
    /* 5. UI Page: Watermark Editor (Equal 3-Side Narrow Frame Preview!) */
    st.page = UI_PAGE_WATERMARK; st.wm_row = 1u; st.wm_scroll = 0u;
    st.wm.style = WM_STYLE_HASSY_WHITE;
    st.wm_row=2;st.logo=1;st.lut_enabled=0;
    render_full(&st, "out/v15wm.ppm", NULL);
    st.lut_enabled=1;

    /* 6. v15.1 Left Semi-Transparent Vertical LUT Preview List over clean photo backdrop */
    {
        static u32 peek_ovl[UI_SCR_W * UI_SCR_H];
        static u32 peek_bar[PEEK_W * PEEK_H];
        memset(peek_ovl, 0, sizeof(peek_ovl));
        gx9_ui_state_t pst = st;
        pst.peek = 1u;
        pst.lut_enabled = 1u;
        pst.cat_name_en = "CUSTOM .CUBE";
        pst.pos_in_cat = 3u;
        pst.total_in_cat = 8u;
        pst.peek_count = 7u;
        pst.peek_sel_vis = 2u;
        pst.peek_names[0] = "PT400SP V3";
        pst.peek_names[1] = "5207E V3";
        pst.peek_names[2] = "5219T V2 Plady";
        pst.peek_names[3] = "CCV2-Plady";
        pst.peek_names[4] = "CNV2-Plady";
        pst.peek_names[5] = "GR3-N-V3 Plady";
        pst.peek_names[6] = "Gold200";
        pst.film_name = "5219T V2 Plady";
        pst.rec.strength = 85u;
        pst.prefs.lang = UI_LANG_CN;
        gx9_ui_render_peek_bar(&pst, peek_bar);
        for (u32 y = 0u; y < PEEK_H; y++) {
            for (u32 x = 0u; x < PEEK_W; x++) {
                peek_ovl[(PEEK_Y + y) * UI_SCR_W + (PEEK_X + x)] = peek_bar[y * PEEK_W + x];
            }
        }
        save_ppm_rgba("out/v15_1_peek_vertical.ppm", peek_ovl, UI_SCR_W, UI_SCR_H, live_bg_clean);
    }

    /* 7. v15.1 Home (Split Shelf+Personal), Fine-Tune (w/ Grain+Halation+Strength), Personal, LUT Manager */
    st.page = UI_PAGE_HOME; st.home_focus = HOME_FOCUS_SHELF; st.prefs.lang = UI_LANG_CN;
    st.cube_count = 8u; st.cube_enabled_count = 6u; st.rec.halation = 4u;
    gx9_fx.value[FX_DENSITY] = +3; gx9_fx.value[FX_HDF] = 2;
    render_full(&st, "out/v15_1_home.ppm", NULL);
    /* RC3 Home EN + CN max-width stress test (centered desc + live params, zero overflow) */
    st.prefs.lang = UI_LANG_EN;
    render_full(&st, "out/v15_3_rc3_home_en.ppm", NULL);
    {
        gx9_ui_state_t mst = st;
        i8 saved_den = gx9_fx.value[FX_DENSITY], saved_hdf = gx9_fx.value[FX_HDF], saved_dyn = gx9_fx.value[FX_DYNAMIC];
        mst.prefs.lang = UI_LANG_CN;
        mst.rec.strength = 100u; mst.rec.contrast = -9; mst.rec.grain_level = 6u; mst.rec.vignette = -9;
        gx9_fx.value[FX_DENSITY] = -9; gx9_fx.value[FX_HDF] = 9; gx9_fx.value[FX_DYNAMIC] = 1;
        render_full(&mst, "out/v15_3_rc3_home_max.ppm", NULL);
        gx9_fx.value[FX_DENSITY] = saved_den; gx9_fx.value[FX_HDF] = saved_hdf; gx9_fx.value[FX_DYNAMIC] = saved_dyn;
    }
    st.prefs.lang = UI_LANG_CN;
    st.page=UI_PAGE_GRID;st.hud_grid=1;st.grid_row=1;render_full(&st,"out/grid.ppm",NULL);st.page=UI_PAGE_ASSIST;st.hud_grid=1;st.hud_level_on=1;
    render_full(&st,"out/assist.ppm",NULL);
    st.page=UI_PAGE_TOOLS;st.tools_row=0;st.sd_free_mb=117125;st.sd_total_mb=119818;
    render_full(&st,"out/system.ppm",NULL);st.page=UI_PAGE_BIND;st.bind_map=3;render_full(&st,"out/bind.ppm",NULL);
    static u32 board[864*480],slice[CC_W*16];
    for(int y=0;y<CC_H;y+=16){
      unsigned h=CC_H-y>16?16:CC_H-y;
      gx9_ctrl_render_slice(&st,3,y,h,256,slice);
      for(int j=0;j<h;j++)memcpy(board+(CC_Y+y+j)*864+CC_X,slice+j*CC_W,CC_W*4);
    }
    save_ppm_rgba("out/cc.ppm",board,864,480,live_bg_clean);

    /* RC3 Dual-Panel preview (Long-press DISP: Left Film Preview + Right Control Center simultaneously!) */
    {
        static u32 dual_fb[UI_SCR_W * UI_SCR_H];
        static u32 pslice[PEEK_W * 16];
        memcpy(dual_fb, board, sizeof(dual_fb));
        gx9_ui_state_t pst = st;
        pst.peek = 1u; pst.cat_name_en = "FUJI X-TRANS"; pst.pos_in_cat = 2u; pst.total_in_cat = 10u;
        pst.peek_count = 7u; pst.peek_sel_vis = 1u;
        pst.peek_names[0] = "Classic Chrome"; pst.peek_names[1] = "Classic Neg";
        pst.peek_names[2] = "Eterna"; pst.peek_names[3] = "Velvia";
        pst.peek_names[4] = "Provia"; pst.peek_names[5] = "Astia"; pst.peek_names[6] = "ProNeg Hi";
        for (u32 sy = 0u; sy < PEEK_H; sy += 16u) {
            u32 sh = (PEEK_H - sy < 16u) ? (PEEK_H - sy) : 16u;
            gx9_ui_render_peek_slice_alpha(&pst, sy, sh, 256u, pslice);
            for (u32 j = 0u; j < sh; j++) memcpy(dual_fb + (PEEK_Y + sy + j) * UI_SCR_W + PEEK_X, pslice + j * PEEK_W, PEEK_W * 4u);
        }
        save_ppm_rgba("out/v15_3_rc3_dual.ppm", dual_fb, UI_SCR_W, UI_SCR_H, live_bg_clean);

        /* RC3 Mid-drag semi-transparent Left Film Preview (slide_left=110, alpha_q8=168) */
        memset(dual_fb, 0, sizeof(dual_fb));
        int px = (int)PEEK_X - 110;
        u32 soff = (px < 0) ? (u32)(-px) : 0u;
        u32 dx = (px < 0) ? 0u : (u32)px;
        u32 vw = PEEK_W - soff;
        for (u32 sy = 0u; sy < PEEK_H; sy += 16u) {
            u32 sh = (PEEK_H - sy < 16u) ? (PEEK_H - sy) : 16u;
            gx9_ui_render_peek_slice_alpha(&pst, sy, sh, 168u, pslice);
            for (u32 j = 0u; j < sh; j++) memcpy(dual_fb + (PEEK_Y + sy + j) * UI_SCR_W + dx, pslice + j * PEEK_W + soff, vw * 4u);
        }
        save_ppm_rgba("out/v15_3_rc3_drag_mid.ppm", dual_fb, UI_SCR_W, UI_SCR_H, live_bg_clean);

        /* RC3 Top-edge downward finger-following NOVA Home shade (reveal_h=240, y_slide=-240) */
        memset(dual_fb, 0, sizeof(dual_fb));
        gx9_ui_state_t hst2 = st;
        hst2.page = UI_PAGE_HOME; hst2.peek = 0u;
        u32 reveal_h = 240u;
        static u32 sband[UI_SCR_W * UI_BAND_H];
        for (u32 sy = 0u; sy < reveal_h; sy += UI_BAND_H) {
            u32 sh = (reveal_h - sy < UI_BAND_H) ? (reveal_h - sy) : UI_BAND_H;
            gx9_ui_render_rect(&hst2, 0u, sy, UI_SCR_W, sh, -(int)(UI_SCR_H - reveal_h), sband);
            memcpy(dual_fb + sy * UI_SCR_W, sband, UI_SCR_W * sh * 4u);
        }
        for (u32 x = 0u; x < UI_SCR_W; x++) {
            dual_fb[(reveal_h - 2u) * UI_SCR_W + x] = 0xf2c872ffu;
            dual_fb[(reveal_h - 1u) * UI_SCR_W + x] = 0xf2c872ffu;
        }
        save_ppm_rgba("out/v15_3_rc3_top_shade.ppm", dual_fb, UI_SCR_W, UI_SCR_H, live_bg_clean);
    }
    st.page=UI_PAGE_FINETUNE;st.ft_scroll=4;st.ft_row=8;
    render_full(&st,"out/edge.ppm",NULL);st.ft_scroll=0;
    st.page = UI_PAGE_FINETUNE; st.ft_row = 4u;
    render_full(&st, "out/v15_1_finetune.ppm", NULL);
    st.page = UI_PAGE_PERSONAL; st.personal_row = 0u;
    render_full(&st, "out/v15_1_personal.ppm", NULL);
    st.page = UI_PAGE_LUT_MGR; st.lmgr_count = 4u; st.lmgr_enabled_cnt = 3u; st.lmgr_en_mask = 0x0bu;
    st.lmgr_target_n = 17u; st.lmgr_hi_cnt = 3u;
    st.lmgr_names[0] = "5207E V3"; st.lmgr_names[1] = "5219T V2 Plady"; st.lmgr_names[2] = "CCV2-Plady"; st.lmgr_names[3] = "Gold200";
    st.lmgr_sizes[0] = 33u; st.lmgr_sizes[1] = 33u; st.lmgr_sizes[2] = 17u; st.lmgr_sizes[3] = 33u;
    assert(gx9_ui_hit_test(&st, 100, 210, &ch) && ch.kind == UI_HIT_ROW && ch.param == 103u);
    assert(gx9_ui_hit_test(&st, 100, 286, &ch) && ch.kind == UI_HIT_ROW && ch.param == 102u);
    render_full(&st, "out/v15_2_lut_mgr.ppm", NULL);

    /* Shelf My LUTs with Fn1 Rename button */
    st.page = UI_PAGE_SHELF; st.active_cat = 0xfeu; st.shelf_focus_cat = 0u;
    st.cat_name_en = "CUSTOM .CUBE"; st.film_name = "5207E V3";
    st.shelf_tile_count = 4u; st.shelf_sel_in_page = 0u;
    st.shelf_tiles[0].name = "5207E V3"; st.shelf_tiles[0].can_id = 12u;
    st.shelf_tiles[1].name = "5219T V2 Plady"; st.shelf_tiles[1].can_id = 12u;
    st.shelf_tiles[2].name = "CCV2-Plady"; st.shelf_tiles[2].can_id = 12u;
    st.shelf_tiles[3].name = "Gold200"; st.shelf_tiles[3].can_id = 12u;
    assert(gx9_ui_hit_test(&st, 100, 390, &ch) && ch.kind == UI_HIT_ROW && ch.param == 99u);
    render_full(&st, "out/v15_2_shelf_mylut.ppm", NULL);

    /* Pure-black zero-flicker LUT conversion progress screen */
    {
        static u32 cvt_fb[UI_SCR_W * UI_SCR_H];
        gx9_ui_draw_cvt_fb(cvt_fb, UI_SCR_W, UI_SCR_H, UI_SCR_W, UI_THEME_GOLD, 0, 17u, 5u, 8u, 625u);
        save_ppm_rgba("out/v15_3_cvt_progress.ppm", cvt_fb, UI_SCR_W, UI_SCR_H, NULL);
    }

    st.peek=0;
    st.page=UI_PAGE_HOME;
    if(!gx9_ui_hit_test(&st,560,342,&hit)||hit.param!=UI_PAGE_ADJUST)return 12;
    st.page=UI_PAGE_ADJUST;
    if(!gx9_ui_hit_test(&st,560,72,&hit)||hit.kind!=UI_HIT_ROW||hit.param)return 13;
    render_full(&st,"out/adjust.ppm",NULL);
    st.page=UI_PAGE_FINETUNE;
    for(int i=0;i<7;i++)if(!gx9_ui_hit_test(&st,620,70+i*46,&hit)||hit.param!=i||hit.kind!=(i<4?UI_HIT_SLIDER:UI_HIT_ROW))return 14;
    st.page=UI_PAGE_COLOR;
    for(int i=0;i<3;i++) if(!gx9_ui_hit_test(&st,152+280*i,230,&hit)||hit.param!=i)return 15;
    st.page=UI_PAGE_STUDIO;
    for(int i=0;i<2;i++) if(!gx9_ui_hit_test(&st,560,90+i*186,&hit)||hit.param!=i)return 16;
    puts("PASS v15.3 touch controls");
    render_full(&st,"out/studio.ppm",NULL);
    st.page=UI_PAGE_COLOR;
    gx9_fx.value[4]=5; gx9_fx.value[5]=-3; gx9_fx.value[8]=-4; gx9_fx.value[9]=3;
    render_full(&st,"out/wheels.ppm",NULL);
    st.page=UI_PAGE_FINETUNE;gx9_fx.value[FX_DYNAMIC]=1;gx9_fx.value[FX_CNR]=1;
    gx9_fx.value[0]=5; gx9_fx.value[1]=3; gx9_fx.value[2]=4;
    render_full(&st,"out/film.ppm",NULL);
    printf("Rendered all v15.1 simulator previews successfully!\n");
    return 0;
}
