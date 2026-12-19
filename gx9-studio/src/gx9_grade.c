/* GX9 v8.0 Studio Grading & Vectorscope Engine (Zero-FPU, freestanding ARMv7-A) */
#include "gx9_grade.h"

#define GRADE_RGBA(r, g, b, a) (((u32)(r) << 24) | ((u32)(g) << 16) | ((u32)(b) << 8) | (u32)(a))

static inline int clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline int sub_lsb_dither(int q_steps, int q_phase)
{
    int base = q_steps / 4;
    int rem  = q_steps - base * 4;
    if (rem > 0 && q_phase < rem) return base + 1;
    if (rem < 0 && q_phase < -rem) return base - 1;
    return base;
}

static const char * const g_hsl_names[GX9_HSL_BANDS] = {
    "RED", "ORG", "YEL", "GRN", "CYN", "BLU", "PUR", "MAG"
};

static const char * const g_hsl_names_cn[GX9_HSL_BANDS] = {
    "红", "橙", "黄", "绿", "青", "蓝", "紫", "洋红"
};

static const u32 g_hsl_swatches[GX9_HSL_BANDS] = {
    GRADE_RGBA(206,  84,  82, 255), /* Red */
    GRADE_RGBA(212, 136,  78, 255), /* Orange */
    GRADE_RGBA(210, 184,  86, 255), /* Yellow */
    GRADE_RGBA( 94, 174, 118, 255), /* Green */
    GRADE_RGBA( 84, 172, 184, 255), /* Cyan */
    GRADE_RGBA( 92, 134, 206, 255), /* Blue */
    GRADE_RGBA(148, 108, 198, 255), /* Purple */
    GRADE_RGBA(198,  98, 158, 255), /* Magenta */
};

/* Exact BT.601 YCbCr atan2(Cr, Cb) centers [0..255] calibrated to ColorChecker 24 patches */
static const u8 g_hsl_centers[GX9_HSL_BANDS] = {
    76u, 100u, 120u, 165u, 208u, 244u, 24u, 52u
};

static const u16 g_sin_q10[65] = {
       0,   25,   50,   75,  100,  125,  150,  175,
     200,  224,  249,  273,  297,  321,  345,  369,
     392,  415,  438,  460,  483,  505,  526,  548,
     569,  590,  610,  630,  650,  669,  688,  706,
     724,  742,  759,  776,  792,  807,  823,  837,
     851,  865,  878,  891,  903,  914,  925,  936,
     946,  955,  964,  972,  980,  987,  994,  999,
    1005, 1009, 1014, 1017, 1020, 1022, 1023, 1024, 1024
};

static int isin_256(int a)
{
    a &= 255;
    if (a <= 64)  return  (int)g_sin_q10[a];
    if (a <= 128) return  (int)g_sin_q10[128 - a];
    if (a <= 192) return -(int)g_sin_q10[a - 128];
    return -(int)g_sin_q10[256 - a];
}

static int icos_256(int a) { return isin_256(a + 64); }

static int iatan2_256(int y, int x)
{
    if (x == 0 && y == 0) return 0;
    int ax = (x < 0) ? -x : x;
    int ay = (y < 0) ? -y : y;
    int mn = (ax < ay) ? ax : ay;
    int mx = (ax > ay) ? ax : ay;
    int t = (mn * 256) / mx;
    int a = (t * 32 + (t * (256 - t) * 7) / 256 + 128) / 256;
    if (ay > ax) a = 64 - a;
    if (x < 0)   a = 128 - a;
    if (y < 0)   a = 256 - a;
    return a & 255;
}

const char *gx9_hsl_band_name(u32 band)    { return (band < GX9_HSL_BANDS) ? g_hsl_names[band]    : "RED"; }
const char *gx9_hsl_band_name_cn(u32 band) { return (band < GX9_HSL_BANDS) ? g_hsl_names_cn[band] : "红"; }
u32 gx9_hsl_band_rgba(u32 band)            { return (band < GX9_HSL_BANDS) ? g_hsl_swatches[band] : g_hsl_swatches[0]; }
u8  gx9_hsl_band_angle(u32 band)           { return (band < GX9_HSL_BANDS) ? g_hsl_centers[band]  : g_hsl_centers[0]; }

void gx9_recipe_reset(gx9_recipe_t *r)
{
    u8 *p = (u8 *)r;
    for (u32 i = 0u; i < sizeof(*r); i++) p[i] = 0u;
    r->strength = 100u;
}

void gx9_recipe_reset_finetune(gx9_recipe_t *r)
{
    if (!r) return;
    r->strength      = 100u;
    r->ft_contrast   = 0;
    r->ft_saturation = 0;
    r->warmth        = 0;
    r->tint          = 0;
    r->grain_level   = 0u;
    r->halation      = 0u;
    r->film_wb_off   = 0u;
}

#include "gx9_color.h"
gx9_effects_t gx9_fx;
static int grading_active(void)
{
    if (gx9_fx.value[FX_DENSITY]) return 1;
    for(int i=FX_WHEEL;i<FX_CNR;i++) if(gx9_fx.value[i]) return 1;
    return 0;
}
int gx9_recipe_curve_active(const gx9_recipe_t *r)
{
    return (gx9_fx.value[FX_ROLL] || r->exposure || r->contrast || r->ft_contrast ||
            r->shadows || r->highlights || r->blacks || r->whites) ? 1 : 0;
}

int gx9_recipe_hsl_active(const gx9_recipe_t *r)
{
    for (u32 i = 0u; i < GX9_HSL_BANDS; i++) {
        if (r->hsl_h[i] || r->hsl_s[i] || r->hsl_l[i]) return 1;
    }
    return 0;
}

int gx9_recipe_is_modified(const gx9_recipe_t *r)
{
    if (r->strength != 100u || r->saturation != 0 || r->ft_saturation != 0 ||
        r->warmth != 0 || r->tint != 0 || r->vignette != 0 ||
        r->tone_preset != 0u || r->film_wb_off != 0u || r->grain_level != 0u ||
        r->halation != 0u) return 1;
    return (gx9_recipe_curve_active(r) || gx9_recipe_hsl_active(r)) ? 1 : 0;
}

/* Full NOVA Q14 Tone Curve evaluation (input & output 0..16384) */
int gx9_curve_eval_q14(const gx9_recipe_t *r, int y)
{
    y = clamp_i(y, 0, 16384);
    int n = 16384 - y;

    /* 1. Exposure (-10..+10 => -2.0..+2.0 EV) with photographic highlight roll-off */
    if (r->exposure) {
        int ev = (int)r->exposure; /* -10..+10 */
        /* Smooth gamma-like midtone lift/drop + shoulder protection */
        int bend = ((y * n) >> 14) * ev * 36 / 100;
        int lin  = (y * ev * 11) / 100;
        y += bend + ((lin * n) >> 14);
        y = clamp_i(y, 0, 16384);
        n = 16384 - y;
    }

    /* 2. Contrast (Independent Fine-Tune + Pro Adjust combined cleanly; S-curve around pivot 0.45 = 7373) */
    int eff_c = clamp_i((int)r->contrast + (int)r->ft_contrast, -12, 12);
    if (eff_c) {
        int c = eff_c * 5;
        int s = ((((y - 7373) * y) >> 14) * n) >> 14;
        y += s * c * 3 / 50;
        y = clamp_i(y, 0, 16384);
        n = 16384 - y;
    }

    /* 3. Shadows: y * (1-y)^3 */
    if (r->shadows) {
        int sh = (int)r->shadows * 6;
        int s = ((((((y * n) >> 14) * n) >> 14) * n) >> 14);
        y += s * sh * 3 / 50;
        y = clamp_i(y, 0, 16384);
        n = 16384 - y;
    }

    /* 4. Highlights: y^3 * (1-y) */
    if (r->highlights) {
        int hi = (int)r->highlights * 6;
        int s = ((((((y * y) >> 14) * y) >> 14) * n) >> 14);
        y += s * hi * 3 / 50;
        y = clamp_i(y, 0, 16384);
    }

    /* 5. Blacks & Whites levels (-9..+9): lo lifts/crushes blacks, hi boosts/pulls whites */
    if (r->blacks || r->whites) {
        int lo = (int)r->blacks * 180;          /* + = lift blacks, - = crush blacks */
        int hi = 16384 + (int)r->whites * 180;  /* + = brighter whites, - = muted whites */
        y = lo + (((hi - lo) * y) >> 14);
        y = clamp_i(y, 0, 16384);
    }
    return film_shoulder(y,gx9_fx.value[FX_ROLL]);
}

/* Shared continuous Q2 (0..252) grading core: Saturation + Tone Curve + Calibrated 8-Band HSL */
static void apply_recipe_q2(const gx9_recipe_t *r, int crv_on, int hsl_on, int sat_mul,
                            int *yq_p, int *cbq_p, int *crq_p)
{
    int yq = *yq_p, cbq = *cbq_p, crq = *crq_p;

    /* 2. Global Saturation */
    if (sat_mul != 100) {
        cbq = 128 + ((cbq - 128) * sat_mul) / 100;
        crq = 128 + ((crq - 128) * sat_mul) / 100;
    }

    /* 3. Per-Film Tone Curve */
    if (crv_on) {
        int y14 = (yq * 16384 + 126) / 252;
        y14 = gx9_curve_eval_q14(r, y14);
        yq = (y14 * 252 + 8192) >> 14;
    }

    /* 4. Calibrated 8-Band HSL Colour Mixer (Lightroom/DaVinci Circular Piecewise-Linear Partition of Unity!)
     *    Zero dilution from neighboring zero sliders -> 100% full Hue/Sat/Lum peak at every band center,
     *    with C0 seamless transitions across all 8 uneven YCbCr hue sectors! */
    if (hsl_on) {
        static const u8 ring_b[8] = { 6u, 7u, 0u, 1u, 2u, 3u, 4u, 5u }; /* Pur(24)->Mag(52)->Red(76)->Org(100)->Yel(120)->Grn(165)->Cyn(208)->Blu(244) */
        int dcb = cbq - 128;
        int dcr = crq - 128;
        int rad2 = dcb * dcb + dcr * dcr;
        if (rad2 >= 24) {
            int ang = iatan2_256(dcr, dcb);
            u32 seg = 7u; /* default wrap segment: Blu(244) -> Pur(24+256=280) */
            for (u32 s = 0u; s < 7u; s++) {
                int c0 = (int)g_hsl_centers[ring_b[s]];
                int c1 = (int)g_hsl_centers[ring_b[s + 1u]];
                if (ang >= c0 && ang < c1) { seg = s; break; }
            }
            u32 b0 = ring_b[seg];
            u32 b1 = ring_b[(seg + 1u) & 7u];
            int c0 = (int)g_hsl_centers[b0];
            int c1 = (int)g_hsl_centers[b1];
            int span = (c1 - c0) & 255;
            if (span <= 0) span = 1;
            int off = (ang - c0) & 255;
            int t = (off * 256) / span; /* 0..256 */
            int w0 = 256 - t;

            int h_q8 = w0 * (int)r->hsl_h[b0] + t * (int)r->hsl_h[b1];
            int s_q8 = w0 * (int)r->hsl_s[b0] + t * (int)r->hsl_s[b1];
            int l_q8 = w0 * (int)r->hsl_l[b0] + t * (int)r->hsl_l[b1];

            int dh = (h_q8 * 30) / (256 * 9);   /* +-42 deg full Hue swing */
            int ds = (s_q8 * 100) / (256 * 9);  /* -100%..+100% full Sat swing */
            int dl = (l_q8 * 72) / (256 * 9);   /* +-28% full Luma swing */
            if (dh != 0) {
                int ca = icos_256(dh), sa = isin_256(dh);
                int ncb = (dcb * ca - dcr * sa + 512) >> 10;
                int ncr = (dcb * sa + dcr * ca + 512) >> 10;
                dcb = ncb; dcr = ncr;
            }
            if (ds != 0) {
                int mul = 100 + ds; if (mul < 0) mul = 0;
                dcb = (dcb * mul) / 100;
                dcr = (dcr * mul) / 100;
            }
            if (dl != 0) {
                int cw = (rad2 >= 320) ? 320 : rad2;
                yq += (dl * cw) / 320;
            }
            cbq = 128 + dcb;
            crq = 128 + dcr;
        }
    }

    if (grading_active()) {
        int cb=clamp_i(cbq-128,-128,127), cr=clamp_i(crq-128,-128,127);
        yq=clamp_i(yq,0,252);
        film_color(&yq,&cb,&cr,gx9_fx.value[FX_DENSITY],gx9_fx.value+FX_WHEEL);
        cbq=cb+128;
        crq=cr+128;
    }
    *yq_p  = clamp_i(yq,  0, 252);
    *cbq_p = clamp_i(cbq, 0, 252);
    *crq_p = clamp_i(crq, 0, 252);
}

static inline int div_round_sym(int num, int den)
{
    if (den <= 0) return 0;
    return (num >= 0) ? ((num + (den >> 1)) / den) : ((num - (den >> 1)) / den);
}

/* Measure baked neutral-gray chroma bias along the 9-pt gray axis (Cb=32, Cr=32)
 * of a 9x9x9 YCbCr 3D LUT and compute a bounded neutralizing correction in Q2 steps. */
static void compute_bounded_gray_corr_q2(const int cb_err_q2[9], const int cr_err_q2[9],
                                         int *out_corr_cb_q2, int *out_corr_cr_q2)
{
    /* Weight mid-tones (iy=1..7) smoothly, ignoring crushed black (0) & specular white (8). */
    static const int gray_w[9] = { 0, 1, 2, 3, 4, 3, 2, 1, 0 };
    int sum_cb = 0, sum_cr = 0, sum_w = 0;
    for (int iy = 0; iy < 9; iy++) {
        int w = gray_w[iy];
        if (w <= 0) continue;
        sum_cb += w * cb_err_q2[iy];
        sum_cr += w * cr_err_q2[iy];
        sum_w  += w;
    }
    int cast_cb = div_round_sym(sum_cb, sum_w);
    int cast_cr = div_round_sym(sum_cr, sum_w);

    if (cast_cb >= -1 && cast_cb <= 1 && cast_cr >= -1 && cast_cr <= 1) {
        *out_corr_cb_q2 = 0;
        *out_corr_cr_q2 = 0;
        return;
    }

    /* Proportional neutralization (7/8 = 87.5%) bounded to +-20 Q2 (+-5 LUT steps) per axis */
    int ccb = div_round_sym(-cast_cb * 7, 8);
    int ccr = div_round_sym(-cast_cr * 7, 8);
    ccb = clamp_i(ccb, -20, 20);
    ccr = clamp_i(ccr, -20, 20);

    /* Keep radial correction norm <= 24 Q2 (+-6 LUT steps) using integer scaling (Zero-FPU) */
    int n2 = ccb * ccb + ccr * ccr;
    if (n2 > 576) {
        int lo = 1, hi = 2048;
        while (lo + 1 < hi) {
            int mid = (lo + hi) >> 1;
            int scb = (ccb * mid) >> 10;
            int scr = (ccr * mid) >> 10;
            if (scb * scb + scr * scr <= 576) lo = mid; else hi = mid;
        }
        ccb = div_round_sym(ccb * lo, 1024);
        ccr = div_round_sym(ccr * lo, 1024);
    }
    *out_corr_cb_q2 = ccb;
    *out_corr_cr_q2 = ccr;
}

static void measure_hw_neutral_wb_q2(const u32 *raw_nodes,
                                     const u8 *id_y, const u8 *id_cb, const u8 *id_cr,
                                     int *out_corr_cb_q2, int *out_corr_cr_q2)
{
    int cb_err[9], cr_err[9]; for (volatile int k=0;k<9;k++) cb_err[k]=cr_err[k]=0;
    for (u32 n = 0u; n < 729u; n++) {
        if (id_cb[n] == 32u && id_cr[n] == 32u) {
            int iy = clamp_i(((int)id_y[n] * 8 + 31) / 63, 0, 8);
            u32 raw = raw_nodes[n];
            int fcr = (int)((raw >> 16) & 63u);
            int fcb = (int)((raw >> 22) & 63u);
            cb_err[iy] = fcb * 4 - 128;
            cr_err[iy] = fcr * 4 - 128;
        }
    }
    compute_bounded_gray_corr_q2(cb_err, cr_err, out_corr_cb_q2, out_corr_cr_q2);
}

static void measure_lin_neutral_wb_q2(const u8 lin[729 * 3],
                                      int *out_corr_cb_q2, int *out_corr_cr_q2)
{
    int cb_err[9], cr_err[9];
    for (int iy = 0; iy < 9; iy++) {
        const u8 *e = lin + ((iy * 9 + 4) * 9 + 4) * 3;
        cb_err[iy] = (int)e[1] * 4 - 128;
        cr_err[iy] = (int)e[2] * 4 - 128;
    }
    compute_bounded_gray_corr_q2(cb_err, cr_err, out_corr_cb_q2, out_corr_cr_q2);
}

void gx9_grade_build_hw_lut(const u32 *raw_nodes,
                            const u8 *id_y, const u8 *id_cb, const u8 *id_cr,
                            const u8 *dither_q,
                            const gx9_recipe_t *r,
                            int hw_wb_offload,
                            u32 *out_nodes)
{
    int str    = (int)r->strength;
    int crv_on = gx9_recipe_curve_active(r);
    int hsl_on = gx9_recipe_hsl_active(r);
    int g_sat  = clamp_i((int)r->saturation + (int)r->ft_saturation, -12, 12);
    int sw_wrm = hw_wb_offload ? 0 : (int)r->warmth;
    int sw_tnt = hw_wb_offload ? 0 : (int)r->tint;
    int fwb_cb = 0, fwb_cr = 0;
    if (!r->film_wb_off && str > 0) {
        measure_hw_neutral_wb_q2(raw_nodes, id_y, id_cb, id_cr, &fwb_cb, &fwb_cr);
    }

    if (!grading_active() && str == 100 && !crv_on && !hsl_on && g_sat == 0 &&
        sw_wrm == 0 && sw_tnt == 0 && fwb_cb == 0 && fwb_cr == 0) {
        for (u32 n = 0u; n < 729u; n++) out_nodes[n] = raw_nodes[n];
        return;
    }

    int sat_mul = 100 + g_sat * 9; /* -9..+9 => 19%..181% */
    if (sat_mul < 0) sat_mul = 0;

    for (u32 n = 0u; n < 729u; n++) {
        u32 raw = raw_nodes[n];
        int fy  = (int)(raw & 63u);
        int fcr = (int)((raw >> 16) & 63u);
        int fcb = (int)((raw >> 22) & 63u);

        int iy  = (int)id_y[n];
        int icb = (int)id_cb[n];
        int icr = (int)id_cr[n];
        int qp = dither_q ? dither_q[n] : (((iy+4)/8+2*((icr+4)/8)+3*((icb+4)/8))&3);

        /* 1. Strength blend (Q2: 0..252) */
        int yq  = ((iy  * (100 - str) + fy  * str) * 4 + 50) / 100;
        int cbq = ((icb * (100 - str) + fcb * str) * 4 + 50) / 100;
        int crq = ((icr * (100 - str) + fcr * str) * 4 + 50) / 100;

        /* 1b. Bounded Film Auto-WB measured from active LUT's neutral-gray axis */
        if (fwb_cb != 0 || fwb_cr != 0) {
            int wf = (iy < 63 - iy) ? iy : (63 - iy);
            if (wf > 12) wf = 12;
            cbq = clamp_i(cbq + div_round_sym(fwb_cb * str * wf, 100 * 12), 0, 252);
            crq = clamp_i(crq + div_round_sym(fwb_cr * str * wf, 100 * 12), 0, 252);
        }

        apply_recipe_q2(r, crv_on, hsl_on, sat_mul, &yq, &cbq, &crq);

        /* 5. Optional SW WB fallback */
        if (sw_wrm != 0 || sw_tnt != 0) {
            int w = (iy < 32) ? iy : (63 - iy);
            if (w > 16) w = 16;
            crq += ((sw_wrm + sw_tnt) * w) / 16;
            cbq += ((-sw_wrm + sw_tnt) * w) / 16;
        }

        int y  = clamp_i(sub_lsb_dither(yq,  qp),           0, 63);
        int cb = clamp_i(sub_lsb_dither(cbq, (qp + 2) & 3), 0, 63);
        int cr = clamp_i(sub_lsb_dither(crq, (qp + 1) & 3), 0, 63);
        out_nodes[n] = (u32)y | ((u32)cr << 16) | ((u32)cb << 22);
    }
}

void gx9_grade_build_false_color_lut(const u8 *id_y, u32 *out_nodes)
{
    /* Broadcast IRE False Color Exposure Meter (0..63 luma mapped to IRE color zones):
     *   0..4   (0-7%):   Deep Purple (crushed blacks)
     *   5..11  (8-18%):  Blue (deep shadows)
     *   12..25 (19-40%): Monochrome mid-dark grey
     *   26..30 (41-48%): Green (middle grey 18% IRE)
     *   31..38 (49-60%): Monochrome mid-bright grey
     *   39..45 (61-72%): Pink (skin tone IRE)
     *   46..54 (73-86%): Bright grey
     *   55..59 (87-94%): Yellow (near highlight clip)
     *   60..63 (95-100%): Red (highlight clipping!) */
    for (u32 n = 0u; n < 729u; n++) {
        int iy = (int)id_y[n];
        int y, cb, cr;
        if      (iy <=  4) { y = 14; cb = 52; cr = 44; } /* Purple */
        else if (iy <= 11) { y = 20; cb = 58; cr = 22; } /* Blue */
        else if (iy <= 25) { y = iy; cb = 32; cr = 32; } /* Grey */
        else if (iy <= 30) { y = 34; cb = 16; cr = 14; } /* Green (18% grey) */
        else if (iy <= 38) { y = iy; cb = 32; cr = 32; } /* Grey */
        else if (iy <= 45) { y = 44; cb = 38; cr = 48; } /* Pink (skin) */
        else if (iy <= 54) { y = iy; cb = 32; cr = 32; } /* Grey */
        else if (iy <= 59) { y = 54; cb =  8; cr = 36; } /* Yellow */
        else               { y = 30; cb = 16; cr = 62; } /* Red clip */
        out_nodes[n] = (u32)y | ((u32)cr << 16) | ((u32)cb << 22);
    }
}

void gx9_grade_build_clipping_lut(const u8 *id_y, const u8 *id_cb, const u8 *id_cr, u32 *out_nodes)
{
    /* Shadow/Highlight Clipping Alert:
     *   iy <= 3  -> electric cyan-blue shadow crush alert
     *   iy >= 59 -> bright crimson highlight clip alert
     *   else     -> clean neutral pass-through */
    for (u32 n = 0u; n < 729u; n++) {
        int iy = (int)id_y[n], icb = (int)id_cb[n], icr = (int)id_cr[n];
        if (iy <= 3)       { iy = 28; icb = 58; icr = 12; }
        else if (iy >= 59) { iy = 32; icb = 14; icr = 62; }
        out_nodes[n] = (u32)iy | ((u32)icr << 16) | ((u32)icb << 22);
    }
}

void gx9_grade_build_night_lut(const u8 *id_y, u32 *out_nodes)
{
    /* Dark-adapted red-only night vision LUT: maps luma to deep red (high Cr, low Cb, dim Y) */
    for (u32 n = 0u; n < 729u; n++) {
        int iy = (int)id_y[n];
        int y  = (iy * 22) / 63;            /* keep dark so night vision stays preserved */
        int cb = 32 - (iy * 12) / 63;       /* suppress blue */
        int cr = 32 + (iy * 28) / 63;       /* pure red channel */
        out_nodes[n] = (u32)clamp_i(y, 0, 63) |
                       ((u32)clamp_i(cr, 0, 63) << 16) |
                       ((u32)clamp_i(cb, 0, 63) << 22);
    }
}

static void unpack_hw_to_lin(const u32 *hw, u8 lin[729 * 3])
{
    static const u8 grp_order[8] = { 0, 4, 1, 2, 5, 6, 3, 7 };
    u32 n = 0u;
    for (u32 d = 0u; d < 8u; d++) {
        u32 pb = d & 1u, pc = (d >> 1) & 1u, pa = (d >> 2) & 1u;
        for (u32 g = 0u; g < 8u; g++) {
            u32 want = grp_order[g];
            for (u32 i = pa; i <= 8u; i += 2u) {
                for (u32 k = pc; k <= 8u; k += 2u) {
                    for (u32 j = pb; j <= 8u; j += 2u) {
                        u32 m = ((i == 8u) << 2) | ((j == 8u) << 1) | (k == 8u);
                        if (m != want) continue;
                        u32 w = hw[n++];
                        u8 *e = lin + ((i * 9u + k) * 9u + j) * 3u;
                        e[0] = (u8)(w & 63u);
                        e[1] = (u8)((w >> 22) & 63u);
                        e[2] = (u8)((w >> 16) & 63u);
                    }
                }
            }
        }
    }
}

static void sample_lin_rgb(const u8 lin[729 * 3], int r, int g, int b,
                           int *out_y8, int *out_cb_s, int *out_cr_s, u32 *out_rgba)
{
    int y  = clamp_i(( 77 * r + 150 * g +  29 * b + 128) >> 8, 0, 255);
    int cb = clamp_i(128 + ((-43 * r -  85 * g + 128 * b + 128) >> 8), 0, 255);
    int cr = clamp_i(128 + ((128 * r - 107 * g -  21 * b + 128) >> 8), 0, 255);

    int py = (y  * 8 * 256) / 255; int iy = py >> 8; int fy = py & 255; if (iy >= 8) { iy = 7; fy = 256; }
    int pb = (cb * 8 * 256) / 255; int ib = pb >> 8; int fb = pb & 255; if (ib >= 8) { ib = 7; fb = 256; }
    int pr = (cr * 8 * 256) / 255; int ir = pr >> 8; int fr = pr & 255; if (ir >= 8) { ir = 7; fr = 256; }

    int oy = 0, ocb = 0, ocr = 0, wsum = 0;
    for (int a = 0; a < 2; a++) {
        int wa = a ? fy : (256 - fy);
        for (int c = 0; c < 2; c++) {
            int wac = (wa * (c ? fb : (256 - fb)) + 128) >> 8;
            for (int d = 0; d < 2; d++) {
                int w = (wac * (d ? fr : (256 - fr)) + 128) >> 8;
                const u8 *e = lin + (((iy + a) * 9 + (ib + c)) * 9 + (ir + d)) * 3;
                oy   += w * e[0];
                ocb  += w * e[1];
                ocr  += w * e[2];
                wsum += w;
            }
        }
    }
    if (wsum <= 0) wsum = 1;
    int y8  = clamp_i((oy * 255 + wsum * 31) / (wsum * 63), 0, 255);
    int cb8 = clamp_i(((ocb - wsum * 32) * 255) / (wsum * 63), -128, 127);
    int cr8 = clamp_i(((ocr - wsum * 32) * 255) / (wsum * 63), -128, 127);

    int or_ = clamp_i(y8 + ((359 * cr8 + 128) >> 8), 0, 255);
    int og_ = clamp_i(y8 - (( 88 * cb8 + 183 * cr8 + 128) >> 8), 0, 255);
    int ob_ = clamp_i(y8 + ((454 * cb8 + 128) >> 8), 0, 255);
    if (out_y8)   *out_y8   = y8;
    if (out_cb_s) *out_cb_s = cb8;
    if (out_cr_s) *out_cr_s = cr8;
    if (out_rgba) *out_rgba = GRADE_RGBA(or_, og_, ob_, 255);
}

/* Continuous film-LUT + recipe evaluator (exact neutral centering + zero 9x9x9 coarse-grid HSL blur!) */
static void sample_lin_rgb_recipe(const u8 lin[729 * 3], const gx9_recipe_t *r,
                                  int fwb_cb_q2, int fwb_cr_q2,
                                  int ir_in, int ig_in, int ib_in,
                                  int *out_y8, int *out_cb_s, int *out_cr_s, u32 *out_rgba)
{
    int fy8 = 0, fcb_s = 0, fcr_s = 0;
    sample_lin_rgb(lin, ir_in, ig_in, ib_in, &fy8, &fcb_s, &fcr_s, (u32 *)0);

    int yq, cbq, crq;
    if (r) {
        int iy8   = clamp_i(( 77 * ir_in + 150 * ig_in +  29 * ib_in + 128) >> 8, 0, 255);
        int icb_s = clamp_i((-43 * ir_in -  85 * ig_in + 128 * ib_in + 128) >> 8, -128, 127);
        int icr_s = clamp_i((128 * ir_in - 107 * ig_in -  21 * ib_in + 128) >> 8, -128, 127);
        int str   = (int)r->strength;

        int by8   = (iy8   * (100 - str) + fy8   * str + 50) / 100;
        int bcb_s = (icb_s * (100 - str) + fcb_s * str) / 100;
        int bcr_s = (icr_s * (100 - str) + fcr_s * str) / 100;

        yq  = (by8 * 252 + 127) / 255;
        cbq = clamp_i(128 + (bcb_s * 124) / 128, 0, 252);
        crq = clamp_i(128 + (bcr_s * 124) / 128, 0, 252);

        if ((fwb_cb_q2 != 0 || fwb_cr_q2 != 0) && str > 0) {
            int wf = (iy8 < 255 - iy8) ? iy8 : (255 - iy8);
            if (wf > 48) wf = 48;
            cbq = clamp_i(cbq + div_round_sym(fwb_cb_q2 * str * wf, 100 * 48), 0, 252);
            crq = clamp_i(crq + div_round_sym(fwb_cr_q2 * str * wf, 100 * 48), 0, 252);
        }

        int eff_sat = clamp_i((int)r->saturation + (int)r->ft_saturation, -12, 12);
        int sat_mul = 100 + eff_sat * 9;
        if (sat_mul < 0) sat_mul = 0;
        apply_recipe_q2(r, gx9_recipe_curve_active(r), gx9_recipe_hsl_active(r),
                        sat_mul, &yq, &cbq, &crq);
    } else {
        yq  = (fy8 * 252 + 127) / 255;
        cbq = clamp_i(128 + (fcb_s * 124) / 128, 0, 252);
        crq = clamp_i(128 + (fcr_s * 124) / 128, 0, 252);
    }

    int y8  = clamp_i((yq * 255 + 126) / 252, 0, 255);
    int cb8 = clamp_i(((cbq - 128) * 128) / 124, -128, 127);
    int cr8 = clamp_i(((crq - 128) * 128) / 124, -128, 127);

    int or_ = clamp_i(y8 + ((359 * cr8 + 128) >> 8), 0, 255);
    int og_ = clamp_i(y8 - (( 88 * cb8 + 183 * cr8 + 128) >> 8), 0, 255);
    int ob_ = clamp_i(y8 + ((454 * cb8 + 128) >> 8), 0, 255);
    if (out_y8)   *out_y8   = y8;
    if (out_cb_s) *out_cb_s = cb8;
    if (out_cr_s) *out_cr_s = cr8;
    if (out_rgba) *out_rgba = GRADE_RGBA(or_, og_, ob_, 255);
}

/* 30 Broadcast Vectorscope Samples:
 *   [0..11]  12-pt Hue Ring ordered counter-clockwise in YCbCr (Purple->Mag->Red->Org->Yel->Grn->Cyn->Blu)
 *   [12..17] 6 inner mid-saturation spokes (R, Mg, B, Cy, G, Yl)
 *   [18..28] 11 key skin/natural Macbeth tones
 *   [29]     Pure neutral gray (128,128,128) -> live WB & film tint center dot! */
static const u8 g_vs_samples[GX9_VSCOPE_PTS][3] = {
    /* [0..11] Smooth 12-vertex outer hue polygon (strictly ordered by YCbCr angle!) */
    {152, 72,224}, /*  0: Purple   (~24) */
    {216, 62,196}, /*  1: Magenta  (~52) */
    {236, 52, 78}, /*  2: Red      (~76) */
    {234, 98, 48}, /*  3: Orange   (~96) */
    {234,162, 42}, /*  4: Gold     (~110) */
    {228,214, 46}, /*  5: Yellow   (~122) */
    {146,216, 62}, /*  6: Lime     (~144) */
    { 54,218, 84}, /*  7: Green    (~168) */
    { 48,214,164}, /*  8: Teal     (~194) */
    { 48,206,228}, /*  9: Cyan     (~214) */
    { 54,132,234}, /* 10: Azure    (~234) */
    { 76, 82,232}, /* 11: Blue     (~248) */
    /* [12..17] 6 mid-sat spokes */
    {196, 98, 98}, {194, 98,194}, { 98, 98,196}, { 98,194,194}, { 98,196, 98}, {194,194, 98},
    /* [18..28] 11 skin & natural tones */
    {115, 82, 68}, {194,150,130}, { 98,122,157}, { 87,108, 67}, {133,128,177},
    {103,189,170}, {214,126, 44}, { 80, 91,166}, {193, 90, 99}, {157,188, 64}, {224,163, 46},
    /* [29] Neutral gray reference for live WB center shift */
    {128,128,128},
};

void gx9_eval_vectorscope_live(const u32 *raw_hw_nodes, const gx9_recipe_t *r,
                               int wb_ab, int wb_gm,
                               gx9_vscope_pt_t out_pts[GX9_VSCOPE_PTS])
{
    u8 lin[729 * 3];
    unpack_hw_to_lin(raw_hw_nodes, lin);
    int fwb_cb = 0, fwb_cr = 0;
    if (r && !r->film_wb_off && r->strength > 0u) {
        measure_lin_neutral_wb_q2(lin, &fwb_cb, &fwb_cr);
    }

    int r_mul = clamp_i(100 + wb_ab * 4, 45, 195);
    int b_mul = clamp_i(100 - wb_ab * 4, 45, 195);
    int g_mul = clamp_i(100 - wb_gm * 4, 45, 195);

    for (u32 i = 0u; i < GX9_VSCOPE_PTS; i++) {
        int sr = g_vs_samples[i][0], sg = g_vs_samples[i][1], sb = g_vs_samples[i][2];
        int scb = (-43 * sr - 85 * sg + 128 * sb + 128) >> 8;
        int scr = (128 * sr - 107 * sg - 21 * sb + 128) >> 8;

        int wr = clamp_i((sr * r_mul + 50) / 100, 0, 255);
        int wg = clamp_i((sg * g_mul + 50) / 100, 0, 255);
        int wb = clamp_i((sb * b_mul + 50) / 100, 0, 255);

        int dcb = 0, dcr = 0; u32 rgba = 0u;
        sample_lin_rgb_recipe(lin, r, fwb_cb, fwb_cr, wr, wg, wb, (int *)0, &dcb, &dcr, &rgba);

        out_pts[i].src_cb = (i8)clamp_i(scb >> 1, -64, 63);
        out_pts[i].src_cr = (i8)clamp_i(scr >> 1, -64, 63);
        out_pts[i].dst_cb = (i8)clamp_i(dcb >> 1, -64, 63);
        out_pts[i].dst_cr = (i8)clamp_i(dcr >> 1, -64, 63);
        out_pts[i].rgba   = rgba;
    }
}

void gx9_eval_vectorscope(const u32 *graded_hw_nodes, int wb_ab, int wb_gm,
                          gx9_vscope_pt_t out_pts[GX9_VSCOPE_PTS])
{
    gx9_eval_vectorscope_live(graded_hw_nodes, (const gx9_recipe_t *)0, wb_ab, wb_gm, out_pts);
}

const u8 g_cc24_rgb[24][3] = {
    {115, 82, 68}, {194,150,130}, { 98,122,157}, { 87,108, 67}, {133,128,177}, {103,189,170},
    {214,126, 44}, { 80, 91,166}, {193, 90, 99}, { 94, 60,108}, {157,188, 64}, {224,163, 46},
    { 56, 61,150}, { 70,148, 73}, {175, 54, 60}, {231,199, 31}, {187, 86,149}, {  8,133,161},
    {243,243,242}, {200,200,200}, {160,160,160}, {122,122,121}, { 85, 85, 85}, { 52, 52, 52}
};

int gx9_cc24_matches_band(u32 patch_idx, u32 hsl_band)
{
    if (patch_idx >= 18u || hsl_band >= GX9_HSL_BANDS) return 0;
    int rr = g_cc24_rgb[patch_idx][0], gg = g_cc24_rgb[patch_idx][1], bb = g_cc24_rgb[patch_idx][2];
    int cb = (-43 * rr - 85 * gg + 128 * bb + 128) >> 8;
    int cr = (128 * rr - 107 * gg - 21 * bb + 128) >> 8;
    if (cb * cb + cr * cr < 144) return 0;
    int ang = iatan2_256(cr, cb);
    int diff = (ang - (int)g_hsl_centers[hsl_band]) & 255;
    if (diff > 128) diff = 256 - diff;
    return (diff < 26) ? 1 : 0;
}

void gx9_eval_colorchecker_live(const u32 *raw_hw_nodes, const gx9_recipe_t *r, u32 out_rgba[24])
{
    u8 lin[729 * 3];
    unpack_hw_to_lin(raw_hw_nodes, lin);
    int fwb_cb = 0, fwb_cr = 0;
    if (r && !r->film_wb_off && r->strength > 0u) {
        measure_lin_neutral_wb_q2(lin, &fwb_cb, &fwb_cr);
    }
    for (u32 p = 0u; p < 24u; p++) {
        sample_lin_rgb_recipe(lin, r, fwb_cb, fwb_cr, g_cc24_rgb[p][0], g_cc24_rgb[p][1], g_cc24_rgb[p][2],
                              (int *)0, (int *)0, (int *)0, &out_rgba[p]);
    }
}

void gx9_eval_colorchecker(const u32 *graded_hw_nodes, u32 out_rgba[24])
{
    gx9_eval_colorchecker_live(graded_hw_nodes, (const gx9_recipe_t *)0, out_rgba);
}

/* Smooth Catmull-Rom-like neutral-axis luminance curve sampled directly from the active 9x9x9 3D LUT!
 * Neutral gray in 9x9x9 YCbCr lattice sits at (ib = 4, ir = 4, iy = 0..8) -> 9 exact knots interpolated to 33 Q14 points. */
void gx9_eval_lut_curve(const u32 *hw_nodes, u16 out_q14[GX9_CURVE_PTS])
{
    if (!hw_nodes || !out_q14) return;
    u8 lin[729 * 3];
    unpack_hw_to_lin(hw_nodes, lin);

    int k[9];
    for (int iy = 0; iy < 9; iy++) {
        /* Exact neutral gray (Cb=mid idx 4, Cr=mid idx 4) output Y in 0..63 -> Q14 (0..16384) */
        const u8 *e = lin + ((iy * 9 + 4) * 9 + 4) * 3;
        k[iy] = ((int)e[0] * 16384 + 31) / 63;
    }

    /* Smooth cubic Catmull-Rom interpolation across the 8 intervals (4 steps per interval = 33 pts!) */
    for (int seg = 0; seg < 8; seg++) {
        int p0 = (seg > 0) ? k[seg - 1] : k[0];
        int p1 = k[seg];
        int p2 = k[seg + 1];
        int p3 = (seg < 7) ? k[seg + 2] : k[8];
        for (int sub = 0; sub < 4; sub++) {
            int t = sub * 64; /* 0, 64, 128, 192 (Q8) */
            int t2 = (t * t) >> 8;
            int t3 = (t2 * t) >> 8;
            /* Catmull-Rom: 0.5 * ((2*p1) + (-p0+p2)*t + (2p0-5p1+4p2-p3)*t^2 + (-p0+3p1-3p2+p3)*t^3) */
            int c0 = 2 * p1;
            int c1 = -p0 + p2;
            int c2 = 2 * p0 - 5 * p1 + 4 * p2 - p3;
            int c3 = -p0 + 3 * p1 - 3 * p2 + p3;
            int v  = (c0 + ((c1 * t + c2 * t2 + c3 * t3) >> 8)) >> 1;
            /* Clamp gently within local monotonic envelope to avoid overshoot */
            int lo = (p1 < p2) ? p1 : p2;
            int hi = (p1 > p2) ? p1 : p2;
            if (v < lo) v = lo;
            if (v > hi) v = hi;
            out_q14[seg * 4 + sub] = (u16)clamp_i(v, 0, 16384);
        }
    }
    out_q14[32] = (u16)clamp_i(k[8], 0, 16384);
}
