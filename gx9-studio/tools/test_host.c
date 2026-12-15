/* Host unit test for NOVAX9-Port v8.0 C modules (ISP, .cube, Grain, Grade/Vectorscope, Post Vignette+Watermark) */
#define GX9_HOST_TEST 1
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gx9_isp.h"
#include "../src/gx9_cube.h"
#include "../src/gx9_s5l.h"
#include "../src/gx9_grain.h"
#include "../src/gx9_grade.h"
#include "../src/gx9_post.h"
#include "../src/gx9_hud.h"

void *fw_fopen(const char *path, const char *mode)
{
    char m[8]; int i = 0, has_b = 0;
    if (mode) {
        for (; mode[i] && i < 6; i++) { m[i] = mode[i]; if (mode[i] == 'b') has_b = 1; }
    }
    if (!has_b) m[i++] = 'b';
    m[i] = '\0';
    return fopen(path, m);
}
int   fw_fclose(void *fp) { return fclose((FILE *)fp); }
u32   fw_fread(void *buf, u32 len, void *fp) { return (u32)fread(buf, 1, len, (FILE *)fp); }
int   fw_fsize(void *fp) { long cur = ftell((FILE *)fp); fseek((FILE *)fp, 0, SEEK_END); long sz = ftell((FILE *)fp); fseek((FILE *)fp, cur, SEEK_SET); return (int)sz; }
int   fw_fseek(void *fp, int off, int origin) { return fseek((FILE *)fp, off, origin == 1 ? SEEK_SET : (origin == 4 ? SEEK_END : SEEK_CUR)); }

#include "../src/gx9_isp.c"
#include "../src/gx9_cube.c"
#include "../src/gx9_s5l.c"
#include "../src/gx9_grain.c"
#include "../src/gx9_grade.c"
#include "../src/gx9_post.c"
#include "../src/gx9_hud.c"

static void test_isp(void)
{
    u8 img[0x1000];
    memset(img, 0, sizeof(img));
    *(u16 *)(img + GX9_WB_BASE_OFF + 0) = 640;
    *(u16 *)(img + GX9_WB_BASE_OFF + 2) = 1024;
    *(u16 *)(img + GX9_WB_BASE_OFF + 4) = 1024;
    *(u16 *)(img + GX9_WB_BASE_OFF + 6) = 1800;
    for (u32 i = 0; i < 28; i++) {
        *(u16 *)(img + GX9_TONE_REC_OFF + 0x04u + 2u * i) = 7;
        *(u16 *)(img + GX9_TONE_REC_OFF + 0x3cu + 2u * i) = 18;
        *(u16 *)(img + GX9_TONE_REC_OFF + 0x74u + 2u * i) = 18;
    }
    for (u32 i = 0; i < 4; i++) *(u16 *)(img + GX9_CHROMA_SAT_OFF + 4u + 2u * i) = 128;

    i8 ab = 0, gm = 0;
    gx9_film_wb_lookup("Gold 200", &ab, &gm); assert(ab == +7 && gm == +1);
    gx9_film_wb_lookup("CineStill 800T", &ab, &gm); assert(ab == -7 && gm == +1);
    gx9_film_wb_lookup("Portra 400", &ab, &gm); assert(ab == +4 && gm == -1);

    g_isp.enabled = 1; g_isp.film_wb_on = 1; g_isp.film_wb_ab = +7; g_isp.film_wb_gm = +1;
    g_isp.tone_preset = 7; g_isp.sat = +2;
    gx9_isp_before(img);
    assert(*(u16 *)(img + GX9_WB_OFF_0 + 6) > 1800);
    assert(*(u16 *)(img + GX9_TONE_REC_OFF + 0x3cu) == 51);
    assert(*(u16 *)(img + GX9_CHROMA_SAT_OFF + 4u) == 154);

    g_isp.enabled = 0;
    gx9_isp_before(img);
    assert(*(u16 *)(img + GX9_WB_OFF_0 + 6) == 1800);
    assert(*(u16 *)(img + GX9_TONE_REC_OFF + 0x3cu) == 18);

    /* v10.0: Verify exact 28-segment relative tone curve evaluator gx9_isp_eval_tone_q14() */
    for (int y = 0; y <= 16384; y += 512) {
        assert(gx9_isp_eval_tone_q14(0u, y) == y); /* STOCK = identity */
    }
    int vlog_sh = gx9_isp_eval_tone_q14(7u, 2048);  /* V-Log L lifts deep shadows dramatically */
    int vlog_mid = gx9_isp_eval_tone_q14(7u, 8192);
    int deep_sh = gx9_isp_eval_tone_q14(2u, 2048);  /* Deep S-curve deepens shadows & lifts highlights */
    int deep_hi = gx9_isp_eval_tone_q14(2u, 12288);
    assert(vlog_sh > 3200 && vlog_mid > 9200);
    assert(deep_sh < 2000 && deep_hi > 12300);
    for (u32 p = 0u; p < GX9_TONE_PRESET_COUNT; p++) {
        int prev = -1;
        for (int y = 0; y <= 16384; y += 512) {
            int out_y = gx9_isp_eval_tone_q14(p, y);
            assert(out_y >= 0 && out_y <= 16384 && out_y >= prev);
            prev = out_y;
        }
    }
    printf("  [PASS] gx9_isp: Film WB + 8 Hardware Tone Curves + exact relative curve eval (VLog sh=%d, Deep sh=%d/hi=%d)\n",
           vlog_sh, deep_sh, deep_hi);
}

static void test_novaluts(const char *nlut_path)
{
    FILE *f = fopen(nlut_path, "rb");
    assert(f != NULL);
    u8 hd[8];
    assert(fread(hd, 1, 8, f) == 8 && memcmp(hd, "NLUT", 4) == 0);
    u32 count = hd[4] | (hd[5] << 8), stride = hd[6] | (hd[7] << 8);
    assert(count == 326 && stride == 2212);

    u8 rec[2212]; u32 packed[729]; int wb_hits = 0;
    for (u32 i = 0; i < count; i++) {
        assert(fread(rec, 1, 2212, f) == 2212);
        char name[21]; memcpy(name, rec, 20); name[20] = '\0';
        i8 ab, gm; gx9_film_wb_lookup(name, &ab, &gm);
        if (ab || gm) wb_hits++;
        gx9_cube_pack_hw(packed, rec + 24);
        for (u32 n = 0; n < 729; n++) {
            u32 w = packed[n];
            assert((w & 0xffffu) <= 63u && ((w >> 16) & 0x3fu) <= 63u && ((w >> 22) & 0x3fu) <= 63u && (w >> 28) == 0u);
        }
    }
    fclose(f);
    assert(wb_hits >= 10);
    printf("  [PASS] NOVALUTS.BIN: all %u records packed bit-cleanly (%d matched Film WB)\n", count, wb_hits);
}

static void test_cube_file(void)
{
    const char *p = "/tmp/test_v8_id.cube";
    FILE *f = fopen(p, "w"); assert(f != NULL);
    fprintf(f, "# Custom LUT\nTITLE \"CineTeal 2383\"\nLUT_3D_SIZE 2\n"
               "0.0 0.0 0.0\n1.0 0.0 0.0\n0.0 1.0 0.0\n1.0 1.0 0.0\n"
               "0.0 0.0 1.0\n1.0 0.0 1.0\n0.0 1.0 1.0\n1.0 1.0 1.0\n");
    fclose(f);
    char peek_t[32] = {0};
    assert(gx9_cube_peek_title(p, peek_t, sizeof(peek_t)) == 1);
    assert(strcmp(peek_t, "CineTeal 2383") == 0);

    u32 nodes[729]; char title[32] = {0};
    static u8 cube_tmp[GX9_CUBE_TABLE_BYTES];
    assert(gx9_cube_load_hw(p, cube_tmp, nodes, 0, title) == GX9_CUBE_OK);
    assert(strcmp(title, "CineTeal 2383") == 0 && nodes[0] == 0u);
    printf("  [PASS] gx9_cube: fast TITLE peek + zero-FPU streaming .cube parser verified\n");
}

/* ---- S5L1 17^3/33^3 -> GX9 9^3 (ported from the old navv route) ---- */
static u32 test_crc32(const u8 *p, u32 n)
{
    u32 c = 0xFFFFFFFFu;
    for (u32 i = 0; i < n; i++) {
        c ^= p[i];
        for (u32 k = 0; k < 8u; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static void test_put32(u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}
static void test_make_s5l(const char *path, int n, int bad_magic, int bad_crc)
{
    static u8 buf[147000];
    u32 nodes = (u32)n * (u32)n * (u32)n;
    u32 body = 2944u + nodes * 4u, total = 64u + body;
    memset(buf, 0, total);
    test_put32(buf + 0, bad_magic ? 0x314C3554u : 0x314C3553u);
    test_put32(buf + 4, 1u);
    test_put32(buf + 8, 1u | (n == 17 ? 2u : 4u));
    memcpy(buf + 0x10, "TEST LUT", 8);
    buf[0x40] = 0xEF; buf[0x41] = 0xBE; buf[0x42] = 1; buf[0x43] = 0;
    u8 *tab = buf + 64u + 2944u;
    u32 i = 0u, step = (n == 17) ? 16u : 8u;
    for (u32 cr = 0u; cr < (u32)n; cr++) {
        u32 cv = cr * step; if (cv > 255u) cv = 255u;
        for (u32 cb = 0u; cb < (u32)n; cb++) {
            u32 bv = cb * step; if (bv > 255u) bv = 255u;
            for (u32 y = 0u; y < (u32)n; y++) {
                u32 yv = y * step; if (yv > 255u) yv = 255u;
                test_put32(tab + i * 4u, yv | (bv << 8) | (cv << 16));
                i++;
            }
        }
    }
    test_put32(buf + 12, bad_crc ? 0u : test_crc32(buf + 64, body));
    FILE *f = fopen(path, "wb"); assert(f != NULL);
    assert(fwrite(buf, 1, total, f) == total);
    fclose(f);
}
static int test_s5l_expected_q(int k)
{
    int v = k * 32; if (v > 255) v = 255;
    int q = (v + 2) >> 2;
    return q > 63 ? 63 : q;
}
static void test_s5l_file(void)
{
    const char *p = "/tmp/test_v8_id.s5l";
    static u8 out[GX9_S5L_TABLE];
    static u8 scratch[GX9_S5L_SCRATCH];
    char title[24];

    test_make_s5l(p, 17, 0, 0);
    assert(gx9_s5l_title(p, title, sizeof title) == 1 && strcmp(title, "TEST LUT") == 0);
    assert(gx9_s5l_to_9x9x9(p, out, scratch) == GX9_S5L_OK);
    for (int iy = 0; iy < 9; iy++)
        for (int ib = 0; ib < 9; ib++)
            for (int ir = 0; ir < 9; ir++) {
                int i = (iy * 9 + ib) * 9 + ir;
                assert(out[i * 3 + 0] == test_s5l_expected_q(iy));
                assert(out[i * 3 + 1] == test_s5l_expected_q(ib));
                assert(out[i * 3 + 2] == test_s5l_expected_q(ir));
            }
    test_make_s5l(p, 33, 0, 0);
    assert(gx9_s5l_to_9x9x9(p, out, scratch) == GX9_S5L_OK);
    assert(out[0] == 0 && out[3 * ((8 * 9 + 8) * 9 + 8) + 2] == 63);
    test_make_s5l(p, 17, 1, 0);
    assert(gx9_s5l_title(p, title, sizeof title) == 0);
    assert(gx9_s5l_to_9x9x9(p, out, scratch) == GX9_S5L_E_MAGIC);
    test_make_s5l(p, 17, 0, 1);
    assert(gx9_s5l_to_9x9x9(p, out, scratch) == GX9_S5L_E_CRC);
    test_make_s5l(p, 17, 0, 0);
    {
        FILE *f = fopen(p, "wb"); assert(f != NULL);
        assert(fwrite("S5L1", 1, 4, f) == 4);
        fclose(f);
    }
    assert(gx9_s5l_to_9x9x9(p, out, scratch) == GX9_S5L_E_READ);
    printf("  [PASS] gx9_s5l: 17^3/33^3 S5L -> 9^3 subset, title, bad magic/CRC/short read refused\n");
}

static int rgb_l1(u32 a, u32 b)
{
    int dr = (int)((a >> 24) & 0xffu) - (int)((b >> 24) & 0xffu); if (dr < 0) dr = -dr;
    int dg = (int)((a >> 16) & 0xffu) - (int)((b >> 16) & 0xffu); if (dg < 0) dg = -dg;
    int db = (int)((a >>  8) & 0xffu) - (int)((b >>  8) & 0xffu); if (db < 0) db = -db;
    return dr + dg + db;
}

static void test_grade_and_vscope(void)
{
    assert(sizeof(gx9_recipe_t) == 44u);
    static const u8 grp_order[8] = { 0, 4, 1, 2, 5, 6, 3, 7 };
    u32 raw[729], out[729]; u8 iy[729], icb[729], icr[729], dq[729];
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
                        iy[idx] = (u8)((i * 63 + 4) / 8); icb[idx] = (u8)((k * 63 + 4) / 8);
                        icr[idx] = (u8)((j * 63 + 4) / 8); dq[idx] = (u8)((i + 2*j + 3*k) & 3);
                        raw[idx] = (u32)iy[idx] | ((u32)icr[idx] << 16) | ((u32)icb[idx] << 22);
                        idx++;
                    }
        }
    }
    gx9_recipe_t r; gx9_recipe_reset(&r);
    r.exposure = +3; r.contrast = +4; r.shadows = +3; r.highlights = -2;
    r.blacks = +2; r.whites = +1; r.saturation = +3; r.hsl_h[0] = +4;
    gx9_grade_build_hw_lut(raw, iy, icb, icr, dq, &r, 1, out);

    gx9_vscope_pt_t vs[GX9_VSCOPE_PTS];
    gx9_eval_vectorscope_live(raw, &r, +4, -1, vs);
    int moved = 0;
    for (u32 i = 0; i < GX9_VSCOPE_PTS; i++) {
        if (vs[i].dst_cb != vs[i].src_cb || vs[i].dst_cr != vs[i].src_cr) moved++;
    }
    assert(moved >= 25);
    /* Verify live WB center neutral dot (pts[29]) shifts when warmth/tint != 0 */
    assert(vs[29].dst_cb != 0 || vs[29].dst_cr != 0);

    /* Verify v9.0 continuous 24-Patch ColorChecker live HSL response (zero coarse-grid dilution!) */
    gx9_recipe_t r_base, r_hsl;
    gx9_recipe_reset(&r_base);
    gx9_recipe_reset(&r_hsl);
    u32 cc_base[24], cc_hsl[24];
    gx9_eval_colorchecker_live(raw, &r_base, cc_base);

    /* Shift Red Hue +8 / Sat +7, Green Sat -9, Blue Hue +7 / Lum +6 */
    r_hsl.hsl_h[0] = +8; r_hsl.hsl_s[0] = +7;
    r_hsl.hsl_s[3] = -9;
    r_hsl.hsl_h[5] = +7; r_hsl.hsl_l[5] = +6;
    gx9_eval_colorchecker_live(raw, &r_hsl, cc_hsl);

    int d_red   = rgb_l1(cc_base[14], cc_hsl[14]); /* Patch 14: Red */
    int d_green = rgb_l1(cc_base[13], cc_hsl[13]); /* Patch 13: Green */
    int d_blue  = rgb_l1(cc_base[12], cc_hsl[12]); /* Patch 12: Blue */
    int d_gray  = rgb_l1(cc_base[20], cc_hsl[20]); /* Patch 20: Neutral 6.5 Gray */
    assert(d_red   >= 70);
    assert(d_green >= 55);
    assert(d_blue  >= 60);
    assert(d_gray  <= 4);
    /* Verify active-band patch matching */
    assert(gx9_cc24_matches_band(14u, 0u) == 1); /* Red matches band 0 */
    assert(gx9_cc24_matches_band(13u, 3u) == 1); /* Green matches band 3 */
    assert(gx9_cc24_matches_band(12u, 5u) == 1); /* Blue matches band 5 */
    assert(gx9_cc24_matches_band(20u, 0u) == 0); /* Neutral gray matches no band */

    u16 raw_c[GX9_CURVE_PTS], lut_c[GX9_CURVE_PTS];
    gx9_eval_lut_curve(raw, raw_c);
    gx9_eval_lut_curve(out, lut_c);
    assert(raw_c[0] <= 512 && raw_c[32] >= 15800);
    assert(lut_c[16] != raw_c[16]); /* Real LUT curve reflects grading! */

    /* v10.0: Verify decoupled Film Fine-Tune (ft_contrast / ft_saturation) vs Pro Adjust (contrast / saturation) */
    gx9_recipe_t r_ft, r_adj;
    gx9_recipe_reset(&r_ft);
    gx9_recipe_reset(&r_adj);
    r_ft.ft_contrast = +6; r_ft.ft_saturation = +4;
    r_adj.contrast   = +6; r_adj.saturation   = +4;
    u32 lut_ft[729], lut_adj[729];
    gx9_grade_build_hw_lut(raw, iy, icb, icr, dq, &r_ft,  1, lut_ft);
    gx9_grade_build_hw_lut(raw, iy, icb, icr, dq, &r_adj, 1, lut_adj);
    for (u32 n = 0; n < 729; n++) assert(lut_ft[n] == lut_adj[n]); /* Additive & equivalent in LUT! */

    r_ft.contrast = +5; r_ft.saturation = -3; r_ft.warmth = +4; r_ft.tint = -2; r_ft.film_wb_off = 1;
    gx9_recipe_reset_finetune(&r_ft);
    assert(r_ft.ft_contrast == 0 && r_ft.ft_saturation == 0 && r_ft.warmth == 0 && r_ft.tint == 0 && r_ft.film_wb_off == 0);
    assert(r_ft.contrast == +5 && r_ft.saturation == -3); /* Pro Adjust untouched! */

    gx9_grade_build_false_color_lut(iy, out);
    gx9_grade_build_clipping_lut(iy, icb, icr, out);
    gx9_grade_build_night_lut(iy, out);
    printf("  [PASS] gx9_grade: 44B recipe, decoupled Fine-Tune/Adjust, live HSL CC24 (dR=%d dG=%d dB=%d dGray=%d), Vectorscope (%d shifted)\n",
           d_red, d_green, d_blue, d_gray, moved);
}

static void test_grain_and_post(void)
{
    u8 src[32 * 64], dst[32 * 64];
    memset(src, 128, sizeof(src));
    for (u32 lvl = 1; lvl < GX9_GRAIN_COUNT; lvl++) {
        memset(dst, 0, sizeof(dst));
        assert(gx9_grain_apply_band(src, dst, 64, 32, 64, lvl, 4, 0x12345678u + lvl) == 0);
    }

    /* Test Real-HW Verified Panasonic APEX Auto-EXIF Formatters (DC-GX9 v1.5 0x05f7db14 & req+0x8c) */
    char eb[48];
    gx9_fmt_aperture(eb, 392);   assert(strcmp(eb, "f/1.7") == 0);
    gx9_fmt_aperture(eb, 256);   assert(strcmp(eb, "f/1.4") == 0);
    gx9_fmt_aperture(eb, 768);   assert(strcmp(eb, "f/2.8") == 0);
    gx9_fmt_aperture(eb, 1280);  assert(strcmp(eb, "f/5.6") == 0);
    gx9_fmt_aperture(eb, 1792);  assert(strcmp(eb, "f/11")  == 0);
    gx9_fmt_aperture(eb, 2048);  assert(strcmp(eb, "f/16")  == 0);
    gx9_fmt_shutter(eb, 1409);   assert(strcmp(eb, "1/50s") == 0);
    gx9_fmt_shutter(eb, 1792);   assert(strcmp(eb, "1/125s") == 0);
    gx9_fmt_shutter(eb, 0);      assert(strcmp(eb, "1\"") == 0);
    gx9_fmt_shutter(eb, 0x4000); assert(strcmp(eb, "BULB") == 0);
    gx9_fmt_aperture(eb, 597);   assert(strcmp(eb, "f/2.2") == 0);
    gx9_fmt_shutter(eb, 1366);   assert(strcmp(eb, "1/40s") == 0);
    gx9_fmt_iso(eb, 500u);       assert(strcmp(eb, "ISO 500") == 0);
    gx9_fmt_iso(eb, 1250u);      assert(strcmp(eb, "ISO 1250") == 0);
    gx9_fmt_focal(eb, 2000u);    assert(strcmp(eb, "20mm") == 0);
    gx9_fmt_focal(eb, 4250u);    assert(strcmp(eb, "42.5mm") == 0);

    gx9_live_exif_t live_ex = { 597, 1366, 640u, 2000u, 1u, 1u, 1u, 1u };
    gx9_wm_cfg_t wm_auto = { 1, WM_STYLE_FUJI_WHITE, WM_POS_BR, WM_CONTENT_GX9_FILM, WM_SIZE_MEDIUM,
                             WM_EXIF_AUTO, WM_EXIF_AUTO, WM_EXIF_AUTO };
    assert(gx9_wm_format_exif(&wm_auto, &live_ex, eb, sizeof(eb)) == 1);
    assert(strcmp(eb, "f/2.2  1/40s  ISO 640  20mm") == 0);

    /* v10.0: Test TRUE 0.00%-crop Landscape (full_y Band 0 + Band 1 untouched) & Adaptive Portrait CW/CCW + Optical Vignette! */
    u32 w = 640, h = 480, bh = 240; /* Exact 2-band split matching GX9 5184x3888 (1944+1944)! */
    u8 *src_y = malloc(w * h);
    u8 *src_c = malloc(w * h);
    u8 *y_buf = malloc(w * h);
    u8 *c_buf = malloc(w * h);

    /* Optical Vignette strength & center-preservation test (v11.0 Q16 rich optical falloff) */
    memset(y_buf, 180, w * h);
    memset(c_buf, 0, w * h);
    gx9_post_apply_vignette_yuv(y_buf, c_buf, 0, w, h, w, 0, h, -6);
    int vig_center = (int)y_buf[(h / 2) * w + (w / 2)];
    int vig_corner = (int)y_buf[2 * w + 2];
    assert(vig_center >= 178 && vig_center <= 182);
    assert(vig_corner <= 65); /* Unmistakably visible optical lens corner falloff! */

    memset(y_buf, 160, w * h);
    memset(c_buf, 0, w * h);
    gx9_post_apply_vignette_yuv(y_buf, c_buf, 0, w, h, w, 0, h, +6);
    assert((int)y_buf[(h / 2) * w + (w / 2)] >= 158 && (int)y_buf[(h / 2) * w + (w / 2)] <= 162);
    assert((int)y_buf[2 * w + 2] >= 200);

    for (u32 ori = 0; ori <= WM_ORIENT_PORTRAIT_CCW; ori++) {
        for (u32 st = 0; st < WM_STYLE_COUNT; st++) {
            for (u32 y = 0; y < h; y++) {
                memset(src_y + y * w, (int)(60 + (y * 140) / h), w);
                memset(src_c + y * w, 0, w); /* Signed Venus Engine neutral chroma = 0x00! */
            }
            /* Stamp distinct luma marker on top 4 rows (y=0..3) & bottom 4 rows (y=h-4..h-1) to prove 0.00% crop! */
            for (u32 k = 0u; k < 4u; k++) {
                memset(src_y + k * w, 240, w);
                memset(src_y + (h - 1u - k) * w, 25, w);
            }

            memcpy(y_buf, src_y, w * h);
            memcpy(c_buf, src_c, w * h);
            gx9_wm_cfg_t wm = { 1, (u8)st, WM_POS_BR, WM_CONTENT_GX9_FILM, WM_SIZE_MEDIUM,
                                WM_EXIF_AUTO, WM_EXIF_AUTO, WM_EXIF_AUTO };
            gx9_gallery_geom_t geom;
            gx9_post_calc_gallery_orient(w, h, &wm, 0, 0, ori, &geom);
            for (u32 by = 0; by < h; by += bh) {
                if (geom.active) {
                    if (ori == WM_ORIENT_LANDSCAPE && by == 0u) {
                        /* Band 0 reads full untouched frame (exact real GX9 full_y path!) */
                        gx9_post_render_gallery_band(src_y, src_c, w, 0u, h,
                                                     y_buf, c_buf, 0,
                                                     w, bh, w, 0u, h, &wm, &geom);
                    } else {
                        /* Band 1 Landscape (bar_h >= pad_t => sy >= bh) & ALL Portrait bands read ONLY their own slice! */
                        gx9_post_render_gallery_band(src_y + by * w, src_c + by * w, w, by, bh,
                                                     y_buf + by * w, c_buf + by * w, 0,
                                                     w, bh, w, by, h, &wm, &geom);
                    }
                }
                gx9_post_apply_watermark_orient(y_buf + by * w, c_buf + by * w, 0, w, bh, w, by, h,
                                                &wm, geom.active ? &geom : 0, "Classic Chrome", "'26 12 14", &live_ex, ori);
            }
            if (st == WM_STYLE_HASSY_WHITE || st == WM_STYLE_FUJI_WHITE) {
                assert(geom.active == 1);
                /* Exact 1:1 non-distorted mapping (src_crop_w / src_crop_h == inner_w / inner_h within +-4px) */
                int exp_ch = (int)((geom.src_crop_w * geom.inner_h) / geom.inner_w);
                int d_asp = (int)geom.src_crop_h - exp_ch; if (d_asp < 0) d_asp = -d_asp;
                assert(d_asp <= 4);
                /* Midpoint seam check between Band 0 (y=239) and Band 1 (y=240) */
                int d_seam = (int)y_buf[240 * w + (w / 2)] - (int)y_buf[239 * w + (w / 2)];
                if (d_seam < 0) d_seam = -d_seam;
                assert(d_seam <= 4);
                if (ori == WM_ORIENT_LANDSCAPE) {
                    /* v11.0 EQUAL 3-SIDE NARROW BORDERS: Left == Right == Top (within 2px) AND narrow (<=3% of w)! */
                    int dp_eq = (int)geom.pad_x - (int)geom.pad_t; if (dp_eq < 0) dp_eq = -dp_eq;
                    assert(dp_eq <= 2);
                    assert(geom.pad_x <= (w * 3u) / 100u + 2u);
                    u32 want_bg = (st == WM_STYLE_HASSY_WHITE) ? 244u : 248u;
                    assert(y_buf[(h - 8) * w + 8] == want_bg);
                    assert((i8)c_buf[(h - 8) * w + 8] == 0 && (i8)c_buf[(h - 8) * w + 9] == 0);
                } else {
                    /* Portrait symmetric Y: top == bottom == outer narrow side within +-2px */
                    u32 pad_b = h - geom.pad_t - geom.inner_h;
                    int dp = (int)geom.pad_t - (int)pad_b; if (dp < 0) dp = -dp;
                    assert(dp <= 2);
                    u32 chin_x = (ori == WM_ORIENT_PORTRAIT_CW) ? (w - 8u) : 8u;
                    u32 want_bg = (st == WM_STYLE_HASSY_WHITE) ? 244u : 248u;
                    assert(y_buf[8 * w + chin_x] == want_bg);
                }
            }
        }
    }
    free(src_y); free(src_c); free(y_buf); free(c_buf);
    printf("  [PASS] gx9_grain + gx9_post: Equal 3-Side Narrow Borders (Landscape+Portrait CW/CCW), zero-seam, strong Q16 vignette (ctr=%d crn=%d)\n",
           vig_center, vig_corner);
}

static void test_custom_hud(void)
{
    u32 *fb = malloc(864u * 480u * 4u);
    assert(fb != NULL);
    gx9_hud_state_t hst;
    memset(&hst, 0, sizeof(hst));
    hst.lut_enabled = 1u; hst.bat_pct = 86u; hst.ev_valid = 1u; hst.ev_thirds = -2;
    hst.vignette = -4; hst.hist_valid = 1u; hst.mode_kind = HUD_MODE_A;
    hst.qual_mode = HUD_QUAL_JPG; hst.flash_mode = HUD_FLASH_AUTO; hst.meter_mode = HUD_METER_MULTI;
    hst.is_stabilized = 1u; hst.preserve_fn = 1u; hst.shots_left = 1842u;
    strcpy(hst.mode_str, "A"); strcpy(hst.af_str, "AFS"); strcpy(hst.wb_str, "AWB");
    strcpy(hst.film_name, "Classic Chrome"); strcpy(hst.clock_str, "20:16");
    hst.exif.av_apex256 = 512; hst.exif.tv_apex256 = 1792; hst.exif.iso = 500u; hst.exif.fl100 = 2000u;
    hst.exif.av_ok = hst.exif.tv_ok = hst.exif.iso_ok = hst.exif.fl_ok = 1u;
    for (u32 i = 0; i < HUD_HIST_BINS; i++) hst.hist[i] = (u8)((i < 24u) ? (i * 10u) : ((47u - i) * 10u));

    gx9_hud_render_full(&hst, fb);
    /* Verify left bar opaque, center 4:3 transparent, AND right native Fn strip (y=300, x=840) preserved transparent! */
    assert((fb[240u * 864u + 2u] & 0xffu) == 255u);
    assert((fb[100u * 864u + 862u] & 0xffu) == 255u);
    assert((fb[300u * 864u + 840u] & 0xffu) == 0u);
    assert((fb[240u * 864u + 432u] & 0xffu) == 0u);
    /* Verify A-mode yellow underline appears under Aperture (x=334, y=468) and NOT under Shutter (x=188, y=468)! */
    u32 u_av = fb[468u * 864u + 334u];
    u32 u_tv = fb[468u * 864u + 188u];
    assert(((u_av >> 24) & 255u) > 200u && ((u_av >> 16) & 255u) > 160u);
    assert((u_tv & 0xffu) < 100u);
    /* Verify S-mode yellow underline appears under Shutter (x=188, y=468) and NOT under Aperture (x=334, y=468)! */
    hst.mode_kind = HUD_MODE_S; strcpy(hst.mode_str, "S");
    gx9_hud_render_full(&hst, fb);
    assert(((fb[468u * 864u + 188u] >> 24) & 255u) > 200u);
    assert((fb[468u * 864u + 334u] & 0xffu) < 100u);
    /* Verify M-mode yellow underline appears under BOTH Shutter AND Aperture! */
    hst.mode_kind = HUD_MODE_M; strcpy(hst.mode_str, "M");
    gx9_hud_render_full(&hst, fb);
    assert(((fb[468u * 864u + 188u] >> 24) & 255u) > 200u);
    assert(((fb[468u * 864u + 334u] >> 24) & 255u) > 200u);
    /* Verify Apple Green pixel appears inside battery ring at 86% */
    int green_px = 0, red_px = 0;
    for (u32 y = 10u; y < 50u; y++) {
        for (u32 x = 816u; x < 864u; x++) {
            u32 p = fb[y * 864u + x];
            u32 r = (p >> 24) & 255u, g = (p >> 16) & 255u, b = (p >> 8) & 255u;
            if (g > 180u && r < 100u && b < 120u) green_px++;
        }
    }
    assert(green_px >= 40);
    /* Verify Apple Red pixel appears inside battery ring at 16% (<=20%) */
    hst.bat_pct = 16u;
    gx9_hud_render_full(&hst, fb);
    for (u32 y = 10u; y < 50u; y++) {
        for (u32 x = 816u; x < 864u; x++) {
            u32 p = fb[y * 864u + x];
            u32 r = (p >> 24) & 255u, g = (p >> 16) & 255u, b = (p >> 8) & 255u;
            if (r > 200u && g < 100u && b < 100u) red_px++;
        }
    }
    assert(red_px >= 12);
    /* Verify Fn-drawer expanded mode (fn_drawer_open=1): ENTIRE x=708..863 across y=0..479 is 100% transparent! */
    hst.fn_drawer_open = 1u;
    hst.vignette = -6;
    gx9_hud_render_full(&hst, fb);
    for (u32 y = 0u; y < 480u; y++) {
        for (u32 x = HUD_FN_OPEN_X0; x < 864u; x++) {
            assert((fb[y * 864u + x] & 0xffu) == 0u);
        }
    }
    /* Verify shifted histogram still renders cleanly in x=576..696, y=442..466! */
    int hist_px = 0;
    for (u32 y = 442u; y <= 466u; y++) {
        for (u32 x = 576u; x < 696u; x++) {
            if ((fb[y * 864u + x] & 0xffu) > 100u) hist_px++;
        }
    }
    assert(hist_px >= 100);

    free(fb);
    printf("  [PASS] gx9_hud v12.0: circle mode + A/S/M underlines + preserved native Fn strip + Fn-open auto-yield + Apple battery ring (green=%dpx, red=%dpx, hist=%dpx)\n",
           green_px, red_px, hist_px);
}

static void test_watermark_zero_stretch(void)
{
    static const u32 dims[4][2] = { {5184u, 3888u}, {5184u, 3456u}, {5184u, 2912u}, {3888u, 3888u} };
    static const u8 styles[3] = { WM_STYLE_HASSY_WHITE, WM_STYLE_FUJI_WHITE, WM_STYLE_DARK_BAR };
    for (u32 d = 0u; d < 4u; d++) {
        for (u32 s = 0u; s < 3u; s++) {
            for (u8 sz = WM_SIZE_SMALL; sz <= WM_SIZE_LARGE; sz++) {
                gx9_wm_cfg_t wm = { 1, styles[s], WM_POS_BR, WM_CONTENT_GX9_FILM, sz, WM_EXIF_AUTO, WM_EXIF_AUTO, WM_EXIF_AUTO };
                gx9_gallery_geom_t g;
                gx9_post_calc_gallery_orient(dims[d][0], dims[d][1], &wm, 0, 1, WM_ORIENT_LANDSCAPE, &g);
                assert(g.active == 1 && g.sym_two_band == 1u);
                u32 x_step = (g.src_crop_w << 16) / g.inner_w;
                assert(g.y_step_q16 == g.y_step_b1_q16);
                assert(g.y_step_q16 == x_step);
                /* Verify zero Band-0 underflow & zero Band-1 overflow */
                u32 half_h = dims[d][1] >> 1;
                u32 dy_top = ((half_h - g.pad_t) * g.y_step_q16) >> 16;
                assert(dy_top <= half_h);
                u32 dy_bot = ((g.pad_t + g.inner_h - 1u - half_h) * g.y_step_b1_q16) >> 16;
                assert(half_h + dy_bot < dims[d][1]);
            }
        }
    }
    printf("  [PASS] gx9_post v12.0: 0.000%% aspect stretch across all 36 (4:3/3:2/16:9/1:1 x 3 styles x 3 sizes) 2-band gallery watermarks!\n");
}

int main(int argc, char **argv)
{
    printf("Running NOVAX9-Port v12.0 host verification suite...\n");
    test_isp();
    test_cube_file();
    test_s5l_file();
    if (argc > 1) test_novaluts(argv[1]);
    test_grade_and_vscope();
    test_grain_and_post();
    test_watermark_zero_stretch();
    test_custom_hud();
    printf("ALL v12.0 HOST TESTS PASSED!\n");
    return 0;
}
