/* NOVA GX9 v12.0+ — LUT Floating Card Renderer (8 rows x 34 px, smoked glass, Zero-FPU)
 *
 * Band canvas output is 0xRRGGBBAA (same as gx9_hud.c / OSD buffer). Every pixel inside
 * GX9_FLT_RECT is first cleared to 0 and then SRC_OVER blended onto the band. In custom
 * HUD mode the HUD band already has HUD/transparent pixels; in stock Live View the caller
 * only blits GX9_FLT_RECT to the OSD buffer.
 */
#include "gx9_float.h"

#define FLT_SCR_W 864u
#define FLT_RGBA(r, g, b, a) (((u32)(r) << 24) | ((u32)(g) << 16) | ((u32)(b) << 8) | (u32)(a))

/* Luminol/nav_float palette, expressed in the OSD word order 0xRRGGBBAA. */
#define FL_GLASS    FLT_RGBA(0x0B, 0x0D, 0x12, GX9_FLT_GLASS_A)
#define FL_EDGE     FLT_RGBA(0xFF, 0xFF, 0xFF, 0x32)   /* frosted 1 px border, 20 % */
#define FL_AMBER    FLT_RGBA(0xF0, 0xAD, 0x14, 0xFF)   /* Lumix amber */
#define FL_AMBER_BG FLT_RGBA(0xF0, 0xAD, 0x14, 0xF0)   /* selected row fill, 94 % */
#define FL_DARK     FLT_RGBA(0x14, 0x16, 0x1A, 0xFF)   /* text on the amber row */
#define FL_WHITE    FLT_RGBA(0xFF, 0xFF, 0xFF, 0xFF)
#define FL_MUTED    FLT_RGBA(0x8A, 0x91, 0x9C, 0xFF)
#define FL_HAIR     FLT_RGBA(0xFF, 0xFF, 0xFF, 0x24)   /* divider hairline, 14 % */
#define FL_TRACK    FLT_RGBA(0xFF, 0xFF, 0xFF, 0x28)   /* strength/scroll track, 16 % */
#define FL_TAG_BG   FLT_RGBA(0xFF, 0xFF, 0xFF, 0x18)   /* row tag pill, 9 % */
#define FL_TAG_BGS  FLT_RGBA(0x14, 0x16, 0x1A, 0x2E)   /* ... on the amber row */
#define FL_KNOB     FLT_RGBA(0xF4, 0xF6, 0xF9, 0xFF)
#define FL_OFF_DOT  FLT_RGBA(0xA2, 0xA8, 0xB2, 0xFF)

static const u8 *g_flt_f0;
static const u8 *g_flt_f1;
static const u8 *g_flt_fwm;

void gx9_float_set_fonts(const u8 *f0, const u8 *f1, const u8 *fwm)
{
    g_flt_f0  = f0;
    g_flt_f1  = f1;
    g_flt_fwm = fwm ? fwm : f1;
}

/* ---- 1. Clipping Band Canvas Primitives (same canvas contract as gx9_hud.c) ---- */
typedef struct {
    u32 *buf;
    int  ry;
    int  rh;
} flt_cv_t;

static inline u32 flt_blend_over(u32 dst, u32 src)
{
    u32 sa = src & 0xffu;
    if (sa == 0u) return dst;
    if (sa == 255u) return src;
    u32 da = dst & 0xffu;
    if (da == 0u) return src;
    u32 inv = 255u - sa;
    u32 r = (((src >> 24) & 0xffu) * sa + ((dst >> 24) & 0xffu) * inv + 127u) / 255u;
    u32 g = (((src >> 16) & 0xffu) * sa + ((dst >> 16) & 0xffu) * inv + 127u) / 255u;
    u32 b = (((src >>  8) & 0xffu) * sa + ((dst >>  8) & 0xffu) * inv + 127u) / 255u;
    u32 a = sa + ((da * inv + 127u) / 255u);
    if (a > 255u) a = 255u;
    return (r << 24) | (g << 16) | (b << 8) | a;
}

static inline void flt_put(const flt_cv_t *c, int x, int y, u32 col)
{
    if (x < 0 || x >= (int)FLT_SCR_W || y < c->ry || y >= c->ry + c->rh) return;
    u32 *p = &c->buf[(u32)(y - c->ry) * FLT_SCR_W + (u32)x];
    *p = flt_blend_over(*p, col);
}

static void flt_fill_rect(const flt_cv_t *c, int x, int y, int w, int h, u32 col)
{
    if (w <= 0 || h <= 0) return;
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < c->ry) ? c->ry : y;
    int x1 = (x + w > (int)FLT_SCR_W) ? (int)FLT_SCR_W : (x + w);
    int y1 = (y + h > c->ry + c->rh) ? (c->ry + c->rh) : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    u32 a = col & 0xffu;
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = c->buf + (u32)(yy - c->ry) * FLT_SCR_W;
        if (a == 255u) {
            for (int xx = x0; xx < x1; xx++) row[xx] = col;
        } else {
            for (int xx = x0; xx < x1; xx++) row[xx] = flt_blend_over(row[xx], col);
        }
    }
}

/* Wipe a rectangle inside this band to transparent (alpha 0). */
static void flt_clear_rect(const flt_cv_t *c, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < c->ry) ? c->ry : y;
    int x1 = (x + w > (int)FLT_SCR_W) ? (int)FLT_SCR_W : (x + w);
    int y1 = (y + h > c->ry + c->rh) ? (c->ry + c->rh) : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = c->buf + (u32)(yy - c->ry) * FLT_SCR_W;
        for (int xx = x0; xx < x1; xx++) row[xx] = 0u;
    }
}

static void flt_fill_rrect(const flt_cv_t *c, int x, int y, int w, int h, int r, u32 col)
{
    if (w <= 0 || h <= 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int y0 = (y < c->ry) ? c->ry : y;
    int y1 = (y + h > c->ry + c->rh) ? (c->ry + c->rh) : (y + h);
    if (y0 >= y1) return;
    int rr = r * r;
    for (int yy = y0; yy < y1; yy++) {
        int dy = 0;
        if (yy < y + r)          dy = (y + r) - yy;
        else if (yy >= y + h - r) dy = yy - (y + h - r - 1);
        int inset = 0;
        if (dy > 0) {
            int rem = rr - dy * dy;
            int dx = 0;
            while ((dx + 1) * (dx + 1) <= rem) dx++;
            inset = r - dx;
        }
        flt_fill_rect(c, x + inset, yy, w - inset * 2, 1, col);
    }
}

/* ---- 2. Text (NOVAUI.BIN v4 4-bit AA font blocks; mirrors gx9_hud.c glyph layout) ---- */
static inline u16 flt_rd16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static inline u32 flt_rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

typedef struct { u16 cp; u8 w, h, adv; signed char bx, by; u32 off; } flt_gl_t;

static int flt_find_glyph(const u8 *fb, u16 cp, flt_gl_t *out, const u8 **blob_out, u16 *lh_out)
{
    if (!fb) return 0;
    u16 lh = flt_rd16(fb + 0u), cnt = flt_rd16(fb + 4u);
    if (lh == 0u || cnt == 0u) return 0;
    const u8 *tbl = fb + 8u;
    int lo = 0, hi = (int)cnt - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const u8 *e = tbl + (u32)mid * 12u;
        u16 k = flt_rd16(e + 4u);
        if (k == cp) {
            out->off = flt_rd32(e + 0u);
            out->cp  = k;
            out->bx  = (signed char)e[6];
            out->by  = (signed char)e[7];
            out->w   = e[8];
            out->h   = e[9];
            out->adv = e[10];
            *blob_out = tbl + (u32)cnt * 12u;
            *lh_out = lh;
            return 1;
        }
        if (k < cp) lo = mid + 1;
        else        hi = mid - 1;
    }
    return 0;
}

static inline u32 flt_gl_a(const flt_gl_t *g, const u8 *blob, int sx, int sy)
{
    if (sx < 0 || sy < 0 || sx >= (int)g->w || sy >= (int)g->h) return 0u;
    u32 rb = ((u32)g->w + 1u) >> 1;
    u8 b = blob[g->off + (u32)sy * rb + ((u32)sx >> 1)];
    return (((sx & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u)) * 17u;
}

static int flt_measure_text(const u8 *fb, const char *s, int scale_q8, int track_px)
{
    if (!fb || !s || !*s) return 0;
    int w = 0, n = 0;
    while (*s) {
        u16 cp = (u8)*s++;
        flt_gl_t g; const u8 *blob = 0; u16 lh = 0;
        if (flt_find_glyph(fb, cp, &g, &blob, &lh)) w += ((int)g.adv * scale_q8 + 128) >> 8;
        else w += (8 * scale_q8) >> 8;
        n++;
    }
    if (n > 1) w += (n - 1) * track_px;
    return w;
}

/* align: 0=left, 1=center around x, 2=right edge at x. clip_w>0 clips the visible span. */
static void flt_draw_text(const flt_cv_t *c, const u8 *fb, const char *s, int x, int y,
                          int scale_q8, int track_px, u32 col, int align, int clip_w, int shadow)
{
    if (!fb || !s || !*s || scale_q8 < 48) return;
    u16 lh = flt_rd16(fb);
    int out_lh = ((int)lh * scale_q8 + 128) >> 8;
    if (y + out_lh + 4 <= c->ry || y - 4 >= c->ry + c->rh) return;

    int cx = x;
    if (align == 1) cx = x - flt_measure_text(fb, s, scale_q8, track_px) / 2;
    else if (align == 2) cx = x - flt_measure_text(fb, s, scale_q8, track_px);

    int clip0 = 0, clip1 = 0;
    if (clip_w > 0) {
        if (align == 1)      clip0 = cx + (flt_measure_text(fb, s, scale_q8, track_px) - clip_w) / 2;
        else if (align == 2) clip0 = cx;
        else                 clip0 = x;
        clip1 = clip0 + clip_w;
    }

    u32 cr = (col >> 24) & 0xffu, cg = (col >> 16) & 0xffu, cb = (col >> 8) & 0xffu, ca = col & 0xffu;
    int inv_s_q8 = 65536 / scale_q8;

    while (*s) {
        u16 cp = (u8)*s++;
        flt_gl_t g; const u8 *blob = 0; u16 lh2 = 0;
        if (!flt_find_glyph(fb, cp, &g, &blob, &lh2)) {
            cx += ((8 * scale_q8) >> 8) + track_px;
            continue;
        }
        if (g.w > 0u && g.h > 0u) {
            int dx0 = cx + (((int)g.bx * scale_q8 + 128) >> 8);
            int dy0 = y  + (((int)g.by * scale_q8 + 128) >> 8);
            int dw  = (scale_q8 == 256) ? (int)g.w : (((int)g.w * scale_q8 + 255) >> 8);
            int dh  = (scale_q8 == 256) ? (int)g.h : (((int)g.h * scale_q8 + 255) >> 8);
            int yy0 = dy0; if (yy0 < c->ry) yy0 = c->ry;
            int yy1 = dy0 + dh; if (yy1 > c->ry + c->rh) yy1 = c->ry + c->rh;

            for (int yy = yy0; yy < yy1; yy++) {
                int sy_q8 = (scale_q8 == 256) ? ((yy - dy0) << 8) : ((yy - dy0) * inv_s_q8);
                int sy0 = sy_q8 >> 8, fy = sy_q8 & 255;
                for (int px = 0; px < dw; px++) {
                    int xx = dx0 + px;
                    if (clip_w > 0 && (xx < clip0 || xx >= clip1)) continue;
                    u32 a;
                    if (scale_q8 == 256) {
                        a = flt_gl_a(&g, blob, px, sy0);
                    } else {
                        int sx_q8 = px * inv_s_q8;
                        int sx0 = sx_q8 >> 8, fx = sx_q8 & 255;
                        u32 a00 = flt_gl_a(&g, blob, sx0,     sy0);
                        u32 a10 = flt_gl_a(&g, blob, sx0 + 1, sy0);
                        u32 a01 = flt_gl_a(&g, blob, sx0,     sy0 + 1);
                        u32 a11 = flt_gl_a(&g, blob, sx0 + 1, sy0 + 1);
                        u32 top = (a00 * (256u - (u32)fx) + a10 * (u32)fx) >> 8;
                        u32 bot = (a01 * (256u - (u32)fx) + a11 * (u32)fx) >> 8;
                        a = (top * (256u - (u32)fy) + bot * (u32)fy) >> 8;
                    }
                    if (a < 14u) continue;
                    u32 fa = (a * ca) / 255u;
                    if (shadow) {
                        u32 sha = (fa * 196u) / 255u;
                        flt_put(c, xx + 1, yy + 1, FLT_RGBA(0, 0, 0, sha));
                    }
                    flt_put(c, xx, yy, FLT_RGBA(cr, cg, cb, fa));
                }
            }
        }
        cx += (((int)g.adv * scale_q8 + 128) >> 8) + track_px;
    }
}

/* ---- 3. Decimal formatting + division without __aeabi_uidiv ---- */
static int flt_num(char *d, int pos, int cap, int v)
{
    char t[8];
    int n = 0;
    if (v < 0) v = 0;
    if (v == 0) t[n++] = '0';
    while (v > 0 && n < 8) { t[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0 && pos + 1 < cap) d[pos++] = t[--n];
    if (pos < cap) d[pos] = 0;
    return pos;
}

static int flt_udiv(int n, int d)
{
    int q = 0;
    volatile int rn = n, rd = d;
    if (rd <= 0) return 0;
    while (rn >= rd) { rn -= rd; q++; }
    return q;
}

/* ---- 4. Card Sections ---- */
static const char *flt_row_tag(u8 kind)
{
    if (kind == GX9_FLT_ROW_OFF)  return "OFF";
    if (kind == GX9_FLT_ROW_CUBE) return "CUB";
    return "STD";
}

static void flt_header(const flt_cv_t *c, const gx9_float_state_t *st)
{
    char cnt[16];
    int pos = 0;
    u32 ccol;

    flt_fill_rect(c, (int)GX9_FLT_X + 18, (int)GX9_FLT_Y + 15, 4, 20, FL_AMBER);
    flt_draw_text(c, g_flt_fwm, "LUT", (int)GX9_FLT_X + 32, (int)GX9_FLT_Y + 8,
                  200, 1, FL_WHITE, 0, 0, 0);

    if (st->sel == 0u) {
        cnt[pos++] = 'O'; cnt[pos++] = 'F'; cnt[pos++] = 'F'; cnt[pos] = 0;
        ccol = FL_MUTED;
    } else {
        pos = flt_num(cnt, 0, (int)sizeof cnt, (int)st->sel);
        if (pos + 1 < (int)sizeof cnt) { cnt[pos++] = '/'; cnt[pos] = 0; }
        (void)flt_num(cnt, pos, (int)sizeof cnt, (int)st->total);
        ccol = FL_AMBER;
    }
    flt_draw_text(c, g_flt_f0, cnt, (int)GX9_FLT_X + (int)GX9_FLT_W - 18,
                  (int)GX9_FLT_Y + 13, 220, 0, ccol, 2, 0, 0);

    flt_fill_rect(c, (int)GX9_FLT_X + 16, (int)GX9_FLT_HEAD_Y, (int)GX9_FLT_W - 32, 1, FL_HAIR);
}

static void flt_rows(const flt_cv_t *c, const gx9_float_state_t *st)
{
    for (u32 v = 0u; v < GX9_FLT_ROWS; v++) {
        u32 vi = st->scroll + v;
        if (vi > st->total) break;
        int ry = (int)GX9_FLT_LIST_Y + (int)v * (int)GX9_FLT_ROW_H;
        int is_sel = (vi == st->sel);
        const char *label = (vi == 0u) ? "OFF" : (st->row_name[v] ? st->row_name[v] : "-");
        const char *tag = flt_row_tag((vi == 0u) ? GX9_FLT_ROW_OFF : st->row_kind[v]);
        u32 lcol, tbg, tcol;

        if (is_sel) {
            flt_fill_rrect(c, (int)GX9_FLT_X + 14, ry + 3, (int)GX9_FLT_W - 34,
                           (int)GX9_FLT_ROW_H - 6, 7, FL_AMBER_BG);
        }
        lcol = is_sel ? FL_DARK : ((vi == 0u) ? FL_MUTED : FL_WHITE);
        flt_draw_text(c, g_flt_f0, label, (int)GX9_FLT_X + 26, ry + 5,
                      256, 0, lcol, 0, 198, 0);

        tbg = is_sel ? FL_TAG_BGS : FL_TAG_BG;
        tcol = is_sel ? FL_DARK : FL_MUTED;
        flt_fill_rrect(c, (int)GX9_FLT_X + (int)GX9_FLT_W - 86, ry + 5, 52, 21, 5, tbg);
        int tw = flt_measure_text(g_flt_f0, tag, 160, 0);
        int off = (tw < 52) ? flt_udiv(52 - tw, 2) : 2;
        flt_draw_text(c, g_flt_f0, tag, (int)GX9_FLT_X + (int)GX9_FLT_W - 86 + off,
                      ry + 8, 160, 0, tcol, 0, 0, 0);
    }
}

static void flt_scrollbar(const flt_cv_t *c, const gx9_float_state_t *st)
{
    int rows = (int)st->total + 1;
    if (rows <= (int)GX9_FLT_ROWS) return;
    int trk_x = (int)GX9_FLT_X + (int)GX9_FLT_W - 8;
    int trk_y = (int)GX9_FLT_LIST_Y + 4;
    int trk_h = (int)(GX9_FLT_ROWS * GX9_FLT_ROW_H) - 8;
    int th = flt_udiv(trk_h * (int)GX9_FLT_ROWS, rows);
    if (th < 28) th = 28;
    if (th > trk_h) th = trk_h;
    int max_sc = rows - (int)GX9_FLT_ROWS;
    int ty = trk_y + flt_udiv((trk_h - th) * (int)st->scroll, max_sc);
    if (ty < trk_y) ty = trk_y;
    if (ty > trk_y + trk_h - th) ty = trk_y + trk_h - th;
    flt_fill_rrect(c, trk_x, trk_y, 3, trk_h, 1, FL_TRACK);
    flt_fill_rrect(c, trk_x, ty, 3, th, 1, FL_AMBER_BG);
}

static void flt_footer(const flt_cv_t *c, const gx9_float_state_t *st)
{
    int pct = (int)st->strength;
    int on = (st->sel > 0u);
    char val[8];
    int pos = flt_num(val, 0, (int)sizeof val, pct);
    if (pos + 1 < (int)sizeof val) { val[pos++] = '%'; val[pos] = 0; }
    else val[pos ? pos - 1 : 0] = 0;

    flt_fill_rect(c, (int)GX9_FLT_X + 16, (int)GX9_FLT_FOOT_Y, (int)GX9_FLT_W - 32, 1, FL_HAIR);
    flt_draw_text(c, g_flt_f0, "LUT", (int)GX9_FLT_X + 20, (int)GX9_FLT_FOOT_Y + 8,
                  160, 0, FL_MUTED, 0, 0, 0);
    flt_draw_text(c, g_flt_f1, val, (int)GX9_FLT_X + (int)GX9_FLT_W - 20,
                  (int)GX9_FLT_FOOT_Y + 3, 180, 0, on ? FL_AMBER : FL_MUTED, 2, 0, 0);

    flt_fill_rrect(c, (int)GX9_FLT_X + 20, (int)GX9_FLT_BAR_Y, (int)GX9_FLT_W - 40, 6, 3, FL_TRACK);
    int fill_w = ((int)GX9_FLT_W - 40) * pct / 100;
    if (fill_w > 0) {
        if (fill_w < 6) fill_w = 6;
        flt_fill_rrect(c, (int)GX9_FLT_X + 20, (int)GX9_FLT_BAR_Y, fill_w, 6, 3,
                       on ? FL_AMBER : FL_OFF_DOT);
    }
    int knob_x = (int)GX9_FLT_X + 20 + fill_w - 6;
    if (knob_x < (int)GX9_FLT_X + 18) knob_x = (int)GX9_FLT_X + 18;
    if (knob_x > (int)GX9_FLT_X + (int)GX9_FLT_W - 30) knob_x = (int)GX9_FLT_X + (int)GX9_FLT_W - 30;
    flt_fill_rrect(c, knob_x, (int)GX9_FLT_BAR_Y - 3, 12, 12, 6, FL_KNOB);
}

/* Direct copy (no blend) for the glass body so the fill keeps exactly GX9_FLT_GLASS_A. */
static void flt_store_rrect(const flt_cv_t *c, int x, int y, int w, int h, int r, u32 col)
{
    if (w <= 0 || h <= 0) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int y0 = (y < c->ry) ? c->ry : y;
    int y1 = (y + h > c->ry + c->rh) ? (c->ry + c->rh) : (y + h);
    if (y0 >= y1) return;
    int rr = r * r;
    for (int yy = y0; yy < y1; yy++) {
        int dy = 0;
        if (yy < y + r)          dy = (y + r) - yy;
        else if (yy >= y + h - r) dy = yy - (y + h - r - 1);
        int inset = 0;
        if (dy > 0) {
            int rem = rr - dy * dy;
            int dx = 0;
            while ((dx + 1) * (dx + 1) <= rem) dx++;
            inset = r - dx;
        }
        int x0 = x + inset, x1 = x + w - inset;
        if (x0 < 0) x0 = 0;
        if (x1 > (int)FLT_SCR_W) x1 = (int)FLT_SCR_W;
        u32 *row = c->buf + (u32)(yy - c->ry) * FLT_SCR_W;
        for (int xx = x0; xx < x1; xx++) row[xx] = col;
    }
}

/* ---- 5. Public Band Entrypoint ---- */
int gx9_float_draw_band(const gx9_float_state_t *st, u32 *band_buf, u32 ry, u32 rh)
{
    if (!st || !st->open || !band_buf || rh == 0u) return 0;
    if ((int)ry >= (int)(GX9_FLT_RECT_Y + GX9_FLT_RECT_H) ||
        (int)(ry + rh) <= (int)GX9_FLT_RECT_Y) return 0;

    flt_cv_t cv;
    cv.buf = band_buf;
    cv.ry  = (int)ry;
    cv.rh  = (int)rh;

    /* Clear only the card rectangle in this band, then draw the glass + border + content. */
    flt_clear_rect(&cv, (int)GX9_FLT_RECT_X, (int)GX9_FLT_RECT_Y,
                   (int)GX9_FLT_RECT_W, (int)GX9_FLT_RECT_H);
    flt_fill_rrect(&cv, (int)GX9_FLT_RECT_X, (int)GX9_FLT_RECT_Y,
                   (int)GX9_FLT_RECT_W, (int)GX9_FLT_RECT_H, 13, FL_EDGE);
    flt_store_rrect(&cv, (int)GX9_FLT_X, (int)GX9_FLT_Y,
                    (int)GX9_FLT_W, (int)GX9_FLT_H, 12, FL_GLASS);

    flt_header(&cv, st);
    flt_rows(&cv, st);
    flt_scrollbar(&cv, st);
    flt_footer(&cv, st);
    return 1;
}
