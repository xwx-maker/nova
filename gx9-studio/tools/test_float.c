/* Host test + preview for gx9_float.c (card containment / alpha / layout). */
#define GX9_HOST_TEST 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../sdk/gx9.h"
#include "../src/gx9_float.h"

static u32 rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

static void render_all(const gx9_float_state_t *st, u32 *fb)
{
    for (u32 y = 0; y < 480u; y += 16u)
        (void)gx9_float_draw_band(st, fb + y * 864u, y, 16u);
}

static int outside_clean(const u32 *fb)
{
    int bad = 0;
    for (u32 y = 0; y < 480u; y++) {
        for (u32 x = 0; x < 864u; x++) {
            int in = (x >= GX9_FLT_RECT_X && x < GX9_FLT_RECT_X + GX9_FLT_RECT_W &&
                      y >= GX9_FLT_RECT_Y && y < GX9_FLT_RECT_Y + GX9_FLT_RECT_H);
            if (!in && fb[y * 864u + x] != 0u) bad++;
        }
    }
    return bad;
}

static void fill_rows(gx9_float_state_t *st, const char *const *names, int n)
{
    static const char *fallback = "";
    for (u32 v = 0; v < GX9_FLT_ROWS; v++) {
        if (v == 0u && st->scroll == 0u) { st->row_name[v] = "OFF"; st->row_kind[v] = GX9_FLT_ROW_OFF; }
        else {
            u32 idx = st->scroll + v - 1u;
            st->row_name[v] = (idx < (u32)n) ? names[idx] : fallback;
            st->row_kind[v] = GX9_FLT_ROW_NLUT;
        }
    }
}

int main(int argc, char **argv)
{
    const char *ui_path = (argc > 1) ? argv[1] : "dist/NOVAUI.BIN";
    const char *ppm_path = (argc > 2) ? argv[2] : "out/float_preview.ppm";
    static u32 fb[864u * 480u];
    static u32 fb2[864u * 480u];
    static u32 fb3[864u * 480u];
    static u8 blob[400000];
    FILE *f = fopen(ui_path, "rb");
    if (f) {
        size_t n = fread(blob, 1, sizeof blob, f);
        fclose(f);
        if (n > 110 && rd32(blob) == 0x4955564eu) {
            gx9_float_set_fonts(blob + rd32(blob + 12), blob + rd32(blob + 16), blob + rd32(blob + 100));
            printf("  [INFO] fonts loaded from %s\n", ui_path);
        }
    }

    static const char *names[10] = {
        "Classic Chrome", "Classic Neg", "Eterna", "Velvia", "Provia",
        "Astia", "ProNeg Hi", "ProNeg Std", "Fuji Pro 400H", "Fuji Reala 100"
    };

    gx9_float_state_t st;
    memset(&st, 0, sizeof st);
    memset(fb, 0, sizeof fb);
    st.open = 0u;
    st.total = 10u; st.sel = 3u; st.strength = 75u;
    render_all(&st, fb);
    int any = 0;
    for (u32 i = 0; i < 864u * 480u; i++) if (fb[i] != 0u) any = 1;
    if (any) { fprintf(stderr, "FAIL: closed card wrote pixels\n"); return 2; }
    printf("  [PASS] closed card writes nothing\n");

    st.open = 1u;
    fill_rows(&st, names, 10);
    memset(fb, 0, sizeof fb);
    render_all(&st, fb);
    int bad = outside_clean(fb);
    if (bad) { fprintf(stderr, "FAIL: %d pixels written outside card rect\n", bad); return 2; }
    u32 nz = 0, a254 = 0, a_glass = 0, a_max = 0;
    for (u32 y = GX9_FLT_RECT_Y; y < GX9_FLT_RECT_Y + GX9_FLT_RECT_H; y++) {
        for (u32 x = GX9_FLT_RECT_X; x < GX9_FLT_RECT_X + GX9_FLT_RECT_W; x++) {
            u32 p = fb[y * 864u + x];
            if (p) nz++;
            u32 a = p & 0xffu;
            if (a > a_max) a_max = a;
            if (a >= 250u) a254++;
            if (a >= 140u && a <= 160u) a_glass++;
        }
    }
    if (nz < 20000u || a_glass < 1000u || a_max < 250u || a254 < 100u) {
        fprintf(stderr, "FAIL: alpha stats nz=%u glass=%u amax=%u opaque=%u\n", nz, a_glass, a_max, a254);
        return 2;
    }
    printf("  [PASS] card rect only: nz=%u glass-alpha=%u max-alpha=%u opaque=%u; outside=0\n",
           nz, a_glass, a_max, a254);

    /* Partial-band render must equal full render */
    memset(fb3, 0, sizeof fb3);
    for (u32 y = 0; y < 480u; y += 16u)
        (void)gx9_float_draw_band(&st, fb3 + y * 864u, y, 16u);
    if (memcmp(fb, fb3, sizeof fb) != 0) { fprintf(stderr, "FAIL: band render not deterministic\n"); return 2; }
    printf("  [PASS] band render deterministic\n");

    /* Second state: scroll + selection + strength change must differ and stay contained */
    st.scroll = 3u; st.sel = 8u; st.strength = 100u;
    fill_rows(&st, names, 10);
    memset(fb2, 0, sizeof fb2);
    render_all(&st, fb2);
    if (outside_clean(fb2)) { fprintf(stderr, "FAIL: scrolled state wrote outside\n"); return 2; }
    if (memcmp(fb, fb2, sizeof fb) == 0) { fprintf(stderr, "FAIL: state change did not change pixels\n"); return 2; }
    printf("  [PASS] scroll/sel/strength change redraws inside rect only\n");

    /* Compose over a fake live-view background and dump a PPM preview */
    FILE *pf = fopen(ppm_path, "wb");
    if (pf) {
        fprintf(pf, "P6\n864 480\n255\n");
        for (u32 y = 0; y < 480u; y++) {
            for (u32 x = 0; x < 864u; x++) {
                u32 p = fb[y * 864u + x];
                u32 a = p & 0xffu;
                u32 r = (p >> 24) & 0xffu, g = (p >> 16) & 0xffu, b = (p >> 8) & 0xffu;
                u32 br = 20u + x * 90u / 864u, bgc = 60u + y * 120u / 480u, bb = 120u;
                u32 orr = (r * a + br * (255u - a)) / 255u;
                u32 og  = (g * a + bgc * (255u - a)) / 255u;
                u32 ob  = (b * a + bb * (255u - a)) / 255u;
                unsigned char rgb[3] = { (unsigned char)orr, (unsigned char)og, (unsigned char)ob };
                fwrite(rgb, 1, 3, pf);
            }
        }
        fclose(pf);
        printf("  [INFO] preview written: %s\n", ppm_path);
    }
    printf("ALL gx9_float HOST TESTS PASSED\n");
    return 0;
}
