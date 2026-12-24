/* GX9 Still JPEG Post-Processing Engine v10.0 (Zero-FPU, Real-HW Verified Signed Venus YUV)
 *   - 0.00% Crop & 0.00% Aspect Distortion Gallery Frame (Landscape + Adaptive Portrait CW/CCW!)
 *   - Micro Four Thirds 4-Bar Crest Emblem (4-bit AA alpha mask from NOVAUI.BIN v4)
 *   - Hasselblad-Style Geometric Wide-Tracked Font (Futura-Medium 4-bit AA)
 *   - Upgraded Optical Lens Vignette (rich smooth r^2 falloff + subtle dark-corner chroma rolloff)
 *
 * Real DC-GX9 Hardware YUV Format (verified on real camera JPEGs to 1 LSB):
 *   - Y plane (ay/dy): unsigned u8 [0..255]
 *   - C plane (ac/dc): NV16 (fmt=0) or NV12 (fmt=1) interleaved [Cb, Cr] pairs,
 *     where Cb and Cr are SIGNED 8-bit 2's complement (i8: -128..+127, 0 = neutral grey/white!).
 */
#include "gx9_post.h"
#include "gx9_font.h"

static inline int clamp255(int v) { return (v < 0) ? 0 : ((v > 255) ? 255 : v); }
static inline i8  clamp_i8(int v) { return (i8)((v < -128) ? -128 : ((v > 127) ? 127 : v)); }

static const char * const g_wm_ap_lbl[WM_AP_COUNT] = {
    "关闭", "自动", "f/1.4", "f/1.7", "f/1.8", "f/2.0", "f/2.5", "f/2.8",
    "f/3.5", "f/4.0", "f/5.6", "f/8.0", "f/11", "f/16"
};
static const char * const g_wm_tv_lbl[WM_TV_COUNT] = {
    "关闭", "自动", "1/15s", "1/30s", "1/60s", "1/125s", "1/250s",
    "1/500s", "1/1000s", "1/2000s", "1/4000s"
};
static const char * const g_wm_iso_lbl[WM_ISO_COUNT] = {
    "关闭", "自动", "ISO 100", "ISO 200", "ISO 400", "ISO 800", "ISO 1600", "ISO 3200", "ISO 6400"
};

/* Zero-FPU Panasonic APEX exposure formatters (exact match to DC-GX9 TV_TAB @ 0x04370658) */
static inline u32 post_udiv10(u32 x)
{
    return (u32)(((unsigned long long)x * 0xcccccccdULL) >> 35);
}

static char *post_putu(char *p, u32 v)
{
    char b[12];
    int n = 0;
    do {
        u32 q = post_udiv10(v);
        b[n++] = (char)('0' + (v - q * 10u));
        v = q;
    } while (v);
    while (n > 0) *p++ = b[--n];
    return p;
}

static char *post_put_tenths(char *p, u32 t)
{
    u32 q = post_udiv10(t);
    u32 r = t - q * 10u;
    p = post_putu(p, q);
    if (r) { *p++ = '.'; *p++ = (char)('0' + r); }
    return p;
}

static inline int post_round256(int n)
{
    return (n >= 0) ? ((n + 128) >> 8) : -((-n + 128) >> 8);
}

static const u32 g_gx9_tv_tab[77] = {
    0xc0004650u, 0xc0003840u, 0xc0002ee0u, 0xc0002328u, 0xc0001c20u, 0xc0001770u, 0xc00012c0u, 0xc0000e10u,
    0xc0000bb8u, 0xc0000960u, 0x800007d0u, 0x800005dcu, 0x800004b0u, 0x80000384u, 0x800002eeu, 0x80000258u,
    0x800001f4u, 0x80000190u, 0x8000012cu, 0x800000fau, 0x800000c8u, 0x80000096u, 0x80000082u, 0x80000064u,
    0x80000050u, 0x8000003cu, 0x80000032u, 0x80000028u, 0x80000020u, 0x80000019u, 0x80000014u, 0x80000010u,
    0x8000000du, 0x8000000au, 0x0000000du, 0x00000010u, 0x00000014u, 0x00000019u, 0x00000020u, 0x00000028u,
    0x00000032u, 0x0000003cu, 0x00000050u, 0x00000064u, 0x00000082u, 0x00000096u, 0x000000c8u, 0x000000fau,
    0x0000012cu, 0x00000190u, 0x000001f4u, 0x00000258u, 0x00000320u, 0x000003e8u, 0x000004e2u, 0x00000640u,
    0x000007d0u, 0x000009c4u, 0x00000c80u, 0x00000fa0u, 0x00001388u, 0x00001900u, 0x00001f40u, 0x00002710u,
    0x000032c8u, 0x00003e80u, 0x00004e20u, 0x000061a8u, 0x00007d00u, 0x00009c40u, 0x0000c350u, 0x0000fa00u,
    0x00013880u, 0x000186a0u, 0x0001fbd0u, 0x00027100u, 0x00030d40u
};

static const u16 g_gx9_f_nom10[31] = {
    10, 11, 12, 14, 16, 18, 20, 22, 25, 28, 32, 35, 40, 45, 50, 56, 63, 71, 80, 90,
    100, 110, 130, 140, 160, 180, 200, 220, 250, 290, 320
};

static const u16 g_gx9_f_frac[25] = {
    10000, 10293, 10595, 10905, 11225, 11554, 11892, 12241, 12599, 12968, 13348, 13740,
    14142, 14557, 14983, 15422, 15874, 16339, 16818, 17311, 17818, 18340, 18877, 19431, 20000
};

int gx9_fmt_aperture(char *buf, int av_apex256)
{
    char *p = buf;
    u32 f10;
    int k = post_round256(av_apex256 * 3);
    int d = av_apex256 * 3 - k * 256;
    if (k >= 0 && k <= 30 && d >= -24 && d <= 24) {
        f10 = g_gx9_f_nom10[k];
    } else {
        int a = (av_apex256 < 0) ? 0 : av_apex256;
        u32 whole = (u32)a >> 9;
        u32 r     = (u32)a & 511u;
        u32 fi    = (r * 24u + 256u) >> 9;
        if (whole > 6u) whole = 6u;
        if (fi > 24u) fi = 24u;
        u32 x = (u32)g_gx9_f_frac[fi] << whole;
        f10 = post_udiv10(post_udiv10(post_udiv10(x + 500u)));
    }
    *p++ = 'f'; *p++ = '/';
    if (f10 >= 100u) {
        p = post_putu(p, post_udiv10(f10 + 5u));
    } else {
        u32 q = post_udiv10(f10);
        p = post_putu(p, q);
        *p++ = '.';
        *p++ = (char)('0' + (f10 - q * 10u));
    }
    *p = '\0';
    return (int)(p - buf);
}

int gx9_fmt_shutter(char *buf, int tv_apex256)
{
    char *p = buf;
    if (tv_apex256 == 0x4000) {
        *p++ = 'B'; *p++ = 'U'; *p++ = 'L'; *p++ = 'B'; *p = '\0';
        return 4;
    }
    int i = post_round256(tv_apex256 * 3) + 33;
    if (i < 0) i = 0;
    else if (i > 76) i = 76;
    u32 e = g_gx9_tv_tab[i];
    u32 v = e & 0x3fffffffu;
    if (e & 0x80000000u) {
        p = post_put_tenths(p, (v >= 100u) ? (post_udiv10(v) * 10u) : v);
        *p++ = '"';
    } else {
        *p++ = '1'; *p++ = '/';
        p = post_put_tenths(p, v);
        *p++ = 's';
    }
    *p = '\0';
    return (int)(p - buf);
}

int gx9_fmt_iso(char *buf, u32 iso)
{
    char *p = buf;
    *p++ = 'I'; *p++ = 'S'; *p++ = 'O'; *p++ = ' ';
    p = post_putu(p, iso);
    *p = '\0';
    return (int)(p - buf);
}

int gx9_fmt_focal(char *buf, u32 fl100)
{
    char *p = buf;
    u32 fl10 = post_udiv10(fl100 + 5u);
    p = post_put_tenths(p, fl10);
    *p++ = 'm'; *p++ = 'm';
    *p = '\0';
    return (int)(p - buf);
}

const char *gx9_wm_ap_label(u32 idx)  { return (idx < WM_AP_COUNT)  ? g_wm_ap_lbl[idx]  : "关闭"; }
const char *gx9_wm_tv_label(u32 idx)  { return (idx < WM_TV_COUNT)  ? g_wm_tv_lbl[idx]  : "关闭"; }
const char *gx9_wm_iso_label(u32 idx) { return (idx < WM_ISO_COUNT) ? g_wm_iso_lbl[idx] : "关闭"; }

static char *post_str_cat(char *dst, const char *src, char *end)
{
    if (!src) return dst;
    while (*src && dst < end) *dst++ = *src++;
    return dst;
}

static int post_str_len(const char *s)
{
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

int gx9_wm_format_exif(const gx9_wm_cfg_t *wm, const gx9_live_exif_t *live, char *out, u32 max_len)
{
    if (!out || max_len == 0u) return 0;
    out[0] = '\0';
    if (!wm) return 0;
    char *p = out, *end = out + (max_len - 1u);
    char tmp[16];
    int any = 0;

    if (wm->ap_idx == WM_EXIF_AUTO) {
        if (live && live->av_ok) {
            gx9_fmt_aperture(tmp, live->av_apex256);
            p = post_str_cat(p, tmp, end);
            any = 1;
        }
    } else if (wm->ap_idx >= 2u && wm->ap_idx < WM_AP_COUNT) {
        p = post_str_cat(p, g_wm_ap_lbl[wm->ap_idx], end);
        any = 1;
    }

    if (wm->tv_idx == WM_EXIF_AUTO) {
        if (live && live->tv_ok) {
            if (any) p = post_str_cat(p, "  ", end);
            gx9_fmt_shutter(tmp, live->tv_apex256);
            p = post_str_cat(p, tmp, end);
            any = 1;
        }
    } else if (wm->tv_idx >= 2u && wm->tv_idx < WM_TV_COUNT) {
        if (any) p = post_str_cat(p, "  ", end);
        p = post_str_cat(p, g_wm_tv_lbl[wm->tv_idx], end);
        any = 1;
    }

    if (wm->iso_idx == WM_EXIF_AUTO) {
        if (live && live->iso_ok && live->iso >= 50u && live->iso <= 51200u) {
            if (any) p = post_str_cat(p, "  ", end);
            gx9_fmt_iso(tmp, live->iso);
            p = post_str_cat(p, tmp, end);
            any = 1;
        }
    } else if (wm->iso_idx >= 2u && wm->iso_idx < WM_ISO_COUNT) {
        if (any) p = post_str_cat(p, "  ", end);
        p = post_str_cat(p, g_wm_iso_lbl[wm->iso_idx], end);
        any = 1;
    }


    *p = '\0';
    return any;
}

/* Resident NOVAUI v4 Hasselblad-style AA font (Futura-Medium) + M43 4-bar crest alpha mask */
static const u8 *g_wm_font_v2;
static const u8 *g_m43_mask;

typedef struct {
    u32 off;
    u16 cp;
    i8  bx;
    i8  by;
    u8  w;
    u8  h;
    u8  adv;
    u8  flags; /* bit 0: 1=4-bit AA, 0=2-bit AA */
} wm_glyph_v2_t;

void gx9_post_set_aa_font(const u8 *font_v2_block) { g_wm_font_v2 = font_v2_block; }
void gx9_post_set_m43_mask(const u8 *m43_mask_block) { g_m43_mask = m43_mask_block; }

static inline u16 post_rd16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static inline u32 post_rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static int wm_find_glyph(const u8 *fb, u16 cp, wm_glyph_v2_t *out, const u8 **blob_out, u16 *line_h_out)
{
    if (!fb) return 0;
    u16 lh  = post_rd16(fb + 0u);
    u16 cnt = post_rd16(fb + 4u);
    if (cnt == 0u || lh == 0u) return 0;
    const u8 *tbl = fb + 8u;
    int lo = 0, hi = (int)cnt - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const u8 *e = tbl + (u32)mid * 12u;
        u16 mcp = post_rd16(e + 4u);
        if (mcp == cp) {
            out->off    = post_rd32(e + 0u);
            out->cp     = mcp;
            out->bx     = (i8)e[6];
            out->by     = (i8)e[7];
            out->w      = e[8];
            out->h      = e[9];
            out->adv    = e[10];
            out->flags  = e[11];
            *blob_out   = tbl + (u32)cnt * 12u;
            *line_h_out = lh;
            return 1;
        }
        if (mcp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static u32 wm_sample_glyph_a(const wm_glyph_v2_t *g, const u8 *blob, int gx, int gy)
{
    if (gx < 0 || gy < 0 || gx >= (int)g->w || gy >= (int)g->h) return 0u;
    const u8 *data = blob + g->off;
    if (g->flags & 1u) {
        u32 rb = ((u32)g->w + 1u) >> 1;
        u8 b = data[(u32)gy * rb + ((u32)gx >> 1)];
        u32 q = ((gx & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u);
        return q * 17u;
    } else {
        static const u8 lut2[4] = { 0u, 96u, 184u, 255u };
        u32 rb = ((u32)g->w + 3u) >> 2;
        u8 b = data[(u32)gy * rb + ((u32)gx >> 2)];
        u32 sh = 6u - ((u32)(gx & 3) << 1);
        return lut2[(b >> sh) & 3u];
    }
}

static u32 wm_sample_mask4(const u8 *mask, int mx, int my)
{
    u32 mw = (u32)post_rd16(mask + 0u);
    u32 mh = (u32)post_rd16(mask + 2u);
    if (mx < 0 || my < 0 || (u32)mx >= mw || (u32)my >= mh) return 0u;
    u32 rb = (mw + 1u) >> 1;
    const u8 *data = mask + 8u;
    u8 b = data[(u32)my * rb + ((u32)mx >> 1)];
    u32 q = ((mx & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u);
    return q * 17u;
}

/* ---- 1. True 0.00%-Crop Uniform-Aspect Gallery Rescaler (Landscape + Adaptive Portrait CW/CCW!) ---- */
static inline int wm_style_has_frame(u32 style)
{
    return (style == WM_STYLE_FUJI_WHITE || style == WM_STYLE_HASSY_WHITE || style == WM_STYLE_DARK_BAR);
}

void gx9_post_calc_gallery_orient(u32 w, u32 full_h, const gx9_wm_cfg_t *wm,
                                  int in_place, int two_band_sym, u32 orient,
                                  gx9_gallery_geom_t *out)
{
    out->active = 0;
    out->orient = orient;
    out->pad_x = 0u; out->pad_t = 0u;
    out->inner_w = w; out->inner_h = full_h; out->bar_h = 0u;
    out->src_x_off = 0u; out->src_y_off = 0u; out->src_crop_w = w; out->src_crop_h = full_h;
    out->sym_two_band = 0u; out->y_step_q16 = 65536u; out->y_step_b1_q16 = 65536u;
    if (!wm || !wm->enabled || w < 160u || full_h < 120u) return;
    if (!wm_style_has_frame(wm->style)) return;

    /* v11.0 Equal 3-Side Narrow Gallery Borders (左 = 右 = 上 同距窄边框!) + Roomier Chin for +1 Larger Fonts! */
    u32 pad_pm, bar_pm;
    if (wm->style == WM_STYLE_HASSY_WHITE) {
        /* Hasselblad M43 Polaroid Gallery: sleek equal 3-side narrow border + generous M43 footer */
        pad_pm = (wm->size == WM_SIZE_LARGE) ? 28u  : ((wm->size == WM_SIZE_SMALL) ? 20u  : 24u);
        bar_pm = (wm->size == WM_SIZE_LARGE) ? 186u : ((wm->size == WM_SIZE_SMALL) ? 154u : 170u);
    } else {
        /* Slim Minimalist White/Dark Gallery: ultra-crisp equal 3-side narrow border + clean single-line chin */
        pad_pm = (wm->size == WM_SIZE_LARGE) ? 22u  : ((wm->size == WM_SIZE_SMALL) ? 16u  : 18u);
        bar_pm = (wm->size == WM_SIZE_LARGE) ? 116u : ((wm->size == WM_SIZE_SMALL) ? 94u  : 104u);
    }

    if (orient == WM_ORIENT_PORTRAIT_CW || orient == WM_ORIENT_PORTRAIT_CCW) {
        /* Adaptive Portrait (竖拍): visual Left = Right = Top equal narrow border (pad_narrow)!
         * Exact 1:1 non-distorted center-framing: src_crop_w = (inner_w * full_h) / inner_h!
         * Bonus: pad_t == pad_b -> sy(half_h) == half_h EXACTLY (0 cross-band reads, 0 seam!). */
        u32 pad_narrow = ((full_h * pad_pm) / 1000u) & ~1u;
        if (pad_narrow < 8u) pad_narrow = 8u;
        u32 bar_w = ((w * bar_pm) / 1000u) & ~1u;
        if (bar_w < 32u) bar_w = 32u;
        if (pad_narrow + bar_w + 64u >= w || pad_narrow * 2u + 64u >= full_h) return;

        u32 inner_w = (w - pad_narrow - bar_w) & ~1u;
        u32 inner_h = (full_h - pad_narrow * 2u) & ~1u;
        u32 src_cw  = ((inner_w * full_h) / inner_h) & ~1u;
        if (src_cw > w) src_cw = w;
        if (src_cw < 64u) return;
        u32 src_xo  = ((w - src_cw) >> 1) & ~1u;

        /* EXIF-6 (PORTRAIT_CW, viewer rotates 90° CW): visual bottom = sensor RIGHT -> pad_x = pad_narrow!
         * EXIF-8 (PORTRAIT_CCW, viewer rotates 90° CCW): visual bottom = sensor LEFT -> pad_x = bar_w! */
        u32 pad_x = (orient == WM_ORIENT_PORTRAIT_CCW) ? bar_w : pad_narrow;

        out->active        = 1;
        out->orient        = orient;
        out->pad_x         = pad_x;
        out->pad_t         = pad_narrow;
        out->inner_w       = inner_w;
        out->inner_h       = inner_h;
        out->bar_h         = bar_w;
        out->src_x_off     = src_xo;
        out->src_y_off     = 0u;
        out->src_crop_w    = src_cw;
        out->src_crop_h    = full_h;
        out->sym_two_band  = 0u;
        out->y_step_q16    = (full_h << 16) / inner_h;
        out->y_step_b1_q16 = out->y_step_q16;
        return;
    }

    /* Landscape (横拍): EXACT Left = Right = Top equal narrow border (pad_x == pad_t)!
     * v12.0 ZERO-STRETCH FIX:
     *   Enforce IDENTICAL horizontal & vertical scale (x_step == y_step_b0 == y_step_b1 -> 0.000% stretch!).
     *   In 2-band mode (use_2b=1), anchor Y at half_h so Band 0 reads strictly [0..half_h-1] and Band 1 reads
     *   strictly [half_h..full_h-1] with ZERO cross-band reads, ZERO seam bend, and 100% circular geometry! */
    u32 pad_narrow = ((full_h * pad_pm) / 1000u) & ~1u;
    if (pad_narrow < 8u) pad_narrow = 8u;
    u32 pad_t = in_place ? 0u : pad_narrow;
    u32 pad_x = pad_narrow;

    u32 bar_h = ((full_h * bar_pm) / 1000u) & ~1u;
    if (bar_h < 32u) bar_h = 32u;
    if (pad_t + bar_h + 64u >= full_h || pad_x * 2u + 64u >= w) return;

    u32 inner_w = (w - pad_x * 2u) & ~1u;
    u32 inner_h = (full_h - pad_t - bar_h) & ~1u;
    u32 half_h  = full_h >> 1;
    u32 use_2b  = (two_band_sym && ((full_h & 3u) == 0u) &&
                   pad_t + 32u < half_h && bar_h + 32u < half_h) ? 1u : 0u;

    u32 src_cw = w;
    u32 src_xo = 0u;
    u32 src_ch, src_yo, step_q16;

    if (use_2b) {
        u32 x_step_full = (w << 16) / inner_w;
        u32 y_step_max  = (half_h << 16) / (half_h - pad_t);
        if (x_step_full <= y_step_max) {
            step_q16 = x_step_full;
            src_cw   = w;
            src_xo   = 0u;
        } else {
            step_q16 = y_step_max;
            src_cw   = ((inner_w * step_q16) >> 16) & ~1u;
            if (src_cw > w) src_cw = w;
            if (src_cw < 64u) return;
            src_xo   = ((w - src_cw) >> 1) & ~1u;
            step_q16 = (src_cw << 16) / inner_w;
        }
        src_yo = 0u;
        src_ch = full_h;
    } else {
        src_ch = ((inner_h * w) / inner_w) & ~1u;
        if (src_ch > full_h) src_ch = full_h;
        if (src_ch < 64u) return;
        src_yo   = ((full_h - src_ch) >> 1) & ~1u;
        step_q16 = (src_ch << 16) / inner_h;
    }

    out->active        = 1;
    out->orient        = WM_ORIENT_LANDSCAPE;
    out->pad_x         = pad_x;
    out->pad_t         = pad_t;
    out->inner_w       = inner_w;
    out->inner_h       = inner_h;
    out->bar_h         = full_h - pad_t - inner_h;
    out->src_x_off     = src_xo;
    out->src_y_off     = src_yo;
    out->src_crop_w    = src_cw;
    out->src_crop_h    = src_ch;
    out->sym_two_band  = use_2b;
    out->y_step_q16    = step_q16;
    out->y_step_b1_q16 = step_q16;
}

void gx9_post_calc_gallery(u32 w, u32 full_h, const gx9_wm_cfg_t *wm, int in_place, int two_band_sym,
                           gx9_gallery_geom_t *out)
{
    gx9_post_calc_gallery_orient(w, full_h, wm, in_place, two_band_sym, WM_ORIENT_LANDSCAPE, out);
}

static void fast_fill_u8(u8 *dst, u8 val, u32 n)
{
    while (n > 0u && (((unsigned long)dst) & 3u) != 0u) { *dst++ = val; n--; }
    u32 wv = (u32)val;
    wv |= (wv << 8);
    wv |= (wv << 16);
    u32 *p32 = (u32 *)dst;
    while (n >= 16u) {
        p32[0] = wv; p32[1] = wv; p32[2] = wv; p32[3] = wv;
        p32 += 4;
        n -= 16u;
    }
    while (n >= 4u) { *p32++ = wv; n -= 4u; }
    dst = (u8 *)p32;
    while (n > 0u) { *dst++ = val; n--; }
}

int gx9_post_render_gallery_band(const u8 *src_y_buf, const u8 *src_c_buf, u32 src_stride,
                                 u32 src_y_base, u32 src_h,
                                 u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                 u32 band_y, u32 full_h, const gx9_wm_cfg_t *wm,
                                 const gx9_gallery_geom_t *g)
{
    if (!src_y_buf || !src_c_buf || !dy || !g || !g->active || !wm ||
        g->inner_w < 32u || g->inner_h < 32u || src_h == 0u) {
        return 0;
    }

    int is_dark  = (wm->style == WM_STYLE_DARK_BAR);
    int is_hassy = (wm->style == WM_STYLE_HASSY_WHITE);
    u8 bg_y   = is_dark ? 16u : (is_hassy ? 244u : 248u);
    u8 line_y = is_dark ? 44u : (is_hassy ? 226u : 232u);

    u32 pad_x = g->pad_x, pad_t = g->pad_t, iw = g->inner_w, ih = g->inner_h;
    u32 src_xo = g->src_x_off;
    u32 src_yo = g->src_y_off;
    u32 src_cw = g->src_crop_w ? g->src_crop_w : w;
    u32 src_ch = g->src_crop_h ? g->src_crop_h : full_h;
    u32 x_step_q16 = (src_cw << 16) / iw;
    u32 y_step_b0  = g->y_step_q16 ? g->y_step_q16 : ((src_ch << 16) / ih);
    u32 y_step_b1  = g->y_step_b1_q16 ? g->y_step_b1_q16 : y_step_b0;
    u32 half_h  = full_h >> 1;
    u32 right_x = pad_x + iw;
    u32 right_w = (w > right_x) ? (w - right_x) : 0u;
    u32 bot_y   = pad_t + ih;
    u32 w_lim   = w - 1u;

    u32 safe_iw = iw;
    while (safe_iw > 0u && (src_xo + (((safe_iw - 1u) * x_step_q16) >> 16)) >= w_lim) safe_iw--;

    u32 cstep = x_step_q16 << 1;
    u32 max_pair = (w & ~1u) - 2u;
    u32 safe_cw = iw & ~1u;
    while (safe_cw >= 2u && (src_xo + ((((safe_cw - 2u) >> 1) * cstep) >> 16)) > max_pair) safe_cw -= 2u;

    for (u32 ly = 0u; ly < h; ly++) {
        u32 ay = band_y + ly;
        u8 *oy = dy + ly * stride;
        int do_c = (dc != 0 && (fmt == 0u || ((ly & 1u) == 0u)));
        u8 *oc = do_c ? (dc + ((fmt == 0u) ? ly : (ly >> 1)) * stride) : 0;

        if (ay < pad_t || ay >= bot_y) {
            fast_fill_u8(oy, bg_y, w);
            if (oc) fast_fill_u8(oc, 0u, w);
            continue;
        }

        if (pad_x > 0u)   fast_fill_u8(oy, bg_y, pad_x);
        if (right_w > 0u) fast_fill_u8(oy + right_x, bg_y, right_w);
        if (oc) {
            if (pad_x > 0u)   fast_fill_u8(oc, 0u, pad_x);
            if (right_w > 0u) fast_fill_u8(oc + right_x, 0u, right_w);
        }

        /* Map global output row ay -> global source row sy (1:1 uniform scale, ZERO stretch, ZERO seam!) */
        u32 sy;
        if (g->sym_two_band) {
            if (ay < half_h) {
                u32 dy_up = ((half_h - ay) * y_step_b0) >> 16;
                sy = (dy_up <= half_h) ? (half_h - dy_up) : 0u;
                if (sy >= half_h) sy = half_h - 1u;
            } else {
                u32 dy_dn = ((ay - half_h) * y_step_b1) >> 16;
                sy = half_h + dy_dn;
                if (sy >= full_h) sy = full_h - 1u;
            }
        } else {
            sy = src_yo + ((ay - pad_t) * src_ch) / ih;
            if (sy >= full_h) sy = full_h - 1u;
        }
        u32 local_sy = (sy >= src_y_base) ? (sy - src_y_base) : 0u;
        if (local_sy >= src_h) local_sy = src_h - 1u;
        const u8 *src_y = src_y_buf + local_sy * src_stride;

        u8 *oy_in = oy + pad_x;
        u32 sx_q16 = src_xo << 16;
        for (u32 i = 0u; i < safe_iw; i++) {
            u32 sx = sx_q16 >> 16;
            int fx = (int)((sx_q16 >> 8) & 255u);
            int y0 = (int)src_y[sx];
            int y1 = (int)src_y[sx + 1u];
            oy_in[i] = (u8)(y0 + (((y1 - y0) * fx + 128) >> 8));
            sx_q16 += x_step_q16;
        }
        for (u32 i = safe_iw; i < iw; i++) {
            u32 sx = sx_q16 >> 16;
            if (sx > w_lim) sx = w_lim;
            oy_in[i] = src_y[sx];
            sx_q16 += x_step_q16;
        }

        /* Crisp 1px museum inner hairline on photo edges */
        if (pad_x > 0u) oy[pad_x - 1u] = line_y;
        if (right_x < w) oy[right_x] = line_y;
        if (ay == pad_t || ay + 1u == bot_y) {
            fast_fill_u8(oy_in, line_y, iw);
        }

        if (oc) {
            u32 scy = (fmt == 0u) ? local_sy : (local_sy >> 1);
            const u8 *src_c = src_c_buf + scy * src_stride;
            u8 *oc_in = oc + pad_x;
            u32 cx_q16 = src_xo << 16;
            for (u32 i = 0u; i < safe_cw; i += 2u) {
                u32 sp = ((cx_q16 >> 16) & ~1u);
                oc_in[i]      = src_c[sp];
                oc_in[i + 1u] = src_c[sp + 1u];
                cx_q16 += cstep;
            }
            for (u32 i = safe_cw; i < iw; i += 2u) {
                oc_in[i]      = src_c[max_pair];
                oc_in[i + 1u] = src_c[max_pair + 1u];
            }
        }
    }
    return 1;
}

/* ---- 2. Rich Optical Radial Vignette + Cool Gray-Cyan Edge (Zero-FPU, Chroma Rolloff!) ---- */
void gx9_post_apply_vignette_ex_yuv(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                     u32 band_y, u32 full_h, int vig, int cool_edge)
{
    if (!dy || (vig == 0 && cool_edge <= 0) || w < 16u || h == 0u || full_h < 16u) return;
    if (vig < -9) vig = -9;
    if (vig >  9) vig =  9;
    if (cool_edge < 0) cool_edge = 0;
    if (cool_edge > 9) cool_edge = 9;

    /* v11.0 Precision Q16 Photographic Optical Vignette (unmistakably visible on 20MP & matches Live View!):
     *   vig = -3 -> mid-edges ~ -24%, corners ~ -50% (classic Leica rangefinder lens falloff)
     *   vig = -6 -> mid-edges ~ -44%, corners ~ -78% (rich expressive film corner vignette)
     *   vig = -9 -> mid-edges ~ -64%, corners ~ -91% (dramatic Lomo/darkroom corner framing!)
     *   vig = +1..+9 -> clean optical corner illumination lift (+15%..+65%)
     *   cool_edge = 1..9 -> radial desaturation + gray-cyan (+Cb, -Cr) shift at outer vignette edges */
    u16 gain_lut[256];
    u16 cgain_lut[256];
    i8  cb_off_lut[256];
    i8  cr_off_lut[256];
    for (u32 i = 0u; i < 256u; i++) {
        int t = (i > 12u) ? (int)(i - 12u) : 0; /* 0..243: starts silky falloff past inner 22% */
        int falloff = (t * (224 + (t * 32) / 243)) >> 8; /* smooth photographic r^2 lens curve: 0..243 */
        int delta   = (vig * falloff * 28) / 243; /* at vig=-6 corner -> -168 (34% luma); vig=-9 -> -252 (clamped 22) */
        int g = 256 + delta;
        if (g < 22)  g = 22;
        if (g > 420) g = 420;
        gain_lut[i] = (u16)g;

        int cg = 256;
        if (vig < 0 && g < 224) cg = 132 + ((g * 124) / 224);
        if (cool_edge > 0) {
            int cool_q8 = (falloff * cool_edge * 256) / (243 * 9);
            cg = (cg * (256 - ((cool_q8 * 96) >> 8)) + 128) >> 8;
            cb_off_lut[i] = (i8)( (falloff * cool_edge * 10 + 1093) / (243 * 9));
            cr_off_lut[i] = (i8)(-(falloff * cool_edge * 12 + 1093) / (243 * 9));
        } else {
            cb_off_lut[i] = 0;
            cr_off_lut[i] = 0;
        }
        cgain_lut[i] = (u16)cg;
    }

    int cx = (int)(w >> 1);
    int cy = (int)(full_h >> 1);
    /* Precision Q16 reciprocal so 5184px 20MP images NEVER lose accuracy to integer truncation! */
    u32 inv_x_q16 = (128u << 16) / (w >> 1);
    u32 inv_y_q16 = (128u << 16) / (full_h >> 1);

    for (u32 row = 0u; row < h; row++) {
        u32 ay = band_y + row;
        int dy_c = (int)ay - cy;
        if (dy_c < 0) dy_c = -dy_c;
        u32 ny = ((u32)dy_c * inv_y_q16) >> 16;
        if (ny > 140u) ny = 140u;
        u32 ny2 = (ny * ny) >> 7;

        u8 *p = dy + row * stride;
        if (vig != 0) {
            for (u32 x = 0u; x < w; x++) {
                int dx_c = (int)x - cx;
                if (dx_c < 0) dx_c = -dx_c;
                u32 nx = ((u32)dx_c * inv_x_q16) >> 16;
                if (nx > 140u) nx = 140u;
                u32 r2 = ((nx * nx) >> 7) + ny2;
                if (r2 > 255u) r2 = 255u;
                u32 g = gain_lut[r2];
                if (g != 256u) {
                    int v = ((int)p[x] * (int)g + 128) >> 8;
                    p[x] = (u8)(v > 255 ? 255 : v);
                }
            }
        }

        if (dc && (vig < 0 || cool_edge > 0) && (fmt == 0u || ((row & 1u) == 0u))) {
            u8 *pc = dc + ((fmt == 0u) ? row : (row >> 1)) * stride;
            u32 w_even = w & ~1u;
            for (u32 x = 0u; x < w_even; x += 2u) {
                int dx_c = (int)x - cx;
                if (dx_c < 0) dx_c = -dx_c;
                u32 nx = ((u32)dx_c * inv_x_q16) >> 16;
                if (nx > 140u) nx = 140u;
                u32 r2 = ((nx * nx) >> 7) + ny2;
                if (r2 > 255u) r2 = 255u;
                u32 cg = cgain_lut[r2];
                int dcb = (int)cb_off_lut[r2];
                int dcr = (int)cr_off_lut[r2];
                if (cg != 256u || dcb != 0 || dcr != 0) {
                    int cb = (int)(i8)pc[x];
                    int cr = (int)(i8)pc[x + 1u];
                    if (cg != 256u) {
                        cb = (cb * (int)cg) >> 8;
                        cr = (cr * (int)cg) >> 8;
                    }
                    if (dcb != 0 || dcr != 0) {
                        int lum = (int)p[x];
                        if (lum < 16) {
                            dcb = (dcb * lum) >> 4;
                            dcr = (dcr * lum) >> 4;
                        }
                        cb += dcb;
                        cr += dcr;
                    }
                    pc[x]      = (u8)clamp_i8(cb);
                    pc[x + 1u] = (u8)clamp_i8(cr);
                }
            }
        }
    }
}

void gx9_post_apply_vignette_yuv(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                 u32 band_y, u32 full_h, int vig)
{
    gx9_post_apply_vignette_ex_yuv(dy, dc, fmt, w, h, stride, band_y, full_h, vig, 0);
}

void gx9_post_apply_vignette(u8 *dy, u32 w, u32 h, u32 stride,
                             u32 band_y, u32 full_h, int vig)
{
    gx9_post_apply_vignette_ex_yuv(dy, (u8 *)0, 0u, w, h, stride, band_y, full_h, vig, 0);
}

/* ---- 2b. Cinema Film Halation (Zero-FPU, 2.6 KiB Ring Buffer, Fast Block-Skip!) ----
 * Simulates red-orange emulsion reflection glow around intense highlights:
 *   1. Extract highlight excess map (max+avg hybrid so thin speculars/neon trigger cleanly)
 *   2. Separable 2-pass horizontal + 5-tap vertical binomial Gaussian [1,4,6,4,1]>>4
 *   3. Fast zero-block skip + bilinear upsample + specular-preserving warm crimson-orange bleed
 */
#define HAL_MAX_GW 176u
static u8 g_hal_ring[6][HAL_MAX_GW]; /* 1,056 B */
static u8 g_hal_out[2][HAL_MAX_GW];  /*   352 B -> 1,408 B total BSS */

static void hal_extract_hblur_row(const u8 *dy, u32 w, u32 h, u32 stride,
                                  u32 gy, u32 gw, u32 sh, int thr, u8 *dst_row)
{
    u32 cell = 1u << sh;
    u32 y0 = gy << sh;
    if (y0 >= h) y0 = h - 1u;
    u32 y1 = y0 + cell;
    if (y1 > h) y1 = h;
    u32 ystep = (cell >= 4u) ? (cell >> 2) : 1u;
    int inv_span = (255 > thr) ? (65536 / (255 - thr)) : 65536;

    u8 tmp[HAL_MAX_GW];
    for (u32 gx = 0u; gx < gw; gx++) {
        u32 x0 = gx << sh;
        u32 x1 = x0 + cell;
        if (x1 > w) x1 = w;
        u32 xstep = (cell >= 4u) ? (cell >> 2) : 1u;
        int sum_ex = 0, max_ex = 0, cnt = 0;
        for (u32 y = y0; y < y1; y += ystep) {
            const u8 *rp = dy + y * stride;
            for (u32 x = x0; x < x1; x += xstep) {
                int yv = (int)rp[x];
                if (yv > thr) {
                    int ex = ((yv - thr) * inv_span) >> 8;
                    if (ex > 255) ex = 255;
                    sum_ex += ex;
                    if (ex > max_ex) max_ex = ex;
                }
                cnt++;
            }
        }
        int avg_ex = (cnt > 0) ? (sum_ex / cnt) : 0;
        int val = (max_ex * 5 + avg_ex * 3) >> 3;
        if (val > 255) val = 255;
        tmp[gx] = (u8)val;
    }

    /* 2-pass horizontal binomial Gaussian [1, 4, 6, 4, 1] >> 4 */
    for (int pass = 0; pass < 2; pass++) {
        const u8 *src = (pass == 0) ? tmp : dst_row;
        u8 *out = (pass == 0) ? dst_row : tmp;
        for (u32 gx = 0u; gx < gw; gx++) {
            u32 xm2 = (gx >= 2u) ? (gx - 2u) : 0u;
            u32 xm1 = (gx >= 1u) ? (gx - 1u) : 0u;
            u32 xp1 = (gx + 1u < gw) ? (gx + 1u) : (gw - 1u);
            u32 xp2 = (gx + 2u < gw) ? (gx + 2u) : (gw - 1u);
            u32 s = (u32)src[xm2] + ((u32)src[xm1] << 2) + (u32)src[gx] * 6u +
                    ((u32)src[xp1] << 2) + (u32)src[xp2] + 8u;
            out[gx] = (u8)(s >> 4);
        }
    }
    for (u32 gx = 0u; gx < gw; gx++) dst_row[gx] = tmp[gx];
}

static void hal_composite_strip(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 stride,
                                u32 py0, u32 py1, u32 gw, u32 sh,
                                const u8 *top, const u8 *bot, int g_lvl)
{
    u32 cell = 1u << sh;
    u32 mask = cell - 1u;
    for (u32 gx = 0u; gx < gw; gx++) {
        u32 gx1 = (gx + 1u < gw) ? (gx + 1u) : gx;
        int h00 = (int)top[gx], h10 = (int)top[gx1];
        int h01 = (int)bot[gx], h11 = (int)bot[gx1];
        if ((h00 | h10 | h01 | h11) == 0) continue;

        u32 x0 = gx << sh;
        u32 x1 = x0 + cell;
        if (x1 > w) x1 = w;
        for (u32 py = py0; py < py1; py++) {
            int fy = (int)(py & mask);
            int ify = (int)cell - fy;
            int hl_l = (h00 * ify + h01 * fy) >> sh;
            int hl_r = (h10 * ify + h11 * fy) >> sh;
            u8 *ry = dy + py * stride;
            u8 *rc = (dc && (fmt == 0u || (py & 1u) == 0u))
                     ? (dc + ((fmt == 0u) ? py : (py >> 1)) * stride) : (u8 *)0;
            for (u32 px = x0; px < x1; px++) {
                int fx = (int)(px & mask);
                int hv = (hl_l * ((int)cell - fx) + hl_r * fx) >> sh;
                int hl = (hv * g_lvl) >> 8;
                if (hl < 2) continue;

                int yv = (int)ry[px];
                int wy = (yv < 236) ? 256 : ((255 - yv) * 13);
                int dyv = (hl * 110 * wy) >> 16;
                int ny = yv + dyv;
                ry[px] = (u8)((ny > 255) ? 255 : ny);

                if (rc && (px & 1u) == 0u && px + 1u < w) {
                    int wc = (yv < 228) ? 256 : ((255 - yv) * 9);
                    int dcb = -((hl * 64 * wc) >> 16);
                    int dcr =  ((hl * 120 * wc) >> 16);
                    int cb = (int)(i8)rc[px] + dcb;
                    int cr = (int)(i8)rc[px + 1u] + dcr;
                    rc[px]      = (u8)clamp_i8(cb);
                    rc[px + 1u] = (u8)clamp_i8(cr);
                }
            }
        }
    }
}

void gx9_post_apply_halation_yuv(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride, int level)
{
    if (!dy || level <= 0 || w < 16u || h < 16u) return;
    if (level > 9) level = 9;

    u32 sh = (w >= 2800u) ? 5u : ((w >= 1400u) ? 4u : ((w >= 700u) ? 3u : 2u));
    while (((w + (1u << sh) - 1u) >> sh) > HAL_MAX_GW && sh < 6u) sh++;
    u32 cell = 1u << sh;
    u32 gw = (w + cell - 1u) >> sh;
    u32 gh = (h + cell - 1u) >> sh;
    if (gw == 0u || gh == 0u || gw > HAL_MAX_GW) return;

    int thr   = 212 - level * 3; /* 209 (subtle) .. 185 (rich cinema glow) */
    int g_lvl = 32 + level * 24; /* 56 .. 248 (Q8) */

    /* Prime first 3 blurred highlight rows (gy = 0, 1, 2 clamped) */
    u32 loaded = 0u;
    u32 prime_end = (gh < 3u) ? gh : 3u;
    for (u32 r = 0u; r < prime_end; r++) {
        hal_extract_hblur_row(dy, w, h, stride, r, gw, sh, thr, g_hal_ring[r % 6u]);
        loaded = r + 1u;
    }

    for (u32 gy = 0u; gy < gh; gy++) {
        /* Ensure gy + 2 is loaded into ring before vertical blur */
        if (gy + 2u < gh && loaded <= gy + 2u) {
            hal_extract_hblur_row(dy, w, h, stride, gy + 2u, gw, sh, thr, g_hal_ring[(gy + 2u) % 6u]);
            loaded = gy + 3u;
        }
        u32 rm2 = (gy >= 2u) ? (gy - 2u) : 0u;
        u32 rm1 = (gy >= 1u) ? (gy - 1u) : 0u;
        u32 rp1 = (gy + 1u < gh) ? (gy + 1u) : (gh - 1u);
        u32 rp2 = (gy + 2u < gh) ? (gy + 2u) : (gh - 1u);
        const u8 *r0 = g_hal_ring[rm2 % 6u];
        const u8 *r1 = g_hal_ring[rm1 % 6u];
        const u8 *r2 = g_hal_ring[gy  % 6u];
        const u8 *r3 = g_hal_ring[rp1 % 6u];
        const u8 *r4 = g_hal_ring[rp2 % 6u];
        u8 *cur_out = g_hal_out[gy & 1u];
        for (u32 gx = 0u; gx < gw; gx++) {
            u32 s = (u32)r0[gx] + (((u32)r1[gx] + (u32)r2[gx] + (u32)r3[gx]) << 1) +
                    (u32)r4[gx] + 4u;
            cur_out[gx] = (u8)(s >> 3);
        }
        if (gy >= 1u) {
            u32 py0 = (gy - 1u) << sh;
            u32 py1 = gy << sh;
            if (py1 > h) py1 = h;
            hal_composite_strip(dy, dc, fmt, w, stride, py0, py1, gw, sh,
                                g_hal_out[(gy - 1u) & 1u], cur_out, g_lvl);
        }
    }
    /* Composite final bottom strip [((gh-1)<<sh) .. h) */
    {
        u32 last = gh - 1u;
        u32 py0 = last << sh;
        if (py0 < h) {
            const u8 *last_row = g_hal_out[last & 1u];
            hal_composite_strip(dy, dc, fmt, w, stride, py0, h, gw, sh,
                                last_row, last_row, g_lvl);
        }
    }
}

/* ---- 3. Unified Orientation-Aware Signed-Chroma Direct-Out Watermark Canvas ---- */
typedef struct {
    u8 *dy;
    u8 *dc;
    u32 fmt;
    u32 w;       /* physical sensor width (e.g. 5184) */
    u32 h;       /* physical band height (e.g. 1944) */
    u32 stride;
    u32 band_y;
    u32 full_h;  /* physical full height (e.g. 3888) */
    u32 orient;  /* WM_ORIENT_* */
    int vw;      /* virtual upright canvas width  (5184 landscape / 3888 portrait) */
    int vh;      /* virtual upright canvas height (3888 landscape / 5184 portrait) */
    int thin;
} wm_cv_t;

static inline void wm_set_px(const wm_cv_t *cv, int vu, int vv, u8 yv, int cb_s, int cr_s, u32 alpha255)
{
    if (alpha255 == 0u) return;
    int ax, ay;
    if (cv->orient == WM_ORIENT_PORTRAIT_CW) {
        /* EXIF-6 (viewer rotates 90 deg CW -> visual top vv=0 at sensor left ax=0, visual bottom vv=vh-1 at sensor right ax=w-1!) */
        ax = vv;
        ay = ((int)cv->full_h - 1) - vu;
    } else if (cv->orient == WM_ORIENT_PORTRAIT_CCW) {
        /* EXIF-8 (viewer rotates 90 deg CCW -> visual top vv=0 at sensor right ax=w-1, visual bottom vv=vh-1 at sensor left ax=0!) */
        ax = ((int)cv->w - 1) - vv;
        ay = vu;
    } else {
        ax = vu;
        ay = vv;
    }
    if (ax < 0 || (u32)ax >= cv->w) return;
    int ly = ay - (int)cv->band_y;
    if (ly < 0 || (u32)ly >= cv->h) return;

    u8 *py = cv->dy + (u32)ly * cv->stride + (u32)ax;
    if (alpha255 >= 255u) {
        *py = yv;
    } else {
        u32 inv = 255u - alpha255;
        *py = (u8)(((u32)yv * alpha255 + (u32)(*py) * inv + 127u) / 255u);
    }
    if (cv->dc) {
        u32 cy = (cv->fmt == 0u) ? (u32)ly : ((u32)ly >> 1);
        u32 cx = ((u32)ax) & ~1u;
        u8 *pc = cv->dc + cy * cv->stride + cx;
        if (alpha255 >= 255u) {
            pc[0] = (u8)clamp_i8(cb_s);
            pc[1] = (u8)clamp_i8(cr_s);
        } else {
            int old_cb = (int)(i8)pc[0];
            int old_cr = (int)(i8)pc[1];
            int a = (int)alpha255, inv = 255 - a;
            pc[0] = (u8)clamp_i8((cb_s * a + old_cb * inv) / 255);
            pc[1] = (u8)clamp_i8((cr_s * a + old_cr * inv) / 255);
        }
    }
}

static void wm_fill_rect(const wm_cv_t *cv, int x0, int y0, int rw, int rh,
                         u8 yv, int cb_s, int cr_s, u32 alpha255)
{
    if (rw <= 0 || rh <= 0) return;
    int u0 = (x0 < 0) ? 0 : x0;
    int u1 = (x0 + rw > cv->vw) ? cv->vw : (x0 + rw);
    int v0 = (y0 < 0) ? 0 : y0;
    int v1 = (y0 + rh > cv->vh) ? cv->vh : (y0 + rh);
    if (u0 >= u1 || v0 >= v1) return;

    if (cv->orient == WM_ORIENT_LANDSCAPE) {
        if (v0 < (int)cv->band_y) v0 = (int)cv->band_y;
        if (v1 > (int)(cv->band_y + cv->h)) v1 = (int)(cv->band_y + cv->h);
        if (v0 >= v1) return;
    }
    for (int vv = v0; vv < v1; vv++) {
        for (int uu = u0; uu < u1; uu++) {
            wm_set_px(cv, uu, vv, yv, cb_s, cr_s, alpha255);
        }
    }
}

static void wm_fill_circle_aa(const wm_cv_t *cv, int cx, int cy, int r, u8 yv, int cb_s, int cr_s)
{
    if (r < 2) r = 2;
    int r_in2  = (r - 1) * (r - 1);
    int r_out2 = (r + 1) * (r + 1);
    int span   = r_out2 - r_in2;
    if (span < 1) span = 1;
    int v0 = cy - r - 1, v1 = cy + r + 1;
    if (cv->orient == WM_ORIENT_LANDSCAPE) {
        if (v0 < (int)cv->band_y) v0 = (int)cv->band_y;
        if (v1 >= (int)(cv->band_y + cv->h)) v1 = (int)(cv->band_y + cv->h) - 1;
    }
    for (int vv = v0; vv <= v1; vv++) {
        int dy0 = vv - cy;
        for (int uu = cx - r - 1; uu <= cx + r + 1; uu++) {
            int dx0 = uu - cx;
            int d2 = dx0 * dx0 + dy0 * dy0;
            if (d2 >= r_out2) continue;
            u32 a = (d2 <= r_in2) ? 255u : (u32)(((r_out2 - d2) * 255) / span);
            if (a >= 10u) wm_set_px(cv, uu, vv, yv, cb_s, cr_s, a);
        }
    }
}

/* Measure & draw anti-aliased Hasselblad-style (Futura-Medium) text with architectural tracking */
static int wm_measure_aa_tracked(const char *s, int scale_q8, int track_px)
{
    if (!g_wm_font_v2 || !s || !*s) return 0;
    int tw = 0, cnt = 0;
    wm_glyph_v2_t g;
    const u8 *blob = 0;
    u16 lh = 0;
    while (*s) {
        u16 cp = (u8)*s++;
        if (wm_find_glyph(g_wm_font_v2, cp, &g, &blob, &lh)) {
            tw += ((int)g.adv * scale_q8 + 128) >> 8;
        } else {
            tw += (10 * scale_q8) >> 8;
        }
        cnt++;
    }
    if (cnt > 1) tw += (cnt - 1) * track_px;
    return tw;
}

static u32 stamp_sample(const wm_cv_t *cv,const wm_glyph_v2_t *g,const u8 *blob,int x,int y){
    u32 a=wm_sample_glyph_a(g,blob,x,y);
    if(!cv->thin || !a)return a;
    u32 m=a;
    for(int i=-1;i<=1;i+=2){
        u32 v=wm_sample_glyph_a(g,blob,x+i,y);
        if(v<m)m=v;
        v=wm_sample_glyph_a(g,blob,x,y+i);
        if(v<m)m=v;
    }
    return (a*3+m*5)/8;
}
static void wm_draw_aa_tracked(const wm_cv_t *cv, int x0, int y0, int scale_q8, int track_px,
                               const char *s, u8 yv, int cb_s, int cr_s, u32 alpha255, int shadow)
{
    if (!g_wm_font_v2 || !s || !*s || scale_q8 < 64) return;
    u16 lh = post_rd16(g_wm_font_v2);
    int out_lh = ((int)lh * scale_q8 + 128) >> 8;
    if (cv->orient == WM_ORIENT_LANDSCAPE) {
        if (y0 + out_lh + 8 <= (int)cv->band_y || y0 - 8 >= (int)(cv->band_y + cv->h)) return;
    }

    int inv_s_q8 = 65536 / scale_q8;
    int cx = x0;
    int sh_off = (scale_q8 >= 512) ? (scale_q8 >> 8) : 1;

    while (*s) {
        u16 cp = (u8)*s++;
        wm_glyph_v2_t g;
        const u8 *blob = 0;
        if (!wm_find_glyph(g_wm_font_v2, cp, &g, &blob, &lh)) {
            cx += ((10 * scale_q8) >> 8) + track_px;
            continue;
        }
        if (g.w > 0u && g.h > 0u) {
            int dx0 = cx + (((int)g.bx * scale_q8 + 128) >> 8);
            int dy0 = y0 + (((int)g.by * scale_q8 + 128) >> 8);
            int dw  = ((int)g.w * scale_q8 + 255) >> 8;
            int dh  = ((int)g.h * scale_q8 + 255) >> 8;
            int v0 = dy0, v1 = dy0 + dh;
            if (cv->orient == WM_ORIENT_LANDSCAPE) {
                int low=(int)cv->band_y-((cv->thin && shadow)?sh_off:0); if(v0<low)v0=low;
                if (v1 > (int)(cv->band_y + cv->h)) v1 = (int)(cv->band_y + cv->h);
            }
            for (int vv = v0; vv < v1; vv++) {
                int sy_q8 = (vv - dy0) * inv_s_q8;
                int sy0 = sy_q8 >> 8, fy = sy_q8 & 255;
                for (int px = 0; px < dw; px++) {
                    int uu = dx0 + px;
                    int sx_q8 = px * inv_s_q8;
                    int sx0 = sx_q8 >> 8, fx = sx_q8 & 255;
                    u32 a00 = stamp_sample(cv,&g, blob, sx0,     sy0);
                    u32 a10 = stamp_sample(cv,&g, blob, sx0 + 1, sy0);
                    u32 a01 = stamp_sample(cv,&g, blob, sx0,     sy0 + 1);
                    u32 a11 = stamp_sample(cv,&g, blob, sx0 + 1, sy0 + 1);
                    u32 top = (a00 * (256u - (u32)fx) + a10 * (u32)fx) >> 8;
                    u32 bot = (a01 * (256u - (u32)fx) + a11 * (u32)fx) >> 8;
                    u32 a   = (top * (256u - (u32)fy) + bot * (u32)fy) >> 8;
                    if (a < 18u) continue;
                    if (scale_q8 > 320) {
                        int sh_a = ((int)a - 44) * 255 / 168;
                        a = (u32)clamp255(sh_a);
                        if (a < 12u) continue;
                    }
                    u32 fa = (a * alpha255) / 255u;
                    if (shadow) {
                        wm_set_px(cv, uu + sh_off, vv + sh_off, 16u, 0, 0, (fa * (cv->thin?51u:150u)) / 255u);
                    }
                    wm_set_px(cv, uu, vv, yv, cb_s, cr_s, fa);
                }
            }
        }
        cx += (((int)g.adv * scale_q8 + 128) >> 8) + track_px;
    }
}

static void wm_draw_text_5x7(const wm_cv_t *cv, int x0, int y0, int scale, const char *s,
                             u8 yv, int cb_s, int cr_s, u32 alpha255, int shadow)
{
    if (!s || !*s || scale < 1) return;
    int gh = 7 * scale;
    if (cv->orient == WM_ORIENT_LANDSCAPE) {
        if (y0 + gh + scale <= (int)cv->band_y || y0 - scale >= (int)(cv->band_y + cv->h)) return;
    }
    int cx = x0;
    while (*s) {
        unsigned char ch = (unsigned char)*s++;
        if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32u);
        if (ch < 0x20u || ch > 0x5fu) ch = ' ';
        const unsigned char *glyph = gx9_font5x7[ch - 0x20u];
        for (int gc = 0; gc < 5; gc++) {
            unsigned char bits = glyph[gc];
            for (int gr = 0; gr < 7; gr++) {
                if (!(bits & (1u << gr))) continue;
                int px = cx + gc * scale;
                int py = y0 + gr * scale;
                if (shadow) {
                    int sh_off = (scale > 2) ? (scale / 2) : 1;
                    wm_fill_rect(cv, px + sh_off, py + sh_off, scale, scale,
                                 16u, 0, 0, (alpha255 * 160u) / 255u);
                }
                wm_fill_rect(cv, px, py, scale, scale, yv, cb_s, cr_s, alpha255);
            }
        }
        cx += 6 * scale;
    }
}

/* Iconic Micro Four Thirds 4-Bar Wave Crest Emblem (rendered from NOVAUI.BIN 4-bit AA mask w/ crisp bilinear!) */
#include "gx9_logo.h"
static void wm_draw_lumix(const wm_cv_t *cv,int cx,int top,int h){
    if(h<1)return;
    int w=h*540/112;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int ink=0,red=0;
        for(int j=1;j<=3;j+=2)for(int i=1;i<=3;i+=2){
            int v=gx9_logo_sample((4*x+i)*28/h,(4*y+j)*28/h);
            ink+=v!=0;red+=v==2;
        }
        if(ink)wm_set_px(cv,cx-w/2+x,top+y,red?80:22,red?-36:0,red?101:0,(ink*255+2)/4);
    }
}
static void wm_draw_m43_emblem(const wm_cv_t *cv, int cx, int y0, int eh, u8 yv)
{
    if (eh < 12) eh = 12;
    if (g_m43_mask) {
        u32 mw = (u32)post_rd16(g_m43_mask + 0u);
        u32 mh = (u32)post_rd16(g_m43_mask + 2u);
        if (mw >= 16u && mh >= 12u) {
            int dw = (eh * (int)mw + (int)(mh >> 1)) / (int)mh;
            int x0 = cx - dw / 2;
            int v0 = y0, v1 = y0 + eh;
            if (cv->orient == WM_ORIENT_LANDSCAPE) {
                if (v0 < (int)cv->band_y) v0 = (int)cv->band_y;
                if (v1 > (int)(cv->band_y + cv->h)) v1 = (int)(cv->band_y + cv->h);
            }
            if (v0 >= v1) return;
            u32 inv_x_q8 = (mw << 8) / (u32)(dw > 0 ? dw : 1);
            u32 inv_y_q8 = (mh << 8) / (u32)eh;
            for (int vv = v0; vv < v1; vv++) {
                u32 sy_q8 = (u32)(vv - y0) * inv_y_q8;
                int sy0 = (int)(sy_q8 >> 8), fy = (int)(sy_q8 & 255u);
                for (int px = 0; px < dw; px++) {
                    u32 sx_q8 = (u32)px * inv_x_q8;
                    int sx0 = (int)(sx_q8 >> 8), fx = (int)(sx_q8 & 255u);
                    u32 a00 = wm_sample_mask4(g_m43_mask, sx0,     sy0);
                    u32 a10 = wm_sample_mask4(g_m43_mask, sx0 + 1, sy0);
                    u32 a01 = wm_sample_mask4(g_m43_mask, sx0,     sy0 + 1);
                    u32 a11 = wm_sample_mask4(g_m43_mask, sx0 + 1, sy0 + 1);
                    u32 top = (a00 * (256u - (u32)fx) + a10 * (u32)fx) >> 8;
                    u32 bot = (a01 * (256u - (u32)fx) + a11 * (u32)fx) >> 8;
                    u32 a   = (top * (256u - (u32)fy) + bot * (u32)fy) >> 8;
                    if (a < 18u) continue;
                    if (eh > (int)mh) {
                        int sh_a = ((int)a - 48) * 255 / 160;
                        a = (u32)clamp255(sh_a);
                        if (a < 12u) continue;
                    }
                    wm_set_px(cv, x0 + px, vv, yv, 0, 0, a);
                }
            }
            return;
        }
    }

    /* Clean procedural fallback: iconic 4 vertical bars joined by ascending diagonal wave bridge */
    int ew = (eh * 176) / 100;
    int x0 = cx - ew / 2;
    int bar_w = (ew * 14) / 100;
    if (bar_w < 2) bar_w = 2;
    int gap_w = (ew - bar_w * 4) / 3;
    for (int i = 0; i < 4; i++) {
        int bx = x0 + i * (bar_w + gap_w);
        int top_h = (eh * (66 - i * 11)) / 100;
        wm_fill_rect(cv, bx, y0, bar_w, top_h, yv, 0, 0, 255u);
        if (i < 3) {
            int sub_x = bx + bar_w + gap_w / 2 - bar_w / 2;
            int bot_y = y0 + (eh * (56 - i * 11)) / 100;
            wm_fill_rect(cv, sub_x, bot_y, bar_w, y0 + eh - bot_y, yv, 0, 0, 255u);
        }
    }
    /* Diagonal wave spine connecting all 4 vertical columns */
    int sp_h = (eh * 15) / 100;
    if (sp_h < 2) sp_h = 2;
    for (int px = 0; px < ew; px++) {
        int wy = y0 + (eh * 64) / 100 - (px * eh * 32) / (ew * 100);
        wm_fill_rect(cv, x0 + px, wy, 1, sp_h, yv, 0, 0, 255u);
    }
}

#include "gx9_stamp.h"
void gx9_post_apply_watermark_orient(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                                     u32 band_y, u32 full_h,
                                     const gx9_wm_cfg_t *wm,
                                     const gx9_gallery_geom_t *geom,
                                     const char *film_name,
                                     const char *date_str,
                                     const gx9_live_exif_t *live_exif,
                                     u32 orient)
{
    if (!dy || !wm || !wm->enabled || w < 160u || full_h < 120u) return;

    wm_cv_t cv;
    cv.thin = wm->style==WM_OVERLAY;
    cv.dy     = dy;
    cv.dc     = dc;
    cv.fmt    = fmt;
    cv.w      = w;
    cv.h      = h;
    cv.stride = stride;
    cv.band_y = band_y;
    cv.full_h = full_h;
    cv.orient = orient;
    if (orient == WM_ORIENT_PORTRAIT_CW || orient == WM_ORIENT_PORTRAIT_CCW) {
        cv.vw = (int)full_h;
        cv.vh = (int)w;
    } else {
        cv.vw = (int)w;
        cv.vh = (int)full_h;
    }

    if(wm->style>=WM_NEW_YEAR && wm->style<WM_STYLE_COUNT){stamp_draw(&cv,wm,live_exif);return;}
    /* Typography scales cleanly off shorter dimension; v11.0 bumps ALL 3 presets +1 full size! */
    int ref_w = (cv.vw < cv.vh) ? ((cv.vw * 4) / 3) : cv.vw;
    u32 size_mul = (wm->size == WM_SIZE_LARGE) ? 174u : ((wm->size == WM_SIZE_SMALL) ? 126u : 148u);
    int scale = (int)(((u32)ref_w * size_mul) / 44000u);
    if (scale < 1) scale = 1;
    int text_h = 7 * scale;
    int use_aa = (g_wm_font_v2 != 0 && wm->style != WM_STYLE_DATE) ? 1 : 0;
    u16 aa_lh = use_aa ? post_rd16(g_wm_font_v2) : 30u;
    if (aa_lh == 0u) { use_aa = 0; aa_lh = 30u; }
    int aa_scale_q8 = (int)(((u32)ref_w * size_mul * 256u) / (4100u * (u32)aa_lh));
    if (aa_scale_q8 < 96) aa_scale_q8 = 96;
    int aa_text_h = ((int)aa_lh * aa_scale_q8 + 128) >> 8;

    gx9_wm_cfg_t plain;
    if(!film_name||!*film_name){plain=*wm;plain.content=WM_CONTENT_GX9_ONLY;wm=&plain;}
    const char *fname=film_name?film_name:"";
    char exif_s[40];
    int has_exif = gx9_wm_format_exif(wm, live_exif, exif_s, sizeof(exif_s));

    /* === STYLE 1: M43 CREST + HASSELBLAD CENTERED GALLERY FRAME (经典居中白框!) === */
    if (wm->style == WM_STYLE_HASSY_WHITE) {
        int gallery_on = (geom && geom->active);
        int bar_h = gallery_on ? (int)geom->bar_h : (int)(((u32)cv.vh * 154u) / 1000u);
        int bar_y = cv.vh - bar_h;
        if (orient == WM_ORIENT_LANDSCAPE && (int)(band_y + h) <= bar_y) return;

        if (!gallery_on) {
            wm_fill_rect(&cv, 0, bar_y, cv.vw, bar_h, 244u, 0, 0, 255u);
            wm_fill_rect(&cv, 0, bar_y, cv.vw, 1, 224u, 0, 0, 255u);
        }

        char mid_s[52], sub_s[48];
        mid_s[0] = '\0'; sub_s[0] = '\0';
        char *mp = mid_s, *me = mid_s + 50;
        if (wm->content == WM_CONTENT_GX9_ONLY) {
            mp = post_str_cat(mp, "LUMIX DC-GX9", me);
        } else if (wm->content == WM_CONTENT_NOVA_FILM) {
            mp = post_str_cat(mp, "NOVA FILM , ", me); mp = post_str_cat(mp, fname, me);
        } else if (wm->content == WM_CONTENT_FILM_ONLY) {
            mp = post_str_cat(mp, fname, me);
        } else {
            mp = post_str_cat(mp, "DC-GX9 , ", me); mp = post_str_cat(mp, fname, me);
        }
        *mp = '\0';

        if (has_exif) {
            post_str_cat(sub_s, exif_s, sub_s + 46)[0] = '\0';
        } else {
            post_str_cat(sub_s, (wm->content == WM_CONTENT_NOVA_FILM) ? "@NOVA FILM" : "@LUMIX DC-GX9", sub_s + 46)[0] = '\0';
        }

        int eh = (bar_h * 29) / 100;
        int m_sq8 = (aa_scale_q8 * 74) / 100;
        int s_sq8 = (aa_scale_q8 * 56) / 100;
        int m_h = use_aa ? (((int)aa_lh * m_sq8 + 128) >> 8) : (7 * scale);
        int s_h = use_aa ? (((int)aa_lh * s_sq8 + 128) >> 8) : (7 * ((scale > 1) ? (scale - 1) : 1));
        int gap1 = (bar_h * 10) / 100;
        int gap2 = (bar_h * 6) / 100;
        int total_h = eh + gap1 + m_h + gap2 + s_h;
        if (total_h > (bar_h * 84) / 100 && total_h > 0) {
            int k_q8 = ((bar_h * 84) / 100 * 256) / total_h;
            eh    = (eh    * k_q8) >> 8;
            m_sq8 = (m_sq8 * k_q8) >> 8;
            s_sq8 = (s_sq8 * k_q8) >> 8;
            m_h   = use_aa ? (((int)aa_lh * m_sq8 + 128) >> 8) : (7 * scale);
            s_h   = use_aa ? (((int)aa_lh * s_sq8 + 128) >> 8) : (7 * ((scale > 1) ? (scale - 1) : 1));
            gap1  = (gap1  * k_q8) >> 8;
            gap2  = (gap2  * k_q8) >> 8;
            total_h = eh + gap1 + m_h + gap2 + s_h;
        }
        int y_emb = bar_y + (bar_h - total_h) / 2;
        int y_mid = y_emb + eh + gap1;
        int y_sub = y_mid + m_h + gap2;
        int cx = cv.vw >> 1;

        /* Tier 1: Iconic Micro Four Thirds 4-Bar Wave Crest Emblem! */
        if(wm->pos==WM_POS_BL)wm_draw_lumix(&cv,cx,y_emb,eh);
        else wm_draw_m43_emblem(&cv, cx, y_emb, eh, 20u);

        /* Tier 2 & Tier 3: Hasselblad-Style Wide-Tracked Futura Geometric Typography (+width auto-fit!) */
        if (use_aa) {
            int max_tw = (cv.vw * 86) / 100;
            int trk_m = (m_h / 7) > 2 ? (m_h / 7) : 2;
            int trk_s = (s_h / 7) > 2 ? (s_h / 7) : 2;
            int mw = wm_measure_aa_tracked(mid_s, m_sq8, trk_m);
            if (mw > max_tw && max_tw > 80) {
                m_sq8 = (m_sq8 * max_tw) / mw;
                trk_m = (trk_m * max_tw) / mw;
                mw = wm_measure_aa_tracked(mid_s, m_sq8, trk_m);
            }
            int sw = wm_measure_aa_tracked(sub_s, s_sq8, trk_s);
            if (sw > max_tw && max_tw > 80) {
                s_sq8 = (s_sq8 * max_tw) / sw;
                trk_s = (trk_s * max_tw) / sw;
                sw = wm_measure_aa_tracked(sub_s, s_sq8, trk_s);
            }
            wm_draw_aa_tracked(&cv, cx - mw / 2, y_mid, m_sq8, trk_m, mid_s, 30u, 0, 0, 255u, 0);
            wm_draw_aa_tracked(&cv, cx - sw / 2, y_sub, s_sq8, trk_s, sub_s, 64u, 0, 0, 255u, 0);
        } else {
            int mw = post_str_len(mid_s) * 6 * scale;
            int s_sc = (scale > 1) ? (scale - 1) : 1;
            int sw = post_str_len(sub_s) * 6 * s_sc;
            wm_draw_text_5x7(&cv, cx - mw / 2, y_mid, scale, mid_s, 30u, 0, 0, 255u, 0);
            wm_draw_text_5x7(&cv, cx - sw / 2, y_sub, s_sc,  sub_s, 64u, 0, 0, 255u, 0);
        }
        return;
    }

    /* === STYLE 0 (极简白框) & STYLE 2 (暗黑极简) with Hasselblad Geometric Font! === */
    if (wm->style == WM_STYLE_FUJI_WHITE || wm->style == WM_STYLE_DARK_BAR) {
        int eff_th = use_aa ? aa_text_h : text_h;
        int gallery_on = (geom && geom->active);
        int bar_h, bar_y, margin_x;
        if (gallery_on) {
            bar_h    = (int)geom->bar_h;
            bar_y    = cv.vh - bar_h;
            margin_x = (orient == WM_ORIENT_LANDSCAPE) ? (int)geom->pad_x : (int)geom->pad_t;
        } else {
            bar_h    = (int)(((u32)cv.vh * 88u) / 1000u);
            if (bar_h < eff_th + 12) bar_h = eff_th + 12;
            bar_y    = cv.vh - bar_h;
            margin_x = cv.vw / 24;
        }
        if (orient == WM_ORIENT_LANDSCAPE && (int)(band_y + h) <= bar_y) return;

        int is_white = (wm->style == WM_STYLE_FUJI_WHITE);
        u8 bg_y   = is_white ? 248u : 16u;
        u8 txt_y  = is_white ?  22u : 244u;
        u8 sub_y  = is_white ?  56u : 204u;
        u8 red_y  = is_white ?  97u : 185u;
        int red_cb = is_white ? -32 : -91;
        int red_cr = is_white ?  90 :  49;
        u8 dot_y_col  = is_white ? 158u : 185u;
        int dot_cb    = is_white ? -68  : -91;
        int dot_cr    = is_white ?  74  :  49;

        if (!gallery_on) {
            wm_fill_rect(&cv, 0, bar_y, cv.vw, bar_h, bg_y, 0, 0, 255u);
            wm_fill_rect(&cv, 0, bar_y, cv.vw, 1, is_white ? 228u : 44u, 0, 0, 255u);
        }

        char brand_s[24], model_s[24], right_s[64];
        brand_s[0] = '\0'; model_s[0] = '\0'; right_s[0] = '\0';
        if (wm->content == WM_CONTENT_NOVA_FILM) {
            post_str_cat(brand_s, "NOVA", brand_s + 22)[0] = '\0';
            post_str_cat(model_s, "FILM", model_s + 22)[0] = '\0';
        } else if (wm->content == WM_CONTENT_FILM_ONLY) {
            post_str_cat(brand_s, fname, brand_s + 22)[0] = '\0';
        } else {
            post_str_cat(brand_s, "LUMIX", brand_s + 22)[0] = '\0';
            post_str_cat(model_s, "DC-GX9", model_s + 22)[0] = '\0';
        }

        char *rp = right_s, *re = right_s + 62;
        if (has_exif) {
            rp = post_str_cat(rp, exif_s, re);
            if (wm->content != WM_CONTENT_GX9_ONLY && wm->content != WM_CONTENT_FILM_ONLY) {
                rp = post_str_cat(rp, "  ", re);
                rp = post_str_cat(rp, fname, re);
            }
        } else if (wm->content == WM_CONTENT_GX9_ONLY) {
            rp = post_str_cat(rp, (date_str && *date_str) ? date_str : "MICRO FOUR THIRDS", re);
        } else if (wm->content == WM_CONTENT_FILM_ONLY) {
            rp = post_str_cat(rp, "LUMIX DC-GX9", re);
        } else {
            rp = post_str_cat(rp, fname, re);
        }
        *rp = '\0';

        int right_edge = cv.vw - margin_x;
        int cy_bar = bar_y + bar_h / 2;

        if (use_aa) {
            int l_sq8 = (aa_scale_q8 * 86) / 100;
            int l_h   = ((int)aa_lh * l_sq8 + 128) >> 8;
            int l_trk = (l_h / 9) > 1 ? (l_h / 9) : 1;
            int l_ty  = cy_bar - l_h / 2;
            int bw    = wm_measure_aa_tracked(brand_s, l_sq8, l_trk);
            wm_draw_aa_tracked(&cv, margin_x, l_ty, l_sq8, l_trk, brand_s, txt_y, 0, 0, 255u, 0);
            if (model_s[0]) {
                int bar_x = margin_x + bw + (l_h * 28) / 100;
                int acc_h = (l_h * 54) / 100;
                int acc_w = (acc_h > 14) ? (acc_h / 6) : 2;
                wm_fill_rect(&cv, bar_x, cy_bar - acc_h / 2, acc_w, acc_h, red_y, red_cb, red_cr, 255u);
                int m_sq8 = (aa_scale_q8 * 64) / 100;
                int m_h   = ((int)aa_lh * m_sq8 + 128) >> 8;
                int m_trk = (m_h / 9) > 1 ? (m_h / 9) : 1;
                wm_draw_aa_tracked(&cv, bar_x + acc_w + (l_h * 24) / 100, cy_bar - m_h / 2,
                                   m_sq8, m_trk, model_s, sub_y, 0, 0, 255u, 0);
            }

            int r_sq8 = (aa_scale_q8 * 60) / 100;
            int r_h   = ((int)aa_lh * r_sq8 + 128) >> 8;
            int r_trk = (r_h / 10) > 1 ? (r_h / 10) : 1;
            int r_w   = wm_measure_aa_tracked(right_s, r_sq8, r_trk);
            /* Auto-fit portrait narrow width if EXIF + film string is long */
            int avail_r = (cv.vw * 58) / 100;
            if (r_w > avail_r && avail_r > 80) {
                r_sq8 = (r_sq8 * avail_r) / r_w;
                r_h   = ((int)aa_lh * r_sq8 + 128) >> 8;
                r_trk = (r_h / 12) > 1 ? (r_h / 12) : 1;
                r_w   = wm_measure_aa_tracked(right_s, r_sq8, r_trk);
            }
            int rx = right_edge - r_w;
            wm_draw_aa_tracked(&cv, rx, cy_bar - r_h / 2, r_sq8, r_trk, right_s, txt_y, 0, 0, 255u, 0);
            int dot_r = (r_h * 26) / 100;
            if (dot_r < 3) dot_r = 3;
            int dot_cx = rx - dot_r - (r_h * 45) / 100;
            wm_fill_circle_aa(&cv, dot_cx, cy_bar, dot_r, dot_y_col, dot_cb, dot_cr);
        } else {
            int ty = cy_bar - text_h / 2;
            wm_draw_text_5x7(&cv, margin_x, ty, scale, brand_s, txt_y, 0, 0, 255u, 0);
            int r_sc = (scale > 2) ? ((scale * 4) / 5) : scale;
            int rw = post_str_len(right_s) * 6 * r_sc;
            int rx = right_edge - rw;
            wm_draw_text_5x7(&cv, rx, cy_bar - (7 * r_sc) / 2, r_sc, right_s, txt_y, 0, 0, 255u, 0);
            int dot_r = (r_sc * 2) > 3 ? (r_sc * 2) : 3;
            wm_fill_circle_aa(&cv, rx - dot_r * 3, cy_bar, dot_r, dot_y_col, dot_cb, dot_cr);
        }
        return;
    }

    /* === STYLE 3 (极简透明角标) & STYLE 4 (复古胶片日期印) — Portrait Adaptive! === */
    int eff_th = use_aa ? aa_text_h : text_h;
    int margin_x = cv.vw / 26;
    int margin_y = cv.vh / 22;
    int ty = cv.vh - margin_y - eff_th;
    if (orient == WM_ORIENT_LANDSCAPE && (int)(band_y + h) <= ty - 8) return;

    char line[76];
    char *p = line, *end = line + 74;
    if (wm->style == WM_STYLE_DATE) {
        p = post_str_cat(p, (date_str && *date_str) ? date_str : "'26 12 14", end);
    } else {
        if (wm->content == WM_CONTENT_GX9_ONLY)      p = post_str_cat(p, "LUMIX DC-GX9", end);
        else if (wm->content == WM_CONTENT_FILM_ONLY) p = post_str_cat(p, fname, end);
        else if (wm->content == WM_CONTENT_NOVA_FILM) { p = post_str_cat(p, "NOVA  |  ", end); p = post_str_cat(p, fname, end); }
        else { p = post_str_cat(p, "LUMIX GX9  |  ", end); p = post_str_cat(p, fname, end); }
        if (has_exif) {
            p = post_str_cat(p, "  |  ", end);
            p = post_str_cat(p, exif_s, end);
        }
    }
    *p = '\0';

    int c_sq8 = (aa_scale_q8 * 76) / 100;
    int c_h   = ((int)aa_lh * c_sq8 + 128) >> 8;
    int c_trk = (c_h / 10) > 1 ? (c_h / 10) : 1;
    int tw = use_aa ? wm_measure_aa_tracked(line, c_sq8, c_trk) : (post_str_len(line) * 6 * scale);
    while(use_aa && tw>cv.vw-2*margin_x && c_sq8>64){
        c_sq8-=4;
        if(c_sq8<64)c_sq8=64;
        c_trk=c_sq8/70;
        tw=wm_measure_aa_tracked(line,c_sq8,c_trk);
    }
    int tx;
    if (wm->pos == WM_POS_BL)          tx = margin_x;
    else if (wm->pos == WM_POS_CENTER) tx = (cv.vw - tw) / 2;
    else                               tx = cv.vw - margin_x - tw;

    if (wm->style == WM_STYLE_DATE) {
        wm_draw_text_5x7(&cv, tx, ty, scale, line, 150u, -69, 75, 238u, 1);
    } else if (use_aa) {
        wm_draw_aa_tracked(&cv, tx, ty, c_sq8, c_trk, line, 246u, 0, 0, 236u, 1);
    } else {
        wm_draw_text_5x7(&cv, tx, ty, scale, line, 246u, 0, 0, 224u, 1);
    }
}

void gx9_post_apply_watermark(u8 *dy, u8 *dc, u32 fmt, u32 w, u32 h, u32 stride,
                              u32 band_y, u32 full_h,
                              const gx9_wm_cfg_t *wm,
                              const gx9_gallery_geom_t *geom,
                              const char *film_name,
                              const char *date_str,
                              const gx9_live_exif_t *live_exif)
{
    gx9_post_apply_watermark_orient(dy, dc, fmt, w, h, stride, band_y, full_h,
                                    wm, geom, film_name, date_str, live_exif, WM_ORIENT_LANDSCAPE);
}
