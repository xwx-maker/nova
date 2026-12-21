/* NOVA GX9 v15 — Custom 3:2 Minimalist Hasselblad Live View HUD Renderer (Zero-FPU!)
 *   - 864x480 GX9 OSD -> 720x480 physical 3:2 LCD (48px left bar + uncropped 4:3 center + 48px right bar)
 *   - Left Black Bar (x=0..47): Enlarged [A], [LUT], AF, Quality, 2-line A/WB (and all WB modes), [IS], Flash, Metering
 *   - Right Black Bar (x=816..863): Apple Circular Battery Ring (Green >20%, Red <=20%), Vertical EV Scale, Clock
 *   - Preserves Panasonic's 3 native right-edge touch tabs (x=800..863, y=200..439), expanded Fn drawer (x=708..863),
 *     and Hardware Overlay Plane A (native histogram, spirit level, AF frame) in Live View
 */
#include "gx9_hud.h"

#define HUD_W 864u
#define HUD_H 480u
#define HUD_RGBA(r, g, b, a) (((u32)(r) << 24) | ((u32)(g) << 16) | ((u32)(b) << 8) | (u32)(a))

static const u8 *g_hud_f0;
static const u8 *g_hud_f1;
static const u8 *g_hud_fwm;

void gx9_hud_set_fonts(const u8 *f0, const u8 *f1, const u8 *f_wm)
{
    g_hud_f0  = f0;
    g_hud_f1  = f1;
    g_hud_fwm = f_wm ? f_wm : f1;
}

/* ---- 1. Clipping Band Canvas Primitives ---- */
typedef struct {
    u32 *buf;
    int  rx;
    int  ry;
    int  rw;
    int  rh;
} hud_cv_t;

static inline u32 hud_blend_over(u32 dst, u32 src)
{
    u32 sa = src & 0xffu;
    if (sa == 0u) return dst;
    if (sa == 255u) return src;
    u32 da = dst & 0xffu;
    if (da == 0u) return src;
    if (da == 255u) {
        u32 inv = 255u - sa;
        u32 r = (((src >> 24) & 0xffu) * sa + ((dst >> 24) & 0xffu) * inv + 127u) / 255u;
        u32 g = (((src >> 16) & 0xffu) * sa + ((dst >> 16) & 0xffu) * inv + 127u) / 255u;
        u32 b = (((src >>  8) & 0xffu) * sa + ((dst >>  8) & 0xffu) * inv + 127u) / 255u;
        return (r << 24) | (g << 16) | (b << 8) | 255u;
    }
    u32 w_src = sa * 255u;
    u32 w_dst = da * (255u - sa);
    u32 w_tot = w_src + w_dst;
    if (w_tot == 0u) return 0u;
    u32 a = (w_tot + 127u) / 255u;
    if (a > 255u) a = 255u;
    u32 r = (((src >> 24) & 0xffu) * w_src + ((dst >> 24) & 0xffu) * w_dst + (w_tot >> 1)) / w_tot;
    u32 g = (((src >> 16) & 0xffu) * w_src + ((dst >> 16) & 0xffu) * w_dst + (w_tot >> 1)) / w_tot;
    u32 b = (((src >>  8) & 0xffu) * w_src + ((dst >>  8) & 0xffu) * w_dst + (w_tot >> 1)) / w_tot;
    return (r << 24) | (g << 16) | (b << 8) | a;
}

static inline void hud_put(const hud_cv_t *c, int x, int y, u32 col)
{
    if (x < c->rx || x >= c->rx + c->rw || y < c->ry || y >= c->ry + c->rh) return;
    u32 *p = &c->buf[(u32)(y - c->ry) * (u32)c->rw + (u32)(x - c->rx)];
    *p = hud_blend_over(*p, col);
}

static void hud_fill_rect(const hud_cv_t *c, int x, int y, int w, int h, u32 col)
{
    if (w <= 0 || h <= 0) return;
    int x0 = (x < c->rx) ? c->rx : x;
    int y0 = (y < c->ry) ? c->ry : y;
    int x1 = (x + w > c->rx + c->rw) ? (c->rx + c->rw) : (x + w);
    int y1 = (y + h > c->ry + c->rh) ? (c->ry + c->rh) : (y + h);
    if (x0 >= x1 || y0 >= y1) return;
    u32 a = col & 0xffu;
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = c->buf + (u32)(yy - c->ry) * (u32)c->rw;
        if (a == 255u) {
            for (int xx = x0; xx < x1; xx++) row[xx - c->rx] = col;
        } else {
            for (int xx = x0; xx < x1; xx++) row[xx - c->rx] = hud_blend_over(row[xx - c->rx], col);
        }
    }
}

static void hud_fill_rrect(const hud_cv_t *c, int x, int y, int w, int h, int r, u32 col)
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
        hud_fill_rect(c, x + inset, yy, w - inset * 2, 1, col);
    }
}

static void hud_stroke_rrect(const hud_cv_t *c, int x, int y, int w, int h, int r, u32 col)
{
    if (w <= 2 || h <= 2) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int y0 = (y < c->ry) ? c->ry : y;
    int y1 = (y + h > c->ry + c->rh) ? (c->ry + c->rh) : (y + h);
    if (y0 >= y1) return;
    int rr = r * r;
    for (int yy = y0; yy < y1; yy++) {
        int dy = 0;
        if (yy < y + r)           dy = (y + r) - yy;
        else if (yy >= y + h - r) dy = yy - (y + h - r - 1);
        int inset = 0;
        if (dy > 0) {
            int rem = rr - dy * dy;
            int dx = 0;
            while ((dx + 1) * (dx + 1) <= rem) dx++;
            inset = r - dx;
        }
        if (yy == y || yy == y + h - 1) {
            hud_fill_rect(c, x + inset, yy, w - inset * 2, 1, col);
        } else {
            hud_put(c, x + inset, yy, col);
            hud_put(c, x + w - 1 - inset, yy, col);
        }
    }
}

static u32 hud_isqrt(u32 n)
{
    u32 res = 0u;
    u32 bit = 1u << 30;
    while (bit > n) bit >>= 2;
    while (bit != 0u) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static void hud_aa_fill_ellipse(const hud_cv_t *c, int cx, int cy, int rx, int ry, u32 col)
{
    if (rx <= 0 || ry <= 0) return;
    int y0 = cy - ry - 1; if (y0 < c->ry) y0 = c->ry;
    int y1 = cy + ry + 1; if (y1 >= c->ry + c->rh) y1 = c->ry + c->rh - 1;
    if (y0 > y1) return;
    u32 ca = col & 0xffu;
    int r_in2 = 228 * 228, r_out2 = 276 * 276;
    for (int y = y0; y <= y1; y++) {
        int ny = ((y - cy) * 256) / ry;
        int ny2 = ny * ny;
        for (int x = cx - rx - 1; x <= cx + rx + 1; x++) {
            int nx = ((x - cx) * 256) / rx;
            int d2 = nx * nx + ny2;
            if (d2 >= r_out2) continue;
            u32 aa = 255u;
            if (d2 > r_in2) aa = (u32)(((r_out2 - d2) * 255) / (r_out2 - r_in2));
            u32 fa = (ca * aa + 127u) / 255u;
            if (fa > 0u) hud_put(c, x, y, (col & 0xffffff00u) | fa);
        }
    }
}

static void hud_aa_stroke_rrect(const hud_cv_t *c, int x, int y, int w, int h, int r, int hw_q8, u32 col)
{
    if (w <= 2 || h <= 2) return;
    if (r < 0) r = 0;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    int y0 = y - 1; if (y0 < c->ry) y0 = c->ry;
    int y1 = y + h; if (y1 >= c->ry + c->rh) y1 = c->ry + c->rh - 1;
    if (y0 > y1) return;
    u32 ca = col & 0xffu;
    int cx2 = x * 2 + w - 1;
    int cy2 = y * 2 + h - 1;
    int bx  = w - 1 - r * 2;
    int by  = h - 1 - r * 2;
    int r2  = r * 2;
    int outer_q8 = hw_q8 + 128;
    int inner_q8 = (hw_q8 > 128) ? (hw_q8 - 128) : 0;
    int span_q8  = outer_q8 - inner_q8;

    for (int py = y0; py <= y1; py++) {
        int ay = py * 2 - cy2; if (ay < 0) ay = -ay;
        int qy = ay - by;
        for (int px = x - 1; px <= x + w; px++) {
            int ax = px * 2 - cx2; if (ax < 0) ax = -ax;
            int qx = ax - bx;
            int dist_q8;
            if (qx > 0 && qy > 0) {
                dist_q8 = ((int)hud_isqrt((u32)(qx * qx + qy * qy)) - r2) << 7;
            } else {
                int m = (qx > qy) ? qx : qy;
                dist_q8 = (m - r2) << 7;
            }
            if (dist_q8 < 0) dist_q8 = -dist_q8;
            if (dist_q8 >= outer_q8) continue;
            u32 aa = (dist_q8 <= inner_q8) ? 255u : (u32)(((outer_q8 - dist_q8) * 255) / span_q8);
            u32 fa = (ca * aa + 127u) / 255u;
            if (fa > 0u) hud_put(c, px, py, (col & 0xffffff00u) | fa);
        }
    }
}

static void hud_aa_line(const hud_cv_t *c, int x0, int y0, int x1, int y1, int hw_q8, u32 col)
{
    int dx = x1 - x0, dy = y1 - y0;
    int len2 = dx * dx + dy * dy;
    int len  = (len2 > 0) ? (int)hud_isqrt((u32)len2) : 1;
    if (len < 1) len = 1;
    int min_x = (x0 < x1 ? x0 : x1) - 2;
    int max_x = (x0 > x1 ? x0 : x1) + 2;
    int min_y = (y0 < y1 ? y0 : y1) - 2;
    int max_y = (y0 > y1 ? y0 : y1) + 2;
    if (min_y < c->ry) min_y = c->ry;
    if (max_y >= c->ry + c->rh) max_y = c->ry + c->rh - 1;
    if (min_y > max_y) return;

    u32 ca = col & 0xffu;
    int outer_q8 = hw_q8 + 128;
    int inner_q8 = (hw_q8 > 128) ? (hw_q8 - 128) : 0;
    int span_q8  = outer_q8 - inner_q8;

    for (int y = min_y; y <= max_y; y++) {
        int vy = y - y0;
        for (int x = min_x; x <= max_x; x++) {
            int vx = x - x0;
            int proj = vx * dx + vy * dy;
            int d_q8;
            if (proj <= 0) {
                d_q8 = (int)hud_isqrt((u32)(vx * vx + vy * vy)) << 8;
            } else if (proj >= len2) {
                int ex = x - x1, ey = y - y1;
                d_q8 = (int)hud_isqrt((u32)(ex * ex + ey * ey)) << 8;
            } else {
                int cross = vx * dy - vy * dx;
                if (cross < 0) cross = -cross;
                d_q8 = (cross << 8) / len;
            }
            if (d_q8 >= outer_q8) continue;
            u32 aa = (d_q8 <= inner_q8) ? 255u : (u32)(((outer_q8 - d_q8) * 255) / span_q8);
            u32 fa = (ca * aa + 127u) / 255u;
            if (fa > 0u) hud_put(c, x, y, (col & 0xffffff00u) | fa);
        }
    }
}

static void hud_fill_ellipse(const hud_cv_t *c, int cx, int cy, int rx, int ry, u32 col)
{
    hud_aa_fill_ellipse(c, cx, cy, rx, ry, col);
}

static void hud_line(const hud_cv_t *c, int x0, int y0, int x1, int y1, u32 col)
{
    int dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        hud_put(c, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err << 1;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

/* ---- 2. Integer atan2 (0..359 degrees clockwise from 12 o'clock) for Apple Battery Ring! ---- */
/* Exact 0..45 deg arctan table in degrees*4 (0..180 for t = 0..64) */
static const u8 g_atan4_tab[65] = {
      0,   4,   7,  11,  14,  18,  21,  25,  29,  32,  36,  39,  43,  46,  49,  53,
     56,  60,  63,  66,  69,  73,  76,  79,  82,  85,  88,  91,  94,  97, 100, 103,
    106, 109, 112, 115, 117, 120, 123, 125, 128, 131, 133, 136, 138, 141, 143, 145,
    148, 150, 152, 155, 157, 159, 161, 163, 166, 168, 170, 172, 174, 176, 178, 180, 180
};

/* Returns clockwise angle from 12 o'clock in range [0 .. 1439] (quarter-degrees: 360*4 = 1440!) */
static int hud_cw_qdeg(int dx, int dy)
{
    /* 12 o'clock is (dx=0, dy<0); 3 o'clock is (dx>0, dy=0); 6 o'clock is (dx=0, dy>0) */
    int ax = (dx < 0) ? -dx : dx;
    int ay = (dy < 0) ? -dy : dy;
    if (ax == 0 && ay == 0) return 0;
    int a; /* angle in [0..360] quarter-degrees from vertical/horizontal axis */
    if (ax <= ay) {
        int idx = (ax * 64 + (ay >> 1)) / ay;
        if (idx > 64) idx = 64;
        a = (int)g_atan4_tab[idx]; /* 0..180 */
    } else {
        int idx = (ay * 64 + (ax >> 1)) / ax;
        if (idx > 64) idx = 64;
        a = 360 - (int)g_atan4_tab[idx]; /* 180..360 */
    }
    /* Map octant to [0..1439] clockwise from 12 o'clock (dy < 0, dx == 0) */
    if (dx >= 0 && dy <= 0) return a;               /* Q1: 0..360   (12 -> 3 o'clock) */
    if (dx >= 0 && dy >  0) return 720 - a;         /* Q2: 360..720 (3 -> 6 o'clock) */
    if (dx <  0 && dy >= 0) return 720 + a;         /* Q3: 720..1080 (6 -> 9 o'clock) */
    return 1440 - a;                                /* Q4: 1080..1440 (9 -> 12 o'clock) */
}

/* Sine & Cosine lookup in Q8 (-256..+256) for quarter-degree angle [0..1439] clockwise from 12 o'clock */
static const u8 g_sin90_q8[91] = {
      0,   4,   9,  13,  18,  22,  27,  31,  36,  40,  44,  49,  53,  58,  62,  66,
     71,  75,  79,  83,  88,  92,  96, 100, 104, 108, 112, 116, 120, 124, 128, 132,
    136, 139, 143, 147, 150, 154, 157, 161, 164, 167, 171, 174, 177, 180, 183, 186,
    189, 192, 195, 198, 200, 203, 206, 208, 211, 213, 215, 218, 220, 222, 224, 226,
    228, 230, 232, 234, 235, 237, 239, 240, 242, 243, 244, 245, 247, 248, 249, 250,
    251, 251, 252, 253, 253, 254, 254, 255, 255, 255, 255
};

static void hud_cw_sincos(int deg, int *sin_q8, int *cos_q8)
{
    deg %= 360; if (deg < 0) deg += 360;
    int s, c;
    if (deg <= 90)       { s =  (int)g_sin90_q8[deg];       c =  (int)g_sin90_q8[90 - deg]; }
    else if (deg <= 180) { s =  (int)g_sin90_q8[180 - deg]; c = -(int)g_sin90_q8[deg - 90]; }
    else if (deg <= 270) { s = -(int)g_sin90_q8[deg - 180]; c = -(int)g_sin90_q8[270 - deg]; }
    else                 { s = -(int)g_sin90_q8[360 - deg]; c =  (int)g_sin90_q8[deg - 270]; }
    *sin_q8 = s; *cos_q8 = c;
}

/* ---- 3. 4-Bit Smooth AA Font Renderer (reads NOVAUI.BIN v4 font blocks directly, scaleable!) ---- */
static inline u16 hud_rd16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static inline u32 hud_rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

typedef struct { u16 cp; u8 w, h, adv; i8 bx, by; u32 off; } hud_gl_t;

static int hud_find_glyph(const u8 *fb, u16 cp, hud_gl_t *out, const u8 **blob_out, u16 *lh_out)
{
    if (!fb) return 0;
    /* Exact NOVAUI.BIN v4 nvui_font_v2_t layout:
     *   Header (8B): u16 lineH (+0), u16 ascent (+2), u16 count (+4), u16 flags (+6)
     *   Entry (12B): u32 off (+0), u16 cp (+4), i8 bx (+6), i8 by (+7), u8 w (+8), u8 h (+9), u8 adv (+10), u8 flags (+11) */
    u16 lh = hud_rd16(fb + 0u), cnt = hud_rd16(fb + 4u);
    if (lh == 0u || cnt == 0u) return 0;
    const u8 *tbl = fb + 8u;
    int lo = 0, hi = (int)cnt - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const u8 *e = tbl + (u32)mid * 12u;
        u16 k = hud_rd16(e + 4u);
        if (k == cp) {
            out->off = hud_rd32(e + 0u);
            out->cp  = k;
            out->bx  = (i8)e[6];
            out->by  = (i8)e[7];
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

static inline u32 hud_gl_a(const hud_gl_t *g, const u8 *blob, int sx, int sy)
{
    if (sx < 0 || sy < 0 || sx >= (int)g->w || sy >= (int)g->h) return 0u;
    u32 rb = ((u32)g->w + 1u) >> 1;
    u8 b = blob[g->off + (u32)sy * rb + ((u32)sx >> 1)];
    return (((sx & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u)) * 17u;
}

/* Measure ASCII string rendered with font fb at scale_q8 (256=1.0) and extra letter tracking */
static int hud_measure_text(const u8 *fb, const char *s, int scale_q8, int track_px)
{
    if (!fb || !s || !*s) return 0;
    int w = 0, n = 0;
    while (*s) {
        u16 cp = (u8)*s++;
        hud_gl_t g; const u8 *blob = 0; u16 lh = 0;
        if (hud_find_glyph(fb, cp, &g, &blob, &lh)) w += ((int)g.adv * scale_q8 + 128) >> 8;
        else w += (8 * scale_q8) >> 8;
        n++;
    }
    if (n > 1) w += (n - 1) * track_px;
    return w;
}

/* Sample glyph alpha with exact area-box integration when downscaling (<256)
 * and pixel-centered bilinear interpolation when upscaling (>256). */
static u32 hud_sample_glyph_a(const hud_gl_t *g, const u8 *blob, int px, int py, int scale_q8, int inv_s_q8)
{
    if (scale_q8 == 256) return hud_gl_a(g, blob, px, py);
    if (scale_q8 < 256) {
        int sx0_q8 = px * inv_s_q8, sx1_q8 = sx0_q8 + inv_s_q8;
        int sy0_q8 = py * inv_s_q8, sy1_q8 = sy0_q8 + inv_s_q8;
        int ix0 = sx0_q8 >> 8, ix1 = (sx1_q8 - 1) >> 8;
        int iy0 = sy0_q8 >> 8, iy1 = (sy1_q8 - 1) >> 8;
        if (ix0 < 0) ix0 = 0;
        if (iy0 < 0) iy0 = 0;
        if (ix1 >= (int)g->w) ix1 = (int)g->w - 1;
        if (iy1 >= (int)g->h) iy1 = (int)g->h - 1;
        u32 total_w = (u32)(sx1_q8 - sx0_q8) * (u32)(sy1_q8 - sy0_q8);
        if (ix0 > ix1 || iy0 > iy1 || total_w == 0u) return 0u;
        u32 sum = 0u;
        for (int iy = iy0; iy <= iy1; iy++) {
            int y_lo = iy << 8;       if (y_lo < sy0_q8) y_lo = sy0_q8;
            int y_hi = (iy + 1) << 8; if (y_hi > sy1_q8) y_hi = sy1_q8;
            u32 wy = (u32)(y_hi - y_lo);
            u32 row_sum = 0u;
            for (int ix = ix0; ix <= ix1; ix++) {
                int x_lo = ix << 8;       if (x_lo < sx0_q8) x_lo = sx0_q8;
                int x_hi = (ix + 1) << 8; if (x_hi > sx1_q8) x_hi = sx1_q8;
                row_sum += hud_gl_a(g, blob, ix, iy) * (u32)(x_hi - x_lo);
            }
            sum += row_sum * wy;
        }
        u32 a = (sum + (total_w >> 1)) / total_w;
        /* Subtle stem-crispness gamma for Futura-Medium downscales: trims outer box-filter haze toward X2D Book weight */
        if (a > 0u && a < 255u) {
            a = (a + ((a * a + 128u) >> 8)) >> 1;
        }
        return a;
    }
    int sx_q8 = ((px * 2 + 1) * inv_s_q8 - 256) >> 1;
    int sy_q8 = ((py * 2 + 1) * inv_s_q8 - 256) >> 1;
    int sx0 = (sx_q8 < 0) ? -1 : (sx_q8 >> 8);
    int sy0 = (sy_q8 < 0) ? -1 : (sy_q8 >> 8);
    u32 fx = (u32)(sx_q8 - (sx0 << 8));
    u32 fy = (u32)(sy_q8 - (sy0 << 8));
    u32 a00 = hud_gl_a(g, blob, sx0,     sy0);
    u32 a10 = hud_gl_a(g, blob, sx0 + 1, sy0);
    u32 a01 = hud_gl_a(g, blob, sx0,     sy0 + 1);
    u32 a11 = hud_gl_a(g, blob, sx0 + 1, sy0 + 1);
    u32 top = (a00 * (256u - fx) + a10 * fx + 128u) >> 8;
    u32 bot = (a01 * (256u - fx) + a11 * fx + 128u) >> 8;
    return (top * (256u - fy) + bot * fy + 128u) >> 8;
}

static int hud_fit_scale(const u8 *fb, const char *s, int target_sc, int max_w)
{
    int w = hud_measure_text(fb, s, target_sc, 0);
    if (w <= max_w || w <= 0) return target_sc;
    int sc = (target_sc * max_w) / w;
    while (sc > 88 && hud_measure_text(fb, s, sc, 0) > max_w) sc -= 2;
    return (sc < 88) ? 88 : sc;
}

/* Draw crisp AA ASCII text (align: 0=left, 1=center, 2=right; shadow: 1=optical drop shadow, NO box!) */
static void hud_draw_text(const hud_cv_t *c, const u8 *fb, const char *s, int x, int y,
                          int scale_q8, int track_px, u32 col, int align, int shadow)
{
    if (!fb || !s || !*s || scale_q8 < 48) return;
    u16 lh = hud_rd16(fb);
    int out_lh = ((int)lh * scale_q8 + 128) >> 8;
    if (y + out_lh + 4 <= c->ry || y - 4 >= c->ry + c->rh) return;

    int cx = x;
    if (align == 1) cx = x - hud_measure_text(fb, s, scale_q8, track_px) / 2;
    else if (align == 2) cx = x - hud_measure_text(fb, s, scale_q8, track_px);

    u32 cr = (col >> 24) & 0xffu, cg = (col >> 16) & 0xffu, cb = (col >> 8) & 0xffu, ca = col & 0xffu;
    int inv_s_q8 = (65536 + (scale_q8 >> 1)) / scale_q8;

    while (*s) {
        u16 cp = (u8)*s++;
        hud_gl_t g; const u8 *blob = 0;
        if (!hud_find_glyph(fb, cp, &g, &blob, &lh)) {
            cx += ((8 * scale_q8) >> 8) + track_px;
            continue;
        }
        if (g.w > 0u && g.h > 0u) {
            int dx0 = cx + (((int)g.bx * scale_q8 + 128) >> 8);
            int dy0 = y  + (((int)g.by * scale_q8 + 128) >> 8);
            int dw  = (scale_q8 == 256) ? (int)g.w : (((int)g.w * scale_q8 + 255) >> 8);
            int dh  = (scale_q8 == 256) ? (int)g.h : (((int)g.h * scale_q8 + 255) >> 8);
            int pass_start = shadow ? 0 : 1;

            for (int pass = pass_start; pass < 2; pass++) {
                int ox = (pass == 0) ? 1 : 0;
                int oy = (pass == 0) ? 1 : 0;
                int yy0 = dy0 + oy; if (yy0 < c->ry) yy0 = c->ry;
                int yy1 = dy0 + oy + dh; if (yy1 > c->ry + c->rh) yy1 = c->ry + c->rh;

                for (int yy = yy0; yy < yy1; yy++) {
                    int py = yy - (dy0 + oy);
                    for (int px = 0; px < dw; px++) {
                        u32 a = hud_sample_glyph_a(&g, blob, px, py, scale_q8, inv_s_q8);
                        if (a < 4u) continue;
                        u32 fa = (a * ca + 127u) / 255u;
                        u32 pcol = (pass == 0)
                                 ? HUD_RGBA(0, 0, 0, (fa * 188u + 127u) / 255u)
                                 : HUD_RGBA(cr, cg, cb, fa);
                        hud_put(c, dx0 + ox + px, yy, pcol);
                    }
                }
            }
        }
        cx += (((int)g.adv * scale_q8 + 128) >> 8) + track_px;
    }
}

/* ---- 4. Apple-Style Circular Battery Ring (Green >20%, Red <=20%, Rounded Caps, Aspect-Corrected!) ---- */
static void hud_draw_apple_battery(const hud_cv_t *c, int cx, int cy, int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    /* Match Mode Circle: rx=23, ry=19 fills 48px black bar (x=817..863) with thinner crisp ring! */
    int rx = 23, ry = 19;
    int y0 = cy - ry - 2; if (y0 < c->ry) y0 = c->ry;
    int y1 = cy + ry + 2; if (y1 >= c->ry + c->rh) y1 = c->ry + c->rh - 1;
    if (y0 > y1) return;

    int is_low = (pct <= 20);
    u32 col_track = HUD_RGBA(56, 60, 68, 224);
    u32 col_ring  = is_low ? HUD_RGBA(255, 69, 58, 255)  : HUD_RGBA(48, 209, 88, 255); /* Apple Red vs Apple Green */
    u32 col_txt   = is_low ? HUD_RGBA(255, 102, 92, 255) : HUD_RGBA(248, 250, 254, 255);

    int sweep_qdeg = (pct * 1440 + 50) / 100; /* 0..1440 quarter-degrees */

    int r_in2    = 230 * 230;
    int r_out2   = 256 * 256;
    int r_aa_in  = 218 * 218;
    int r_aa_out = 266 * 266;

    /* Compute rounded end-cap centers for start (0 deg = 12 o'clock) and end (pct*360 deg) */
    int cap_r_mid = 243;
    int cap_rad2  = 15 * 15;
    int s_sin = 0, s_cos = 255, e_sin = 0, e_cos = 255;
    if (pct > 0 && pct < 100) {
        hud_cw_sincos((pct * 360 + 50) / 100, &e_sin, &e_cos);
    }
    int scx_q8 = (cap_r_mid * s_sin) >> 8, scy_q8 = -(cap_r_mid * s_cos) >> 8;
    int ecx_q8 = (cap_r_mid * e_sin) >> 8, ecy_q8 = -(cap_r_mid * e_cos) >> 8;

    int x0 = cx - rx - 1; if (x0 < 816) x0 = 816;
    int x1 = cx + rx + 1; if (x1 >= (int)HUD_W) x1 = (int)HUD_W - 1;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int ny = (dy * 256) / ry;
        int ny2 = ny * ny;
        for (int x = x0; x <= x1; x++) {
            int dx = x - cx;
            int nx = (dx * 256) / rx;
            int d2 = nx * nx + ny2;
            if (d2 < r_aa_in || d2 > r_aa_out) continue;

            /* Smooth 1px anti-aliased ring edge alpha */
            u32 ra = 255u;
            if (d2 < r_in2)       ra = (u32)(((d2 - r_aa_in) * 255) / (r_in2 - r_aa_in));
            else if (d2 > r_out2) ra = (u32)(((r_aa_out - d2) * 255) / (r_aa_out - r_out2));

            /* Track ring always drawn underneath */
            u32 ta = ((col_track & 0xffu) * ra) / 255u;
            hud_put(c, x, y, (col_track & 0xffffff00u) | ta);

            /* Check if inside active progress arc OR rounded start/end caps */
            if (pct > 0) {
                int in_arc = (pct >= 100);
                if (!in_arc) {
                    int ang = hud_cw_qdeg(nx, ny);
                    if (ang <= sweep_qdeg) in_arc = 1;
                    else {
                        int dxs = nx - scx_q8, dys = ny - scy_q8;
                        int dxe = nx - ecx_q8, dye = ny - ecy_q8;
                        if (dxs * dxs + dys * dys <= cap_rad2 || dxe * dxe + dye * dye <= cap_rad2) {
                            in_arc = 1;
                        }
                    }
                }
                if (in_arc) {
                    hud_put(c, x, y, (col_ring & 0xffffff00u) | ra);
                }
            }
        }
    }

    /* Crisp centered percentage digits inside the ring */
    char pb[6];
    char *p = pb;
    if (pct >= 100) { *p++ = '1'; *p++ = '0'; *p++ = '0'; }
    else if (pct >= 10) { *p++ = (char)('0' + pct / 10); *p++ = (char)('0' + pct % 10); }
    else { *p++ = (char)('0' + pct); }
    *p = '\0';

    const u8 *fn = g_hud_fwm ? g_hud_fwm : g_hud_f0;
    int sc_q8 = (pct >= 100) ? 124 : 148;
    u16 lh = fn ? hud_rd16(fn) : 20u;
    int th = ((int)lh * sc_q8 + 128) >> 8;
    hud_draw_text(c, fn, pb, cx, cy - th / 2 - 1, sc_q8, 0, col_txt, 1, 0);
}

/* ---- 4b. Aspect-Corrected Circular Mode Badge (Same size & height as Battery Ring, fills 48px bar!) ---- */
static void hud_draw_mode_circle(const hud_cv_t *c, int cx, int cy, const char *mode_str, u32 col_ring, u32 col_txt)
{
    int rx = 23, ry = 19; /* Exact match with Battery Ring (x=1..47, y=9..47) */
    int y0 = cy - ry - 2; if (y0 < c->ry) y0 = c->ry;
    int y1 = cy + ry + 2; if (y1 >= c->ry + c->rh) y1 = c->ry + c->rh - 1;
    if (y0 > y1) return;

    u32 col_fill = HUD_RGBA(14, 16, 20, 240);
    int r_in2    = 230 * 230;
    int r_out2   = 256 * 256;
    int r_aa_in  = 218 * 218;
    int r_aa_out = 266 * 266;

    int x0 = cx - rx - 1; if (x0 < 0) x0 = 0;
    int x1 = cx + rx + 1; if (x1 >= 48) x1 = 47;
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        int ny = (dy * 256) / ry;
        int ny2 = ny * ny;
        for (int x = x0; x <= x1; x++) {
            int dx = x - cx;
            int nx = (dx * 256) / rx;
            int d2 = nx * nx + ny2;
            if (d2 > r_aa_out) continue;

            if (d2 < r_in2) {
                hud_put(c, x, y, col_fill);
            }
            if (d2 >= r_aa_in) {
                u32 ra = 255u;
                if (d2 < r_in2)       ra = (u32)(((d2 - r_aa_in) * 255) / (r_in2 - r_aa_in));
                else if (d2 > r_out2) ra = (u32)(((r_aa_out - d2) * 255) / (r_aa_out - r_out2));
                hud_put(c, x, y, (col_ring & 0xffffff00u) | ra);
            }
        }
    }

    const u8 *fn = g_hud_fwm ? g_hud_fwm : g_hud_f1;
    const char *ms = (mode_str && mode_str[0]) ? mode_str : "A";
    int sc_q8 = (ms[1] != '\0' && ms[2] != '\0') ? 132 : ((ms[1] != '\0') ? 160 : 204);
    u16 lh = fn ? hud_rd16(fn) : 20u;
    int th = ((int)lh * sc_q8 + 128) >> 8;
    hud_draw_text(c, fn, ms, cx, cy - th / 2 - 1, sc_q8, 0, col_txt, 1, 0);
}

/* ---- 4c. Smooth Anti-Aliased Minimalist Flash Mode Vector Icon (OFF / AUTO / ON / SLOW) ---- */
static void hud_draw_flash_icon(const hud_cv_t *c, int cx, int cy, u8 flash_mode, u32 c_white, u32 c_amber, u32 c_dim)
{
    if (cy + 18 <= c->ry || cy - 18 >= c->ry + c->rh) return;
    u32 col = (flash_mode == HUD_FLASH_OFF) ? c_dim :
              (flash_mode == HUD_FLASH_ON)  ? c_amber : c_white;

    int bx = (flash_mode == HUD_FLASH_AUTO || flash_mode == HUD_FLASH_SLOW) ? (cx - 6) : cx;
    hud_aa_line(c, bx + 4, cy - 12, bx - 5, cy + 0, 192, col);
    hud_aa_line(c, bx - 5, cy + 0,  bx + 5, cy + 0, 192, col);
    hud_aa_line(c, bx + 5, cy + 0,  bx - 4, cy + 12, 192, col);

    if (flash_mode == HUD_FLASH_OFF) {
        u32 sl = HUD_RGBA(158, 164, 176, 224);
        hud_aa_line(c, bx - 10, cy - 10, bx + 10, cy + 10, 176, sl);
    } else if (flash_mode == HUD_FLASH_AUTO || flash_mode == HUD_FLASH_SLOW) {
        const u8 *fn = g_hud_fwm ? g_hud_fwm : g_hud_f0;
        const char *tag = (flash_mode == HUD_FLASH_AUTO) ? "A" : "S";
        hud_draw_text(c, fn, tag, bx + 12, cy - 7, 132, 0, c_white, 1, 0);
    }
}

/* ---- 4d. Smooth Anti-Aliased Minimalist Metering Mode Vector Icon (Multi / Center / Spot) ---- */
static void hud_draw_metering_icon(const hud_cv_t *c, int cx, int cy, u8 meter_mode, u32 col)
{
    if (cy + 16 <= c->ry || cy - 16 >= c->ry + c->rh) return;
    /* Crisp 1.5px AA outer rounded viewfinder frame (32x22 inside 48px bar) */
    hud_aa_stroke_rrect(c, cx - 16, cy - 11, 32, 22, 4, 176, col);

    if (meter_mode == HUD_METER_SPOT) {
        hud_aa_fill_ellipse(c, cx, cy, 4, 3, col);
    } else if (meter_mode == HUD_METER_CENTER) {
        int rx = 8, ry = 6;
        int r_in2 = 176 * 176, r_out2 = 256 * 256;
        int r_aa_in = 148 * 148, r_aa_out = 284 * 284;
        int y0 = cy - ry - 1; if (y0 < c->ry) y0 = c->ry;
        int y1 = cy + ry + 1; if (y1 >= c->ry + c->rh) y1 = c->ry + c->rh - 1;
        u32 ca = col & 0xffu;
        for (int y = y0; y <= y1; y++) {
            int ny = ((y - cy) * 256) / ry, ny2 = ny * ny;
            for (int x = cx - rx - 1; x <= cx + rx + 1; x++) {
                int nx = ((x - cx) * 256) / rx;
                int d2 = nx * nx + ny2;
                if (d2 < r_aa_in || d2 > r_aa_out) continue;
                u32 aa = 255u;
                if (d2 < r_in2)       aa = (u32)(((d2 - r_aa_in) * 255) / (r_in2 - r_aa_in));
                else if (d2 > r_out2) aa = (u32)(((r_aa_out - d2) * 255) / (r_aa_out - r_out2));
                u32 fa = (ca * aa + 127u) / 255u;
                if (fa > 0u) hud_put(c, x, y, (col & 0xffffff00u) | fa);
            }
        }
    } else {
        hud_aa_fill_ellipse(c, cx, cy, 4, 3, col);
        hud_aa_line(c, cx - 10, cy - 6, cx - 6,  cy - 6, 144, col);
        hud_aa_line(c, cx - 10, cy - 6, cx - 10, cy - 3, 144, col);
        hud_aa_line(c, cx + 6,  cy - 6, cx + 10, cy - 6, 144, col);
        hud_aa_line(c, cx + 10, cy - 6, cx + 10, cy - 3, 144, col);
        hud_aa_line(c, cx - 10, cy + 6, cx - 6,  cy + 6, 144, col);
        hud_aa_line(c, cx - 10, cy + 3, cx - 10, cy + 6, 144, col);
        hud_aa_line(c, cx + 6,  cy + 6, cx + 10, cy + 6, 144, col);
        hud_aa_line(c, cx + 10, cy + 3, cx + 10, cy + 6, 144, col);
    }
}

/* ---- 4e. White Balance Stack in 48px Left Bar (AWB -> 2 lines A/WB; handles AWBc, Kelvin, DAY..WB4) ---- */
static void hud_draw_wb_stack(const hud_cv_t *c, const u8 *fb, int lx, int y_top, int slot_h, const char *wbs, u32 col)
{
    if (!fb || !wbs || !wbs[0]) return;
    if (wbs[0] == 'A' && wbs[1] == 'W' && wbs[2] == 'B' && wbs[3] == '\0') {
        hud_draw_text(c, fb, "A",  lx, y_top,      168, 0, col, 1, 0);
        hud_draw_text(c, fb, "WB", lx, y_top + 20, 168, 0, col, 1, 0);
        return;
    }
    if (wbs[0] == 'A' && wbs[1] == 'W' && wbs[2] == 'B' && wbs[3] == 'c' && wbs[4] == '\0') {
        int sc2 = hud_fit_scale(fb, "WBc", 162, 44);
        hud_draw_text(c, fb, "A",   lx, y_top,      164, 0, col, 1, 0);
        hud_draw_text(c, fb, "WBc", lx, y_top + 20, sc2, 0, col, 1, 0);
        return;
    }
    int len = 0;
    while (wbs[len] && len < 7) len++;
    if (len >= 4 && wbs[len - 1] == 'K') {
        char knum[8];
        for (int i = 0; i < len - 1; i++) knum[i] = wbs[i];
        knum[len - 1] = '\0';
        int sc1 = hud_fit_scale(fb, knum, 158, 44);
        hud_draw_text(c, fb, knum, lx, y_top + 2,  sc1, 0, col, 1, 0);
        hud_draw_text(c, fb, "K",  lx, y_top + 20, 144, 0, col, 1, 0);
        return;
    }
    int sc = hud_fit_scale(fb, wbs, 168, 44);
    u16 lh = hud_rd16(fb);
    int out_lh = ((int)lh * sc + 128) >> 8;
    int wy = y_top + (slot_h - out_lh) / 2;
    hud_draw_text(c, fb, wbs, lx, wy, sc, 0, col, 1, 0);
}

/* ---- 4f. Hasselblad-Style Edge Spirit Level (Zero ticks/mask, AA hollow ring + dot, band-clipped) ---- */
static int hud_level_offset(int deg10, int max_px)
{
    int neg = (deg10 < 0);
    int a = neg ? -deg10 : deg10;
    if (a > 150) a = 150;
    int px = (a * max_px + 75) / 150;
    if (px > max_px) px = max_px;
    return neg ? -px : px;
}

static void hud_aa_ring(const hud_cv_t *c, int cx, int cy, int rx, int ry, u32 col)
{
    int y0 = cy - ry - 1; if (y0 < c->ry) y0 = c->ry;
    int y1 = cy + ry + 1; if (y1 >= c->ry + c->rh) y1 = c->ry + c->rh - 1;
    if (y0 > y1) return;
    u32 ca = col & 0xffu;
    const int r_aa_in = 204 * 204, r_in2 = 224 * 224, r_out2 = 256 * 256, r_aa_out = 276 * 276;
    for (int y = y0; y <= y1; y++) {
        int ny = ((y - cy) * 256) / ry, ny2 = ny * ny;
        for (int x = cx - rx - 1; x <= cx + rx + 1; x++) {
            int nx = ((x - cx) * 256) / rx;
            int d2 = nx * nx + ny2;
            if (d2 < r_aa_in || d2 > r_aa_out) continue;
            u32 aa = 255u;
            if (d2 < r_in2)       aa = (u32)(((d2 - r_aa_in) * 255) / (r_in2 - r_aa_in));
            else if (d2 > r_out2) aa = (u32)(((r_aa_out - d2) * 255) / (r_aa_out - r_out2));
            u32 fa = (ca * aa + 127u) / 255u;
            if (fa > 0u) hud_put(c, x, y, (col & 0xffffff00u) | fa);
        }
    }
}

static void hud_draw_level_axis(const hud_cv_t *c, int cx, int cy, int lo_span, int hi_span,
                                int off, int vert, int ok)
{
    const int rx = 18, ry = 15; /* 80% of battery ring (23x19) */
    int pad = vert ? (hi_span + 1) : (ry + 1);
    if (cy + pad < c->ry || cy - (vert ? lo_span + 1 : pad) >= c->ry + c->rh) return;

    u32 col_ring = ok ? HUD_RGBA(48, 209, 88, 255) : HUD_RGBA(252, 253, 255, 245);
    u32 col_line = ok ? HUD_RGBA(48, 209, 88, 210) : HUD_RGBA(252, 253, 255, 175);

    if (vert) {
        if (lo_span > ry) hud_fill_rect(c, cx, cy - lo_span, 1, lo_span - ry, col_line);
        if (hi_span > ry) hud_fill_rect(c, cx, cy + ry + 1, 1, hi_span - ry, col_line);
        hud_aa_ring(c, cx, cy, rx, ry, col_ring);
        hud_aa_fill_ellipse(c, cx, cy + off, 15, 12, col_ring);
    } else {
        if (lo_span > rx) hud_fill_rect(c, cx - lo_span, cy, lo_span - rx, 1, col_line);
        if (hi_span > rx) hud_fill_rect(c, cx + rx + 1, cy, hi_span - rx, 1, col_line);
        hud_aa_ring(c, cx, cy, rx, ry, col_ring);
        hud_aa_fill_ellipse(c, cx + off, cy, 15, 12, col_ring);
    }
}

static void hud_draw_spirit_level(const hud_cv_t *c, const gx9_hud_state_t *st, int fn_open)
{
    if (!st->level_valid) return;

    int r_ok = (st->roll10 >= -5 && st->roll10 <= 5);
    int p_ok = (st->pitch10 >= -5 && st->pitch10 <= 5);

    if (st->level_ori == 8u) {
        /* Portrait CCW (-90 deg, grip on top):
         *   Physical bottom = LCD left  (vertical bar at x=78, y=70..410) -> ROLL
         *   Physical right  = LCD bottom (horizontal bar at y=420, x=247..617) -> PITCH */
        int r_off = r_ok ? 0 : hud_level_offset(st->roll10, 158);
        int p_off = p_ok ? 0 : hud_level_offset(st->pitch10, 170);
        hud_draw_level_axis(c, 78, 240, 170, 170, r_off, 1, r_ok);
        hud_draw_level_axis(c, 432, 420, 185, 185, p_off, 0, p_ok);
    } else if (st->level_ori == 6u) {
        /* Portrait CW (+90 deg, grip on bottom):
         *   Physical bottom = LCD right (vertical bar at x=774, y=52..345, yields on Fn open) -> ROLL
         *   Physical right  = LCD top   (horizontal bar at y=58, x=247..617) -> PITCH */
        int p_off = p_ok ? 0 : -hud_level_offset(st->pitch10, 170);
        hud_draw_level_axis(c, 432, 58, 185, 185, p_off, 0, p_ok);
        if (!fn_open) {
            int r_off = r_ok ? 0 : -hud_level_offset(st->roll10, 133);
            hud_draw_level_axis(c, 774, 198, 146, 147, r_off, 1, r_ok);
        }
    } else if (st->level_ori == 3u) {
        /* Upside-down landscape (180 deg): inverted roll & pitch signs */
        int r_off = r_ok ? 0 : -hud_level_offset(st->roll10, 170);
        hud_draw_level_axis(c, 432, 420, 185, 185, r_off, 0, r_ok);
        if (!fn_open) {
            int p_off = p_ok ? 0 : hud_level_offset(st->pitch10, 133);
            hud_draw_level_axis(c, 774, 198, 146, 147, p_off, 1, p_ok);
        }
    } else {
        /* Normal landscape (ori == 1 or 0):
         *   1) Bottom horizontal bar: length 370 (x=247..617), cy=420 clear of y>=439 params -> ROLL
         *   2) Right vertical bar: x=774, y=52..345 (below battery, above Fn), yields when Fn open -> PITCH */
        int r_off = r_ok ? 0 : hud_level_offset(st->roll10, 170);
        hud_draw_level_axis(c, 432, 420, 185, 185, r_off, 0, r_ok);
        if (!fn_open) {
            int p_off = p_ok ? 0 : -hud_level_offset(st->pitch10, 133);
            hud_draw_level_axis(c, 774, 198, 146, 147, p_off, 1, p_ok);
        }
    }
}

/* ---- 4g. Minimalist 4:3 Live View Composition Grids (Zero FPU, Band-Clipped, Fn-Yielding) ---- */
static void hud_grid_hline(const hud_cv_t *c, const gx9_hud_state_t *st, int fn_open, int y, u32 col)
{
    if (y < c->ry || y >= c->ry + c->rh) return;
    int x1 = fn_open ? (int)HUD_FN_OPEN_X0 :
             ((st->preserve_fn && y >= (int)HUD_NATIVE_FN_Y0 && y < (int)HUD_NATIVE_FN_Y1) ? (int)HUD_NATIVE_FN_X0 : 816);
    if (x1 > 48) hud_fill_rect(c, 48, y, x1 - 48, 1, col);
}

static void hud_grid_vline(const hud_cv_t *c, int fn_open, int x, u32 col)
{
    if (fn_open && x >= (int)HUD_FN_OPEN_X0) return;
    int y1 = c->ry + c->rh;
    if (y1 > 436) y1 = 436; /* Keep bottom floating exposure row clear */
    if (c->ry < y1) hud_fill_rect(c, x, c->ry, 1, y1 - c->ry, col);
}

static void hud_draw_grid(const hud_cv_t *c, const gx9_hud_state_t *st, int fn_open)
{
    u8 mode = st->hud_grid;
    if (mode == HUD_GRID_OFF || mode >= HUD_GRID_COUNT) return;
    const u32 col = HUD_RGBA(252, 253, 255, 84);

    if (mode == HUD_GRID_THIRDS) {
        hud_grid_vline(c, fn_open, 304, col);
        hud_grid_vline(c, fn_open, 560, col);
        hud_grid_hline(c, st, fn_open, 160, col);
        hud_grid_hline(c, st, fn_open, 320, col);
    } else if (mode == HUD_GRID_GRID16) {
        hud_grid_vline(c, fn_open, 240, col);
        hud_grid_vline(c, fn_open, 432, col);
        hud_grid_vline(c, fn_open, 624, col);
        hud_grid_hline(c, st, fn_open, 120, col);
        hud_grid_hline(c, st, fn_open, 240, col);
        hud_grid_hline(c, st, fn_open, 360, col);
    } else if (mode == HUD_GRID_GOLDEN) {
        hud_grid_vline(c, fn_open, 341, col);
        hud_grid_vline(c, fn_open, 523, col);
        hud_grid_hline(c, st, fn_open, 183, col);
        hud_grid_hline(c, st, fn_open, 297, col);
    } else if (mode == HUD_GRID_DIAG) {
        int y0 = c->ry;
        int y1 = c->ry + c->rh;
        if (y1 > 480) y1 = 480;
        for (int yy = y0; yy < y1; yy++) {
            int xmax = fn_open ? (int)HUD_FN_OPEN_X0 :
                       ((st->preserve_fn && yy >= (int)HUD_NATIVE_FN_Y0 && yy < (int)HUD_NATIVE_FN_Y1) ? (int)HUD_NATIVE_FN_X0 : 816);
            int dx = (yy * 767 + 239) / 479;
            int xa = 48 + dx;
            int xb = 815 - dx;
            if (xa >= 48 && xa < xmax) hud_put(c, xa, yy, col);
            if (xb != xa && xb >= 48 && xb < xmax) hud_put(c, xb, yy, col);
        }
    }
}

int gx9_hud_level_axis_rects(const gx9_hud_state_t *st, u32 roll_rect[4], u32 pitch_rect[4])
{
    for (u32 i = 0u; i < 4u; i++) {
        if (roll_rect)  roll_rect[i]  = 0u;
        if (pitch_rect) pitch_rect[i] = 0u;
    }
    if (!st || !st->level_valid) return 0;
    int fn_open = (st->fn_drawer_open != 0u);
    if (st->level_ori == 8u) {
        if (roll_rect)  { roll_rect[0]  = 58u;  roll_rect[1]  = 69u;  roll_rect[2]  = 40u;  roll_rect[3]  = 343u; }
        if (pitch_rect) { pitch_rect[0] = 244u; pitch_rect[1] = 404u; pitch_rect[2] = 376u; pitch_rect[3] = 33u;  }
    } else if (st->level_ori == 6u) {
        if (roll_rect && !fn_open) { roll_rect[0] = 754u; roll_rect[1] = 51u; roll_rect[2] = 40u; roll_rect[3] = 296u; }
        if (pitch_rect) { pitch_rect[0] = 244u; pitch_rect[1] = 42u; pitch_rect[2] = 376u; pitch_rect[3] = 33u; }
    } else {
        if (roll_rect)  { roll_rect[0]  = 244u; roll_rect[1]  = 404u; roll_rect[2]  = 376u; roll_rect[3]  = 33u;  }
        if (pitch_rect && !fn_open) { pitch_rect[0] = 754u; pitch_rect[1] = 51u; pitch_rect[2] = 40u; pitch_rect[3] = 296u; }
    }
    return 1;
}

void gx9_hud_render_level_rect(const gx9_hud_state_t *st, u32 rx, u32 ry, u32 rw, u32 rh, u32 *out_buf)
{
    if (!st || !out_buf || rw == 0u || rh == 0u) return;
    u32 n_px = rw * rh;
    for (u32 i = 0u; i < n_px; i++) out_buf[i] = 0u;

    hud_cv_t cv;
    cv.buf = out_buf;
    cv.rx  = (int)rx;
    cv.ry  = (int)ry;
    cv.rw  = (int)rw;
    cv.rh  = (int)rh;

    int fn_open = (st->fn_drawer_open != 0u);
    hud_draw_grid(&cv, st, fn_open);
    hud_draw_spirit_level(&cv, st, fn_open);
}

/* ---- 7. Main Band Renderer for v12.0 Authentic Hardware-Bound 3:2 Minimalist HUD ---- */
void gx9_hud_render_band(const gx9_hud_state_t *st, u32 ry, u32 rh, u32 *out_buf)
{
    if (!st || !out_buf || rh == 0u) return;
    u32 n_px = HUD_W * rh;
    for (u32 i = 0u; i < n_px; i++) out_buf[i] = 0u;

    hud_cv_t cv;
    cv.buf = out_buf;
    cv.rx  = 0;
    cv.ry  = (int)ry;
    cv.rw  = (int)HUD_W;
    cv.rh  = (int)rh;

    /* 0. Pure jet-black left/right 3:2 pillarboxes (48px each = 0..47 & 816..863; center 48..815 = 768px = exact 4:3 uncropped!)
     *    - When fn_drawer_open is set, yield ENTIRE right strip (x=708..863, y=0..479) for Panasonic's expanded Fn4..Fn8 drawer!
     *    - Otherwise when preserve_fn is set, keep x=800..863, y=200..439 transparent for the 3 collapsed native Fn tabs! */
    u32 col_bar = HUD_RGBA(0, 0, 0, 255);
    int fn_open = (st->fn_drawer_open != 0u);
    for (u32 ly = 0u; ly < rh; ly++) {
        u32 gy = ry + ly;
        u32 *row = out_buf + ly * HUD_W;
        for (u32 x = 0u; x < 48u; x++) row[x] = col_bar;
        if (!fn_open && !(st->preserve_fn && gy >= HUD_NATIVE_FN_Y0 && gy < HUD_NATIVE_FN_Y1)) {
            for (u32 x = 816u; x < HUD_W; x++) row[x] = col_bar;
        }
    }

    hud_draw_grid(&cv, st, fn_open);

    u32 c_orange = HUD_RGBA(244, 126,  44, 255); /* Hasselblad signature orange */
    u32 c_yellow = HUD_RGBA(250, 198,  52, 255); /* Active dial yellow underline */
    u32 c_gold   = HUD_RGBA(232, 194, 102, 255); /* Brightened Lumix gold */
    u32 c_white  = HUD_RGBA(252, 253, 255, 250);
    u32 c_sub    = HUD_RGBA(186, 192, 204, 236);
    u32 c_dim    = HUD_RGBA(126, 132, 146, 224);
    const u8 *fwm = g_hud_fwm ? g_hud_fwm : g_hud_f1;

    /* === A. LEFT BLACK PILLARBOX (x = 0..47, center lx = 24 — ZERO overlap with 4:3 photo!) === */
    int lx = 24;
    /* 1) Aspect-Corrected Perfect CIRCLE Exposure Mode Badge (y=12..44, mirrors right Apple Battery Ring!) */
    hud_draw_mode_circle(&cv, lx, 28, st->mode_str, c_orange, c_white);

    /* 2) LUT Active Badge [LUT] (y=56..80) */
    if (st->show_lut_badge && st->lut_enabled) {
        hud_fill_rrect(&cv, 3, 56, 42, 24, 5, HUD_RGBA(232, 194, 102, 36));
        hud_aa_stroke_rrect(&cv, 3, 56, 42, 24, 5, 160, c_gold);
        hud_draw_text(&cv, fwm, "LUT", lx, 57, 152, 0, c_gold, 1, 0);
    } else if (st->show_lut_badge) {
        hud_aa_stroke_rrect(&cv, 3, 56, 42, 24, 5, 144, HUD_RGBA(110, 116, 128, 136));
        hud_draw_text(&cv, fwm, "LUT", lx, 57, 152, 0, c_dim, 1, 0);
    }

    /* 3) Unified Hasselblad X2D-style Status Stack inside 48px bar (AF / Quality / 2-line A-WB / IS) */
    const char *afs = st->af_str[0] ? st->af_str : "AFS";
    hud_draw_text(&cv, fwm, afs, lx, 92, hud_fit_scale(fwm, afs, 168, 44), 0,
                  st->is_mf ? c_yellow : c_white, 1, 0);

    const char *qs = (st->qual_mode == HUD_QUAL_RAW)  ? "RAW" :
                     (st->qual_mode == HUD_QUAL_RAWJ) ? "R+J" : "JPG";
    hud_draw_text(&cv, fwm, qs, lx, 124, hud_fit_scale(fwm, qs, 162, 44), 0, c_sub, 1, 0);

    const char *wbs = st->wb_str[0] ? st->wb_str : "AWB";
    hud_draw_wb_stack(&cv, fwm, lx, 158, 46, wbs, c_sub);

    /* Compact [IS] stabilization badge (only when stabilizer is ON) */
    if (st->is_stabilized) {
        hud_aa_stroke_rrect(&cv, 5, 218, 38, 22, 4, 144, HUD_RGBA(255, 255, 255, 108));
        hud_draw_text(&cv, fwm, "IS", lx, 219, 152, 0, c_sub, 1, 0);
    }

    /* 4) Smooth Anti-Aliased Flash Mode Vector Icon (y=302) & Metering Mode Vector Icon (y=366) */
    hud_draw_flash_icon(&cv, lx, 302, st->flash_mode, c_white, c_yellow, c_dim);
    hud_draw_metering_icon(&cv, lx, 366, st->meter_mode, c_sub);


    /* === B. RIGHT BLACK PILLARBOX (x = 816..863, center rx = 840) — hidden when native Fn drawer expanded! === */
    if (!fn_open) {
        int rx = 840;
        /* 1) Apple-Style Circular Battery Ring (y=12..44, Green >20%, Red <=20%, centered %) */
        hud_draw_apple_battery(&cv, rx, 28, (int)st->bat_pct);

        int ev_top = 72, ev_pitch = 8, tick_x = rx + 5;
        hud_draw_text(&cv, fwm, "+", tick_x, ev_top - 16, 124, 0, c_dim, 1, 0);
        for (int i = 0; i <= 12; i++) {
            int ty = ev_top + i * ev_pitch;
            int is_zero  = (i == 6);
            int is_major = ((i % 3) == 0);
            int lw = is_zero ? 19 : (is_major ? 12 : 6);
            int lh = is_major ? 2 : 1;
            u32 tc = is_zero ? c_white : (is_major ? c_sub : c_dim);
            hud_fill_rect(&cv, tick_x - lw / 2, ty - lh / 2, lw, lh, tc);
        }
        hud_draw_text(&cv, fwm, "-", tick_x, ev_top + 12 * ev_pitch + 2, 124, 0, c_dim, 1, 0);

        int ev3 = (int)st->ev_thirds;
        int ev_clamped = ev3;
        if (ev_clamped >  6) ev_clamped =  6;
        if (ev_clamped < -6) ev_clamped = -6;
        int cur_ev_y = ev_top + (6 - ev_clamped) * ev_pitch;
        hud_fill_ellipse(&cv, tick_x - 15, cur_ev_y, 4, 3, (ev3 == 0) ? c_white : c_orange);

        char evb[10];
        if (ev3 == 0) {
            evb[0] = '0'; evb[1] = '.'; evb[2] = '0'; evb[3] = '\0';
        } else {
            int a = (ev3 < 0) ? -ev3 : ev3;
            int w = a / 3, r = a % 3;
            evb[0] = (ev3 > 0) ? '+' : '-';
            evb[1] = (char)('0' + w);
            evb[2] = '.';
            evb[3] = (r == 0) ? '0' : ((r == 1) ? '3' : '7');
            evb[4] = '\0';
        }
        hud_draw_text(&cv, fwm, evb, rx, 180, 136, 0,
                      (ev3 == 0) ? c_sub : c_orange, 1, 0);

        /* (Rows y=200..439 in right bar are left 100% untouched for Panasonic's 3 real native Fn touch tabs!) */

        /* 4) Clock at Bottom-Right below native Fn tab (y=446) */
        if (st->clock_str[0]) {
            hud_draw_text(&cv, fwm, st->clock_str, rx, 446, 134, 0, c_sub, 1, 0);
        }
    }

    /* === C. TOP-LEFT SUBTLE FILM WHISPER INSIDE 4:3 (ZERO box, pure optical text!) === */
    if (st->lut_enabled && st->film_name[0]) {
        hud_fill_ellipse(&cv, 64, 24, 4, 3, c_gold);
        hud_draw_text(&cv, fwm, st->film_name, 76, 15, 134, 1, HUD_RGBA(248, 250, 254, 236), 0, 1);
    }

    /* === D. BOTTOM ZERO-BOX FLOATING READOUT (Shutter · Aperture · ISO · Equal-Height Live Histogram) === */
    char tv_s[16], av_s[12], iso_s[16];
    if (st->exif.tv_ok) {
        gx9_fmt_shutter(tv_s, st->exif.tv_apex256);
        int n = 0; while (tv_s[n]) n++;
        if (n > 1 && tv_s[n - 1] == 's') tv_s[n - 1] = '\0';
    } else {
        tv_s[0] = '-'; tv_s[1] = '-'; tv_s[2] = '\0';
    }

    if (st->exif.av_ok) {
        gx9_fmt_aperture(av_s, st->exif.av_apex256);
        if (av_s[0] == 'f' && av_s[1] == '/') {
            av_s[0] = 'F';
            int k = 1;
            while (av_s[k + 1]) { av_s[k] = av_s[k + 1]; k++; }
            av_s[k] = '\0';
        }
    } else {
        av_s[0] = 'F'; av_s[1] = '-'; av_s[2] = '-'; av_s[3] = '\0';
    }

    if (st->exif.iso_ok && st->exif.iso > 0u) {
        gx9_fmt_iso(iso_s, st->exif.iso);
    } else {
        iso_s[0] = 'I'; iso_s[1] = 'S'; iso_s[2] = 'O'; iso_s[3] = ' ';
        iso_s[4] = 'A'; iso_s[5] = '\0';
    }

    int y_num = 439, tx = fn_open ? 136 : 154, ax = fn_open ? 262 : 292;
    /* 1) Shutter Speed + Yellow Active Underline ONLY in S or M mode! */
    hud_draw_text(&cv, fwm, tv_s, tx, y_num, 232, 1, c_white, 1, 1);
    if (st->mode_kind == HUD_MODE_S || st->mode_kind == HUD_MODE_M) {
        int tw = hud_measure_text(fwm, tv_s, 232, 1);
        if (tw < 44) tw = 44;
        if (tw > 84) tw = 84;
        hud_fill_rect(&cv, tx - tw / 2, 470, tw, 1, HUD_RGBA(0, 0, 0, 165));
        hud_fill_rect(&cv, tx - tw / 2, 468, tw, 2, c_yellow);
    }

    /* 2) Aperture + Yellow Active Underline ONLY in A or M mode! */
    hud_draw_text(&cv, fwm, av_s, ax, y_num, 232, 1, c_white, 1, 1);
    if (st->mode_kind == HUD_MODE_A || st->mode_kind == HUD_MODE_M) {
        int aw = hud_measure_text(fwm, av_s, 232, 1);
        if (aw < 44) aw = 44;
        if (aw > 72) aw = 72;
        hud_fill_rect(&cv, ax - aw / 2, 470, aw, 1, HUD_RGBA(0, 0, 0, 165));
        hud_fill_rect(&cv, ax - aw / 2, 468, aw, 2, c_yellow);
    }

    /* 3) Live Real-Time ISO (shifts gently left if native Fn drawer expanded so zero overlap!) */
    hud_draw_text(&cv, fwm, iso_s, fn_open ? 426 : 492, y_num + 2, 198, 1, c_white, 1, 1);

    /* 4) Remaining Shots (rebalanced bottom row; OEM Plane A provides native live histogram) */
    char shb[10];
    if (st->shots_left >= 9999u) {
        shb[0] = '9'; shb[1] = '9'; shb[2] = '9'; shb[3] = '9'; shb[4] = '+'; shb[5] = '\0';
    } else {
        u32 v = st->shots_left;
        char tmp[8]; int n = 0;
        do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v && n < 7);
        int k = 0; while (n > 0) shb[k++] = tmp[--n];
        shb[k] = '\0';
    }
    hud_draw_text(&cv, fwm, shb, fn_open ? 644 : 726, y_num + 3, fn_open ? 176 : 188, 0, c_sub, 1, 1);

    /* === E. MINIMALIST EDGE SPIRIT LEVEL (Bottom Roll Bar + Right Pitch Bar, zero mask/box) === */
    hud_draw_spirit_level(&cv, st, fn_open);
}

void gx9_hud_render_full(const gx9_hud_state_t *st, u32 *out_864x480)
{
    if (!st || !out_864x480) return;
    for (u32 y = 0u; y < HUD_H; y += 16u) {
        gx9_hud_render_band(st, y, 16u, out_864x480 + y * HUD_W);
    }
}
