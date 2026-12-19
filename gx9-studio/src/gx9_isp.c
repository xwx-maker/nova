/* GX9 Hardware ISP Cascade Engine (Zero-FPU, freestanding ARMv7-A Thumb-2)
 * Upgraded with NOVA Film WB characteristic shifts + Cinelike D / Cinelike V / L.Mono D / V-Log L curves.
 */
#include "gx9_isp.h"

#define W16(p, off) (*(volatile u16 *)((u8 *)(p) + (off)))

volatile gx9_isp_cfg_t g_isp = {
    .enabled       = 1u,
    .tone_preset   = 0u,
    .shd           = 0,
    .sat           = 0,
    .warmth        = 0,
    .tint          = 0,
    .film_wb_on    = 1u,
    .film_wb_ab    = 0,
    .film_wb_gm    = 0,
    .pad0          = 0u,
    .pushes        = 0u,
    .wb_writes     = 0u,
    .tone_writes   = 0u,
    .chroma_writes = 0u,
};

static u16 g_chroma_base[4];
static u16 g_chroma_last[4];
static u32 g_chroma_valid;

static u16 g_tone_orig_w[28];
static u16 g_tone_orig_b1[28];
static u16 g_tone_orig_b2[28];
static u32 g_tone_was_active;
static u32 g_wb_was_active;

/* 28-segment Venus Engine Gamma / Tone Curve records (42 bytes each):
 *   bytes  0..13: 28 x 4-bit log2 widths = [6,6, 7x12, 8x6, 9x4, 10,11,12,12]
 *   bytes 14..41: 28 x u8 segment increments (verified identical format GX80 <-> GX9).
 */
static const u8 g_tone_recs[GX9_TONE_PRESET_COUNT][42] = {
    /* 0: STOCK (GX9 official Rec 0 @ 0x044cb4bc) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
         6, 8,17,19,23,23,25,25,27,26,25,24,21,17,
        27,22,18,16,13,12,17,14, 9, 8,10,18,26,21
    },
    /* 1: FILM S (NOVA Kodak/Fuji film S-curve from looks.c) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
        10,13,33,30,26,23,20,19,17,15,14,13,12,12,
        22,20,18,14,13,11,19,16,14,11,17,23,35,26
    },
    /* 2: DEEP (rich film shadows + crisp midtone separation) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
         3, 5,11,15,21,25,28,28,29,28,26,25,22,18,
        29,23,19,16,13,12,17,14, 9, 8,10,18,26,21
    },
    /* 3: MATTE (lifted vintage blacks + compressed highlight roll-off) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
        22,22,34,28,24,22,19,18,16,15,14,13,12,12,
        21,19,17,14,13,11,18,15,13,11,16,21,31,25
    },
    /* 4: MNOD (Panasonic L.Monochrome D high-dynamic curve from NOVA looks.c) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
        14,16,26,19,15,15,15,19,17,16,17,17,15,17,
        33,28,24,18,15,12,19,15,11, 7,13,18,33,31
    },
    /* 5: CIND (Panasonic Cinelike D flat cinema curve from NOVA looks.c) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
        28,21,34,24,18,16,15,13,12,10,11, 9,10, 9,
        17,15,14,13,12,13,22,19,17,14,20,33,49,24
    },
    /* 6: CINV (Panasonic Cinelike V contrasty cinema curve from NOVA looks.c) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
        11,13,28,26,24,22,21,18,17,14,15,13,14,11,
        22,17,16,15,12,11,18,15,13,11,18,28,43,26
    },
    /* 7: VLOG (Panasonic V-Log L curve from NOVA looks.c; expose ~ -1 2/3 EV) */
    {
        0x66,0x77,0x77,0x77,0x77,0x77,0x77,0x88,0x88,0x88,0x99,0x99,0xba,0xcc,
        51,31,35,22,16,13,10, 9, 8, 7, 7, 5, 6, 4,
         9, 8, 6, 6, 6, 5, 9, 8, 7, 6,11,18,24,17
    },
};

static const char * const g_tone_names[GX9_TONE_PRESET_COUNT] = {
    "STOCK ", "FILM S", "DEEP  ", "MATTE ", "MNOD  ", "CIND  ", "CINV  ", "VLOG  "
};

const char *gx9_tone_preset_name(u32 preset)
{
    return (preset < GX9_TONE_PRESET_COUNT) ? g_tone_names[preset] : "STOCK ";
}

/* Exact 28-segment Venus Engine relative gamma evaluator: y_out = g_preset(g_stock^-1(y_in)) in Q14 [0..16384].
 * Notice all 8 records share identical 28-segment x-widths, so for any segment k where g_stock covers
 * [s0, s1] and g_preset covers [p0, p1], linear interpolation inside segment k maps y directly to p! */
int gx9_isp_eval_tone_q14(u32 preset, int y_q14)
{
    if (y_q14 <= 0) return 0;
    if (y_q14 >= 16384) return 16384;
    if (preset == 0u || preset >= GX9_TONE_PRESET_COUNT) return y_q14;

    const u8 *srec = g_tone_recs[0];
    const u8 *prec = g_tone_recs[preset];
    u32 s_tot = 0u, p_tot = 0u;
    for (u32 i = 0u; i < 28u; i++) {
        s_tot += (u32)srec[14u + i];
        p_tot += (u32)prec[14u + i];
    }
    if (s_tot == 0u || p_tot == 0u) return y_q14;

    /* Target cumulative stock sum in Q14 scaled units */
    u32 target = ((u32)y_q14 * s_tot);
    u32 s_acc = 0u, p_acc = 0u;
    for (u32 i = 0u; i < 28u; i++) {
        u32 si = (u32)srec[14u + i];
        u32 pi = (u32)prec[14u + i];
        u32 s_next = s_acc + si;
        if (target <= (s_next << 14) || i == 27u) {
            u32 frac_q14 = (si > 0u) ? ((target - (s_acc << 14)) / si) : 0u;
            if (frac_q14 > 16384u) frac_q14 = 16384u;
            u32 p_val_q14 = (p_acc << 14) + pi * frac_q14;
            int out = (int)((p_val_q14 + (p_tot >> 1)) / p_tot);
            if (out < 0) out = 0;
            if (out > 16384) out = 16384;
            return out;
        }
        s_acc = s_next;
        p_acc += pi;
    }
    return y_q14;
}

void gx9_isp_reset_cache(void)
{
    g_chroma_valid = 0u;
}

static char to_up(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int str_contains_ci(const char *hay, const char *needle)
{
    if (!hay || !needle || !*needle) return 0;
    for (u32 i = 0u; hay[i]; i++) {
        u32 j = 0u;
        while (needle[j] && hay[i + j] && to_up(hay[i + j]) == to_up(needle[j])) j++;
        if (!needle[j]) return 1;
    }
    return 0;
}

/* Ported directly from frxncyyy/nova developer/src/feat.c film_wb_of():
 * Characteristic pre-LUT linear WB shifts for classic stocks whose LUTs are neutral-anchored.
 * ab: +amber / -blue (1 unit = +2% R, -2% B); gm: +green / -magenta (1 unit = +1% G, -1% R&B).
 */
void gx9_film_wb_lookup(const char *name, i8 *ab_out, i8 *gm_out)
{
    *ab_out = 0;
    *gm_out = 0;
    if (!name || !*name) return;

    static const struct { const char *key; i8 ab; i8 gm; } rules[] = {
        { "GOLD 200",        +7, +1 },
        { "GOLDEN 200",      +7, +1 },
        { "ULTRAMAX 400",    +6,  0 },
        { "MAX 400",         +6,  0 },
        { "CINESTILL 800",   -7, +1 },
        { "TUNGSTEN 800",    -7, +1 },
        { "CINESTILL 50",    +3,  0 },
        { "DAYLIGHT 50",     +3,  0 },
        { "PORTRA 160 NC",   +3,  0 },
        { "PORTRAIT 160 NC", +3,  0 },
        { "PORTRA 400",      +4, -1 },
        { "PORTRAIT 400",    +4, -1 },
        { "PORTRA 800",      +4,  0 },
        { "PORTRAIT 800",    +4,  0 },
        { "EKTAR 100",       +3, -1 },
        { "FINE NEG 100",    +3, -1 },
        { "ELITE COLOR 200", +4,  0 },
        { "ELITE COLOR 400", +3,  0 },
        { "SUPERIA 100",     +1, +2 },
        { "SUPERIA 200",     +1, +2 },
        { "SUPERIA 400",     +1, +2 },
        { "AGFA VISTA 200",  +4, -1 },
        { "CL. CHROME",      +3,  0 },
        { "CLASSIC CHROME",  +3,  0 },
        { "KODACHROME 25",   +5,  0 },
        { "KODACHROME 64",   +4, +1 },
        { "KODACHROME 200",  +2,  0 },
        { "E100GX",          +5,  0 },
    };
    for (u32 i = 0u; i < (u32)(sizeof(rules) / sizeof(rules[0])); i++) {
        if (str_contains_ci(name, rules[i].key)) {
            *ab_out = rules[i].ab;
            *gm_out = rules[i].gm;
            return;
        }
    }
}

static u32 scale_pct(u32 v, int pct, u32 maxv)
{
    if (pct <= 0) return 0u;
    u32 r = (v * (u32)pct + 50u) / 100u;
    return (r > maxv) ? maxv : r;
}

int gx9_isp_apply_wb(u8 *image, int r_pct, int g_pct, int b_pct)
{
    u16 b0 = W16(image, GX9_WB_BASE_OFF + 0u);
    u16 g1 = W16(image, GX9_WB_BASE_OFF + 2u);
    u16 g2 = W16(image, GX9_WB_BASE_OFF + 4u);
    u16 r0 = W16(image, GX9_WB_BASE_OFF + 6u);

    if (b0 < 0x80u || r0 < 0x80u || b0 > 0x1fffu || r0 > 0x1fffu) return 0;
    if (b0 == 0x400u && g1 == 0x400u && g2 == 0x400u && r0 == 0x400u) return 0;

    if (r_pct < 40) r_pct = 40; else if (r_pct > 250) r_pct = 250;
    if (g_pct < 40) g_pct = 40; else if (g_pct > 250) g_pct = 250;
    if (b_pct < 40) b_pct = 40; else if (b_pct > 250) b_pct = 250;

    u16 sb = (b_pct == 100) ? b0 : (u16)scale_pct(b0, b_pct, 0x1fffu);
    u16 s1 = (g_pct == 100) ? g1 : (u16)scale_pct(g1, g_pct, 0x1fffu);
    u16 s2 = (g_pct == 100) ? g2 : (u16)scale_pct(g2, g_pct, 0x1fffu);
    u16 sr = (r_pct == 100) ? r0 : (u16)scale_pct(r0, r_pct, 0x1fffu);

    static const u16 offs[3] = { GX9_WB_OFF_0, GX9_WB_OFF_1, GX9_WB_OFF_2 };
    for (u32 i = 0u; i < 3u; i++) {
        u32 o = offs[i];
        W16(image, o + 0u) = sb;
        W16(image, o + 2u) = s1;
        W16(image, o + 4u) = s2;
        W16(image, o + 6u) = sr;
    }
    return 1;
}

int gx9_isp_apply_tone(u8 *image, u32 preset, int shd)
{
    if (preset >= GX9_TONE_PRESET_COUNT) preset = 0u;
    const u8 *rec = g_tone_recs[preset];

    if (!g_tone_was_active) {
        for (u32 i = 0u; i < 28u; i++) {
            g_tone_orig_w[i]  = W16(image, GX9_TONE_REC_OFF + 0x04u + 2u * i);
            g_tone_orig_b1[i] = W16(image, GX9_TONE_REC_OFF + 0x3cu + 2u * i);
            g_tone_orig_b2[i] = W16(image, GX9_TONE_REC_OFF + 0x74u + 2u * i);
        }
        g_tone_was_active = 1u;
    }

    for (u32 i = 0u; i < 28u; i++) {
        u32 nib = (u32)((rec[i >> 1] >> ((i & 1u) * 4u)) & 15u);
        int inc = (int)rec[14u + i];
        if (shd != 0) {
            if (i < 4u) {
                inc += (shd * (int)(4u - i) + (shd > 0 ? 2 : -2)) / 4;
            } else if (i >= 8u && i < 16u) {
                inc -= (shd + (shd > 0 ? 2 : -2)) / 4;
            }
            if (inc < 1) inc = 1;
            if (inc > 120) inc = 120;
        }
        W16(image, GX9_TONE_REC_OFF + 0x04u + 2u * i) = (u16)nib;
        W16(image, GX9_TONE_REC_OFF + 0x3cu + 2u * i) = (u16)inc;
        W16(image, GX9_TONE_REC_OFF + 0x74u + 2u * i) = (u16)inc;
    }
    return 1;
}

int gx9_isp_apply_chroma(u8 *image, int sat_pct)
{
    u16 cur[4];
    int matches_last = (g_chroma_valid != 0u);
    for (u32 i = 0u; i < 4u; i++) {
        cur[i] = W16(image, GX9_CHROMA_SAT_OFF + 4u + 2u * i);
        if (matches_last && cur[i] != g_chroma_last[i]) matches_last = 0;
    }
    if (!matches_last) {
        for (u32 i = 0u; i < 4u; i++) g_chroma_base[i] = cur[i];
        g_chroma_valid = 1u;
    }
    if (sat_pct < 0) sat_pct = 0;
    if (sat_pct > 250) sat_pct = 250;
    for (u32 i = 0u; i < 4u; i++) {
        u16 nv = (u16)scale_pct(g_chroma_base[i], sat_pct, 255u);
        W16(image, GX9_CHROMA_SAT_OFF + 4u + 2u * i) = nv;
        g_chroma_last[i] = nv;
    }
    return 1;
}

#include "gx9_nr_probe.h"
volatile u16 nr_live[160];
volatile u32 nr_seq, nr_finished;
void gx9_isp_before(u8 *image)
{
    if (!image) return;
    g_isp.pushes++;
    if(!nr_finished && (g_isp.pushes&3u)==1u){
        nr_seq++;
        nr_blocks(image,nr_live);
        nr_seq++;
    }
    if (!g_isp.enabled) {
        if (g_wb_was_active) {
            gx9_isp_apply_wb(image, 100, 100, 100);
            g_wb_was_active = 0u;
        }
        if (g_tone_was_active) {
            for (u32 i = 0u; i < 28u; i++) {
                W16(image, GX9_TONE_REC_OFF + 0x04u + 2u * i) = g_tone_orig_w[i];
                W16(image, GX9_TONE_REC_OFF + 0x3cu + 2u * i) = g_tone_orig_b1[i];
                W16(image, GX9_TONE_REC_OFF + 0x74u + 2u * i) = g_tone_orig_b2[i];
            }
            g_tone_was_active = 0u;
        }
        return;
    }

    int wrm = (int)g_isp.warmth;
    int tnt = (int)g_isp.tint;
    int fab = g_isp.film_wb_on ? (int)g_isp.film_wb_ab : 0;
    int fgm = g_isp.film_wb_on ? (int)g_isp.film_wb_gm : 0;
    if (wrm != 0 || tnt != 0 || fab != 0 || fgm != 0) {
        /* Combined NOVA Film WB (2%/unit AB, 1%/unit GM) + manual Warmth/Tint (3%/step) */
        int r_pct = 100 + fab * 2 - fgm + wrm * 3;
        int b_pct = 100 - fab * 2 - fgm - wrm * 3;
        int g_pct = 100 + fgm - tnt * 3;
        if (gx9_isp_apply_wb(image, r_pct, g_pct, b_pct)) {
            g_isp.wb_writes++;
            g_wb_was_active = 1u;
        }
    } else if (g_wb_was_active) {
        gx9_isp_apply_wb(image, 100, 100, 100);
        g_wb_was_active = 0u;
    }

    u32 tp = g_isp.tone_preset;
    int shd = (int)g_isp.shd;
    if (tp != 0u || shd != 0) {
        if (gx9_isp_apply_tone(image, tp, shd)) {
            g_isp.tone_writes++;
        }
    } else if (g_tone_was_active) {
        for (u32 i = 0u; i < 28u; i++) {
            W16(image, GX9_TONE_REC_OFF + 0x04u + 2u * i) = g_tone_orig_w[i];
            W16(image, GX9_TONE_REC_OFF + 0x3cu + 2u * i) = g_tone_orig_b1[i];
            W16(image, GX9_TONE_REC_OFF + 0x74u + 2u * i) = g_tone_orig_b2[i];
        }
        g_tone_was_active = 0u;
    }

    int sat = (int)g_isp.sat;
    if (sat != 0) {
        int sat_pct = 100 + sat * 10; /* -9..+9 -> 10%..190% */
        if (gx9_isp_apply_chroma(image, sat_pct)) {
            g_isp.chroma_writes++;
        }
    }
}
