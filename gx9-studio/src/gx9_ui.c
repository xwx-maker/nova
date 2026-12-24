/* NOVAX9-Port v11.0 — Minimalist Chinese Touch Studio UI Renderer (864x480, Zero-FPU) */
#include "gx9_ui.h"
#include "gx9_font.h"
#include "gx9_logo.h"
#include "gx9_isp.h"
#include "gx9_grain.h"

#define RGBA(r, g, b, a) (((u32)(r) << 24) | ((u32)(g) << 16) | ((u32)(b) << 8) | (u32)(a))

/* Core Obsidian Studio Matte Palette (Calm, Low-Saturation Instrument Accents) */
#define C_BG        RGBA( 12,  13,  16, 255)
#define C_CARD      RGBA( 22,  24,  30, 255)
#define C_CARD_HI   RGBA( 31,  35,  44, 255)
#define C_WELL      RGBA( 14,  16,  21, 255)
#define C_BORDER    RGBA( 44,  49,  60, 255)
#define C_BORDER_HI RGBA( 72,  79,  96, 255)
#define C_TXT       RGBA(238, 241, 246, 255)
#define C_TXT_SUB   RGBA(154, 162, 178, 255)
#define C_TXT_DIM   RGBA( 96, 104, 120, 255)
#define C_GREEN     RGBA( 92, 184, 134, 255)
#define C_RED       RGBA(202,  86,  82, 255)
#define C_BLUE      RGBA( 94, 146, 206, 255)
#define C_AMBER     RGBA(212, 174, 102, 255)
#define C_MAG       RGBA(192, 106, 164, 255)
#define C_ORANGE    RGBA(208, 134,  84, 255)

/* Luminous Refined Studio Accents (Brighter ~18% for crisp outdoor GX9 LCD clarity!) */
static const u32 g_theme_colors[UI_THEME_COUNT] = {
    RGBA(242, 200, 114, 255), /* 0: 松下金 Luminous Champagne Gold */
    RGBA(232,  98,  92, 255), /* 1: 徕卡红 Crisp Leica Crimson */
    RGBA( 98, 204, 214, 255), /* 2: 极光青 Luminous Aurora Cyan */
    RGBA(238, 242, 248, 255), /* 3: 纯白极简 Pure Studio White */
    RGBA(108, 206, 148, 255), /* 4: 富士绿 Fresh Fuji Emerald */
    RGBA(242, 156,  92, 255), /* 5: 柯达橙 Vibrant Kodak Amber */
    RGBA(116, 172, 242, 255), /* 6: 哈苏蓝 Bright Hasselblad Cobalt */
    RGBA(234, 152, 188, 255), /* 7: 樱花粉 Luminous Sakura Rose */
};

static inline int ui_is_en(const gx9_ui_state_t *st)
{
    return (st && st->prefs.lang == UI_LANG_EN) ? 1 : 0;
}
#define L(st, cn, en) (ui_is_en(st) ? (en) : (cn))

static const char * const g_theme_names_cn[UI_THEME_COUNT] = {
    "松下金", "徕卡红", "极光青", "纯白极简",
    "富士绿", "柯达橙", "哈苏蓝", "樱花粉"
};
static const char * const g_theme_names_en[UI_THEME_COUNT] = {
    "Gold", "Crimson", "Teal", "Silver",
    "Sage", "Ochre", "Indigo", "Rose"
};
static const char * const g_nav_names_cn[UI_NAV_COUNT] = { "完整", "精简", "隐藏" };
static const char * const g_nav_names_en[UI_NAV_COUNT] = { "Full", "Mini", "Hide" };
static const char * const g_assist_names_cn[ASSIST_COUNT] = { "关闭", "伪色测光", "过曝警告", "夜间红屏" };
static const char * const g_assist_names_en[ASSIST_COUNT] = { "Off", "False Color", "Clipping", "Night Red" };
static const char * const g_grain_cn[GX9_GRAIN_COUNT] = { "关闭", "细 · 弱", "细 · 中", "细 · 强", "粗 · 弱", "粗 · 中", "粗 · 强" };
static const char * const g_grain_en[GX9_GRAIN_COUNT] = { "Off", "Fine Lo", "Fine Mid", "Fine Hi", "Coarse Lo", "Coarse Mid", "Coarse Hi" };
static const char * const g_tone_cn[GX9_TONE_PRESET_COUNT] = { "原厂", "电影 S", "深沉", "哑光", "黑白", "暗影", "鲜艳", "V-Log" };
static const char * const g_tone_en[GX9_TONE_PRESET_COUNT] = { "Stock", "Film S", "Deep", "Matte", "Mono", "Shadow", "Vivid", "V-Log" };
static const char * const g_wm_style_cn[WM_STYLE_COUNT] = { "极简白框", "居中白框", "暗黑极简", "极简角标", "复古日期","新年","圣诞","Lumix叠加" };
static const char * const g_wm_style_en[WM_STYLE_COUNT] = { "Slim White", "Center Frame", "Dark Frame", "Corner", "Film Date","New Year","Christmas","Lumix Overlay" };
static const char * const g_wm_pos_cn[WM_POS_COUNT] = { "右下角", "左下角", "底部居中" };
static const char * const g_wm_pos_en[WM_POS_COUNT] = { "Bottom R", "Bottom L", "Center" };
static const char * const g_wm_content_cn[WM_CONTENT_COUNT] = { "机身 + 胶卷", "仅 GX9", "NOVA + 胶卷", "仅胶卷" };
static const char * const g_wm_content_en[WM_CONTENT_COUNT] = { "GX9 + Film", "GX9 Only", "NOVA + Film", "Film Only" };
static const char * const g_wm_size_cn[WM_SIZE_COUNT] = { "小", "中", "大" };
static const char * const g_wm_size_en[WM_SIZE_COUNT] = { "S", "M", "L" };

/* ---- 1. Resident NOVAUI.BIN v4 Asset Pack (13 Canisters + 4-bit AA CJK + Futura WM + M43 Crest) ---- */
typedef struct {
    const u8 *blob;
    u32       len;
    const u8 *font_ptr[3];
    const u8 *font_wm_ptr;
    const u8 *m43_ptr;
    const u8 *badge_ptr;
    const u8 *home_icon_ptr[3];
    const u8 *can_ptr[NOVAUI_CAN_COUNT];
    u32       can_count;
    int       ready;
} nvui_pack_t;

static nvui_pack_t g_pack;

static inline u16 rd16(const u8 *p) { return (u16)p[0] | ((u16)p[1] << 8); }
static inline u32 rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

int gx9_ui_init_assets(const u8 *blob, u32 len)
{
    g_pack.ready       = 0;
    g_pack.font_wm_ptr = (const u8 *)0;
    g_pack.m43_ptr     = (const u8 *)0;
    if (!blob || len < 100u) return 0;
    if (rd32(blob + 0u) != NOVAUI_MAGIC) return 0;
    u32 ver = rd32(blob + 4u);
    if (ver != NOVAUI_VER && ver != 3u) return 0;
    u32 total = rd32(blob + 8u);
    if (total > len || total < 100u) return 0;

    g_pack.blob = blob;
    g_pack.len  = len;
    for (u32 i = 0u; i < 3u; i++) {
        u32 off = rd32(blob + 12u + i * 4u);
        if (off >= len) return 0;
        g_pack.font_ptr[i] = blob + off;
    }
    u32 boff = rd32(blob + 24u);
    if (boff >= len) return 0;
    g_pack.badge_ptr = blob + boff;
    for (u32 i = 0u; i < 3u; i++) {
        u32 off = rd32(blob + 28u + i * 4u);
        if (off >= len) return 0;
        g_pack.home_icon_ptr[i] = blob + off;
    }
    u32 cc = rd32(blob + 40u);
    if (cc == 0u || cc > NOVAUI_CAN_COUNT) return 0;
    g_pack.can_count = cc;
    for (u32 i = 0u; i < cc; i++) {
        u32 off = rd32(blob + 44u + i * 4u);
        if (off >= len) return 0;
        g_pack.can_ptr[i] = blob + off;
    }
    for (u32 i = cc; i < NOVAUI_CAN_COUNT; i++) g_pack.can_ptr[i] = g_pack.can_ptr[0];

    if (ver >= 4u && len >= 108u) {
        u32 wm_off  = rd32(blob + 100u);
        u32 m43_off = rd32(blob + 104u);
        if (wm_off  > 0u && wm_off  < len) g_pack.font_wm_ptr = blob + wm_off;
        if (m43_off > 0u && m43_off < len) g_pack.m43_ptr     = blob + m43_off;
    }
    g_pack.ready = 1;
    return 1;
}

const u8 *gx9_ui_get_font_v2(u32 font_idx)
{
    if (!g_pack.ready || font_idx >= 3u) return (const u8 *)0;
    return g_pack.font_ptr[font_idx];
}

const u8 *gx9_ui_get_font_wm(void)
{
    if (!g_pack.ready) return (const u8 *)0;
    return g_pack.font_wm_ptr ? g_pack.font_wm_ptr : g_pack.font_ptr[2];
}

const u8 *gx9_ui_get_m43_mask(void)
{
    return (g_pack.ready && g_pack.m43_ptr) ? g_pack.m43_ptr : (const u8 *)0;
}

/* ---- 2. String & Localization Helpers ---- */
static int ci_contains(const char *hay, const char *needle)
{
    if (!hay || !needle || !*needle) return 0;
    for (const char *h = hay; *h; h++) {
        const char *a = h, *b = needle;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
            if (ca != cb) break;
            a++; b++;
        }
        if (!*b) return 1;
    }
    return 0;
}

static char *append_str(char *dst, const char *src, char *end)
{
    if (!src) return dst;
    while (*src && dst < end) *dst++ = *src++;
    return dst;
}

static char *append_int(char *dst, int v, int force_sign, char *end)
{
    if (dst >= end) return dst;
    if (v < 0) { *dst++ = '-'; v = -v; }
    else if (force_sign && v > 0) *dst++ = '+';
    char tmp[12]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < 10) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0 && dst < end) *dst++ = tmp[--n];
    return dst;
}

static void fmt_ev(char *out, int ev_step)
{
    char *p = out, *end = out + 14;
    if (ev_step == 0) { p = append_str(p, "0.0 EV", end); *p = '\0'; return; }
    int neg = (ev_step < 0);
    int a = neg ? -ev_step : ev_step;
    int tenths = a * 2;
    *p++ = neg ? '-' : '+';
    p = append_int(p, tenths / 10, 0, end);
    if (p < end) *p++ = '.';
    p = append_int(p, tenths % 10, 0, end);
    p = append_str(p, " EV", end);
    *p = '\0';
}

/* Exact 13-canister matching (Nano Banana 3 bespoke 35mm rolls):
 *   0=CHROME, 1=C-NEG, 2=ETERNA, 3=VELVIA, 4=PROVIA, 5=400H,
 *   6=PORTRA 400, 7=GOLD, 8=EKTAR, 9=800T, 10=B&W, 11=INSTANT, 12=3D LUT */
u32 gx9_ui_pick_canister(const char *cat_name, const char *film_name, int is_custom_cube)
{
    if (is_custom_cube) return 12u;
    if (ci_contains(cat_name, "CUSTOM") || ci_contains(cat_name, "CUBE") ||
        ci_contains(film_name, "CUBE")  || ci_contains(film_name, "V-LOG") ||
        ci_contains(film_name, "709"))  return 12u;

    /* 10: B&W Silver Monochrome (check before Instant so FP-3000B gets B&W!) */
    if (ci_contains(cat_name, "BLACK")  || ci_contains(cat_name, "B&W") ||
        ci_contains(film_name, "ACROS") || ci_contains(film_name, "TRI-X") ||
        ci_contains(film_name, "HP5")   || ci_contains(film_name, "T-MAX") ||
        ci_contains(film_name, "DELTA") || ci_contains(film_name, "NEOPAN") ||
        ci_contains(film_name, "3000B") || ci_contains(film_name, "MONO") ||
        ci_contains(film_name, "ILFORD")) return 10u;

    /* 11: Instant Rainbow Ivory */
    if (ci_contains(cat_name, "INSTANT") || ci_contains(film_name, "POLAROID") ||
        ci_contains(film_name, "FP-100")) return 11u;

    /* Fujifilm & Slide exact matches (0..5) */
    if (ci_contains(film_name, "CHROME"))   return 0u; /* CHROME */
    if (ci_contains(film_name, "CLASSIC NEG") || ci_contains(film_name, "SUPERIA")) return 1u; /* C-NEG */
    if (ci_contains(film_name, "ETERNA") || ci_contains(film_name, "3513") ||
        ci_contains(film_name, "BLEACH") || ci_contains(film_name, "COOL MATTE")) return 2u; /* ETERNA */
    if (ci_contains(film_name, "VELVIA") || ci_contains(film_name, "AEROCHROME")) return 3u; /* VELVIA */
    if (ci_contains(film_name, "PROVIA") || ci_contains(film_name, "ASTIA") ||
        ci_contains(film_name, "E100GX") || ci_contains(film_name, "PRECISA")) return 4u; /* PROVIA */
    if (ci_contains(film_name, "400H")   || ci_contains(film_name, "REALA") ||
        ci_contains(film_name, "PRONEG")) return 5u; /* 400H */

    /* Kodak / Cinema exact matches (6..9) */
    if (ci_contains(film_name, "PORTRA") || ci_contains(film_name, "WARM FILM")) return 6u; /* PORTRA 400 */
    if (ci_contains(film_name, "GOLD")   || ci_contains(film_name, "ULTRAMAX") ||
        ci_contains(film_name, "VISTA")  || ci_contains(film_name, "AGFA ULTRA") ||
        ci_contains(film_name, "COLORPLUS")) return 7u; /* GOLD */
    if (ci_contains(film_name, "EKTAR")  || ci_contains(film_name, "KODACHROME") ||
        ci_contains(film_name, "2383")   || ci_contains(film_name, "2393") ||
        ci_contains(film_name, "E100VS") || ci_contains(film_name, "REDSCALE")) return 8u; /* EKTAR */
    if (ci_contains(film_name, "800T")   || ci_contains(film_name, "50D") ||
        ci_contains(film_name, "VISION") || ci_contains(film_name, "500T") ||
        ci_contains(film_name, "TEAL")   || ci_contains(film_name, "DAY FOR NIGHT") ||
        ci_contains(film_name, "CINE"))  return 9u; /* 800T */

    /* Category fallbacks */
    if (ci_contains(cat_name, "FUJI"))   return 0u;
    if (ci_contains(cat_name, "PRINT") || ci_contains(cat_name, "CINE")) return 9u;
    if (ci_contains(cat_name, "SLIDE"))  return 4u;
    if (ci_contains(cat_name, "NEG"))    return 6u;
    return 12u;
}

const char *gx9_ui_cat_name(const char *raw_cat, int is_en)
{
    if (!raw_cat) return is_en ? "Films" : "胶卷库";
    if (ci_contains(raw_cat, "FAV"))      return is_en ? "★ Favorites" : "★ 收藏";
    if (ci_contains(raw_cat, "CUSTOM") || ci_contains(raw_cat, "MYLUT")) return is_en ? "My LUTs" : "我的 LUT";
    if (ci_contains(raw_cat, "FUJI"))     return is_en ? "Fuji X"      : "富士胶片";
    if (ci_contains(raw_cat, "NEG"))      return is_en ? "Color Neg"   : "彩色负片";
    if (ci_contains(raw_cat, "PRINT") || ci_contains(raw_cat, "CINE")) return is_en ? "Cinema" : "电影胶片";
    if (ci_contains(raw_cat, "SLIDE"))    return is_en ? "Slide Film"  : "彩色反转";
    if (ci_contains(raw_cat, "BLACK"))    return is_en ? "B&W Film"    : "黑白胶片";
    if (ci_contains(raw_cat, "INSTANT"))  return is_en ? "Instant"     : "拍立得";
    if (ci_contains(raw_cat, "NOVA") || ci_contains(raw_cat, "RECIPE")) return is_en ? "Creative" : "创意风格";
    return is_en ? "Films" : "胶卷库";
}

const char *gx9_ui_cat_cn(const char *raw_cat)
{
    return gx9_ui_cat_name(raw_cat, 0);
}

const char *gx9_ui_film_desc(const char *cat_name, const char *film_name, int is_custom_cube, int is_en)
{
    if (is_en) {
        if (is_custom_cube)
            return "Custom .cube 3D LUT from SD card. Supports strength mix & grading.";
        if (ci_contains(film_name, "PORTRA"))
            return "Warm natural skin tones, gentle highlight roll-off for portraits.";
        if (ci_contains(film_name, "GOLD"))
            return "Golden sunlit warmth and nostalgic highlights for everyday travel.";
        if (ci_contains(film_name, "EKTAR"))
            return "Rich saturation and crisp contrast with deep reds and blues.";
        if (ci_contains(film_name, "ULTRAMAX") || ci_contains(film_name, "COLORPLUS"))
            return "Classic warm consumer negative look with balanced contrast.";
        if (ci_contains(film_name, "CHROME"))
            return "Muted calm tones, firm shadows & slate skies for documentary.";
        if (ci_contains(film_name, "CLASSIC NEG") || ci_contains(film_name, "SUPERIA"))
            return "Distinct cyan-green shadows and warm vintage highlights.";
        if (ci_contains(film_name, "VELVIA"))
            return "High-contrast vivid slide color built for landscapes.";
        if (ci_contains(film_name, "PROVIA") || ci_contains(film_name, "ASTIA"))
            return "Faithful smooth color rendition with clean skin tones.";
        if (ci_contains(film_name, "ETERNA") || ci_contains(film_name, "VISION") || ci_contains(film_name, "2383"))
            return "Soft cinema tone curve with subdued saturation and wide latitude.";
        if (ci_contains(film_name, "800T") || ci_contains(film_name, "500T") || ci_contains(film_name, "CINE"))
            return "Tungsten-balanced cool shadows with glowing neon highlights.";
        if (ci_contains(film_name, "ACROS") || ci_contains(film_name, "TRI-X") || ci_contains(film_name, "HP5") ||
            ci_contains(cat_name, "BLACK"))
            return "Deep blacks and nuanced silver-halide tonal gradation.";
        if (ci_contains(cat_name, "SLIDE"))
            return "Crisp positive reversal tones with clean color separation.";
        if (ci_contains(cat_name, "INSTANT"))
            return "Soft retro instant-film palette with creamy highlights.";
        if (ci_contains(cat_name, "RECIPE") || ci_contains(cat_name, "NOVA"))
            return "Curated NOVA look tuned for LUMIX Venus Engine color.";
        return "Curated 3D LUT film simulation with live grading & direct output.";
    }
    if (is_custom_cube)
        return "自定义 3D LUT (.cube)，支持浓度混合与专业调色。";
    if (ci_contains(film_name, "PORTRA"))
        return "柔和暖调肤色与宽广动态范围，高光顺滑自然，人像与纪实首选。";
    if (ci_contains(film_name, "GOLD"))
        return "阳光金暖色调搭配复古微暖高光，扫街与晴日旅行极具氛围。";
    if (ci_contains(film_name, "EKTAR"))
        return "高饱和浓郁色彩与精细反差，红蓝通透，适合风光与建筑。";
    if (ci_contains(film_name, "ULTRAMAX") || ci_contains(film_name, "COLORPLUS"))
        return "经典民用暖黄胶片质感，自然反差，充满生活复古气息。";
    if (ci_contains(film_name, "CHROME"))
        return "低饱和沉稳色彩配硬朗暗部，青灰天空极富经典街头纪实感。";
    if (ci_contains(film_name, "CLASSIC NEG") || ci_contains(film_name, "SUPERIA"))
        return "鲜明青绿阴影与红棕高光对比，浓郁富士复古负片风格。";
    if (ci_contains(film_name, "VELVIA"))
        return "高反差艳丽反转片色彩，深邃蓝绿与饱和红橙，风光利器。";
    if (ci_contains(film_name, "PROVIA") || ci_contains(film_name, "ASTIA"))
        return "色彩准确柔和且过渡细腻，通透肤色与立体感兼备。";
    if (ci_contains(film_name, "ETERNA") || ci_contains(film_name, "VISION") || ci_contains(film_name, "2383"))
        return "柔和电影院线影调与低饱和宽容度，高光柔顺电影直出。";
    if (ci_contains(film_name, "800T") || ci_contains(film_name, "500T") || ci_contains(film_name, "CINE"))
        return "钨丝灯平衡冷青暗部配霓虹暖光，夜景街头氛围拉满。";
    if (ci_contains(film_name, "ACROS") || ci_contains(film_name, "TRI-X") || ci_contains(film_name, "HP5") ||
        ci_contains(cat_name, "BLACK"))
        return "深邃黑位与丰富银盐灰阶层次，质感锐利沉稳。";
    if (ci_contains(cat_name, "SLIDE"))
        return "正片反转质感，色彩鲜明干净、暗部扎实。";
    if (ci_contains(cat_name, "INSTANT"))
        return "柔和淡雅一次成像复古色调，微青暗部与奶油高光。";
    if (ci_contains(cat_name, "EXPOSURE"))
        return "专业拍摄辅助色彩映射，辅助精确判断曝光分布。";
    if (ci_contains(cat_name, "RECIPE") || ci_contains(cat_name, "NOVA"))
        return "NOVA 精选风格配方，针对松下色彩科学调校。";
    return "精选复古胶片 3D LUT 色彩风格，支持实时取景与直出微调。";
}

const char *gx9_ui_film_desc_cn(const char *cat_name, const char *film_name, int is_custom_cube)
{
    return gx9_ui_film_desc(cat_name, film_name, is_custom_cube, 0);
}

/* ---- 3. Clipped Arbitrary-Rect Canvas Primitives ---- */
typedef struct {
    u32 *buf;
    int  rx, ry, rw, rh;
    int  y_slide;
    u32  accent;
} cv_t;

static inline u32 blend_rgba(u32 dst, u32 src, u32 a)
{
    if (a == 0u) return dst;
    if (a >= 255u) return src | 0xffu;
    u32 inv = 255u - a;
    u32 r = (((src >> 24) & 0xffu) * a + ((dst >> 24) & 0xffu) * inv + 127u) / 255u;
    u32 g = (((src >> 16) & 0xffu) * a + ((dst >> 16) & 0xffu) * inv + 127u) / 255u;
    u32 b = (((src >>  8) & 0xffu) * a + ((dst >>  8) & 0xffu) * inv + 127u) / 255u;
    return (r << 24) | (g << 16) | (b << 8) | 0xffu;
}

static inline void put_px(cv_t *cv, int sx, int sy, u32 col)
{
    sy += cv->y_slide;
    int lx = sx - cv->rx, ly = sy - cv->ry;
    if (lx < 0 || ly < 0 || lx >= cv->rw || ly >= cv->rh) return;
    u32 a = col & 0xffu;
    u32 *p = &cv->buf[ly * cv->rw + lx];
    if (a == 255u) *p = col;
    else if (a > 0u) *p = blend_rgba(*p, col, a);
}

static void fill_rect(cv_t *cv, int x, int y, int w, int h, u32 col)
{
    int sy0 = y + cv->y_slide, sy1 = sy0 + h;
    int sx0 = x, sx1 = x + w;
    if (sy0 < cv->ry) sy0 = cv->ry;
    if (sy1 > cv->ry + cv->rh) sy1 = cv->ry + cv->rh;
    if (sx0 < cv->rx) sx0 = cv->rx;
    if (sx1 > cv->rx + cv->rw) sx1 = cv->rx + cv->rw;
    if (sy0 >= sy1 || sx0 >= sx1) return;

    u32 a = col & 0xffu;
    for (int py = sy0; py < sy1; py++) {
        u32 *row = cv->buf + (py - cv->ry) * cv->rw;
        if (a == 255u) {
            for (int px = sx0; px < sx1; px++) row[px - cv->rx] = col;
        } else {
            for (int px = sx0; px < sx1; px++) {
                row[px - cv->rx] = blend_rgba(row[px - cv->rx], col, a);
            }
        }
    }
}

static void punch_transparent_rrect(cv_t *cv, int x, int y, int w, int h, int r)
{
    int sy0 = y + cv->y_slide, sy1 = sy0 + h;
    int cy0 = (sy0 < cv->ry) ? cv->ry : sy0;
    int cy1 = (sy1 > cv->ry + cv->rh) ? (cv->ry + cv->rh) : sy1;
    if (cy0 >= cy1) return;

    for (int py = cy0; py < cy1; py++) {
        int dy = py - sy0;
        int inset = 0;
        if (dy < r) {
            int k = r - 1 - dy;
            int d2 = r * r - k * k;
            int rt = 0; while ((rt + 1) * (rt + 1) <= d2) rt++;
            inset = r - rt;
        } else if (dy >= h - r) {
            int k = dy - (h - r);
            int d2 = r * r - k * k;
            int rt = 0; while ((rt + 1) * (rt + 1) <= d2) rt++;
            inset = r - rt;
        }
        int sx0 = x + inset, sx1 = x + w - inset;
        if (sx0 < cv->rx) sx0 = cv->rx;
        if (sx1 > cv->rx + cv->rw) sx1 = cv->rx + cv->rw;
        if (sx0 >= sx1) continue;
        u32 *row = cv->buf + (py - cv->ry) * cv->rw;
        for (int px = sx0; px < sx1; px++) row[px - cv->rx] = 0u;
    }
}

/* Render a 4-bit smooth anti-aliased alpha mask (such as M43 crest) scaled cleanly onto UI canvas */
static void blit_alpha_mask4_scaled(cv_t *cv, const u8 *mask, int x0, int y0, int dw, int dh, u32 col)
{
    if (!mask || dw <= 0 || dh <= 0) return;
    int mw = (int)rd16(mask + 0u), mh = (int)rd16(mask + 2u);
    if (mw < 8 || mh < 8) return;
    int rb = (mw + 1) >> 1;
    const u8 *data = mask + 8u;
    int sy0 = y0 + cv->y_slide;
    int py0 = (sy0 < cv->ry) ? cv->ry : sy0;
    int py1 = (sy0 + dh > cv->ry + cv->rh) ? (cv->ry + cv->rh) : (sy0 + dh);
    for (int py = py0; py < py1; py++) {
        int my = ((py - sy0) * mh) / dh;
        if (my < 0) my = 0; else if (my >= mh) my = mh - 1;
        u32 *row = cv->buf + (py - cv->ry) * cv->rw;
        for (int dx = 0; dx < dw; dx++) {
            int px = x0 + dx;
            if (px < cv->rx || px >= cv->rx + cv->rw) continue;
            int mx = (dx * mw) / dw;
            if (mx >= mw) mx = mw - 1;
            u8 b = data[my * rb + (mx >> 1)];
            u32 q = ((mx & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u);
            if (q == 0u) continue;
            u32 a = q * 17u;
            row[px - cv->rx] = blend_rgba(row[px - cv->rx], col, a);
        }
    }
}

static void fill_rrect(cv_t *cv, int x, int y, int w, int h, int r, u32 col)
{
    if (r <= 0 || w <= 0 || h <= 0) { fill_rect(cv, x, y, w, h, col); return; }
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    int sy0 = y + cv->y_slide, sy1 = sy0 + h;
    int cy0 = (sy0 < cv->ry) ? cv->ry : sy0;
    int cy1 = (sy1 > cv->ry + cv->rh) ? (cv->ry + cv->rh) : sy1;
    if (cy0 >= cy1) return;

    u32 a = col & 0xffu;
    for (int py = cy0; py < cy1; py++) {
        int dy = py - sy0;
        int inset = 0;
        if (dy < r) {
            int k = r - 1 - dy;
            int d2 = r * r - k * k;
            int rt = 0; while ((rt + 1) * (rt + 1) <= d2) rt++;
            inset = r - rt;
        } else if (dy >= h - r) {
            int k = dy - (h - r);
            int d2 = r * r - k * k;
            int rt = 0; while ((rt + 1) * (rt + 1) <= d2) rt++;
            inset = r - rt;
        }
        int sx0 = x + inset, sx1 = x + w - inset;
        if (sx0 < cv->rx) sx0 = cv->rx;
        if (sx1 > cv->rx + cv->rw) sx1 = cv->rx + cv->rw;
        if (sx0 >= sx1) continue;
        u32 *row = cv->buf + (py - cv->ry) * cv->rw;
        if (a == 255u) {
            for (int px = sx0; px < sx1; px++) row[px - cv->rx] = col;
        } else {
            for (int px = sx0; px < sx1; px++) row[px - cv->rx] = blend_rgba(row[px - cv->rx], col, a);
        }
    }
}

static void stroke_rrect(cv_t *cv, int x, int y, int w, int h, int r, int thick, u32 col)
{
    if (thick < 1) thick = 1;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) {
        fill_rect(cv, x, y, w, thick, col);
        fill_rect(cv, x, y + h - thick, w, thick, col);
        fill_rect(cv, x, y, thick, h, col);
        fill_rect(cv, x + w - thick, y, thick, h, col);
        return;
    }
    fill_rect(cv, x + r, y, w - 2 * r, thick, col);
    fill_rect(cv, x + r, y + h - thick, w - 2 * r, thick, col);
    fill_rect(cv, x, y + r, thick, h - 2 * r, col);
    fill_rect(cv, x + w - thick, y + r, thick, h - 2 * r, col);

    int r_out2 = r * r;
    int r_in   = (r > thick) ? (r - thick) : 0;
    int r_in2  = r_in * r_in;
    for (int dy = 0; dy < r; dy++) {
        int cy = r - 1 - dy;
        for (int dx = 0; dx < r; dx++) {
            int cx = r - 1 - dx;
            int d2 = cx * cx + cy * cy;
            if (d2 <= r_out2 && d2 >= r_in2) {
                put_px(cv, x + dx,         y + dy,         col);
                put_px(cv, x + w - 1 - dx, y + dy,         col);
                put_px(cv, x + dx,         y + h - 1 - dy, col);
                put_px(cv, x + w - 1 - dx, y + h - 1 - dy, col);
            }
        }
    }
}

static void fill_circle(cv_t *cv, int cx, int cy, int rad, u32 col)
{
    int r2 = rad * rad;
    for (int dy = -rad; dy <= rad; dy++) {
        int py = cy + dy + cv->y_slide;
        if (py < cv->ry || py >= cv->ry + cv->rh) continue;
        for (int dx = -rad; dx <= rad; dx++) {
            if (dx * dx + dy * dy <= r2) put_px(cv, cx + dx, cy + dy, col);
        }
    }
}

static void stroke_circle(cv_t *cv, int cx, int cy, int rad, u32 col)
{
    int x = rad, y = 0, err = 1 - rad;
    while (x >= y) {
        put_px(cv, cx + x, cy + y, col); put_px(cv, cx + y, cy + x, col);
        put_px(cv, cx - y, cy + x, col); put_px(cv, cx - x, cy + y, col);
        put_px(cv, cx - x, cy - y, col); put_px(cv, cx - y, cy - x, col);
        put_px(cv, cx + y, cy - x, col); put_px(cv, cx + x, cy - y, col);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

static void draw_line(cv_t *cv, int x0, int y0, int x1, int y1, int thick, u32 col)
{
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int dy = (y1 > y0) ? (y1 - y0) : (y0 - y1);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        if (thick <= 1) put_px(cv, x0, y0, col);
        else fill_rect(cv, x0 - (thick >> 1), y0 - (thick >> 1), thick, thick, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

/* ---- 4. UTF-8 Anti-Aliased Font Engine ---- */
static u16 utf8_next(const char **pp)
{
    const u8 *p = (const u8 *)(*pp);
    u8 c = *p++;
    if (c == 0u) { *pp = (const char *)(p - 1); return 0u; }
    if (c < 0x80u) { *pp = (const char *)p; return (u16)c; }
    if ((c & 0xe0u) == 0xc0u && p[0]) {
        u16 cp = (u16)(((c & 0x1fu) << 6) | (p[0] & 0x3fu));
        *pp = (const char *)(p + 1);
        return cp;
    }
    if ((c & 0xf0u) == 0xe0u && p[0] && p[1]) {
        u16 cp = (u16)(((c & 0x0fu) << 12) | ((p[0] & 0x3fu) << 6) | (p[1] & 0x3fu));
        *pp = (const char *)(p + 2);
        return cp;
    }
    if ((c & 0xf8u) == 0xf0u && p[0] && p[1] && p[2]) { *pp = (const char *)(p + 3); return '?'; }
    *pp = (const char *)p;
    return '?';
}

typedef struct {
    u32 off;
    u16 cp;
    i8  bx, by;
    u8  w, h, adv, flags;
    const u8 *blob;
    u16 line_h;
} ui_glyph_t;

static int find_glyph_in_font(u32 fidx, u16 cp, ui_glyph_t *out)
{
    if (!g_pack.ready || fidx >= 3u) return 0;
    const u8 *fb = g_pack.font_ptr[fidx];
    u16 lh  = rd16(fb + 0u);
    u16 cnt = rd16(fb + 4u);
    if (cnt == 0u) return 0;
    const u8 *tbl = fb + 8u;
    int lo = 0, hi = (int)cnt - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const u8 *e = tbl + (u32)mid * 12u;
        u16 mcp = rd16(e + 4u);
        if (mcp == cp) {
            out->off    = rd32(e + 0u);
            out->cp     = mcp;
            out->bx     = (i8)e[6];
            out->by     = (i8)e[7];
            out->w      = e[8];
            out->h      = e[9];
            out->adv    = e[10];
            out->flags  = e[11];
            out->blob   = tbl + (u32)cnt * 12u;
            out->line_h = lh;
            return 1;
        }
        if (mcp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

static int find_glyph_fallback(u32 fidx, u16 cp, ui_glyph_t *out, int *y_adj)
{
    *y_adj = 0;
    if (fidx >= 3u) fidx = 2u;
    if (find_glyph_in_font(fidx, cp, out)) return 1;
    u16 want_lh = g_pack.ready ? rd16(g_pack.font_ptr[fidx]) : 19u;
    static const u8 order[3][2] = { { 1, 2 }, { 0, 2 }, { 1, 0 } };
    for (u32 k = 0u; k < 2u; k++) {
        u32 fb_i = order[fidx][k];
        if (find_glyph_in_font(fb_i, cp, out)) {
            *y_adj = ((int)want_lh - (int)out->line_h) / 2;
            return 1;
        }
    }
    return 0;
}

static u32 glyph_sample_a255(const ui_glyph_t *g, int gx, int gy)
{
    if (gx < 0 || gy < 0 || gx >= (int)g->w || gy >= (int)g->h) return 0u;
    const u8 *data = g->blob + g->off;
    if (g->flags & 1u) {
        u32 rb = ((u32)g->w + 1u) >> 1;
        u8 b = data[(u32)gy * rb + ((u32)gx >> 1)];
        u32 q = ((gx & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u);
        return q * 17u;
    } else {
        static const u8 lut2[4] = { 0u, 96u, 188u, 255u };
        u32 rb = ((u32)g->w + 3u) >> 2;
        u8 b = data[(u32)gy * rb + ((u32)gx >> 2)];
        u32 sh = 6u - ((u32)(gx & 3) << 1);
        return lut2[(b >> sh) & 3u];
    }
}

static void ui_font_scale(u32 fidx, int *num, int *den, int *inv_q8)
{
    int single_f = (g_pack.ready && g_pack.font_ptr[0] == g_pack.font_ptr[2]);
    if (fidx >= 3u) { *num = 6; *den = 5; *inv_q8 = 213; return; }
    if (single_f) {
        if (fidx == 0u) { *num = 17; *den = 25; *inv_q8 = 376; return; }
        if (fidx == 1u) { *num = 21; *den = 25; *inv_q8 = 305; return; }
    }
    *num = 1; *den = 1; *inv_q8 = 256;
}

static int measure_text(u32 fidx, const char *s)
{
    if (!s || !*s) return 0;
    u32 base_f = (fidx >= 3u) ? 2u : fidx;
    if (!g_pack.ready) {
        int n = 0; while (*s) { utf8_next(&s); n++; }
        return n * 6 * ((base_f == 2u) ? 3 : 2);
    }
    int num, den, inv_q8;
    ui_font_scale(fidx, &num, &den, &inv_q8);
    int w = 0;
    const char *p = s;
    while (*p) {
        u16 cp = utf8_next(&p);
        ui_glyph_t g; int ya = 0;
        int adv = 16;
        if (find_glyph_fallback(base_f, cp, &g, &ya)) adv = (int)g.adv;
        else adv = (cp > 0x7fu) ? 16 : 8;
        w += (num == den) ? adv : ((adv * num + (den >> 1)) / den);
    }
    return w;
}

static int draw_text_clip(cv_t *cv, u32 fidx, int x, int y, int max_w, const char *s, u32 col)
{
    if (!s || !*s) return 0;
    u32 base_f = (fidx >= 3u) ? 2u : fidx;
    if (!g_pack.ready) {
        int sc = (base_f == 2u) ? 3 : 2;
        int cx = x;
        const char *p = s;
        while (*p) {
            u16 cp = utf8_next(&p);
            if (max_w > 0 && cx - x + 6 * sc > max_w) break;
            if (cp >= 0x20u && cp <= 0x5fu) {
                const u8 *gl = gx9_font5x7[cp - 0x20u];
                for (int c = 0; c < 5; c++)
                    for (int r = 0; r < 7; r++)
                        if (gl[c] & (1u << r)) fill_rect(cv, cx + c * sc, y + r * sc, sc, sc, col);
            }
            cx += 6 * sc;
        }
        return cx - x;
    }

    int num, den, inv_q8;
    ui_font_scale(fidx, &num, &den, &inv_q8);
    int scaled = (num != den);
    u16 lh = rd16(g_pack.font_ptr[base_f]);
    int eff_lh = scaled ? (((int)lh * num + (den >> 1)) / den) : (int)lh;
    int sy_top = y + cv->y_slide;
    if (sy_top + eff_lh + 6 <= cv->ry || sy_top - 6 >= cv->ry + cv->rh) {
        return measure_text(fidx, s);
    }

    u32 base_a = col & 0xffu;
    int cx = x;
    const char *p = s;
    while (*p) {
        u16 cp = utf8_next(&p);
        ui_glyph_t g; int ya = 0;
        if (!find_glyph_fallback(base_f, cp, &g, &ya)) {
            int fb_adv = (cp > 0x7fu) ? 16 : 8;
            cx += scaled ? ((fb_adv * num + (den >> 1)) / den) : fb_adv;
            continue;
        }
        int adv = scaled ? (((int)g.adv * num + (den >> 1)) / den) : (int)g.adv;
        if (max_w > 0 && cx - x + adv > max_w) break;
        if (g.w > 0u && g.h > 0u) {
            if (scaled) {
                /* Bilinear 4-bit AA resampler from single master 24.5pt F2 font (0.68x / 0.84x / 1.20x)! */
                int gx0 = cx + (((int)g.bx * num) / den);
                int gy0 = y  + ((((int)g.by + ya) * num) / den);
                int dw  = ((int)g.w * num + den - 1) / den;
                int dh  = ((int)g.h * num + den - 1) / den;
                for (int r = 0; r < dh; r++) {
                    int py = gy0 + r + cv->y_slide;
                    if (py < cv->ry || py >= cv->ry + cv->rh) continue;
                    int sy_q8 = r * inv_q8;
                    int sy0 = sy_q8 >> 8;
                    u32 fy  = (u32)(sy_q8 & 255);
                    u32 *dst_row = cv->buf + (py - cv->ry) * cv->rw;
                    for (int c = 0; c < dw; c++) {
                        int px = gx0 + c;
                        if (px < cv->rx || px >= cv->rx + cv->rw) continue;
                        int sx_q8 = c * inv_q8;
                        int sx0 = sx_q8 >> 8;
                        u32 fx  = (u32)(sx_q8 & 255);
                        u32 a00 = glyph_sample_a255(&g, sx0,     sy0);
                        u32 a10 = glyph_sample_a255(&g, sx0 + 1, sy0);
                        u32 a01 = glyph_sample_a255(&g, sx0,     sy0 + 1);
                        u32 a11 = glyph_sample_a255(&g, sx0 + 1, sy0 + 1);
                        u32 top = (a00 * (256u - fx) + a10 * fx) >> 8;
                        u32 bot = (a01 * (256u - fx) + a11 * fx) >> 8;
                        int a_i = (int)((top * (256u - fy) + bot * fy) >> 8);
                        if (a_i < 16) continue;
                        int crisp = (((a_i - 128) * 5) >> 2) + 128;
                        if (crisp <= 8) continue;
                        if (crisp > 255) crisp = 255;
                        u32 a = ((u32)crisp * base_a) / 255u;
                        dst_row[px - cv->rx] = blend_rgba(dst_row[px - cv->rx], col, a);
                    }
                }
            } else if (g.flags & 1u) {
                int gx0 = cx + (int)g.bx;
                int gy0 = y + (int)g.by + ya;
                const u8 *data = g.blob + g.off;
                u32 rb = ((u32)g.w + 1u) >> 1;
                for (int r = 0; r < (int)g.h; r++) {
                    int py = gy0 + r + cv->y_slide;
                    if (py < cv->ry || py >= cv->ry + cv->rh) continue;
                    u32 *dst_row = cv->buf + (py - cv->ry) * cv->rw;
                    const u8 *src_row = data + (u32)r * rb;
                    for (int c = 0; c < (int)g.w; c++) {
                        int px = gx0 + c;
                        if (px < cv->rx || px >= cv->rx + cv->rw) continue;
                        u8 b = src_row[c >> 1];
                        u32 q = ((c & 1) == 0) ? ((u32)b >> 4) : ((u32)b & 15u);
                        if (!q) continue;
                        u32 a = (q * 17u * base_a) / 255u;
                        dst_row[px - cv->rx] = blend_rgba(dst_row[px - cv->rx], col, a);
                    }
                }
            } else {
                static const u8 lut2[4] = { 0u, 96u, 188u, 255u };
                int gx0 = cx + (int)g.bx;
                int gy0 = y + (int)g.by + ya;
                const u8 *data = g.blob + g.off;
                u32 rb = ((u32)g.w + 3u) >> 2;
                for (int r = 0; r < (int)g.h; r++) {
                    int py = gy0 + r + cv->y_slide;
                    if (py < cv->ry || py >= cv->ry + cv->rh) continue;
                    u32 *dst_row = cv->buf + (py - cv->ry) * cv->rw;
                    const u8 *src_row = data + (u32)r * rb;
                    for (int c = 0; c < (int)g.w; c++) {
                        int px = gx0 + c;
                        if (px < cv->rx || px >= cv->rx + cv->rw) continue;
                        u8 b = src_row[c >> 2];
                        u32 sh = 6u - ((u32)(c & 3) << 1);
                        u32 qa = lut2[(b >> sh) & 3u];
                        if (!qa) continue;
                        u32 a = (qa * base_a) / 255u;
                        dst_row[px - cv->rx] = blend_rgba(dst_row[px - cv->rx], col, a);
                    }
                }
            }
        }
        cx += adv;
    }
    return cx - x;
}

static void draw_text(cv_t *cv, u32 fidx, int x, int y, const char *s, u32 col)
{
    draw_text_clip(cv, fidx, x, y, 0, s, col);
}

static void draw_text_center(cv_t *cv, u32 fidx, int cx, int y, int max_w, const char *s, u32 col)
{
    int tw = measure_text(fidx, s);
    if (max_w > 0 && tw > max_w) tw = max_w;
    draw_text_clip(cv, fidx, cx - tw / 2, y, max_w, s, col);
}

static void draw_text_right(cv_t *cv, u32 fidx, int rx, int y, const char *s, u32 col)
{
    int tw = measure_text(fidx, s);
    draw_text(cv, fidx, rx - tw, y, s, col);
}

static void draw_text_wrap(cv_t *cv, u32 fidx, int x, int y, int max_w, int line_gap, int max_lines, const char *s, u32 col)
{
    if (!s || !*s || max_lines < 1) return;
    if (max_lines > 4) max_lines = 4;
    const char *p = s;
    for (int ln = 0; ln < max_lines && *p; ln++) {
        char line[96];
        int li = 0, lw = 0;
        while (*p) {
            const char *prev = p;
            u16 cp = utf8_next(&p);
            int clen = (int)(p - prev);
            ui_glyph_t g; int ya = 0;
            int adv = 14;
            if (g_pack.ready && find_glyph_fallback(fidx, cp, &g, &ya)) {
                int num, den, inv_q8;
                ui_font_scale(fidx, &num, &den, &inv_q8);
                adv = (num == den) ? (int)g.adv : (((int)g.adv * num + (den >> 1)) / den);
            }
            else if (!g_pack.ready) adv = 12;
            if (lw + adv > max_w || li + clen >= 94) {
                if (ln + 1 < max_lines) p = prev;
                break;
            }
            for (int k = 0; k < clen; k++) line[li++] = prev[k];
            lw += adv;
        }
        line[li] = '\0';
        draw_text(cv, fidx, x, y + ln * line_gap, line, col);
    }
}

static int wrap_lines_measure(u32 fidx, int max_w, int max_lines, const char *s, char out[4][96], int *complete_out)
{
    if (complete_out) *complete_out = 1;
    if (!s || !*s || max_lines < 1) return 0;
    if (max_lines > 4) max_lines = 4;
    const char *p = s;
    int n = 0;
    for (int ln = 0; ln < max_lines && *p; ln++) {
        int li = 0, lw = 0;
        while (*p) {
            const char *prev = p;
            u16 cp = utf8_next(&p);
            int clen = (int)(p - prev);
            ui_glyph_t g; int ya = 0;
            int adv = 14;
            if (g_pack.ready && find_glyph_fallback(fidx, cp, &g, &ya)) {
                int num, den, inv_q8;
                ui_font_scale(fidx, &num, &den, &inv_q8);
                adv = (num == den) ? (int)g.adv : (((int)g.adv * num + (den >> 1)) / den);
            } else if (!g_pack.ready) adv = 12;
            if (lw + adv > max_w || li + clen >= 94) {
                p = prev;
                break;
            }
            for (int k = 0; k < clen; k++) out[ln][li++] = prev[k];
            lw += adv;
        }
        out[ln][li] = '\0';
        n++;
    }
    if (complete_out) *complete_out = (*p == '\0') ? 1 : 0;
    return n;
}

static inline int font_lh(u32 fidx);

static void draw_text_wrap_center_box(cv_t *cv, int cx, int box_y, int box_h, int max_w, const char *s, u32 col)
{
    if (!s || !*s) return;
    char lines[4][96];
    int ok = 0;
    u32 fidx = 2u;
    int line_gap = 34;
    int n = wrap_lines_measure(2u, max_w, 3, s, lines, &ok);
    if (!ok || n == 0) {
        fidx = 1u;
        line_gap = 28;
        n = wrap_lines_measure(1u, max_w, 4, s, lines, &ok);
    }
    if (n <= 0) return;
    int lh = font_lh(fidx);
    int total_h = (n - 1) * line_gap + lh;
    int y0 = box_y + (box_h - total_h) / 2;
    if (y0 < box_y + 4) y0 = box_y + 4;
    for (int ln = 0; ln < n; ln++) {
        draw_text_center(cv, fidx, cx, y0 + ln * line_gap, max_w, lines[ln], col);
    }
}

/* ---- 5. Indexed Sprite Blitters (Color, Pure Grayscale B&W, Theme-Tinted, and Box-Filtered Downscale!) ---- */
static inline u32 to_grayscale_rgba(u32 c)
{
    u32 r = (c >> 24) & 0xffu, g = (c >> 16) & 0xffu, b = (c >> 8) & 0xffu, a = c & 0xffu;
    u32 l = (77u * r + 150u * g + 29u * b) >> 8;
    /* Crisp metallic silver-black monochrome tone for inactive canister */
    l = (l * 212u) >> 8;
    return RGBA(l, l, l, a);
}

static void blit_sprite_v2(cv_t *cv, const u8 *sp, int x, int y, u32 alpha_scale,
                           int tint_amber, u32 theme_col, int grayscale)
{
    if (!sp) return;
    int w = (int)rd16(sp + 0u), h = (int)rd16(sp + 2u);
    u32 n_pal = (u32)rd16(sp + 4u);
    if (w <= 0 || h <= 0 || n_pal == 0u || n_pal > 256u) return;

    int sy0 = y + cv->y_slide;
    if (sy0 + h <= cv->ry || sy0 >= cv->ry + cv->rh) return;
    if (x + w <= cv->rx || x >= cv->rx + cv->rw) return;

    const u8 *pal_raw = sp + 8u;
    const u8 *idx = pal_raw + n_pal * 4u;
    u32 tr = (theme_col >> 24) & 0xffu, tg = (theme_col >> 16) & 0xffu, tb = (theme_col >> 8) & 0xffu;

    int py0 = (sy0 < cv->ry) ? cv->ry : sy0;
    int py1 = (sy0 + h > cv->ry + cv->rh) ? (cv->ry + cv->rh) : (sy0 + h);
    int px0 = (x < cv->rx) ? cv->rx : x;
    int px1 = (x + w > cv->rx + cv->rw) ? (cv->rx + cv->rw) : (x + w);

    for (int py = py0; py < py1; py++) {
        int r = py - sy0;
        u32 *dst_row = cv->buf + (py - cv->ry) * cv->rw;
        const u8 *src_row = idx + r * w;
        for (int px = px0; px < px1; px++) {
            u8 ci = src_row[px - x];
            if (ci == 0u || ci >= n_pal) continue;
            u32 c = rd32(pal_raw + (u32)ci * 4u);
            u32 a = c & 0xffu;
            if (a == 0u) continue;
            if (grayscale) {
                c = to_grayscale_rgba(c);
            } else if (tint_amber) {
                int pr = (int)((c >> 24) & 0xffu), pg = (int)((c >> 16) & 0xffu), pb = (int)((c >> 8) & 0xffu);
                if (pr > pb + 55 && pg > pb + 25) {
                    u32 lum = (u32)pr;
                    u32 nr = (tr * lum) / 254u; if (nr > 255u) nr = 255u;
                    u32 ng = (tg * lum) / 254u; if (ng > 255u) ng = 255u;
                    u32 nb = (tb * lum) / 254u; if (nb > 255u) nb = 255u;
                    c = RGBA(nr, ng, nb, a);
                }
            }
            if (alpha_scale < 255u) a = (a * alpha_scale) / 255u;
            dst_row[px - cv->rx] = blend_rgba(dst_row[px - cv->rx], c, a);
        }
    }
}

/* Smooth 2x2 area-averaged downscale blitter (renders 84x112 canisters cleanly at 48x64 for 5x3 Shelf!) */
static void blit_sprite_scaled_v2(cv_t *cv, const u8 *sp, int x, int y, int dw, int dh,
                                  u32 alpha_scale, int grayscale)
{
    if (!sp || dw <= 0 || dh <= 0) return;
    int sw = (int)rd16(sp + 0u), sh = (int)rd16(sp + 2u);
    u32 n_pal = (u32)rd16(sp + 4u);
    if (sw <= 0 || sh <= 0 || n_pal == 0u || n_pal > 256u) return;

    int sy0 = y + cv->y_slide;
    if (sy0 + dh <= cv->ry || sy0 >= cv->ry + cv->rh) return;
    if (x + dw <= cv->rx || x >= cv->rx + cv->rw) return;

    const u8 *pal_raw = sp + 8u;
    const u8 *idx = pal_raw + n_pal * 4u;

    int py0 = (sy0 < cv->ry) ? cv->ry : sy0;
    int py1 = (sy0 + dh > cv->ry + cv->rh) ? (cv->ry + cv->rh) : (sy0 + dh);
    int px0 = (x < cv->rx) ? cv->rx : x;
    int px1 = (x + dw > cv->rx + cv->rw) ? (cv->rx + cv->rw) : (x + dw);

    for (int py = py0; py < py1; py++) {
        int dy = py - sy0;
        int src_y0 = (dy * sh) / dh;
        int src_y1 = ((dy + 1) * sh - 1) / dh;
        if (src_y1 >= sh) src_y1 = sh - 1;
        u32 *dst_row = cv->buf + (py - cv->ry) * cv->rw;

        for (int px = px0; px < px1; px++) {
            int dx = px - x;
            int src_x0 = (dx * sw) / dw;
            int src_x1 = ((dx + 1) * sw - 1) / dw;
            if (src_x1 >= sw) src_x1 = sw - 1;

            u32 sr = 0u, sg = 0u, sb = 0u, sa = 0u, cnt = 0u;
            for (int sy = src_y0; sy <= src_y1; sy++) {
                const u8 *srow = idx + sy * sw;
                for (int sx = src_x0; sx <= src_x1; sx++) {
                    u8 ci = srow[sx];
                    if (ci != 0u && ci < n_pal) {
                        u32 c = rd32(pal_raw + (u32)ci * 4u);
                        u32 a = c & 0xffu;
                        sr += ((c >> 24) & 0xffu) * a;
                        sg += ((c >> 16) & 0xffu) * a;
                        sb += ((c >>  8) & 0xffu) * a;
                        sa += a;
                    }
                    cnt++;
                }
            }
            if (sa == 0u || cnt == 0u) continue;
            u32 a = sa / cnt;
            u32 r = sr / sa, g = sg / sa, b = sb / sa;
            u32 c = RGBA(r, g, b, a);
            if (grayscale) c = to_grayscale_rgba(c);
            if (alpha_scale < 255u) a = (a * alpha_scale) / 255u;
            dst_row[px - cv->rx] = blend_rgba(dst_row[px - cv->rx], c, a);
        }
    }
}

/* ---- 6. Reusable Studio Widgets (Locked to Largest Size — Single 4-bit F2 Font!) ---- */
static inline int ui_scale_val(const gx9_ui_state_t *st)
{
    (void)st;
    return 2;
}

static inline int font_lh(u32 fidx)
{
    u32 bf = (fidx >= 3u) ? 2u : fidx;
    if (g_pack.ready && bf < 3u && g_pack.font_ptr[bf]) {
        int lh = (int)rd16(g_pack.font_ptr[bf] + 0u);
        if (lh > 0) {
            int num, den, inv_q8;
            ui_font_scale(fidx, &num, &den, &inv_q8);
            return (num == den) ? lh : ((lh * num + (den >> 1)) / den);
        }
    }
    return (fidx >= 3u) ? 37 : ((bf == 2u) ? 31 : ((bf == 1u) ? 26 : 21));
}

static void draw_toggle(cv_t *cv, int x, int y, int on, u32 accent, int big)
{
    int tw = big ? 54 : 48, th = big ? 28 : 26;
    int rad = th / 2;
    fill_rrect(cv, x, y, tw, th, rad, on ? accent : RGBA(48, 53, 66, 255));
    int kx = on ? (x + tw - rad) : (x + rad);
    fill_circle(cv, kx, y + rad, rad - 3, on ? RGBA(16, 18, 22, 255) : RGBA(205, 212, 224, 255));
}

static void draw_slider_bar(cv_t *cv, int x, int y, int w, int val, int vmin, int vmax,
                            int centered, u32 fill_col, int focused, int big)
{
    int th = big ? 10 : 8;
    int r  = th / 2;
    fill_rrect(cv, x, y, w, th, r, RGBA(38, 43, 54, 255));
    int span = vmax - vmin;
    if (span <= 0) span = 1;
    int pos = ((val - vmin) * w) / span;
    if (pos < 0) pos = 0;
    if (pos > w) pos = w;
    if (centered) {
        int mid = w / 2;
        if (pos >= mid) fill_rrect(cv, x + mid, y, pos - mid, th, r, fill_col);
        else            fill_rrect(cv, x + pos, y, mid - pos, th, r, fill_col);
        fill_rect(cv, x + mid - 1, y - 3, 2, th + 6, RGBA(110, 118, 136, 255));
    } else {
        if (pos > 0) fill_rrect(cv, x, y, pos, th, r, fill_col);
    }
    int kr = focused ? (big ? 11 : 10) : (big ? 9 : 8);
    fill_circle(cv, x + pos, y + th / 2, kr, focused ? C_TXT : fill_col);
    if (focused) fill_circle(cv, x + pos, y + th / 2, big ? 5 : 4, fill_col);
}

static void draw_header(cv_t *cv, const gx9_ui_state_t *st, const char *page_title, int is_home)
{
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_sm = big ? 1u : 0u;
    u32 f_md = (sc >= 2) ? 3u : (big ? 2u : 1u);

    fill_rect(cv, 0, 0, (int)UI_SCR_W, 46, RGBA(15, 17, 22, 255));
    fill_rect(cv, 0, 46, (int)UI_SCR_W, 1, C_BORDER);

    if (is_home) {
        fill_circle(cv, 26, 23, big ? 6 : 5, cv->accent);
        draw_text(cv, f_md, 40, (46 - font_lh(f_md)) / 2, "NOVA GX9", C_TXT);
    } else {
        int bw = big ? 96 : 80;
        fill_rrect(cv, 14, 7, bw, 32, 16, RGBA(30, 34, 44, 255));
        stroke_rrect(cv, 14, 7, bw, 32, 16, 1, C_BORDER_HI);
        draw_text_center(cv, f_sm, 14 + bw / 2, 7 + (32 - font_lh(f_sm)) / 2, bw - 8, L(st, "◀ 返回", "◀ Back"), C_TXT_SUB);
        int tx = 14 + bw + 14;
        draw_text(cv, f_md, tx, (46 - font_lh(f_md)) / 2, page_title, C_TXT);
        if(st->page==UI_PAGE_CAL || st->page==UI_PAGE_RENAME){
            if(st->toast_ticks && st->toast_msg[0])draw_text_right(cv,0,840,12,st->toast_msg,C_TXT);
            return;
        }
        if (st->film_name && *st->film_name) {
            int pw = measure_text(f_md, page_title);
            draw_text_clip(cv, f_sm, tx + pw + 16, (46 - font_lh(f_sm)) / 2, 220, st->film_name, C_TXT_DIM);
        }
    }

    int rx = (int)UI_SCR_W - 14;

    /* Touchable LUT ON/OFF Pill */
    const char *lut_lbl = st->lut_enabled ? L(st, "LUT 开", "LUT ON") : L(st, "LUT 关", "LUT OFF");
    int lw = big ? 96 : 82;
    rx -= lw;
    fill_rrect(cv, rx, 7, lw, 32, 16, st->lut_enabled ? cv->accent : RGBA(42, 46, 56, 255));
    draw_text_center(cv, f_sm, rx + lw / 2, 7 + (32 - font_lh(f_sm)) / 2, lw, lut_lbl,
                     st->lut_enabled ? RGBA(14, 16, 20, 255) : C_TXT_SUB);
    rx -= 10;

    if (st->clock_str[0]) {
        int cw = measure_text(f_sm, st->clock_str) + 4;
        rx -= cw;
        draw_text(cv, f_sm, rx, (46 - font_lh(f_sm)) / 2, st->clock_str, C_TXT_SUB);
        rx -= 12;
    }

    if (st->wm.enabled) {
        int ww = big ? 66 : 54;
        rx -= ww;
        fill_rrect(cv, rx, 9, ww, 28, 14, RGBA(34, 38, 48, 255));
        stroke_rrect(cv, rx, 9, ww, 28, 14, 1, cv->accent);
        draw_text_center(cv, f_sm, rx + ww / 2, 9 + (28 - font_lh(f_sm)) / 2, ww, L(st, "水印", "WM"), cv->accent);
        rx -= 10;
    }

    if (st->assist_mode != ASSIST_OFF) {
        const char *am = ui_is_en(st) ? g_assist_names_en[st->assist_mode % ASSIST_COUNT]
                                      : g_assist_names_cn[st->assist_mode % ASSIST_COUNT];
        int aw = measure_text(0u, am) + 18;
        rx -= aw;
        fill_rrect(cv, rx, 10, aw, 26, 13, RGBA(168, 62, 58, 255));
        draw_text_center(cv, 0u, rx + aw / 2, 10 + (26 - font_lh(0u)) / 2, aw, am, C_TXT);
        rx -= 10;
    }

    if (st->toast_ticks > 0u && st->toast_msg[0]) {
        int tw = measure_text(0u, st->toast_msg) + 20;
        rx -= tw;
        fill_rrect(cv, rx, 10, tw, 26, 13, RGBA(28, 68, 46, 255));
        stroke_rrect(cv, rx, 10, tw, 26, 13, 1, C_GREEN);
        draw_text_center(cv, 0u, rx + tw / 2, 10 + (26 - font_lh(0u)) / 2, tw, st->toast_msg, C_GREEN);
    } else if (st->cfg_saved_flash > 0u) {
        const char *sv = L(st, "✓ 已保存", "✓ Saved");
        int tw = measure_text(0u, sv) + 18;
        rx -= tw;
        fill_rrect(cv, rx, 10, tw, 26, 13, RGBA(24, 54, 38, 255));
        draw_text_center(cv, 0u, rx + tw / 2, 10 + (26 - font_lh(0u)) / 2, tw, sv, C_GREEN);
    }
}

static int draw_keycap(cv_t *cv, int x, int y, const char *key, const char *desc, int big)
{
    u32 f = big ? 1u : 0u;
    int kh = big ? 26 : 22;
    int kw = measure_text(0u, key) + (big ? 16 : 14);
    if (kw < 34) kw = 34;
    fill_rrect(cv, x, y, kw, kh, 6, RGBA(32, 36, 46, 255));
    stroke_rrect(cv, x, y, kw, kh, 6, 1, C_BORDER_HI);
    draw_text_center(cv, 0u, x + kw / 2, y + (kh - font_lh(0u)) / 2, kw, key, C_TXT);
    x += kw + 6;
    int dw = draw_text_clip(cv, f, x, y + (kh - font_lh(f)) / 2, 180, desc, C_TXT_SUB);
    return x + dw + (big ? 14 : 16);
}

static void draw_nav_bar_ex(cv_t *cv, const gx9_ui_state_t *st,
                            const char *k1, const char *d1,
                            const char *k2, const char *d2,
                            const char *k3, const char *d3,
                            const char *k4, const char *d4,
                            const char *k5, const char *d5)
{
    if (st->prefs.nav_mode == UI_NAV_HIDE) return;
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    fill_rect(cv, 0, 442, (int)UI_SCR_W, 38, RGBA(14, 16, 20, 255));
    fill_rect(cv, 0, 442, (int)UI_SCR_W, 1, C_BORDER);

    if (st->prefs.nav_mode == UI_NAV_MINI) {
        char buf[112]; char *p = buf, *end = buf + 110;
        if (k1) { p = append_str(p, k1, end); p = append_str(p, " ", end); p = append_str(p, d1, end); }
        if (k2) { p = append_str(p, "  ·  ", end); p = append_str(p, k2, end); p = append_str(p, " ", end); p = append_str(p, d2, end); }
        if (k3) { p = append_str(p, "  ·  ", end); p = append_str(p, k3, end); p = append_str(p, " ", end); p = append_str(p, d3, end); }
        if (k5) { p = append_str(p, "  ·  ", end); p = append_str(p, k4, end); p = append_str(p, " ", end); p = append_str(p, d4, end); }
        *p = '\0';
        u32 fm = big ? 1u : 0u;
        draw_text_center(cv, fm, (int)UI_SCR_W / 2, 442 + (38 - font_lh(fm)) / 2, (int)UI_SCR_W - 40, buf, C_TXT_DIM);
        return;
    }

    int x = 16, y = big ? 448 : 450;
    if (k1) x = draw_keycap(cv, x, y, k1, d1, big);
    if (k2) x = draw_keycap(cv, x, y, k2, d2, big);
    if (k3) x = draw_keycap(cv, x, y, k3, d3, big);
    if (k4) x = draw_keycap(cv, x, y, k4, d4, big);
    if (k5) draw_keycap(cv, x, y, k5, d5, big);
}

static void draw_nav_bar(cv_t *cv, const gx9_ui_state_t *st,
                         const char *k1, const char *d1,
                         const char *k2, const char *d2,
                         const char *k3, const char *d3,
                         const char *k4, const char *d4)
{
    draw_nav_bar_ex(cv, st, k1, d1, k2, d2, k3, d3, k4, d4, (const char *)0, (const char *)0);
}

/* ---- 7. Real Active 9x9x9 Film LUT Tone Curve (PURE WHITE + Subtle Film Baseline!) & Vectorscope ---- */
static void draw_tone_curve(cv_t *cv, int x, int y, int w, int h, const gx9_ui_state_t *st, int compact, int big)
{
    fill_rrect(cv, x, y, w, h, 10, C_WELL);
    stroke_rrect(cv, x, y, w, h, 10, 1, C_BORDER);

    u32 fl = (big && !compact) ? 1u : 0u;
    int pad_t = compact ? 24 : (big ? 30 : 26);
    int gx = x + 12, gy = y + pad_t, gw = w - 24, gh = h - pad_t - 10;
    draw_text(cv, fl, x + 10, y + 3, L(st, "胶片曲线", "Tone Curve"), C_TXT_SUB);
    if (!compact) {
        draw_text_right(cv,fl,x+w-12,y+3,L(st,"胶片原线","LUT Base"),C_TXT_DIM);
    }
    for (int i = 1; i <= 3; i++) {
        fill_rect(cv, gx + (gw * i) / 4, gy, 1, gh, RGBA(32, 36, 46, 255));
        fill_rect(cv, gx, gy + (gh * i) / 4, gw, 1, RGBA(32, 36, 46, 255));
    }
    /* Faint 45-degree linear neutral diagonal */
    draw_line(cv, gx, gy + gh - 1, gx + gw - 1, gy, 1, RGBA(52, 58, 72, 255));

    u32 curve_col  = C_TXT;
    u32 curve_fill = RGBA(244, 246, 250, 26);

    if (st->curve_valid) {
        /* 1. Film LUT's own intrinsic raw baseline curve (subtle slate reference line) */
        int rx_prev = gx, ry_prev = gy + gh - 1;
        for (int i = 0; i < (int)GX9_CURVE_PTS; i++) {
            int cx = gx + (i * (gw - 1)) / ((int)GX9_CURVE_PTS - 1);
            int cy = gy + gh - 1 - (((int)st->raw_curve_q14[i] * (gh - 1)) >> 14);
            if (i > 0) draw_line(cv, rx_prev, ry_prev, cx, cy, 1, RGBA(120, 132, 156, 175));
            rx_prev = cx; ry_prev = cy;
        }
        /* 2. Live active film LUT + fine-tune curve (pure crisp white 2px + translucent white fill) */
        int px_prev = gx, py_prev = gy + gh - 1;
        for (int i = 0; i < (int)GX9_CURVE_PTS; i++) {
            int cx = gx + (i * (gw - 1)) / ((int)GX9_CURVE_PTS - 1);
            int cy = gy + gh - 1 - (((int)st->lut_curve_q14[i] * (gh - 1)) >> 14);
            if (i > 0) {
                int col_w = cx - px_prev;
                int mid_y = (cy + py_prev) >> 1;
                if (col_w > 0 && mid_y < gy + gh - 1) {
                    fill_rect(cv, px_prev, mid_y, col_w, (gy + gh - 1) - mid_y, curve_fill);
                }
                draw_line(cv, px_prev, py_prev, cx, cy, 2, curve_col);
            }
            px_prev = cx; py_prev = cy;
        }
    } else {
        int px_prev = gx, py_prev = gy + gh - 1;
        int steps = 64;
        for (int i = 0; i <= steps; i++) {
            int y_in = (i * 16384) / steps;
            int y_out = gx9_curve_eval_q14(&st->rec, y_in);
            int cx = gx + (i * (gw - 1)) / steps;
            int cy = gy + gh - 1 - ((y_out * (gh - 1)) >> 14);
            if (i > 0) {
                int col_w = cx - px_prev;
                int mid_y = (cy + py_prev) >> 1;
                if (col_w > 0 && mid_y < gy + gh - 1) {
                    fill_rect(cv, px_prev, mid_y, col_w, (gy + gh - 1) - mid_y, curve_fill);
                }
                draw_line(cv, px_prev, py_prev, cx, cy, 2, curve_col);
            }
            px_prev = cx; py_prev = cy;
        }
    }
    stroke_rrect(cv, gx, gy, gw, gh, 2, 1, RGBA(48, 54, 68, 255));
}

/* Pro Broadcast Studio Vectorscope (DaVinci / Lumix style):
 *   - Outer graticule + 50% ring + Skin-tone I-line + 6 labeled broadcast targets (R/M/B/C/G/Y)
 *   - Dim baseline hue polygon vs bright glowing 12-edge live hue polygon (saturation/HSL/WB immediately obvious!)
 *   - Live WB center crosshair dot (pts[29]) + optional active HSL band radial indicator */
static void vscope_xy(int cx, int cy, int plot_r, int max_r, int cb, int cr, int *ox, int *oy)
{
    int dx = (cb * plot_r) / 64;
    int dy = -(cr * plot_r) / 64;
    int d2 = dx * dx + dy * dy;
    int m2 = max_r * max_r;
    if (d2 > m2 && d2 > 0) {
        /* Fast integer radial clamp so even extreme +9 saturation glides neatly along the outer graticule */
        int r = max_r;
        for (int it = 0; it < 4; it++) r = (r + d2 / (r > 0 ? r : 1)) >> 1;
        if (r > max_r) {
            dx = (dx * max_r) / r;
            dy = (dy * max_r) / r;
        }
    }
    *ox = cx + dx;
    *oy = cy + dy;
}

static void draw_vectorscope(cv_t *cv, int x, int y, int w, int h,
                             const gx9_ui_state_t *st, u32 accent, int compact, int big, int hi_hsl_band)
{
    const gx9_vscope_pt_t *pts = st->vscope;
    fill_rrect(cv, x, y, w, h, 10, C_WELL);
    stroke_rrect(cv, x, y, w, h, 10, 1, C_BORDER);
    draw_text(cv, (big && !compact) ? 1u : 0u, x + 10, y + 4, L(st, "颜色矢量图", "Vectorscope"), C_TXT_SUB);

    int top_off = compact ? 22 : 24;
    int pad_v   = compact ? 10 : 20;
    int rad = ((h - top_off - pad_v) < (w - 30)) ? ((h - top_off - pad_v) / 2) : ((w - 30) / 2);
    if (rad < 28) rad = 28;
    int cx = x + w / 2;
    int cy = y + top_off + (h - top_off - 4) / 2;
    int plot_r = rad - 6;
    int max_r  = rad - 3;

    /* 1. Studio radar dial, 50% saturation ring & subtle crosshairs */
    fill_circle(cv, cx, cy, rad, RGBA(16, 19, 25, 255));
    stroke_circle(cv, cx, cy, rad, RGBA(56, 63, 78, 255));
    stroke_circle(cv, cx, cy, (rad * 55) / 100, RGBA(38, 44, 56, 255));
    fill_rect(cv, cx - rad, cy, rad * 2 + 1, 1, RGBA(34, 39, 50, 255));
    fill_rect(cv, cx, cy - rad, 1, rad * 2 + 1, RGBA(34, 39, 50, 255));

    /* Skin-tone I-line (warm amber reference at ~123 deg) */
    draw_line(cv, cx, cy, cx - (rad * 48) / 100, cy - (rad * 80) / 100, 1, RGBA(208, 146, 94, 130));

    /* 2. Active HSL band directional beam (when inside HSL Adjust!) */
    if (hi_hsl_band >= 0 && hi_hsl_band < (int)GX9_HSL_BANDS) {
        static const struct { i8 cb; i8 cr; } bdir[GX9_HSL_BANDS] = {
            { -18,  58 }, { -42,  44 }, { -56,  22 }, { -34, -48 },
            {  24, -56 }, {  56, -16 }, {  42,  34 }, {  22,  54 },
        };
        u32 bc = gx9_hsl_band_rgba((u32)hi_hsl_band);
        int bx, by;
        vscope_xy(cx, cy, plot_r, max_r, bdir[hi_hsl_band].cb, bdir[hi_hsl_band].cr, &bx, &by);
        draw_line(cv, cx, cy, bx, by, 2, (bc & 0xffffff00u) | 120u);
        fill_circle(cv, bx, by, 4, (bc & 0xffffff00u) | 185u);
    }

    /* 3. 6 Broadcast Color Target Boxes + Crisp Single-Letter Labels (R / M / B / C / G / Y) */
    static const struct { i8 cb; i8 cr; u32 col; const char *lbl; } targets[6] = {
        { -18,  52, RGBA(216,  86,  84, 230), "R" },
        {  34,  42, RGBA(206,  98, 178, 230), "M" },
        {  52, -14, RGBA( 96, 142, 220, 230), "B" },
        {  18, -52, RGBA( 84, 188, 200, 230), "C" },
        { -34, -42, RGBA( 92, 188, 122, 230), "G" },
        { -52,  14, RGBA(218, 192,  82, 230), "Y" },
    };
    for (u32 t = 0u; t < 6u; t++) {
        int tx, ty;
        vscope_xy(cx, cy, plot_r, max_r, targets[t].cb, targets[t].cr, &tx, &ty);
        stroke_rrect(cv, tx - 4, ty - 4, 9, 9, 2, 1, targets[t].col);
        if (!compact) {
            int lx = cx + ((int)targets[t].cb * (rad + 14)) / 64;
            int ly = cy - ((int)targets[t].cr * (rad + 14)) / 64 - 9;
            if (ly < y + 4) ly = y + 4;
            if (ly > y + h - 20) ly = y + h - 20;
            if (lx > x + 8 && lx < x + w - 12) {
                draw_text_center(cv, 0u, lx, ly, 16, targets[t].lbl, targets[t].col);
            }
        }
    }

    /* 4. Dim Neutral Baseline 12-gon (pts[0..11] src) -> instant visual reference for shift! */
    for (u32 i = 0u; i < 12u; i++) {
        u32 j = (i + 1u) % 12u;
        int x0, y0, x1, y1;
        vscope_xy(cx, cy, plot_r, max_r, pts[i].src_cb, pts[i].src_cr, &x0, &y0);
        vscope_xy(cx, cy, plot_r, max_r, pts[j].src_cb, pts[j].src_cr, &x1, &y1);
        draw_line(cv, x0, y0, x1, y1, 1, RGBA(86, 94, 114, 110));
    }

    /* 5. Glowing Connected Live 12-gon Hue Loop + Shift Vectors (pts[0..11] dst) */
    for (u32 i = 0u; i < 12u; i++) {
        u32 j = (i + 1u) % 12u;
        int sx, sy, x0, y0, x1, y1;
        vscope_xy(cx, cy, plot_r, max_r, pts[i].src_cb, pts[i].src_cr, &sx, &sy);
        vscope_xy(cx, cy, plot_r, max_r, pts[i].dst_cb, pts[i].dst_cr, &x0, &y0);
        vscope_xy(cx, cy, plot_r, max_r, pts[j].dst_cb, pts[j].dst_cr, &x1, &y1);
        draw_line(cv, sx, sy, x0, y0, 1, (pts[i].rgba & 0xffffff00u) | 125u);
        draw_line(cv, x0, y0, x1, y1, 2, pts[i].rgba);
    }
    for (u32 i = 0u; i < 12u; i++) {
        int dx, dy;
        vscope_xy(cx, cy, plot_r, max_r, pts[i].dst_cb, pts[i].dst_cr, &dx, &dy);
        fill_circle(cv, dx, dy, compact ? 2 : 3, pts[i].rgba);
    }

    /* 6. Inner Mid-Sat Spokes & Natural Skin/Macbeth Cluster (pts[12..28]) */
    for (u32 i = 12u; i < 29u; i++) {
        int sx = cx + ((int)pts[i].src_cb * plot_r) / 64;
        int sy = cy - ((int)pts[i].src_cr * plot_r) / 64;
        int dx = cx + ((int)pts[i].dst_cb * plot_r) / 64;
        int dy = cy - ((int)pts[i].dst_cr * plot_r) / 64;
        draw_line(cv, sx, sy, dx, dy, 1, (pts[i].rgba & 0xffffff00u) | 96u);
        fill_circle(cv, dx, dy, 2, pts[i].rgba);
    }

    /* 7. Live White-Balance & Tint Neutral Center Indicator (pts[29]) */
    int wx = cx + ((int)pts[29].dst_cb * plot_r) / 64;
    int wy = cy - ((int)pts[29].dst_cr * plot_r) / 64;
    if (wx != cx || wy != cy) {
        draw_line(cv, cx, cy, wx, wy, 2, C_TXT);
    }
    fill_circle(cv, wx, wy, 4, C_TXT);
    fill_circle(cv, wx, wy, 2, accent);
}

/* ---- 8. Page 0: HOME (极简大主菜单: 界面大小自适应 + 波轮调浓度) ---- */
static const char *grain_label(const gx9_ui_state_t *st)
{
    if(gx9_fx.value[FX_DYNAMIC]) return L(st,"动态","Dynamic");
    u32 n=st->rec.grain_level%GX9_GRAIN_COUNT;
    return ui_is_en(st)?g_grain_en[n]:g_grain_cn[n];
}

static void draw_home_vec_icon(cv_t *cv, int kind, int cx, int cy, u32 accent)
{
    if (kind == 0) {
        /* 质感 / Texture: minimalist frame + diagonal S tone curve */
        stroke_rrect(cv, cx - 15, cy - 15, 30, 30, 6, 2, C_TXT);
        draw_line(cv, cx - 10, cy + 10, cx - 3,  cy + 5,  2, accent);
        draw_line(cv, cx - 3,  cy + 5,  cx + 3,  cy - 5,  2, accent);
        draw_line(cv, cx + 3,  cy - 5,  cx + 10, cy - 10, 2, accent);
        fill_circle(cv, cx, cy, 3, accent);
    } else if (kind == 1) {
        /* 胶卷架 / Film Shelf: clean 2x2 minimalist grid */
        fill_rrect(cv, cx - 14, cy - 14, 12, 12, 3, accent);
        stroke_rrect(cv, cx + 2,  cy - 14, 12, 12, 3, 2, C_TXT);
        stroke_rrect(cv, cx - 14, cy + 2,  12, 12, 3, 2, C_TXT);
        stroke_rrect(cv, cx + 2,  cy + 2,  12, 12, 3, 2, C_TXT);
    } else {
        /* 个性化 / Style: minimalist concentric ring + theme core */
        stroke_circle(cv, cx, cy, 15, C_TXT);
        stroke_circle(cv, cx, cy, 14, C_TXT);
        fill_circle(cv, cx, cy, 7, accent);
    }
}

static void render_page_home(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, "", 1);
    int sc   = ui_scale_val(st);
    int big  = (sc >= 1) ? 1 : 0;
    u32 f_sm = big ? 1u : 0u;
    u32 f_md = (sc >= 2) ? 3u : (big ? 2u : 1u);

    /* === Left Top: Active 35mm Film Card (x=18, y=54, w=282, h=250) === */
    int fx = 18, fy = 54, fw = 282, fh = 250;
    int foc_film = (st->home_focus == HOME_FOCUS_FILM);
    fill_rrect(cv, fx, fy, fw, fh, 14, foc_film ? C_CARD_HI : C_CARD);
    stroke_rrect(cv, fx, fy, fw, fh, 14, foc_film ? 2 : 1, foc_film ? cv->accent : C_BORDER);

    /* Top category chip + Favorite star */
    const char *cat_lbl = gx9_ui_cat_name(st->cat_name_en, ui_is_en(st));
    int cw = measure_text(f_sm, cat_lbl) + 22;
    if (cw > 160) cw = 160;
    int ch_chip = big ? 28 : 26;
    fill_rrect(cv, fx + 14, fy + 10, cw, ch_chip, ch_chip / 2, RGBA(34, 38, 48, 255));
    draw_text_center(cv, f_sm, fx + 14 + cw / 2, fy + 10 + (ch_chip - font_lh(f_sm)) / 2, cw - 8, cat_lbl,
                     st->is_custom_cube ? cv->accent : C_TXT_SUB);

    draw_text(cv, f_md, fx + fw - 38, fy + 8, "★", st->is_fav ? C_AMBER : RGBA(62, 68, 82, 255));

    int can_cx = fx + fw / 2;
    int can_cy = fy + 102;
    if (st->lut_enabled) {
        u32 halo = st->is_custom_cube ? cv->accent : st->cat_color;
        fill_circle(cv, can_cx, can_cy, 56, (halo & 0xffffff00u) | 24u);
        fill_circle(cv, can_cx, can_cy, 36, (halo & 0xffffff00u) | 32u);
    } else {
        fill_circle(cv, can_cx, can_cy, 48, RGBA(255, 255, 255, 10));
    }

    /* Flanking Touchable Left ◀ and Right ▶ Film Switch Arrows */
    int ar_w = big ? 40 : 36, ar_h = big ? 48 : 44;
    int ar_y = can_cy - ar_h / 2;
    fill_rrect(cv, fx + 12, ar_y, ar_w, ar_h, 12, RGBA(30, 34, 44, 210));
    stroke_rrect(cv, fx + 12, ar_y, ar_w, ar_h, 12, 1, C_BORDER);
    draw_text_center(cv, f_md, fx + 12 + ar_w / 2, ar_y + (ar_h - font_lh(f_md)) / 2, ar_w, "◀",
                     foc_film ? cv->accent : C_TXT_SUB);

    fill_rrect(cv, fx + fw - 12 - ar_w, ar_y, ar_w, ar_h, 12, RGBA(30, 34, 44, 210));
    stroke_rrect(cv, fx + fw - 12 - ar_w, ar_y, ar_w, ar_h, 12, 1, C_BORDER);
    draw_text_center(cv, f_md, fx + fw - 12 - ar_w / 2, ar_y + (ar_h - font_lh(f_md)) / 2, ar_w, "▶",
                     foc_film ? cv->accent : C_TXT_SUB);

    /* Center 35mm Canister (56x76): Color when enabled, B&W when disabled */
    if (g_pack.ready) {
        u32 cid = (st->cur_can_id < NOVAUI_CAN_COUNT) ? st->cur_can_id : 0u;
        const u8 *sp = g_pack.can_ptr[cid];
        int cw_sp = (int)rd16(sp + 0u), ch_sp = (int)rd16(sp + 2u);
        blit_sprite_v2(cv, sp, can_cx - cw_sp / 2, can_cy - ch_sp / 2,
                       255u, 0, cv->accent, st->lut_enabled ? 0 : 1);
    }

    const char *fn = st->film_name ? st->film_name : L(st, "未加载胶卷", "No Film");
    u32 f_fn = (sc >= 2 && measure_text(3u, fn) <= fw - 16) ? 3u :
               ((big && measure_text(2u, fn) <= fw - 18) ? 2u : 1u);
    draw_text_center(cv, f_fn, can_cx, fy + 150, fw - 16, fn,
                     st->lut_enabled ? C_TXT : C_TXT_SUB);

    const char *st_lbl = st->lut_enabled ? L(st, "● 已启用", "● Active") : L(st, "○ 已关闭", "○ Off");
    u32 f_st = (sc >= 2) ? 2u : f_sm;
    draw_text_center(cv, f_st, can_cx, fy + 202, fw - 24, st_lbl,
                     st->lut_enabled ? cv->accent : C_TXT_DIM);

    /* === Left Bottom: Enlarged Centered Active Film Description Only (x=18, y=312, w=282, h=120) === */
    int dx = 18, dy = 312, dw = 282, dh = 120;
    fill_rrect(cv, dx, dy, dw, dh, 14, C_CARD);
    stroke_rrect(cv, dx, dy, dw, dh, 14, 1, C_BORDER);

    const char *desc = gx9_ui_film_desc(st->cat_name_en, st->film_name, (int)st->is_custom_cube, ui_is_en(st));
    draw_text_wrap_center_box(cv, dx + dw / 2, dy, dh, dw - 24, desc, C_TXT);

    /* === Right Side: 6 Equal Icon Cards (2 rows x 3 cols, 168x182 each, unified largest font f_md!) === */
    static const struct { const char *cn; const char *en; u32 focus_id; int icon_idx; } tiles[6] = {
        { "质感",     "Texture",    HOME_FOCUS_FINETUNE, -1 },
        { "胶卷架",   "Film Shelf", HOME_FOCUS_SHELF,    -2 },
        { "个性化",   "Style",      HOME_FOCUS_PERSONAL, -3 },
        { "拍摄辅助", "Assist",     HOME_FOCUS_ASSIST,    0 },
        { "调整",     "Adjust",     HOME_FOCUS_ADJUST,    1 },
        { "系统",     "System",     HOME_FOCUS_TOOLS,     2 },
    };
    const int tw_card = 168, th_card = 182, hgap = 14, vgap = 14;
    for (u32 i = 0u; i < 6u; i++) {
        int col = (int)(i % 3u), row = (int)(i / 3u);
        int cx = 314 + col * (tw_card + hgap);
        int cy = 54  + row * (th_card + vgap);
        int foc = (st->home_focus == tiles[i].focus_id);
        fill_rrect(cv, cx, cy, tw_card, th_card, 14, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, cx, cy, tw_card, th_card, 14, foc ? 2 : 1, foc ? cv->accent : C_BORDER);

        int icx = cx + tw_card / 2, icy = cy + 66;
        fill_circle(cv, icx, icy, big ? 32 : 28,
                    foc ? ((cv->accent & 0xffffff00u) | 36u) : RGBA(28, 31, 40, 255));
        if (tiles[i].icon_idx >= 0) {
            if (g_pack.ready) {
                blit_sprite_v2(cv, g_pack.home_icon_ptr[tiles[i].icon_idx], icx - 22, icy - 22,
                               255u, 1, cv->accent, 0);
            }
        } else {
            draw_home_vec_icon(cv, -(tiles[i].icon_idx + 1), icx, icy, cv->accent);
        }

        const char *lbl = L(st, tiles[i].cn, tiles[i].en);
        u32 f_lbl = (measure_text(f_md, lbl) <= tw_card - 12) ? f_md : (big ? 2u : 1u);
        draw_text_center(cv, f_lbl, icx, cy + 112 + (54 - font_lh(f_lbl)) / 2, tw_card - 12,
                         lbl, foc ? cv->accent : C_TXT);
    }

    draw_nav_bar_ex(cv, st,
                    "↑↓←→", L(st, "选择", "Move"),
                    L(st, "波轮", "Dial"), L(st, "切胶卷", "Film"),
                    "DISP", L(st, "预览", "Preview"),
                    "Fn1",  L(st, "胶卷架", "Shelf"),
                    "DEL",  L(st, "退出", "Exit"));
}

/* ---- 9. Page 1: SPLIT FILM SHELF (Left Category Column w/ 收藏 & 我的 LUT <-> Right 4x3 Canisters!) ---- */
static void render_page_shelf(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "胶卷架", "Film Shelf"), 0);
    int sc      = ui_scale_val(st);
    int big     = (sc >= 1) ? 1 : 0;
    int foc_cat = st->shelf_focus_cat ? 1 : 0;
    u32 f_sm    = big ? 1u : 0u;
    u32 f_cat   = (sc >= 2) ? 2u : f_sm;

    /* === Left Top: Vertical Category Selector (x=14, y=52, w=216, h=246) === */
    int lx = 14, ly = 52, lw = 216, lh = 246;
    fill_rrect(cv, lx, ly, lw, lh, 12, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 12, foc_cat ? 2 : 1, foc_cat ? cv->accent : C_BORDER);

    int active_tab_i = 0;
    for (u32 i = 0u; i < st->tab_count; i++) {
        if (st->tab_ids[i] == st->active_cat) { active_tab_i = (int)i; break; }
    }
    int vis_tabs = 7;
    int first = active_tab_i - 3;
    if (first < 0) first = 0;
    if ((int)st->tab_count > vis_tabs && first > (int)st->tab_count - vis_tabs) {
        first = (int)st->tab_count - vis_tabs;
    }

    int row_h = 32, row_gap = 2;
    for (int vi = 0; vi < vis_tabs && (first + vi) < (int)st->tab_count; vi++) {
        int ti = first + vi;
        int ry = ly + 5 + vi * (row_h + row_gap);
        int is_act = (ti == active_tab_i);
        if (is_act) {
            fill_rrect(cv, lx + 6, ry, lw - 16, row_h, 8, foc_cat ? RGBA(42, 47, 60, 255) : C_CARD_HI);
            if (foc_cat) {
                stroke_rrect(cv, lx + 6, ry, lw - 16, row_h, 8, 2, cv->accent);
            } else {
                fill_rrect(cv, lx + 6, ry + 6, 4, row_h - 12, 2, cv->accent);
            }
        }
        draw_text_clip(cv, f_cat, lx + 16, ry + (row_h - font_lh(f_cat)) / 2, lw - 60,
                       st->tab_names[ti], is_act ? (foc_cat ? C_TXT : cv->accent) : C_TXT_SUB);
        char cnt_s[8];
        append_int(cnt_s, (int)st->tab_counts[ti], 0, cnt_s + 6)[0] = '\0';
        if (is_act && foc_cat) {
            draw_text_right(cv, 0u, lx + lw - 16, ry + (row_h - font_lh(0u)) / 2, "▶", cv->accent);
        } else {
            draw_text_right(cv, 0u, lx + lw - 16, ry + (row_h - font_lh(0u)) / 2, cnt_s,
                            is_act ? cv->accent : C_TXT_DIM);
        }
    }
    /* Slim scrollbar indicator when category list exceeds 7 visible rows (9 cats incl. 收藏 & 我的 LUT) */
    if ((int)st->tab_count > vis_tabs) {
        int sbx = lx + lw - 6, sby = ly + 10, sbh = lh - 20;
        fill_rrect(cv, sbx, sby, 3, sbh, 1, RGBA(34, 38, 48, 255));
        int th_s = (sbh * vis_tabs) / (int)st->tab_count;
        int max_f = (int)st->tab_count - vis_tabs;
        int ty_s = sby + ((sbh - th_s) * first) / (max_f > 0 ? max_f : 1);
        fill_rrect(cv, sbx, ty_s, 3, th_s, 1, cv->accent);
    }

    /* === Left Bottom: Selected Film Live Description Box (x=14, y=306, w=216, h=130) === */
    int dx = 14, dy = 306, dw = 216, dh = 130;
    fill_rrect(cv, dx, dy, dw, dh, 12, C_WELL);
    stroke_rrect(cv, dx, dy, dw, dh, 12, 1, C_BORDER_HI);
    fill_rect(cv, dx + 12, dy + 1, dw - 24, 2, cv->accent);

    int is_empty_fav   = (st->active_cat == 0xffu && st->shelf_tile_count == 0u);
    int is_empty_mylut = (st->active_cat == 0xfeu && st->shelf_tile_count == 0u);
    if (st->active_cat==0xfeu) {
        draw_text_clip(cv,1,26,321,188,is_empty_mylut?"LUTS / .cube":st->film_name,C_TXT);
        if (!is_empty_mylut) {
            fill_rrect(cv,25,365,194,54,10,C_CARD_HI);
            stroke_rrect(cv,25,365,194,54,10,1,C_BORDER_HI);
            draw_text_center(cv,1,122,379,180,L(st,"Fn1  重命名","Fn1  Rename"),cv->accent);
        } else {
            draw_text_wrap(cv,0u,dx+12,dy+42,dw-24,22,3,
                           L(st,"按 SET 进入 LUT 管理启用或扫描。","Press SET for LUT Manager."),
                           C_TXT_SUB);
        }
    } else if (is_empty_fav) {
        draw_text_clip(cv, f_sm, dx + 12, dy + 8, dw - 24, L(st, "★ 收藏", "★ Favorites"), C_AMBER);
        draw_text_wrap(cv, 0u, dx + 12, dy + 38, dw - 24, 22, 4,
                       L(st, "在任意胶卷按 AE/AF 锁即可加入或取消收藏。", "Press AE/AF Lock on any film to add or remove favorites."),
                       C_TXT_SUB);
    } else {
        draw_text_clip(cv, f_sm, dx + 12, dy + 8, dw - 36,
                       st->film_name ? st->film_name : L(st, "未加载", "None"), C_TXT);
        if (st->is_fav) draw_text(cv, 1u, dx + dw - 26, dy + 7, "★", C_AMBER);
        const char *desc = gx9_ui_film_desc(st->cat_name_en, st->film_name, (int)st->is_custom_cube, ui_is_en(st));
        draw_text_wrap(cv, 0u, dx + 12, dy + (big ? 39 : 35), dw - 24, 22, 4, desc, C_TXT_SUB);
    }

    /* === Right Area: 4x3 LARGE Tiled Film Grid (x=240..848, y=52..398) or Clean Empty State === */
    int gx0 = 240, gy0 = 52, tw = 146, th = 110, gap_x = 8, gap_y = 8;
    if (st->shelf_tile_count == 0u) {
        fill_rrect(cv, gx0, gy0, 608, 346, 14, C_CARD);
        stroke_rrect(cv, gx0, gy0, 608, 346, 14, 1, C_BORDER);
        if (is_empty_mylut) {
            if (st->cube_count > 0u && st->cube_enabled_count == 0u) {
                draw_text_center(cv, 2u, gx0 + 304, gy0 + 114, 560, L(st, "未启用自定义 LUT", "No Enabled Custom LUTs"), C_TXT);
                draw_text_center(cv, 1u, gx0 + 304, gy0 + 162, 560,
                                 L(st, "请进入 系统 → LUT 管理 启用", "Enable in System -> LUT Manager"),
                                 C_TXT_SUB);
                fill_rrect(cv, gx0 + 204, gy0 + 216, 200, 44, 12, (cv->accent & 0xffffff00u) | 40u);
                stroke_rrect(cv, gx0 + 204, gy0 + 216, 200, 44, 12, 1, cv->accent);
                draw_text_center(cv, 1u, gx0 + 304, gy0 + 216 + (44 - font_lh(1u)) / 2, 190,
                                 L(st, "SET 进入 LUT 管理", "SET: LUT Manager"), cv->accent);
            } else {
                draw_text_center(cv, 2u, gx0 + 304, gy0 + 114, 560, L(st, "暂无自定义 .cube LUT", "No Custom .cube LUTs Yet"), C_TXT);
                draw_text_center(cv, 1u, gx0 + 304, gy0 + 162, 560,
                                 L(st, "将 .cube 放入 SD 卡 LUTS 目录", "Copy .cube files into LUTS on SD card"),
                                 C_TXT_SUB);
                fill_rrect(cv, gx0 + 204, gy0 + 216, 200, 44, 12, (cv->accent & 0xffffff00u) | 40u);
                stroke_rrect(cv, gx0 + 204, gy0 + 216, 200, 44, 12, 1, cv->accent);
                draw_text_center(cv, 1u, gx0 + 304, gy0 + 216 + (44 - font_lh(1u)) / 2, 190,
                                 L(st, "按 SET 立即扫描", "Press SET to Scan"), cv->accent);
            }
        } else {
            draw_text_center(cv, 2u, gx0 + 304, gy0 + 126, 560, L(st, "暂无收藏胶卷", "No Favorite Films Yet"), C_TXT);
            draw_text_center(cv, 1u, gx0 + 304, gy0 + 176, 560,
                             L(st, "浏览其他胶卷分类，按 AE/AF 锁即可 ★ 收藏", "Browse films and press AE/AF Lock to ★ Favorite"),
                             C_TXT_SUB);
        }
    } else {
        for (u32 idx = 0u; idx < st->shelf_tile_count && idx < SHELF_PER_PAGE; idx++) {
            const gx9_shelf_tile_t *t = &st->shelf_tiles[idx];
            int col = (int)(idx % SHELF_COLS);
            int row = (int)(idx / SHELF_COLS);
            int x = gx0 + col * (tw + gap_x);
            int y = gy0 + row * (th + gap_y);
            int is_sel = (idx == st->shelf_sel_in_page);
            int is_foc_tile = (is_sel && !foc_cat);

            fill_rrect(cv, x, y, tw, th, 12, is_foc_tile ? C_CARD_HI : C_CARD);
            stroke_rrect(cv, x, y, tw, th, 12, is_foc_tile ? 2 : 1,
                         is_foc_tile ? cv->accent : (is_sel ? C_BORDER_HI : C_BORDER));

            if (is_foc_tile) {
                fill_circle(cv, x + tw / 2, y + 40, 34, (cv->accent & 0xffffff00u) | 28u);
            }

            if (g_pack.ready) {
                int bw = (t->is_active && !st->lut_enabled) ? 1 : 0;
                u32 cid = (u32)t->can_id % NOVAUI_CAN_COUNT;
                blit_sprite_scaled_v2(cv, g_pack.can_ptr[cid],
                                      x + (tw - 54) / 2, y + 6, 54, 72, 255u, bw);
            }

            if (t->is_active) fill_circle(cv, x + 12, y + 12, 4, st->lut_enabled ? cv->accent : C_TXT_DIM);
            if (t->is_fav)    draw_text(cv, 0u, x + tw - 22, y + 5, "★", C_AMBER);

            const char *tn = t->name ? t->name : "";
            int ny = y + 80 + (26 - font_lh(0u)) / 2;
            draw_text_center(cv, 0u, x + tw / 2, ny, tw - 8, tn, is_foc_tile ? C_TXT : C_TXT_SUB);
        }
    }

    /* === Right Bottom: Category Count & Touchable Page Switcher (y=406..436) === */
    char cat_stat[48]; char *cp = cat_stat, *ce = cat_stat + 46;
    cp = append_str(cp, gx9_ui_cat_name(st->cat_name_en, ui_is_en(st)), ce);
    cp = append_str(cp, "  ·  ", ce);
    cp = append_int(cp, (int)st->pos_in_cat, 0, ce);
    cp = append_str(cp, " / ", ce);
    cp = append_int(cp, (int)st->total_in_cat, 0, ce);
    *cp = '\0';
    draw_text(cv, f_sm, 244, 406 + (30 - font_lh(f_sm)) / 2, cat_stat, C_TXT_SUB);

    int py = 406, ph = 30;
    fill_rrect(cv, 670, py, 38, ph, 8, RGBA(30, 34, 44, 255));
    draw_text_center(cv, f_sm, 689, py + (ph - font_lh(f_sm)) / 2, 38, "◀", C_TXT_SUB);

    char pg_s[24]; char *p = pg_s, *e = pg_s + 22;
    p = append_int(p, (int)(st->shelf_page + 1u), 0, e);
    p = append_str(p, " / ", e);
    p = append_int(p, (int)(st->shelf_pages ? st->shelf_pages : 1u), 0, e);
    if (!ui_is_en(st)) p = append_str(p, " 页", e);
    *p = '\0';
    draw_text_center(cv, f_sm, 759, py + (ph - font_lh(f_sm)) / 2, 100, pg_s, cv->accent);

    fill_rrect(cv, 810, py, 38, ph, 8, RGBA(30, 34, 44, 255));
    draw_text_center(cv, f_sm, 829, py + (ph - font_lh(f_sm)) / 2, 38, "▶", C_TXT_SUB);

    if (foc_cat) {
        draw_nav_bar(cv, st,
                     "↑↓",    L(st, "切分类", "Category"),
                     "→/SET", is_empty_mylut ? L(st, "扫描 LUT", "Scan LUTs") : L(st, "选胶卷", "Browse"),
                     "DISP",  L(st, "预览", "Preview"),
                     "DEL",   L(st, "返回", "Back"));
    } else if (st->active_cat == 0xfeu) {
        draw_nav_bar(cv, st,
                     "SET",   L(st, "应用选中", "Apply"),
                     "Fn1",   L(st, "重命名", "Rename"),
                     "DISP",  L(st, "预览", "Preview"),
                     "DEL",   L(st, "返回", "Back"));
    } else {
        draw_nav_bar(cv, st,
                     "↑↓←→",  L(st, "浏览胶卷", "Browse"),
                     "SET",   L(st, "应用选中", "Apply"),
                     "DISP",  L(st, "预览", "Preview"),
                     "DEL",   L(st, "返回", "Back"));
    }
}

/* ---- 10. Page 2: FILM FINE-TUNE (质感: 浓度[每LUT] + 滚降/密度/HDF/颗粒/白平衡/CNR/暗角/冷边[全局]) ---- */
static void render_page_finetune(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "质感", "Texture"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    const u32 f_md=2u,f_val=2u;
    draw_tone_curve(cv, 18, 54, 404, 182, st, 0, big);
    draw_vectorscope(cv, 18, 244, 404, 188, st, cv->accent, 0, big, -1);

    static const char *const cn[9]={"应用浓度","高光滚降","色彩密度","HDF 高光柔化","胶片颗粒","胶片自动白平衡","仅色度降噪","暗角 JPG","冷边 JPG"};
    static const char *const en[9]={"Strength","Highlight roll-off","Color density","HDF diffusion","Film grain","Auto film WB","Chroma NR only","Vignette JPG","Cool edge JPG"};
    int rx=438,rw=402,ry0=54,rh=43,gap=3;
    u32 vis=7u, scroll=(st->ft_scroll>2u)?2u:st->ft_scroll;
    for(u32 vi=0;vi<vis;vi++){
        u32 row=scroll+vi;
        if(row>=9u) break;
        int y=ry0+(int)vi*(rh+gap),focus=(st->ft_row==row);
        int is_slider=(row<4u || row==7u);
        fill_rrect(cv,rx,y,rw,rh,10,focus?C_CARD_HI:C_CARD);
        stroke_rrect(cv,rx,y,rw,rh,10,focus?2:1,focus?cv->accent:C_BORDER);
        draw_text(cv,f_md,rx+14,y+(is_slider?-2:(rh-font_lh(f_md))/2),L(st,cn[row],en[row]),C_TXT);
        if(is_slider){
            int v=0, s_min=0, s_max=9, s_bi=0;
            if(row==0u){ v=st->rec.strength; s_max=100; }
            else if(row<=3u){ v=gx9_fx.value[row-1u]; if(row==2u){ s_min=-9; s_bi=1; } }
            else if(row==7u){ v=st->rec.vignette; s_min=-9; s_bi=1; }
            char buf[24]; char *end=append_int(buf,v,s_bi,buf+12);
            if(row==0u) *end++='%';
            if(row==7u && v) end=append_str(end,v<0?L(st," 暗边"," Dark"):L(st," 白边"," Lift"),buf+22);
            *end=0;
            draw_text_right(cv,f_val,rx+rw-14,y-2,buf,focus?cv->accent:C_TXT_SUB);
            draw_slider_bar(cv,rx+14,y+32,rw-28,v,s_min,s_max,s_bi,cv->accent,focus,0);
        }else if(row==4u){
            draw_text_right(cv,f_val,rx+rw-14,y+(rh-font_lh(f_val))/2,grain_label(st),cv->accent);
        }else draw_toggle(cv,rx+rw-68,y+8,row==5u?!st->rec.film_wb_off:row==8u?!!st->cool_edge:gx9_fx.value[FX_CNR],cv->accent,big);
    }

    int sb_x=rx+rw+6, sb_y=ry0, sb_h=(int)vis*(rh+gap)-gap;
    fill_rrect(cv,sb_x,sb_y,4,sb_h,2,RGBA(34,38,48,255));
    int thumb_h=(sb_h*(int)vis)/9;
    int thumb_y=sb_y+((sb_h-thumb_h)*(int)scroll)/2;
    fill_rrect(cv,sb_x,thumb_y,4,thumb_h,2,cv->accent);

    int half_w = (rw - 12) / 2;
    int foc_save = (st->ft_row == 9u), foc_rst = (st->ft_row == 10u);
    int by = ry0 + 7 * (rh + gap) + 1, bh = 46;
    fill_rrect(cv, rx, by, half_w, bh, 12, foc_save ? cv->accent : RGBA(28, 38, 32, 255));
    stroke_rrect(cv, rx, by, half_w, bh, 12, foc_save ? 2 : 1, foc_save ? C_TXT : C_GREEN);
    draw_text_center(cv, f_md, rx + half_w / 2, by + (bh - font_lh(f_md)) / 2, half_w, L(st, "保存", "Save"),
                     foc_save ? RGBA(14, 16, 20, 255) : C_GREEN);

    int rx2 = rx + half_w + 12;
    fill_rrect(cv, rx2, by, half_w, bh, 12, foc_rst ? RGBA(168, 66, 62, 255) : RGBA(36, 28, 30, 255));
    stroke_rrect(cv, rx2, by, half_w, bh, 12, foc_rst ? 2 : 1, foc_rst ? C_TXT : C_RED);
    draw_text_center(cv, f_md, rx2 + half_w / 2, by + (bh - font_lh(f_md)) / 2, half_w, L(st, "重置", "Reset"),
                     foc_rst ? C_TXT : C_RED);

    draw_nav_bar(cv, st,
                 "↑↓",    L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "调节", "Adjust"),
                 "DISP",  L(st, "预览", "Preview"),
                 "DEL",   L(st, "返回", "Back"));
}

/* ---- 11. Page 3: PRO ADJUST (极简专业调整 + 真实胶片纯白曲线 + 实时取景窗) ---- */
static void render_palette(cv_t *cv,const gx9_ui_state_t *st)
{
    draw_header(cv,st,L(st,"调色盘","Palette"),0);
    draw_vectorscope(cv,18,56,398,364,st,cv->accent,0,1,-1);
    for(int i=0;i<2;i++){
        int y=56+i*186,focus=st->studio_row==(u32)i;
        fill_rrect(cv,432,y,414,178,12,focus?C_CARD_HI:C_CARD);
        stroke_rrect(cv,432,y,414,178,12,2,focus?cv->accent:C_BORDER);
        if(!i){
            for(int b=0;b<8;b++) fill_circle(cv,470+47*b,y+58,12,gx9_hsl_band_rgba(b));
        }else{
            for(int k=0;k<3;k++){
                int cx=551+88*k;
                fill_circle(cv,cx,y+58,24,gx9_hsl_band_rgba(5-2*k));
                fill_circle(cv,cx,y+58,16,C_WELL);
                fill_circle(cv,cx+gx9_fx.value[4+2*k],y+58-gx9_fx.value[5+2*k],4,C_TXT);
            }
        }
        draw_text_center(cv,2,639,y+100,390,i?L(st,"色彩分级","Color grading"):"HSL",focus?cv->accent:C_TXT);
    }
    draw_nav_bar(cv,st,"↑↓",L(st,"选择","Select"),"SET",L(st,"确认","Confirm"),"→",L(st,"进入","Open"),"DEL",L(st,"返回","Back"));
}

static void render_studio(cv_t *cv, const gx9_ui_state_t *st)
{
    static const char *const tones[3]    = { "阴影", "中间调", "高光" };
    static const char *const tones_en[3] = { "Shadows", "Midtones", "Highlights" };

    draw_header(cv, st, L(st, "色彩分级", "Color Grading"), 0);

    for (int i = 0; i < 3; i++) {
        int cx = 152 + 280 * i;
        int cy = 230;
        const int rad = 108;
        int active = (st->fx_row == (u32)i);

        fill_rrect(cv, cx - 132, 56, 264, 356, 14, active ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, cx - 132, 56, 264, 356, 14, active ? 2 : 1, active ? cv->accent : C_BORDER);
        draw_text_center(cv, 2u, cx, 66, 244, L(st, tones[i], tones_en[i]), active ? cv->accent : C_TXT);

        /* Saturated DaVinci-style color wheel aligned to BT.601 (cb = +x, cr = -y) */
        u32 rim_col = active ? cv->accent : RGBA(76, 84, 102, 255);
        int y_min = cy - rad - 1;
        int y_max = cy + rad + 1;
        for (int dy = y_min - cy; dy <= y_max - cy; dy++) {
            int py = cy + dy + cv->y_slide;
            if (py < cv->ry || py >= cv->ry + cv->rh) continue;
            u32 *row = cv->buf + (py - cv->ry) * cv->rw;
            for (int dx = -rad - 1; dx <= rad + 1; dx++) {
                int px = cx + dx;
                if (px < cv->rx || px >= cv->rx + cv->rw) continue;
                u32 d2 = (u32)(dx * dx + dy * dy);
                if (d2 > (u32)((rad + 1) * (rad + 1))) continue;

                /* Fast integer sqrt (0..109) */
                u32 n = d2, r_px = 0u, bit = 1u << 14;
                while (bit > n) bit >>= 2;
                while (bit != 0u) {
                    if (n >= r_px + bit) { n -= r_px + bit; r_px = (r_px >> 1) + bit; }
                    else { r_px >>= 1; }
                    bit >>= 2;
                }

                u32 col;
                if (dx == 0 && dy == 0) {
                    col = RGBA(255, 255, 255, 255);
                } else {
                    int dr = -359 * dy;
                    int dg = -88 * dx + 183 * dy;
                    int db = 454 * dx;
                    int mx = dr; if (dg > mx) mx = dg; if (db > mx) mx = db;
                    int mn = dr; if (dg < mn) mn = dg; if (db < mn) mn = db;
                    int span = mx - mn; if (span < 1) span = 1;
                    int inv = (255 << 16) / span;
                    int nr = ((dr - mn) * inv + 32768) >> 16;
                    int ng = ((dg - mn) * inv + 32768) >> 16;
                    int nb = ((db - mn) * inv + 32768) >> 16;

                    int t = ((int)r_px * 255) / (rad - 1);
                    if (t > 255) t = 255;
                    int sat_ease = 255 - (((255 - t) * (255 - t) + 128) >> 8);
                    int sat = (t + sat_ease) >> 1;
                    int rr = 255 - (((255 - nr) * sat + 128) >> 8);
                    int gg = 255 - (((255 - ng) * sat + 128) >> 8);
                    int bb = 255 - (((255 - nb) * sat + 128) >> 8);
                    if (rr < 0) rr = 0; else if (rr > 255) rr = 255;
                    if (gg < 0) gg = 0; else if (gg > 255) gg = 255;
                    if (bb < 0) bb = 0; else if (bb > 255) bb = 255;
                    col = RGBA(rr, gg, bb, 255);
                }

                /* Subtle center neutral crosshair */
                if (((dx >= -10 && dx <= 10 && dy == 0) || (dy >= -10 && dy <= 10 && dx == 0))) {
                    col = blend_rgba(col, RGBA(24, 28, 36, 255), 88u);
                }
                /* Crisp 1.5px anti-aliased wheel rim */
                if ((int)r_px == rad - 1) {
                    col = blend_rgba(col, rim_col, 220u);
                } else if ((int)r_px == rad) {
                    col = rim_col;
                } else if ((int)r_px > rad) {
                    col = blend_rgba(row[px - cv->rx], rim_col, 110u);
                }
                row[px - cv->rx] = col;
            }
        }

        int cb = (int)gx9_fx.value[4 + 2 * i];
        int cr = (int)gx9_fx.value[5 + 2 * i];
        if (cb < -9) cb = -9; else if (cb > 9) cb = 9;
        if (cr < -9) cr = -9; else if (cr > 9) cr = 9;
        int dot_x = cx + cb * 8;
        int dot_y = cy - cr * 8;

        if (cb != 0 || cr != 0) {
            draw_line(cv, cx, cy, dot_x, dot_y, 2, RGBA(18, 20, 26, 150));
        }
        fill_circle(cv, dot_x, dot_y, 9, active ? cv->accent : RGBA(244, 246, 250, 240));
        fill_circle(cv, dot_x, dot_y, 7, RGBA(10, 12, 16, 255));

        char buf[20];
        char *p = append_str(buf, "Cb ", buf + 18);
        p = append_int(p, cb, 1, buf + 18);
        p = append_str(p, "  Cr ", buf + 18);
        *append_int(p, cr, 1, buf + 18) = '\0';
        fill_rrect(cv, cx - 84, 358, 168, 32, 16, active ? RGBA(20, 24, 32, 255) : C_WELL);
        stroke_rrect(cv, cx - 84, 358, 168, 32, 16, 1, active ? cv->accent : C_BORDER);
        draw_text_center(cv, 1u, cx, 358 + (32 - font_lh(1u)) / 2, 160, buf, active ? cv->accent : C_TXT_SUB);
    }

    draw_nav_bar_ex(cv, st,
                    "←→",    L(st, "选择", "Select"),
                    "前拨轮", L(st, "水平", "Horiz"),
                    "后拨轮", L(st, "竖直", "Vert"),
                    "AEL",   L(st, "归零", "Reset"),
                    "DEL",   L(st, "返回", "Back"));
}


static void render_page_adjust(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "调整", "Adjust"), 0);
    int usc = ui_scale_val(st);
    int big = (usc >= 1) ? 1 : 0;
    u32 f_md = 2u;
    u32 f_sm = (usc >= 2) ? 2u : (big ? 1u : 0u);

    draw_tone_curve(cv,  18, 54, 198, 186, st, 1, big);
    draw_vectorscope(cv, 224, 54, 200, 186, st, cv->accent, 1, big, -1);

    /* Bottom-Left 1/4: Transparent preview (Vignette & Cool Edge moved to Texture page). */
    int lx = (int)ADJ_LV_X, ly = (int)ADJ_LV_Y, lw = (int)ADJ_LV_W, lh = (int)ADJ_LV_H;
    punch_transparent_rrect(cv, lx + 2, ly + 2, lw - 4, lh - 4, 10);
    stroke_rrect(cv, lx, ly, lw, lh, 12, 2, cv->accent);

    fill_rrect(cv, lx + 10, ly + 10, 106, 26, 13, RGBA(12, 14, 18, 195));
    fill_circle(cv, lx + 23, ly + 23, 4, C_RED);
    draw_text(cv, 0u, lx + 34, ly + 10 + (26 - font_lh(0u)) / 2, L(st, "实时取景", "Live View"), C_TXT);

    static const char * const adj_cn[8] = {
        "调色盘", "对比度", "阴影", "高光",
        "黑色阶", "白色阶", "饱和度", "基础曲线"
    };
    static const char * const adj_en[8] = {
        "Palette", "Contrast", "Shadows", "Highlights",
        "Blacks", "Whites", "Saturation", "Tone Curve"
    };
    int rx = 438, rw = 402, ry0 = 54, row_h = 51, gap = 4;
    u32 vis = 7u, sc = (st->adj_scroll > 1u) ? 1u : st->adj_scroll;

    for (u32 vi = 0u; vi < vis; vi++) {
        u32 idx = sc + vi;
        if (idx >= 8u) break;
        int y = ry0 + (int)vi * (row_h + gap);
        int foc = (st->adj_row == idx);
        fill_rrect(cv, rx, y, rw, row_h, 10, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, rx, y, rw, row_h, 10, foc ? 2 : 1, foc ? cv->accent : C_BORDER);

        int ty_top = y + (big ? 2 : 5);
        int sy_bar = y + (big ? 36 : 34);
        u32 f_row = f_md;
        draw_text(cv, f_row, rx + 14, (!idx || idx >= 7u) ? (y + (row_h - font_lh(f_row)) / 2) : ty_top,
                  L(st, adj_cn[idx], adj_en[idx]), C_TXT);

        char vbuf[24]; vbuf[0] = '\0';
        if (idx == 0u) {
            draw_text_right(cv,f_sm,rx+rw-14,y+(row_h-font_lh(f_sm))/2,"▶",cv->accent);
        } else if (idx <= 6u) {
            int v = 0;
            if      (idx == 1u) v = st->rec.contrast;
            else if (idx == 2u) v = st->rec.shadows;
            else if (idx == 3u) v = st->rec.highlights;
            else if (idx == 4u) v = st->rec.blacks;
            else if (idx == 5u) v = st->rec.whites;
            else                v = st->rec.saturation;
            *append_int(vbuf, v, 1, vbuf + 10) = '\0';
            draw_text_right(cv, f_row, rx + rw - 14, ty_top, vbuf, foc ? cv->accent : C_TXT_SUB);
            draw_slider_bar(cv, rx + 14, sy_bar, rw - 28, v, -9, 9, 1, cv->accent, foc, big);
        } else {
            draw_text_right(cv, f_sm, rx + rw - 14, y + (row_h - font_lh(f_sm)) / 2,
                            ui_is_en(st) ? g_tone_en[st->rec.tone_preset % GX9_TONE_PRESET_COUNT]
                                         : g_tone_cn[st->rec.tone_preset % GX9_TONE_PRESET_COUNT],
                            foc ? cv->accent : C_TXT_SUB);
        }
    }

    int sb_x = rx + rw + 6, sb_y = ry0, sb_h = (int)vis * (row_h + gap) - gap;
    fill_rrect(cv, sb_x, sb_y, 4, sb_h, 2, RGBA(34, 38, 48, 255));
    int thumb_h = (sb_h * (int)vis) / 8;
    int thumb_y = sb_y + (sb_h - thumb_h) * (int)sc;
    fill_rrect(cv, sb_x, thumb_y, 4, thumb_h, 2, cv->accent);

    draw_nav_bar(cv, st,
                 "↑↓",    L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "调节", "Adjust"),
                 L(st, "AE锁", "AEL"), L(st, "归零", "Reset"),
                 "DISP",  L(st, "预览", "Peek"));
}

/* ---- 12. Page 4: 8-BAND HSL ADJUST (HSL 调整 + 实时联动 24 色卡 + 广播级矢量图!) ---- */
static void render_page_hsl(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "HSL 调整", "HSL Adjust"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = (sc >= 2) ? 3u : (big ? 2u : 1u);
    u32 f_sm = big ? 1u : 0u;

    u32 band = st->hsl_band % GX9_HSL_BANDS;
    u32 bcol = gx9_hsl_band_rgba(band);

    draw_vectorscope(cv, 18, 54, 380, 214, st, cv->accent, 0, big, (int)band);

    int cx = 18, cy = 276, cw = 380, ch = 156;
    fill_rrect(cv, cx, cy, cw, ch, 12, C_WELL);
    stroke_rrect(cv, cx, cy, cw, ch, 12, 1, C_BORDER);
    draw_text(cv, f_sm, cx + 12, cy + 6, L(st, "24色标准色卡", "24-Patch ColorChecker"), C_TXT_SUB);
    draw_text_right(cv, 0u, cx + cw - 12, cy + 8,
                    ui_is_en(st) ? gx9_hsl_band_name(band) : gx9_hsl_band_name_cn(band), bcol);
    int pw = 54, ph = 24, pg = 6, px0 = cx + 14, py0 = cy + 34;
    for (u32 p = 0u; p < 24u; p++) {
        int r = (int)(p / 6u), c = (int)(p % 6u);
        int px = px0 + c * (pw + pg), py = py0 + r * (ph + pg);
        fill_rrect(cv, px, py, pw, ph, 4, st->cc24[p]);
        if (gx9_cc24_matches_band(p, band)) {
            stroke_rrect(cv, px - 1, py - 1, pw + 2, ph + 2, 5, 2, C_TXT);
        }
    }

    int rx = 414, rw = 432;
    int foc_band = (st->hsl_row == 0u);
    fill_rrect(cv, rx, 54, rw, 108, 12, foc_band ? C_CARD_HI : C_CARD);
    stroke_rrect(cv, rx, 54, rw, 108, 12, foc_band ? 2 : 1, foc_band ? cv->accent : C_BORDER);
    draw_text(cv, f_md, rx + 16, 62, L(st, "色段", "Band"), C_TXT);
    draw_text_right(cv, f_md, rx + rw - 16, 62,
                    ui_is_en(st) ? gx9_hsl_band_name(band) : gx9_hsl_band_name_cn(band), bcol);

    for (u32 i = 0u; i < GX9_HSL_BANDS; i++) {
        int bx = rx + 16 + (int)i * 51, by = 100;
        int is_b = (i == band);
        fill_rrect(cv, bx, by, 44, 48, 8, is_b ? RGBA(44, 48, 60, 255) : RGBA(24, 27, 34, 255));
        if (is_b) stroke_rrect(cv, bx, by, 44, 48, 8, 2, bcol);
        fill_circle(cv, bx + 22, by + 16, 8, gx9_hsl_band_rgba(i));
        draw_text_center(cv, 0u, bx + 22, by + 28, 42,
                         ui_is_en(st) ? gx9_hsl_band_name(i) : gx9_hsl_band_name_cn(i),
                         is_b ? C_TXT : C_TXT_SUB);
    }

    static const char * const hsl_cn[3] = { "色相", "饱和度", "明度" };
    static const char * const hsl_en[3] = { "Hue",  "Saturation", "Luminance" };
    int vals[3] = { st->rec.hsl_h[band], st->rec.hsl_s[band], st->rec.hsl_l[band] };
    for (u32 k = 0u; k < 3u; k++) {
        int y = 176 + (int)k * 86;
        int foc = (st->hsl_row == k + 1u);
        fill_rrect(cv, rx, y, rw, 76, 12, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, rx, y, rw, 76, 12, foc ? 2 : 1, foc ? bcol : C_BORDER);
        draw_text(cv, f_md, rx + 18, y + 10, L(st, hsl_cn[k], hsl_en[k]), C_TXT);
        char vb[12]; append_int(vb, vals[k], 1, vb + 10)[0] = '\0';
        draw_text_right(cv, f_md, rx + rw - 18, y + 10, vb, foc ? bcol : C_TXT_SUB);
        draw_slider_bar(cv, rx + 18, y + 48, rw - 36, vals[k], -9, 9, 1, bcol, foc, big);
    }

    draw_nav_bar(cv, st,
                 "↑↓",    L(st, "通道", "Row"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "调节", "Adjust"),
                 "AE锁",  L(st, "重置", "Reset"),
                 "DEL",   L(st, "返回", "Back"));
}

/* ---- 13. Page 5: DISPLAY (显示设置: 精简 6 项，主题与水印已移至个性化!) ---- */
static void render_page_interface(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "显示", "Display"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = (sc >= 2) ? 2u : (big ? 2u : 1u);
    u32 f_sm = big ? 1u : 0u;

    int lx = 18, ly = 54, lw = 318, lh = 380;
    fill_rrect(cv, lx, ly, lw, lh, 14, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 14, 1, C_BORDER);

    /* Live View / Custom 3:2 Minimalist HUD Miniature Preview */
    int mx = lx + 18, my = ly + 22, mw = lw - 36, mh = 180;
    fill_rrect(cv, mx, my, mw, mh, 10, RGBA(8, 10, 14, 255));
    int vcx = mx + mw / 2;
    if (st->prefs.custom_hud_on) {
        int pb = 22;
        int fx = mx + pb, fw = mw - pb * 2, fy = my + 8, fh = mh - 16;
        fill_rect(cv, fx, fy, fw, fh, RGBA(40, 50, 64, 255));
        fill_rrect(cv, mx + 4, my + 10, 14, 13, 3, RGBA(242, 245, 250, 255));
        if (st->prefs.lv_badge_on) fill_rrect(cv, mx + 4, my + 26, 14, 9, 2, cv->accent);
        for (int k = 0; k < 4; k++)
            fill_rect(cv, mx + 5, my + 48 + k * 16, 12, 3, RGBA(184, 192, 206, 255));
        int rx_b = mx + mw - pb / 2;
        stroke_circle(cv, rx_b, my + 20, 7, RGBA(48, 209, 88, 255));
        fill_circle(cv, rx_b, my + 20, 3, RGBA(238, 242, 248, 255));
        fill_rect(cv, rx_b - 1, my + 40, 2, 52, RGBA(140, 148, 164, 255));
        fill_circle(cv, rx_b, my + 62, 3, RGBA(255, 114, 34, 255));
        fill_rrect(cv, mx + mw - 18, my + 114, 14, 20, 3, RGBA(38, 42, 52, 255));
        fill_rrect(cv, mx + mw - 18, my + 138, 14, 20, 3, RGBA(38, 42, 52, 255));
        fill_rect(cv, fx + 14, fy + fh - 16, 36, 4, RGBA(242, 245, 250, 230));
        fill_rect(cv, fx + 60, fy + fh - 16, 28, 4, RGBA(242, 245, 250, 230));
        fill_rect(cv, fx + 60, fy + fh - 10, 28, 2, RGBA(255, 114, 34, 255));
        fill_rect(cv, fx + 98, fy + fh - 16, 32, 4, RGBA(210, 218, 230, 220));
        static const u8 mh_bars[12] = { 3, 6, 10, 14, 16, 15, 12, 11, 13, 9, 5, 3 };
        for (int b = 0; b < 12; b++) {
            int bh = (int)mh_bars[b];
            fill_rect(cv, fx + fw - 56 + b * 4, fy + fh - 6 - bh, 3, bh, RGBA(236, 240, 246, 225));
        }
        draw_text_center(cv, 0u, vcx, my + 60, fw - 12, L(st, "极简 3:2 HUD", "Minimal 3:2 HUD"), C_TXT);
    } else {
        fill_rect(cv, mx + 46, my + 10, mw - 92, mh - 20, RGBA(44, 52, 66, 255));
        fill_rrect(cv, mx + 9, my + 12, 26, 22, 5, RGBA(176, 56, 56, 255));
        draw_text_center(cv, 0u, mx + 22, my + 12 + (22 - font_lh(0u)) / 2, 24, "A", C_TXT);
        draw_text_center(cv, f_sm, vcx, my + (mh - font_lh(f_sm)) / 2, mw - 98, L(st, "原厂 4:3 取景", "Stock 4:3 Live"), C_TXT_SUB);
    }

    draw_text(cv, f_sm, lx + 20, ly + 222, L(st, "取景操作", "Live View Shortcuts"), C_TXT_SUB);
    fill_rrect(cv, lx + 18, ly + 256, lw - 36, 104, 10, C_WELL);
    stroke_rrect(cv, lx + 18, ly + 256, lw - 36, 104, 10, 1, C_BORDER);
    draw_text_wrap(cv, 0u, lx + 30, ly + 268, lw - 60, 24, 3,
                   L(st, "长按 MENU 进入 NOVA 界面\n系统 ▶ 按键绑定",
                         "Hold MENU: NOVA Home\nSystem ▶ Shortcuts"),
                   C_TXT_SUB);

    /* Right Settings List (6 spacious 58px rows; Screen Color Cal moved here from System!) */
    int rx = 352, rw = 494, ry0 = 54, rh = 58, gap = 6;
    static const char * const if_cn[6] = {
        "语言", "操作导航",
        "HUD LUT 图标", "极简取景 HUD", "屏显校色", "进入动画"
    };
    static const char * const if_en[6] = {
        "Language", "Nav Bar",
        "HUD LUT Badge", "Minimal HUD", "LCD match", "Animation"
    };
    for (u32 row = 0u; row < 6u; row++) {
        int y = ry0 + (int)row * (rh + gap);
        int foc = (st->iface_row == row);
        fill_rrect(cv, rx, y, rw, rh, 12, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, rx, y, rw, rh, 12, foc ? 2 : 1, foc ? cv->accent : C_BORDER);
        int ty_c = y + (rh - font_lh(f_md)) / 2;
        draw_text(cv, f_md, rx + 20, ty_c, L(st, if_cn[row], if_en[row]), C_TXT);

        if (row == 0u) {
            draw_text_right(cv, f_md, rx + rw - 18, ty_c,
                            ui_is_en(st) ? "English" : "简体中文", foc ? cv->accent : C_TXT_SUB);
        } else if (row == 1u) {
            draw_text_right(cv, f_md, rx + rw - 18, ty_c,
                            ui_is_en(st) ? g_nav_names_en[st->prefs.nav_mode % UI_NAV_COUNT]
                                         : g_nav_names_cn[st->prefs.nav_mode % UI_NAV_COUNT],
                            foc ? cv->accent : C_TXT_SUB);
        } else if (row == 2u) {
            draw_toggle(cv, rx + rw - (big ? 70 : 66), y + (rh - (big ? 28 : 26)) / 2,
                        st->prefs.lv_badge_on ? 1 : 0, cv->accent, big);
        } else if (row == 3u) {
            draw_toggle(cv, rx + rw - (big ? 70 : 66), y + (rh - (big ? 28 : 26)) / 2,
                        st->prefs.custom_hud_on ? 1 : 0, cv->accent, big);
        } else if (row == 4u) {
            draw_text_right(cv, f_sm, rx + rw - 18, y + (rh - font_lh(f_sm)) / 2,
                            "24 / sRGB  ▶", foc ? cv->accent : C_TXT_SUB);
        } else {
            draw_toggle(cv,rx+rw-70,y+(rh-28)/2,st->prefs.anim_on,cv->accent,big);
        }
    }

    draw_nav_bar(cv, st,
                 "↑↓",    L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "更改", "Change"),
                 "SET",   L(st, "切换", "Toggle"),
                 "DEL",   L(st, "返回", "Back"));
}

static const char * const g_grid_cn[HUD_GRID_COUNT] = { "关闭", "三分法", "4x4 网格", "对角线", "黄金分割" };
static const char * const g_grid_en[HUD_GRID_COUNT] = { "Off", "Thirds", "4x4 Grid", "Diagonals", "Golden" };

static void draw_assist_grid_lines(cv_t *cv, int fx, int fy, int fw, int fh, u8 hud_grid)
{
    u32 gc = RGBA(248, 250, 254, 90);
    if (hud_grid == HUD_GRID_THIRDS) {
        fill_rect(cv, fx + fw / 3, fy, 1, fh, gc);
        fill_rect(cv, fx + (fw * 2) / 3, fy, 1, fh, gc);
        fill_rect(cv, fx, fy + fh / 3, fw, 1, gc);
        fill_rect(cv, fx, fy + (fh * 2) / 3, fw, 1, gc);
    } else if (hud_grid == HUD_GRID_GRID16) {
        for (int k = 1; k <= 3; k++) {
            fill_rect(cv, fx + (fw * k) / 4, fy, 1, fh, gc);
            fill_rect(cv, fx, fy + (fh * k) / 4, fw, 1, gc);
        }
    } else if (hud_grid == HUD_GRID_GOLDEN) {
        fill_rect(cv, fx + (fw * 382) / 1000, fy, 1, fh, gc);
        fill_rect(cv, fx + (fw * 618) / 1000, fy, 1, fh, gc);
        fill_rect(cv, fx, fy + (fh * 382) / 1000, fw, 1, gc);
        fill_rect(cv, fx, fy + (fh * 618) / 1000, fw, 1, gc);
    } else if (hud_grid == HUD_GRID_DIAG) {
        draw_line(cv, fx, fy, fx + fw - 1, fy + fh - 1, 1, gc);
        draw_line(cv, fx + fw - 1, fy, fx, fy + fh - 1, 1, gc);
    }
}

static void render_page_assist(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "拍摄辅助", "Assist"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = (sc >= 2) ? 2u : (big ? 2u : 1u);
    u32 f_sm = big ? 1u : 0u;

    /* Left Card: Miniature 4:3 Assist + Grid + Edge Level Preview */
    int lx = 18, ly = 54, lw = 318, lh = 380;
    fill_rrect(cv, lx, ly, lw, lh, 14, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 14, 1, C_BORDER);

    int mx = lx + 18, my = ly + 22, mw = lw - 36, mh = 180;
    fill_rrect(cv, mx, my, mw, mh, 10, RGBA(8, 10, 14, 255));
    int pb = 18, fx = mx + pb, fw = mw - pb * 2, fy = my + 8, fh = mh - 16;
    u32 bg_lv = (st->assist_mode == ASSIST_NIGHT_RED) ? RGBA(56, 22, 24, 255) : RGBA(38, 48, 62, 255);
    fill_rect(cv, fx, fy, fw, fh, bg_lv);

    if (st->assist_mode == ASSIST_FALSE_COLOR) {
        static const u32 fc[4] = { RGBA(62,126,220,170), RGBA(72,196,120,170), RGBA(240,196,68,170), RGBA(224,78,72,170) };
        for (int b = 0; b < 4; b++) fill_rect(cv, fx + 18 + b * (fw - 36) / 4, fy + fh - 44, (fw - 36) / 4 - 2, 16, fc[b]);
    } else if (st->assist_mode == ASSIST_CLIPPING) {
        for (int z = 0; z < 6; z++) fill_rect(cv, fx + 24 + z * 16, fy + 24 + (z & 1) * 8, 8, 14, RGBA(232, 82, 76, 210));
    }

    draw_assist_grid_lines(cv, fx, fy, fw, fh, st->hud_grid);

    if (st->hud_level_on) {
        u32 lc = RGBA(48, 209, 88, 235);
        int lcx = fx + fw / 2, lcy = fy + fh - 16;
        fill_rect(cv, lcx - 48, lcy, 96, 1, lc);
        stroke_circle(cv, lcx, lcy, 6, lc);
        fill_circle(cv, lcx, lcy, 2, lc);
        int rvx = fx + fw - 12, rvy = fy + fh / 2;
        fill_rect(cv, rvx, rvy - 34, 1, 68, lc);
        stroke_circle(cv, rvx, rvy, 6, lc);
        fill_circle(cv, rvx, rvy, 2, lc);
    }

    draw_text(cv, f_sm, lx + 20, ly + 220, L(st, "当前状态", "Active Status"), C_TXT_SUB);
    fill_rrect(cv, lx + 18, ly + 254, lw - 36, 106, 10, C_WELL);
    stroke_rrect(cv, lx + 18, ly + 254, lw - 36, 106, 10, 1, C_BORDER);
    draw_text(cv, 0u, lx + 30, ly + 266, L(st, "测光辅助", "Assist"), C_TXT_DIM);
    draw_text_right(cv, 0u, lx + lw - 30, ly + 266,
                    ui_is_en(st) ? g_assist_names_en[st->assist_mode % ASSIST_COUNT]
                                 : g_assist_names_cn[st->assist_mode % ASSIST_COUNT],
                    (st->assist_mode != ASSIST_OFF) ? C_RED : C_TXT_SUB);
    draw_text(cv, 0u, lx + 30, ly + 296, L(st, "水平仪", "Level"), C_TXT_DIM);
    draw_text_right(cv, 0u, lx + lw - 30, ly + 296,
                    st->hud_level_on ? L(st, "开启", "On") : L(st, "关闭", "Off"),
                    st->hud_level_on ? C_GREEN : C_TXT_SUB);
    draw_text(cv, 0u, lx + 30, ly + 326, L(st, "构图线", "Grid"), C_TXT_DIM);
    draw_text_right(cv, 0u, lx + lw - 30, ly + 326,
                    ui_is_en(st) ? g_grid_en[st->hud_grid % HUD_GRID_COUNT]
                                 : g_grid_cn[st->hud_grid % HUD_GRID_COUNT],
                    (st->hud_grid != HUD_GRID_OFF) ? cv->accent : C_TXT_SUB);

    for (u32 row = 0u; row < 5u; row++) {
        int y = 54 + (int)row * 78;
        int focus = (st->assist_row == row);
        fill_rrect(cv, 352, y, 494, 68, 12, focus ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, 352, y, 494, 68, 12, focus ? 2 : 1, focus ? cv->accent : C_BORDER);
        const char *title = (row < 3u) ? (ui_is_en(st) ? g_assist_names_en[row + 1u] : g_assist_names_cn[row + 1u]) :
                            (row == 3u) ? L(st, "HUD 水平仪", "HUD Level") :
                                          L(st, "构图线", "Grid Lines");
        draw_text(cv, f_md, 372, y + (68 - font_lh(f_md)) / 2, title, C_TXT);
        if (row < 4u) {
            int on = (row < 3u) ? (st->assist_mode == row + 1u) : (st->hud_level_on ? 1 : 0);
            draw_toggle(cv, 846 - (big ? 74 : 70), y + (68 - (big ? 28 : 26)) / 2, on, cv->accent, big);
        } else {
            char gb[32];
            char *gp = append_str(gb, ui_is_en(st) ? g_grid_en[st->hud_grid % HUD_GRID_COUNT]
                                                   : g_grid_cn[st->hud_grid % HUD_GRID_COUNT], gb + 24);
            gp = append_str(gp, "  ▶", gb + 30);
            *gp = '\0';
            draw_text_right(cv, f_sm, 828, y + (58 - font_lh(f_sm)) / 2, gb,
                            (st->hud_grid != HUD_GRID_OFF || focus) ? cv->accent : C_TXT_SUB);
        }
    }

    draw_nav_bar(cv, st,
                 "↑↓",          L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "切换", "Change"),
                 "SET",         L(st, "开关/进入", "Toggle/Open"),
                 "DEL",         L(st, "返回", "Back"));
}

static void render_page_grid(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "构图线", "Grid Lines"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = (sc >= 2) ? 2u : (big ? 2u : 1u);
    u32 f_sm = big ? 1u : 0u;

    int lx = 18, ly = 54, lw = 318, lh = 380;
    fill_rrect(cv, lx, ly, lw, lh, 14, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 14, 1, C_BORDER);

    int mx = lx + 18, my = ly + 22, mw = lw - 36, mh = 180;
    fill_rrect(cv, mx, my, mw, mh, 10, RGBA(8, 10, 14, 255));
    int pb = 18, fx = mx + pb, fw = mw - pb * 2, fy = my + 8, fh = mh - 16;
    fill_rect(cv, fx, fy, fw, fh, RGBA(38, 48, 62, 255));
    draw_assist_grid_lines(cv, fx, fy, fw, fh, st->hud_grid);

    draw_text(cv, f_sm, lx + 20, ly + 220, L(st, "当前构图线", "Active Grid"), C_TXT_SUB);
    fill_rrect(cv, lx + 18, ly + 254, lw - 36, 106, 10, C_WELL);
    stroke_rrect(cv, lx + 18, ly + 254, lw - 36, 106, 10, 1, st->hud_grid ? cv->accent : C_BORDER);
    draw_text(cv, f_md, lx + 30, ly + 272,
              ui_is_en(st) ? g_grid_en[st->hud_grid % HUD_GRID_COUNT]
                           : g_grid_cn[st->hud_grid % HUD_GRID_COUNT],
              st->hud_grid ? cv->accent : C_TXT);
    draw_text(cv, 0u, lx + 30, ly + 320, L(st, "实装于取景 HUD 叠层", "Displayed on Live View HUD"), C_TXT_DIM);

    for (u32 row = 0u; row < HUD_GRID_COUNT; row++) {
        int y = 54 + (int)row * 78;
        int focus = (st->grid_row == row);
        int on = (st->hud_grid == row);
        fill_rrect(cv, 352, y, 494, 68, 12, focus ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, 352, y, 494, 68, 12, focus ? 2 : 1, focus ? cv->accent : C_BORDER);
        draw_text(cv, f_md, 372, y + (68 - font_lh(f_md)) / 2,
                  ui_is_en(st) ? g_grid_en[row] : g_grid_cn[row], C_TXT);
        draw_toggle(cv, 846 - (big ? 74 : 70), y + (68 - (big ? 28 : 26)) / 2, on, cv->accent, big);
    }

    draw_nav_bar(cv, st,
                 "↑↓",          L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "切换", "Cycle"),
                 "SET",         L(st, "确认", "Select"),
                 "DEL",         L(st, "返回", "Back"));
}

/* ---- 13b. Page 11: PERSONALIZATION (个性化: 主题颜色 / 直出水印 / 水印编辑) ---- */
static void render_page_personal(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "个性化", "Personalize"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = (sc >= 2) ? 2u : (big ? 2u : 1u);
    u32 f_sm = big ? 1u : 0u;

    int lx = 18, ly = 54, lw = 318, lh = 380;
    fill_rrect(cv, lx, ly, lw, lh, 14, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 14, 1, C_BORDER);

    draw_text(cv, f_sm, lx + 20, ly + 22, L(st, "主题颜色 (8 色)", "Theme Colors (8)"), C_TXT_SUB);
    for (u32 i = 0u; i < UI_THEME_COUNT; i++) {
        int col = (int)(i & 3u), row = (int)(i >> 2);
        int sx = lx + 48 + col * 74;
        int sy = ly + 82 + row * 56;
        if (st->prefs.theme == i) stroke_circle(cv, sx, sy, 20, C_TXT);
        fill_circle(cv, sx, sy, 15, g_theme_colors[i]);
    }
    const char *tn = ui_is_en(st) ? g_theme_names_en[st->prefs.theme % UI_THEME_COUNT]
                                  : g_theme_names_cn[st->prefs.theme % UI_THEME_COUNT];
    draw_text_center(cv, f_md, lx + lw / 2, ly + 186, lw - 32, tn, cv->accent);

    fill_rect(cv, lx + 20, ly + 236, lw - 40, 1, C_BORDER);

    /* Watermark Status Pill */
    fill_rrect(cv, lx + 18, ly + 256, lw - 36, 100, 12, C_WELL);
    stroke_rrect(cv, lx + 18, ly + 256, lw - 36, 100, 12, 1, st->wm.enabled ? cv->accent : C_BORDER);
    draw_text(cv, f_sm, lx + 32, ly + 270, L(st, "直出水印", "Watermark"), C_TXT_SUB);
    draw_text(cv, f_md, lx + 32, ly + 306,
              st->wm.enabled ? (ui_is_en(st) ? g_wm_style_en[st->wm.style % WM_STYLE_COUNT]
                                             : g_wm_style_cn[st->wm.style % WM_STYLE_COUNT])
                             : L(st, "已关闭", "Off"),
              st->wm.enabled ? cv->accent : C_TXT_DIM);

    /* Right Settings List (3 spacious 88px cards) */
    int rx = 352, rw = 494, ry0 = 54, rh = 86, gap = 12;
    static const char * const per_cn[3] = { "主题颜色", "直出水印", "水印编辑" };
    static const char * const per_en[3] = { "Theme Color", "Watermark", "WM Editor" };
    static const char * const per_sub_cn[3] = {
        "切换界面主题强调色",
        "拍摄 JPEG 自动加画框与参数",
        "自定义水印样式、位置与 EXIF"
    };
    static const char * const per_sub_en[3] = {
        "Switch global UI accent color",
        "Auto frame & stamp on still JPEGs",
        "Customize frame style, position & EXIF"
    };
    for (u32 row = 0u; row < 3u; row++) {
        int y = ry0 + (int)row * (rh + gap);
        int foc = (st->personal_row == row);
        fill_rrect(cv, rx, y, rw, rh, 14, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, rx, y, rw, rh, 14, foc ? 2 : 1, foc ? cv->accent : C_BORDER);
        draw_text(cv, f_md, rx + 22, y + 14, L(st, per_cn[row], per_en[row]), C_TXT);
        draw_text_clip(cv, 0u, rx + 22, y + 50, rw - 160, L(st, per_sub_cn[row], per_sub_en[row]), C_TXT_DIM);

        if (row == 0u) {
            int tw = measure_text(f_md, tn);
            fill_circle(cv, rx + rw - 32 - tw, y + rh / 2, 8, cv->accent);
            draw_text_right(cv, f_md, rx + rw - 20, y + (rh - font_lh(f_md)) / 2, tn, foc ? cv->accent : C_TXT_SUB);
        } else if (row == 1u) {
            draw_toggle(cv, rx + rw - (big ? 74 : 70), y + (rh - (big ? 28 : 26)) / 2,
                        st->wm.enabled ? 1 : 0, cv->accent, big);
        } else {
            draw_text_right(cv, f_md, rx + rw - 20, y + (rh - font_lh(f_md)) / 2, "▶", foc ? cv->accent : C_TXT_SUB);
        }
    }

    draw_nav_bar(cv, st,
                 "↑↓",    L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "更改", "Change"),
                 "SET",   L(st, "进入/切换", "Enter"),
                 "DEL",   L(st, "返回", "Back"));
}

/* ---- 14. Page 6: WATERMARK EDITOR (无裁切画框预览 + 光圈 / 快门 / ISO 参数!) ---- */
static void render_page_watermark(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "直出水印", "Watermark"), 0);
    int usc = ui_scale_val(st);
    int big = (usc >= 1) ? 1 : 0;
    u32 f_md = 2u;

    int px = 18, py = 54, pw = 392, ph = 380;
    fill_rrect(cv, px, py, pw, ph, 14, C_CARD);
    stroke_rrect(cv, px, py, pw, ph, 14, 1, C_BORDER);
    draw_text(cv, (usc >= 2) ? 2u : f_md, px + 18, py + 10, L(st, "直出样张预览", "Direct-Out Preview"), C_TXT);

    int fx0 = px + 18, fy0 = py + 48, fw0 = 356, fh0 = 266;
    int is_fuji  = (st->wm.enabled && st->wm.style == WM_STYLE_FUJI_WHITE);
    int is_hassy = (st->wm.enabled && st->wm.style == WM_STYLE_HASSY_WHITE);
    int is_dark  = (st->wm.enabled && st->wm.style == WM_STYLE_DARK_BAR);
    int is_bar   = (is_fuji || is_hassy || is_dark);
    int is_white = (is_fuji || is_hassy);
    int pad = is_hassy ? 8 : 6; /* Equal narrow Left = Right = Top border matching real 20MP JPEG! */
    int bh  = is_hassy ? ((st->wm.size == WM_SIZE_LARGE) ? 62 : ((st->wm.size == WM_SIZE_SMALL) ? 52 : 57))
                       : ((st->wm.size == WM_SIZE_LARGE) ? 36 : ((st->wm.size == WM_SIZE_SMALL) ? 28 : 32));

    /* Equal 3-Side Narrow Frame Preview (pad_left == pad_right == pad_top, 1:1 with real output!) */
    int ix = fx0, iy = fy0, iw = fw0, ih = fh0;
    if (is_bar) {
        u32 bgc = is_dark ? RGBA(18, 19, 24, 255) : (is_hassy ? RGBA(244, 244, 242, 255) : RGBA(248, 248, 248, 255));
        fill_rect(cv, fx0, fy0, fw0, fh0, bgc);
        ix = fx0 + pad;
        iy = fy0 + pad;
        iw = fw0 - pad * 2;
        ih = fh0 - pad - bh;
    }

    int sky_h = ih * 58 / 100;
    for (int band = 0; band < 12; band++) {
        int by0 = iy + (band * sky_h) / 12, by1 = iy + ((band + 1) * sky_h) / 12;
        int r = 34 + band * 15, g = 46 + band * 9;
        int b = 88 + band * 2 - (band > 7 ? (band - 7) * 10 : 0);
        fill_rect(cv, ix, by0, iw, by1 - by0, RGBA(r, g, b, 255));
    }
    fill_circle(cv, ix + iw * 68 / 100, iy + sky_h - 16, 20, RGBA(252, 206, 120, 255));
    fill_rect(cv, ix, iy + sky_h, iw, ih - sky_h, RGBA(26, 32, 44, 255));
    for (int x = 0; x < iw; x++) {
        int d1 = x - (iw * 34 / 100); if (d1 < 0) d1 = -d1;
        int m1 = 38 - (d1 * 38) / 130; if (m1 < 5) m1 = 5;
        int d2 = x - (iw * 80 / 100); if (d2 < 0) d2 = -d2;
        int m2 = 24 - (d2 * 24) / 110; if (m2 < 4) m2 = 4;
        int mh = (m1 > m2) ? m1 : m2;
        fill_rect(cv, ix + x, iy + sky_h - mh, 1, mh + 3, RGBA(34, 40, 56, 255));
        int d3 = x - (iw * 16 / 100); if (d3 < 0) d3 = -d3;
        int m3 = 18 - (d3 * 18) / 110; if (m3 < 2) m3 = 2;
        fill_rect(cv, ix + x, iy + sky_h - m3, 1, m3 + 5, RGBA(18, 22, 32, 255));
    }
    for (int r = 0; r < 5; r++) {
        fill_rect(cv, ix + iw * 68 / 100 - 16 + r * 3, iy + sky_h + 14 + r * 11,
                  32 - r * 5, 3, RGBA(246, 190, 108, 170));
    }
    if (is_bar) {
        stroke_rrect(cv, ix - 1, iy - 1, iw + 2, ih + 2, 1, 1,
                     is_white ? RGBA(214, 216, 220, 255) : RGBA(54, 58, 68, 255));
    }

    u8 content=(st->lut_enabled&&st->rec.strength&&st->film_name&&*st->film_name)?st->wm.content:WM_CONTENT_GX9_ONLY;
    const char *fname = (st->film_name && *st->film_name) ? st->film_name : "Classic Chrome";
    char exif_s[40];
    int has_exif = gx9_wm_format_exif(&st->wm, &st->live_exif, exif_s, sizeof(exif_s));

    if (st->wm.enabled) {
        if(st->wm.style>=WM_NEW_YEAR){
            u8 mask[356];
            int start=cv->ry-iy;
            if(start<ih-122)start=ih-122;
            for(int j=start;j<ih && j+iy<cv->ry+cv->rh;j++){
                for(int x=0;x<356;x++)mask[x]=0;
                gx9_post_apply_watermark_orient(mask,0,0,356,1,356,j,ih,&st->wm,0,"","",&st->live_exif,0);
                for(int x=0;x<356;x++)if(mask[x])
                    fill_rect(cv,ix+x,iy+j,1,1,st->wm.style==WM_OVERLAY?RGBA(255,255,255,mask[x]):RGBA(255,232,176,mask[x]));
            }
        }else         if (is_hassy) {
            /* Miniature M43 Crest + Hasselblad Centered Architectural Layout! */
            int by = fy0 + fh0 - bh;
            int cx = fx0 + fw0 / 2;
            if(st->logo){
                for(int y=0;y<16;y++)for(int x=0;x<77;x++){
                    int v=gx9_logo_sample(x*7+3,y*7+3);
                    if(v)fill_rect(cv,cx-38+x,by+y,1,1,v==2?RGBA(220,22,28,255):C_CARD);
                }
            }else if (g_pack.m43_ptr) {
                blit_alpha_mask4_scaled(cv, g_pack.m43_ptr, cx - 12, by + 3, 24, 14, RGBA(22, 24, 28, 255));
            } else {
                for (int b = 0; b < 4; b++) fill_rect(cv, cx - 10 + b * 6, by + 4, 3, 10, RGBA(22, 24, 28, 255));
            }
            char ms[48]; char *mp = ms, *me = ms + 46;
            if (content == WM_CONTENT_GX9_ONLY) mp = append_str(mp, "LUMIX DC-GX9", me);
            else if (content == WM_CONTENT_FILM_ONLY) mp = append_str(mp, fname, me);
            else if (content == WM_CONTENT_NOVA_FILM) { mp = append_str(mp, "NOVA , ", me); mp = append_str(mp, fname, me); }
            else { mp = append_str(mp, "DC-GX9 , ", me); mp = append_str(mp, fname, me); }
            *mp = '\0';
            draw_text_center(cv, 0u, cx, by + 18, fw0 - 20, ms, RGBA(32, 34, 40, 255));
            draw_text_center(cv, 0u, cx, by + 36, fw0 - 20,
                             has_exif ? exif_s : "@LUMIX DC-GX9", RGBA(96, 102, 114, 255));
        } else if (is_bar) {
            /* Miniature Ref Image 1: Fuji Slim 3-Side + Left Bold Brand + Right Orange/Gold Dot + EXIF */
            int by = fy0 + fh0 - bh;
            int cy = by + bh / 2;
            const char *ls = (content == WM_CONTENT_NOVA_FILM) ? "NOVA" :
                             (content == WM_CONTENT_FILM_ONLY) ? fname : "LUMIX";
            draw_text_clip(cv, 0u, ix, cy - font_lh(0u) / 2, 110, ls,
                           is_white ? RGBA(20, 22, 26, 255) : C_TXT);
            if (content != WM_CONTENT_FILM_ONLY) {
                int lw = measure_text(0u, ls);
                fill_rect(cv, ix + lw + 6, cy - 6, 3, 12, is_white ? C_RED : C_AMBER);
                draw_text_clip(cv, 0u, ix + lw + 13, cy - font_lh(0u) / 2, 68,
                               (content == WM_CONTENT_NOVA_FILM) ? "FILM" : "GX9",
                               is_white ? RGBA(76, 82, 94, 255) : C_TXT_SUB);
            }
            const char *rs = has_exif ? exif_s :
                             ((content == WM_CONTENT_GX9_ONLY) ? st->date_str :
                              (content == WM_CONTENT_FILM_ONLY ? "LUMIX GX9" : fname));
            int rw = measure_text(0u, rs);
            if (rw > 180) rw = 180;
            draw_text_right(cv, 0u, ix + iw, cy - font_lh(0u) / 2, rs,
                            is_white ? RGBA(30, 32, 38, 255) : C_TXT);
            fill_circle(cv, ix + iw - rw - 9, cy, 4, is_white ? C_ORANGE : C_AMBER);
        } else {
            char line[72]; char *lp = line, *le = line + 70;
            if (st->wm.style == WM_STYLE_DATE) lp = append_str(lp, st->date_str[0] ? st->date_str : "'26 12 13", le);
            else {
                if (content == WM_CONTENT_GX9_ONLY) lp = append_str(lp, "LUMIX DC-GX9", le);
                else if (content == WM_CONTENT_FILM_ONLY) lp = append_str(lp, fname, le);
                else if (content == WM_CONTENT_NOVA_FILM) { lp = append_str(lp, "NOVA | ", le); lp = append_str(lp, fname, le); }
                else { lp = append_str(lp, "LUMIX GX9 | ", le); lp = append_str(lp, fname, le); }
                if (has_exif) { lp = append_str(lp, " | ", le); lp = append_str(lp, exif_s, le); }
            }
            *lp = '\0';
            int ty = iy + ih - 24;
            u32 wcol = (st->wm.style == WM_STYLE_DATE) ? C_ORANGE : RGBA(248, 250, 255, 238);
            if (st->wm.pos == WM_POS_BL) draw_text_clip(cv, 0u, ix + 10, ty, iw - 20, line, wcol);
            else if (st->wm.pos == WM_POS_CENTER) draw_text_center(cv, 0u, ix + iw / 2, ty, iw - 20, line, wcol);
            else draw_text_right(cv, 0u, ix + iw - 10, ty, line, wcol);
        }
    } else {
        fill_rrect(cv, fx0 + fw0 / 2 - 58, fy0 + fh0 / 2 - 17, 116, 34, 17, RGBA(14, 16, 20, 205));
        draw_text_center(cv, 1u, fx0 + fw0 / 2, fy0 + fh0 / 2 - 11, 108, L(st, "水印关闭", "WM Off"), C_TXT_SUB);
    }
    stroke_rrect(cv, fx0, fy0, fw0, fh0, 4, 1, C_BORDER_HI);
    draw_text(cv, 0u, px + 18, py + 328,
              is_bar ? L(st, "三边等距窄框 · 自适应横竖拍 · 仅写 JPEG", "Equal 3-Side Frame · Auto Portrait · JPEG")
                     : L(st, "自适应横竖拍 · 仅写 JPEG，RAW 无损", "Auto Portrait · JPEG Only · RAW Untouched"), C_TXT_DIM);

    /* Right 8-Row Scrollable Watermark Editor (7 visible + accent scrollbar!) */
    int rx = 424, rw = 414, ry0 = 54, rh = 51, gap = 4;
    static const char * const wm_cn[8] = {
        "直出水印", "水印样式", "水印位置", "显示内容",
        "水印字号", "光圈参数", "快门参数", "ISO 参数"
    };
    static const char * const wm_en[8] = {
        "Watermark", "Style", "Position", "Content",
        "Text Size", "Aperture", "Shutter", "ISO"
    };
    u32 vis = 7u, sc = (st->wm_scroll > 1u) ? 1u : st->wm_scroll;
    for (u32 vi = 0u; vi < vis; vi++) {
        u32 row = sc + vi;
        if (row >= 8u) break;
        int y = ry0 + (int)vi * (rh + gap);
        int foc = (st->wm_row == row);
        fill_rrect(cv, rx, y, rw, rh, 10, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, rx, y, rw, rh, 10, foc ? 2 : 1, foc ? cv->accent : C_BORDER);
        int ty_c = y + (rh - font_lh(f_md)) / 2;
        draw_text(cv, f_md, rx + 16, ty_c, (row==2&&st->wm.style==WM_STYLE_HASSY_WHITE)?L(st,"水印图标","Logo"):L(st, wm_cn[row], wm_en[row]), C_TXT);

        if(st->wm.style>=WM_NEW_YEAR && row>=2 && row!=4){
            draw_text_right(cv,f_md,rx+rw-16,ty_c,row==2?L(st,"底部居中","Bottom center"):row==3&&st->wm.style==WM_OVERLAY?"EXIF":"—",C_TXT_DIM);
            continue;
        }
        if (row == 0u) {
            draw_toggle(cv, rx + rw - (big ? 70 : 66), y + (rh - (big ? 28 : 26)) / 2,
                        st->wm.enabled ? 1 : 0, cv->accent, big);
        } else if (row == 1u) {
            draw_text_right(cv, f_md, rx + rw - 16, ty_c,
                            ui_is_en(st) ? g_wm_style_en[st->wm.style % WM_STYLE_COUNT]
                                         : g_wm_style_cn[st->wm.style % WM_STYLE_COUNT],
                            foc ? cv->accent : C_TXT_SUB);
        } else if (row == 2u) {
            if(st->wm.style==WM_STYLE_HASSY_WHITE){
                draw_text_right(cv,f_md,rx+rw-16,ty_c,st->logo?"LUMIX":"M43",foc?cv->accent:C_TXT);
                continue;
            }
            int bar_m = (st->wm.style == WM_STYLE_FUJI_WHITE || st->wm.style == WM_STYLE_HASSY_WHITE || st->wm.style == WM_STYLE_DARK_BAR);
            draw_text_right(cv, f_md, rx + rw - 16, ty_c,
                            bar_m ? L(st, "底部留白", "Footer")
                                  : (ui_is_en(st) ? g_wm_pos_en[st->wm.pos % WM_POS_COUNT]
                                                  : g_wm_pos_cn[st->wm.pos % WM_POS_COUNT]),
                            bar_m ? C_TXT_DIM : (foc ? cv->accent : C_TXT_SUB));
        } else if (row == 3u) {
            int dm = (st->wm.style == WM_STYLE_DATE);
            draw_text_right(cv, f_md, rx + rw - 16, ty_c,
                            dm ? L(st, "相机日期", "Date")
                               : (ui_is_en(st) ? g_wm_content_en[st->wm.content % WM_CONTENT_COUNT]
                                               : g_wm_content_cn[st->wm.content % WM_CONTENT_COUNT]),
                            dm ? C_TXT_DIM : (foc ? cv->accent : C_TXT_SUB));
        } else if (row == 4u) {
            draw_text_right(cv, f_md, rx + rw - 16, ty_c,
                            ui_is_en(st) ? g_wm_size_en[st->wm.size % WM_SIZE_COUNT]
                                         : g_wm_size_cn[st->wm.size % WM_SIZE_COUNT],
                            foc ? cv->accent : C_TXT_SUB);
        } else if (row == 5u) {
            char vbuf[24];
            const char *lbl = (st->wm.ap_idx == WM_EXIF_OFF) ? L(st, "关闭", "Off")
                            : (st->wm.ap_idx == WM_EXIF_AUTO ? L(st, "自动", "Auto") : gx9_wm_ap_label(st->wm.ap_idx));
            if (st->wm.ap_idx == WM_EXIF_AUTO && st->live_exif.av_ok) {
                char tmp[12]; gx9_fmt_aperture(tmp, st->live_exif.av_apex256);
                char *vp = append_str(vbuf, L(st, "自动 ", "Auto "), vbuf + 22);
                vp = append_str(vp, tmp, vbuf + 22); *vp = '\0';
                lbl = vbuf;
            }
            draw_text_right(cv, f_md, rx + rw - 16, ty_c, lbl,
                            st->wm.ap_idx == WM_EXIF_AUTO ? (foc ? cv->accent : C_GREEN)
                            : (st->wm.ap_idx ? (foc ? cv->accent : C_TXT) : C_TXT_DIM));
        } else if (row == 6u) {
            char vbuf[24];
            const char *lbl = (st->wm.tv_idx == WM_EXIF_OFF) ? L(st, "关闭", "Off")
                            : (st->wm.tv_idx == WM_EXIF_AUTO ? L(st, "自动", "Auto") : gx9_wm_tv_label(st->wm.tv_idx));
            if (st->wm.tv_idx == WM_EXIF_AUTO && st->live_exif.tv_ok) {
                char tmp[12]; gx9_fmt_shutter(tmp, st->live_exif.tv_apex256);
                char *vp = append_str(vbuf, L(st, "自动 ", "Auto "), vbuf + 22);
                vp = append_str(vp, tmp, vbuf + 22); *vp = '\0';
                lbl = vbuf;
            }
            draw_text_right(cv, f_md, rx + rw - 16, ty_c, lbl,
                            st->wm.tv_idx == WM_EXIF_AUTO ? (foc ? cv->accent : C_GREEN)
                            : (st->wm.tv_idx ? (foc ? cv->accent : C_TXT) : C_TXT_DIM));
        } else {
            char vbuf[24];
            const char *lbl = (st->wm.iso_idx == WM_EXIF_OFF) ? L(st, "关闭", "Off")
                            : (st->wm.iso_idx == WM_EXIF_AUTO ? L(st, "自动", "Auto") : gx9_wm_iso_label(st->wm.iso_idx));
            if (st->wm.iso_idx == WM_EXIF_AUTO && st->live_exif.iso_ok) {
                char *vp = append_str(vbuf, L(st, "自动 ", "Auto "), vbuf + 22);
                vp = append_int(vp, (int)st->live_exif.iso, 0, vbuf + 22); *vp = '\0';
                lbl = vbuf;
            }
            draw_text_right(cv, f_md, rx + rw - 16, ty_c, lbl,
                            st->wm.iso_idx == WM_EXIF_AUTO ? (foc ? cv->accent : C_GREEN)
                            : (st->wm.iso_idx ? (foc ? cv->accent : C_TXT) : C_TXT_DIM));
        }
    }

    int sb_x = rx + rw + 6, sb_y = ry0, sb_h = (int)vis * (rh + gap) - gap;
    fill_rrect(cv, sb_x, sb_y, 4, sb_h, 2, RGBA(34, 38, 48, 255));
    int thumb_h = (sb_h * 7) / 8;
    int thumb_y = sb_y + (sc ? (sb_h - thumb_h) : 0);
    fill_rrect(cv, sb_x, thumb_y, 4, thumb_h, 2, cv->accent);

    draw_nav_bar(cv, st,
                 "↑↓",    L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "切换", "Cycle"),
                 "SET",   L(st, "开关", "Toggle"),
                 "DEL",   L(st, "返回", "Back"));
}

/* ---- 15. Page 9: CUSTOM LUT RENAME KEYBOARD (Fn1 on My LUTs!) ---- */
static void render_page_rename(cv_t *cv, const gx9_ui_state_t *st)
{
    const gx9_rename_t *rn = &st->rename;
    draw_header(cv, st, L(st, "重命名 LUT", "Rename LUT"), 0);

    /* Top Input Preview Card (x=24, y=56, w=816, h=74) */
    fill_rrect(cv, 24, 56, 816, 74, 12, C_CARD);
    stroke_rrect(cv, 24, 56, 816, 74, 12, 2, cv->accent);

    char disp_s[26];
    u32 n = 0u;
    while (n < RENAME_MAX && rn->edit[n]) { disp_s[n] = rn->edit[n]; n++; }
    disp_s[n] = '_'; disp_s[n + 1u] = '\0';
    draw_text_clip(cv, 2u, 42, 74, 540, disp_s, cv->accent);

    char len_s[20]; char *lp = append_int(len_s, (int)n, 0, len_s + 16);
    lp = append_str(lp, " / 20", len_s + 18); *lp = '\0';
    draw_text_right(cv, 1u, 822, 66, len_s, C_TXT_SUB);
    if (rn->orig && rn->orig[0]) {
        draw_text_right(cv, 0u, 822, 98, rn->orig, C_TXT_DIM);
    }

    /* 4x10 Virtual Keyboard (A-Z, 0-9, '-', 'SP', '<', 'OK') */
    for (int i = 0; i < 40; i++) {
        int x = 24 + (i % 10) * 82;
        int y = 144 + (i / 10) * 68;
        int foc = (i == (int)rn->key);
        char label[4];
        const char *txt;
        u32 bg = C_CARD_HI;
        u32 fg = C_TXT;
        if (i == 37) {
            txt = "SP";
        } else if (i == 38) {
            txt = "<";
            bg = RGBA(66, 30, 32, 255);
            fg = C_RED;
        } else if (i == 39) {
            txt = L(st, "保存", "Save");
            bg = RGBA(28, 62, 42, 255);
            fg = C_GREEN;
        } else {
            label[0] = RENAME_KEYS[i];
            label[1] = '\0';
            txt = label;
        }
        if (foc) { bg = cv->accent; fg = C_BG; }
        fill_rrect(cv, x, y, 76, 60, 9, bg);
        if (!foc) stroke_rrect(cv, x, y, 76, 60, 9, 1, C_BORDER);
        u32 kf = (i == 39) ? 1u : 2u;
        draw_text_center(cv, kf, x + 38, y + (60 - font_lh(kf)) / 2, 72, txt, fg);
    }

    draw_nav_bar(cv, st,
                 "↑↓←→", L(st, "选键", "Key"),
                 "SET",  L(st, "确认", "Type"),
                 "AE锁", L(st, "重置", "Clear"),
                 "DEL",  L(st, "取消", "Cancel"));
}

static u32 cal_item_color(int idx, int val, u32 def_col)
{
    if (idx == 3) {
        if (val < 0) return RGBA(96, 168, 255, 255);
        if (val > 0) return RGBA(246, 212, 86, 255);
        return def_col;
    }
    if (idx == 4) {
        if (val < 0) return RGBA(236, 108, 198, 255);
        if (val > 0) return RGBA(98, 214, 134, 255);
        return def_col;
    }
    if (idx >= 6 && idx <= 8)  return RGBA(244, 104, 100, 255);
    if (idx >= 9 && idx <= 11) return RGBA(108, 220, 140, 255);
    if (idx >= 12)             return RGBA(112, 180, 255, 255);
    return def_col;
}

static void cal_draw_photo(cv_t *cv, const gx9_cal_t *s, const gx9_cal_photo_t *ph, int bx, int by, int bw, int bh)
{
    if (!ph || !ph->valid || ph->w < 4u || ph->h < 4u || bw <= 0 || bh <= 0) return;
    int pw = (int)ph->w, phh = (int)ph->h;
    int dw = bw, dh = (bw * phh) / pw;
    if (dh > bh) {
        dh = bh;
        dw = (bh * pw) / phh;
    }
    if (dw < 2 || dh < 2) return;
    int dx0 = bx + (bw - dw) / 2;
    int dy0 = by + (bh - dh) / 2;
    int top = dy0 + cv->y_slide;
    int y0 = (top < cv->ry) ? cv->ry : top;
    int y1 = (top + dh > cv->ry + cv->rh) ? (cv->ry + cv->rh) : (top + dh);
    int x0 = (dx0 < cv->rx) ? cv->rx : dx0;
    int x1 = (dx0 + dw > cv->rx + cv->rw) ? (cv->rx + cv->rw) : (dx0 + dw);
    if (y0 >= y1 || x0 >= x1) return;

    u32 x_step_q8 = ((u32)(pw - 1) << 8) / (u32)(dw > 1 ? dw - 1 : 1);
    u32 y_step_q8 = ((u32)(phh - 1) << 8) / (u32)(dh > 1 ? dh - 1 : 1);
    for (int py = y0; py < y1; py++) {
        u32 sy_q8 = (u32)(py - top) * y_step_q8;
        int iy0 = (int)(sy_q8 >> 8), fy = (int)(sy_q8 & 255u);
        if (iy0 >= phh) iy0 = phh - 1;
        int iy1 = (iy0 + 1 < phh) ? (iy0 + 1) : iy0;
        const u8 *yrow0 = ph->y + iy0 * pw;
        const u8 *yrow1 = ph->y + iy1 * pw;
        const signed char *crow = ph->c + (iy0 >> 1) * pw;
        u32 *dst = cv->buf + (py - cv->ry) * cv->rw;
        for (int px = x0; px < x1; px++) {
            u32 sx_q8 = (u32)(px - dx0) * x_step_q8;
            int ix0 = (int)(sx_q8 >> 8), fx = (int)(sx_q8 & 255u);
            if (ix0 >= pw) ix0 = pw - 1;
            int ix1 = (ix0 + 1 < pw) ? (ix0 + 1) : ix0;
            int top_y = ((int)yrow0[ix0] * (256 - fx) + (int)yrow0[ix1] * fx) >> 8;
            int bot_y = ((int)yrow1[ix0] * (256 - fx) + (int)yrow1[ix1] * fx) >> 8;
            int yv = (top_y * (256 - fy) + bot_y * fy) >> 8;
            int cx_i = ix0 & ~1;
            int cbv = (int)crow[cx_i];
            int crv = (int)crow[cx_i + 1];
            int rr = cal_limit(yv + ((359 * crv + 128) >> 8), 0, 255);
            int gg = cal_limit(yv - ((88 * cbv + 183 * crv + 128) >> 8), 0, 255);
            int bb = cal_limit(yv + ((454 * cbv + 128) >> 8), 0, 255);
            dst[px - cv->rx] = cal_rgb(s, rr, gg, bb);
        }
    }
}

static void cal_page(cv_t *cv,const gx9_ui_state_t *st)
{
    const gx9_cal_t *s=&st->cal;
    static const char *const cn[CAL_ITEM_COUNT]={
        "明度","对比度","饱和度","色温 蓝/黄","色调 品红/绿","中间调",
        "R Gain","R Offset","R 饱和",
        "G Gain","G Offset","G 饱和",
        "B Gain","B Offset","B 饱和"
    };
    static const char *const en[CAL_ITEM_COUNT]={
        "Brightness","Contrast","Saturation","Temp B/Y","Tint M/G","Midtones",
        "R Gain","R Offset","R Sat",
        "G Gain","G Offset","G Sat",
        "B Gain","B Offset","B Sat"
    };
    static const u32 rgb_cols[3]={
        RGBA(244,104,100,255), RGBA(108,220,140,255), RGBA(112,180,255,255)
    };
    int has_photo = (st->cal_photo && st->cal_photo->valid) ? 1 : 0;
    int use_photo = (s->photo && has_photo) ? 1 : 0;
    char buf[48];

    if (s->zoom) {
        fill_rect(cv, 0, 0, (int)UI_SCR_W, (int)UI_SCR_H, RGBA(8, 9, 12, 255));
        if (use_photo) {
            cal_draw_photo(cv, s, st->cal_photo, 0, 0, (int)UI_SCR_W, 444);
        } else {
            for (int i = 0; i < 24; i++) {
                int x = 24 + (i % 6) * 138, y = 14 + (i / 6) * 94;
                const u8 *p = g_cc24_rgb[i];
                if (s->patch == i) stroke_rrect(cv, x - 3, y - 3, 134, 88, 6, 2, cv->accent);
                fill_rect(cv, x, y, 128, 82, cal_rgb(s, p[0], p[1], p[2]));
            }
            for (int i = 0; i < 16; i++) {
                fill_rect(cv, 24 + i * 51, 396, 51, 40, cal_rgb(s, i * 17, i * 17, i * 17));
            }
        }
        fill_rect(cv, 0, 444, (int)UI_SCR_W, 1, C_BORDER);
        fill_rect(cv, 0, 445, (int)UI_SCR_W, 35, RGBA(14, 16, 22, 240));
        int ri = cal_limit((int)s->row, 0, CAL_ITEM_COUNT - 1);
        char *q = append_str(buf, L(st, cn[ri], en[ri]), buf + 36);
        q = append_str(q, "  ", buf + 44);
        q = append_int(q, (int)s->v[ri], 1, buf + 46);
        *q = 0;
        draw_text(cv, 0u, 14, 452, buf, cv->accent);
        const char *tag = s->original ? L(st, "原色", "Reference")
                        : (use_photo ? L(st, "实拍图", "Photo") : L(st, "24色卡", "Chart"));
        draw_text_center(cv, 0u, (int)UI_SCR_W / 2, 452, 160, tag, s->original ? C_AMBER : C_TXT);
        draw_text_right(cv, 0u, (int)UI_SCR_W - 14, 452,
                        (st->toast_ticks && st->toast_msg[0]) ? st->toast_msg
                        : L(st, "DISP 切图 · 长按退出 · SET 对比", "DISP Src · Hold Exit · SET Cmp"),
                        C_TXT_SUB);
        return;
    }

    draw_header(cv,st,L(st,"屏显校色","LCD match"),0);
    fill_rrect(cv,18,54,426,378,12,C_CARD);
    if (use_photo) {
        char *q = append_str(buf, L(st, "实拍图  ", "Photo  "), buf + 40);
        q = append_int(q, (int)st->cal_photo->src_w, 0, buf + 44);
        q = append_str(q, "x", buf + 45);
        q = append_int(q, (int)st->cal_photo->src_h, 0, buf + 46);
        *q = 0;
        draw_text(cv, 1, 32, 63, buf, C_TXT);
    } else {
        draw_text(cv,1,32,63,"24  /  sRGB",C_TXT);
    }
    fill_rrect(cv, 318, 59, 114, 28, 14, RGBA(30, 34, 44, 255));
    stroke_rrect(cv, 318, 59, 114, 28, 14, 1, s->original ? C_AMBER : C_BORDER_HI);
    draw_text_center(cv, 0, 375, 63, 106,
                     s->original ? L(st,"原色","Reference") : (use_photo ? L(st,"实拍校色","Photo") : L(st,"实时校色","Live")),
                     s->original ? C_AMBER : cv->accent);
    if (use_photo) {
        fill_rrect(cv, 32, 100, 398, 258, 8, C_WELL);
        stroke_rrect(cv, 32, 100, 398, 258, 8, 1, C_BORDER);
        cal_draw_photo(cv, s, st->cal_photo, 34, 102, 394, 254);
        draw_text(cv, 0, 36, 368, L(st, "DISP 24色卡 · 长按DISP 全屏", "DISP Chart · Hold DISP Full"), C_TXT_SUB);
        draw_text(cv, 0, 36, 398, L(st, "SET 原色对比 · AE 重置", "SET Compare · AE Reset"), C_TXT_DIM);
    } else {
        for(int i=0;i<24;i++){
            int x=35+i%6*63,y=104+i/6*55;
            const u8 *p=g_cc24_rgb[i];
            if(s->patch==i)stroke_rrect(cv,x-3,y-3,63,55,4,2,cv->accent);
            fill_rect(cv,x,y,57,49,cal_rgb(s,p[0],p[1],p[2]));
        }
        for(int i=0;i<16;i++)fill_rect(cv,37+23*i,333,23,24,cal_rgb(s,i*17,i*17,i*17));
        const u8 *p=g_cc24_rgb[s->patch];
        u32 ccol=cal_rgb(s,p[0],p[1],p[2]);
        int crgb[3]={ (int)((ccol>>24)&255u), (int)((ccol>>16)&255u), (int)((ccol>>8)&255u) };
        char *q=append_str(buf,"#",buf+46);
        q=append_int(q,s->patch+1,0,buf+46);
        q=append_str(q,"  RGB",buf+46);
        *q=0;
        draw_text(cv,1,36,365,buf,C_TXT);
        for(int k=0;k<3;k++){
            *append_int(buf,crgb[k],0,buf+12)=0;
            draw_text_right(cv,1,210+k*66,365,buf,rgb_cols[k]);
        }
        draw_text(cv,0,36,398,
                  has_photo ? L(st,"DISP 载入实拍 · 长按全屏","DISP Photo · Hold Full")
                            : L(st,"拍摄后按 DISP 载入 · 长按全屏","Shoot then DISP · Hold Full"),
                  C_TXT_SUB);
    }
    int vis=6, sc=cal_limit(s->scroll,0,CAL_ITEM_COUNT-vis);
    int rx=456, rw=382, ry0=54, rh=56, gap=6;
    for(int vi=0;vi<vis;vi++){
        int idx=sc+vi;
        if(idx>=CAL_ITEM_COUNT)break;
        int y=ry0+vi*(rh+gap), focus=s->row==idx;
        int val=s->v[idx];
        u32 bar_col=cal_item_color(idx,val,cv->accent);
        u32 num_col=cal_item_color(idx,val,focus?cv->accent:C_TXT_SUB);
        u32 tit_col=(idx>=6)?bar_col:C_TXT;
        fill_rrect(cv,rx,y,rw,rh,10,focus?C_CARD_HI:C_CARD);
        if(focus)stroke_rrect(cv,rx,y,rw,rh,10,2,bar_col);
        draw_text(cv,2,rx+14,y+1,L(st,cn[idx],en[idx]),tit_col);
        *append_int(buf,val,1,buf+16)=0;
        draw_text_right(cv,2,rx+rw-14,y+1,buf,num_col);
        draw_slider_bar(cv,rx+14,y+36,rw-28,val,-CAL_LIM,CAL_LIM,1,bar_col,focus,0);
    }
    int sb_x=rx+rw+6, sb_y=ry0, sb_h=vis*(rh+gap)-gap;
    fill_rrect(cv,sb_x,sb_y,4,sb_h,2,RGBA(34,38,48,255));
    int th=(sb_h*vis)/CAL_ITEM_COUNT;
    int ty=sb_y+((sb_h-th)*sc)/(CAL_ITEM_COUNT-vis);
    fill_rrect(cv,sb_x,ty,4,th,2,cv->accent);
    draw_nav_bar(cv,st,"SET",L(st,"原色对比","Compare"),"DISP",L(st,"实拍/全屏","Photo/Full"),"AE",L(st,"重置","Reset"),"DEL",L(st,"返回","Back"));
}

static char *append_mb_cap(char *p, u32 mb, char *end)
{
    if (mb >= 1024u) {
        u32 gb10 = (u32)(((unsigned long long)mb * 10ull + 512ull) / 1024ull);
        p = append_int(p, (int)(gb10 / 10u), 0, end);
        p = append_str(p, ".", end);
        p = append_int(p, (int)(gb10 % 10u), 0, end);
        p = append_str(p, " GB", end);
    } else {
        p = append_int(p, (int)mb, 0, end);
        p = append_str(p, " MB", end);
    }
    return p;
}

static int sd_cw_qdeg(int dx, int dy)
{
    static const u8 at4[17] = { 0, 14, 28, 42, 56, 69, 82, 95, 106, 117, 128, 138, 148, 157, 166, 174, 180 };
    int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
    if (ax == 0 && ay == 0) return 0;
    int t = (ax <= ay) ? ((ax * 16 + (ay >> 1)) / ay) : ((ay * 16 + (ax >> 1)) / ax);
    if (t > 16) t = 16;
    int a = (int)at4[t];
    if (dx >= 0 && dy < 0)       return (ax <= ay) ? a : (360 - a);
    else if (dx >= 0 && dy >= 0) return (dy <= ax) ? (360 + a) : (720 - a);
    else if (dx < 0 && dy >= 0)  return (ax <= ay) ? (720 + a) : (1080 - a);
    else                         return (ay <= ax) ? (1080 + a) : (1440 - a);
}

static u32 sd_ring_color(int ang_q, int sweep_q, u32 pct)
{
    if (pct <= 12u) return C_RED;
    if (pct <= 30u) return C_AMBER;
    int t = (sweep_q > 0) ? ((ang_q * 255) / sweep_q) : 0;
    if (t > 255) t = 255;
    /* Smooth 2-stop rainbow/cyan->green->amber ring */
    int r, g, b;
    if (t < 128) {
        int u = t * 2;
        r = 68  + ((92 - 68) * u) / 255;
        g = 212 + ((224 - 212) * u) / 255;
        b = 228 + ((138 - 228) * u) / 255;
    } else {
        int u = (t - 128) * 2;
        r = 92  + ((242 - 92) * u) / 255;
        g = 224 + ((196 - 224) * u) / 255;
        b = 138 + ((86 - 138) * u) / 255;
    }
    return RGBA(r, g, b, 255);
}

static void draw_sd_ring(cv_t *cv, const gx9_ui_state_t *st, int cx, int cy, u32 free_mb, u32 total_mb)
{
    const int ro = 78, ri = 64;
    int y0 = cy - ro - 1; if (y0 < cv->ry) y0 = cv->ry;
    int y1 = cy + ro + 1; if (y1 >= cv->ry + cv->rh) y1 = cv->ry + cv->rh - 1;
    int valid = (total_mb > 0u);
    u32 fm = valid ? ((free_mb > total_mb) ? total_mb : free_mb) : 0u;
    u32 pct = valid ? (u32)(((unsigned long long)fm * 100ull + (total_mb >> 1)) / total_mb) : 0u;
    if (pct > 100u) pct = 100u;
    int sweep_q = valid ? (int)((pct * 1440u + 50u) / 100u) : 0;
    u32 track_col = RGBA(36, 42, 54, 255);

    for (int y = y0; y <= y1; y++) {
        int dy = y - cy;
        for (int x = cx - ro - 1; x <= cx + ro + 1; x++) {
            int d2 = (x - cx) * (x - cx) + dy * dy;
            if (d2 < (ri - 1) * (ri - 1) || d2 > (ro + 1) * (ro + 1)) continue;
            u32 aa = 255u;
            if (d2 < ri * ri) {
                int span = ri * ri - (ri - 1) * (ri - 1);
                aa = (u32)(((d2 - (ri - 1) * (ri - 1)) * 255) / (span > 0 ? span : 1));
            } else if (d2 > ro * ro) {
                int span = (ro + 1) * (ro + 1) - ro * ro;
                aa = (u32)((((ro + 1) * (ro + 1) - d2) * 255) / (span > 0 ? span : 1));
            }
            u32 base = track_col;
            if (valid && sweep_q > 0) {
                int aq = sd_cw_qdeg(x - cx, dy);
                if (aq <= sweep_q) base = sd_ring_color(aq, sweep_q, pct);
            }
            put_px(cv, x, y, (base & 0xffffff00u) | aa);
        }
    }

    if (valid) {
        char pb[12];
        char *pp = append_int(pb, (int)pct, 0, pb + 9);
        *pp++ = '%'; *pp = '\0';
        draw_text_center(cv, 0u, cx, cy - font_lh(0u) / 2, ro * 2, pb, C_TXT);
    } else {
        draw_text_center(cv, 0u, cx, cy - font_lh(0u) / 2, ro * 2, L(st, "未知", "N/A"), C_TXT_SUB);
    }
}

static void render_bind(cv_t *cv,const gx9_ui_state_t *st){
    draw_header(cv,st,L(st,"按键绑定","Shortcuts"),0);
    static const char *const cn[]={"关闭","控制中心","胶卷预览","同时打开"};
    static const char *const en[]={"Off","Control Center","Film Preview","Both"};
    static const char *const kn[]={"长按 DISP","长按 Fn1","长按 AF/AE LOCK"};
    static const char *const ke[]={"Hold DISP","Hold Fn1","Hold AF/AE LOCK"};
    for(u32 i=0;i<3;i++){
        int y=76+108*i,sel=st->bind_row==i;
        fill_rrect(cv,64,y,736,88,12,sel?C_CARD_HI:C_CARD);
        stroke_rrect(cv,64,y,736,88,12,sel?2:1,sel?cv->accent:C_BORDER);
        draw_text(cv,2,92,y+24,L(st,kn[i],ke[i]),C_TXT);
        int n=(st->bind_map>>(2*i))&3;
        draw_text_right(cv,2,772,y+24,L(st,cn[n],en[n]),sel?cv->accent:C_TXT_SUB);
    }
    draw_nav_bar(cv,st,"↑↓",L(st,"选择","Select"),"←→",L(st,"切换","Change"),"SET",L(st,"切换","Change"),"DEL",L(st,"返回","Back"));
}

static void render_page_tools(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "系统", "System"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = (sc >= 2) ? 2u : (big ? 2u : 1u);
    u32 f_sm = big ? 1u : 0u;

    int lx = 18, ly = 54, lw = 318, lh = 380;
    fill_rrect(cv, lx, ly, lw, lh, 14, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 14, 1, C_BORDER);
    draw_text(cv, f_md, lx + 20, ly + 12, "NOVA GX9", cv->accent);
    draw_text_right(cv, 1u, lx + lw - 16, ly + 14, GX9_VERSION, C_TXT);
    fill_rect(cv, lx + 20, ly + 50, lw - 40, 1, C_BORDER);

    /* SD Card Remaining Colored Ring (0 = Unknown / 未知) */
    int mid=lx+lw/2;
    draw_sd_ring(cv,st,mid,ly+157,st->sd_free_mb,st->sd_total_mb);
    draw_text_center(cv,f_sm,mid,ly+251,lw-20,L(st,"SD 卡剩余容量","SD Free"),C_TXT_SUB);
    char text[48], *end=text+46;
    if(st->sd_total_mb){
        char *p=append_mb_cap(text,st->sd_free_mb,end);
        p=append_str(p," / ",end);
        *append_mb_cap(p,st->sd_total_mb,end)=0;
        draw_text_center(cv,1,mid,ly+299,lw-12,text,C_TXT);
    }else draw_text_center(cv,1,mid,ly+299,lw-12,L(st,"未知","Unknown"),C_TXT_DIM);

    /* Right 4-Item System List (Row 0 = Display, LUT Manager, Config, Disable) */
    int rx = 352, rw = 494, ry0 = 54, rh = 68, gap = 10;
    static const char * const tl_cn[5] = { "显示", "LUT 管理", "配置备份", "临时关闭","按键绑定" };
    static const char * const tl_en[5] = { "Display", "LUT Manager", "Config", "Disable","Shortcuts" };
    static const char * const bak_cn[3] = { "备份", "恢复", "重置" };
    static const char * const bak_en[3] = { "Backup", "Restore", "Reset" };

    for (u32 row = 0u; row < 5u; row++) {
        int y = ry0 + (int)row * (rh + gap);
        int foc = (st->tools_row == row);
        fill_rrect(cv, rx, y, rw, rh, 12, foc ? C_CARD_HI : C_CARD);
        stroke_rrect(cv, rx, y, rw, rh, 12, foc ? 2 : 1, foc ? cv->accent : C_BORDER);
        int ty_c = y + (rh - font_lh(f_md)) / 2;
        draw_text(cv, f_md, rx + 20, ty_c, L(st, tl_cn[row], tl_en[row]), (row == 3u && foc) ? C_RED : C_TXT);

        if (row == 0u) {
            draw_text_right(cv, f_sm, rx + rw - 18, y + (rh - font_lh(f_sm)) / 2,
                            L(st, "语言 / HUD / 校色  ▶", "Lang / HUD / Match  ▶"), foc ? cv->accent : C_TXT_SUB);
        } else if (row == 1u) {
            char cb[48]; char *cp = cb;
            cp = append_str(cp, L(st, "已启用 ", "On "), cb + 44);
            cp = append_int(cp, (int)st->cube_enabled_count, 0, cb + 44);
            cp = append_str(cp, " / ", cb + 44);
            cp = append_int(cp, (int)st->cube_count, 0, cb + 44);
            cp = append_str(cp, "  ▶", cb + 44);
            *cp = '\0';
            draw_text_right(cv, f_sm, rx + rw - 18, y + (rh - font_lh(f_sm)) / 2, cb, foc ? cv->accent : C_TXT_SUB);
        } else if (row == 2u) {
            draw_text_right(cv, f_md, rx + rw - 18, ty_c,
                            ui_is_en(st) ? bak_en[st->tools_bak_op % 3u] : bak_cn[st->tools_bak_op % 3u],
                            foc ? cv->accent : C_TXT_SUB);
        } else if(row==4u){draw_text_right(cv,2,rx+rw-18,ty_c,"▶",cv->accent);
        } else {
            draw_text_right(cv, f_sm, rx + rw - 18, y + (rh - font_lh(f_sm)) / 2,
                            L(st, "SET 确认", "SET Confirm"), foc ? C_RED : C_TXT_SUB);
        }
    }

    draw_nav_bar(cv, st,
                 "↑↓",          L(st, "选择", "Select"),
                 L(st, "←→/波轮", "←→/Dial"), L(st, "切换", "Cycle"),
                 "SET",         L(st, "执行", "Run"),
                 "DEL",         L(st, "返回", "Back"));
}

/* ---- 15b. Page 10: SD CARD LUT MANAGER (LUT 管理: 启用筛选 + 一键 33位->17/9位 加速转换!) ---- */
static void render_page_lut_mgr(cv_t *cv, const gx9_ui_state_t *st)
{
    draw_header(cv, st, L(st, "LUT 管理", "LUT Manager"), 0);
    int sc = ui_scale_val(st);
    int big = (sc >= 1) ? 1 : 0;
    u32 f_md = big ? 2u : 1u;
    u32 f_sm = big ? 1u : 0u;
    int tgt_n = (st->lmgr_target_n == 9u) ? 9 : 17;

    /* Left Summary + Speed Converter Card (x=18, y=54, w=292, h=380) */
    int lx = 18, ly = 54, lw = 292, lh = 380;
    fill_rrect(cv, lx, ly, lw, lh, 14, C_CARD);
    stroke_rrect(cv, lx, ly, lw, lh, 14, 1, C_BORDER);

    draw_text(cv, f_md, lx + 20, ly + 14, L(st, "SD 卡 LUT", "SD LUTs"), cv->accent);
    char cnt_s[40]; char *cp = cnt_s;
    cp = append_str(cp, L(st, "已启用 ", "Enabled "), cnt_s + 36);
    cp = append_int(cp, (int)st->lmgr_enabled_cnt, 0, cnt_s + 36);
    cp = append_str(cp, " / ", cnt_s + 36);
    cp = append_int(cp, (int)st->lmgr_count, 0, cnt_s + 36);
    *cp = '\0';
    draw_text(cv, f_sm, lx + 20, ly + 52, cnt_s, C_TXT);

    char stat_s[44]; cp = stat_s;
    if (st->lmgr_hi_cnt > 0u) {
        cp = append_str(cp, L(st, "可转换: ", "Can Convert: "), stat_s + 40);
        cp = append_int(cp, (int)st->lmgr_hi_cnt, 0, stat_s + 40);
        cp = append_str(cp, L(st, " 个 (>", " (>"), stat_s + 40);
        cp = append_int(cp, tgt_n, 0, stat_s + 40);
        cp = append_str(cp, L(st, "位)", "pt)"), stat_s + 40);
        *cp = '\0';
        draw_text(cv, 0u, lx + 20, ly + 84, stat_s, C_AMBER);
    } else {
        draw_text(cv, 0u, lx + 20, ly + 84,
                  st->lmgr_count ? L(st, "全部已为极快 LUT", "All LUTs Fast")
                                 : L(st, "仅启用显示在胶卷架", "Enabled show on Shelf"),
                  st->lmgr_count ? C_GREEN : C_TXT_DIM);
    }

    fill_rect(cv, lx + 20, ly + 114, lw - 40, 1, C_BORDER);

    /* Target Grid Selector Pill (x=38, y=178, w=252, h=72 — toggle via ←→ or tap) */
    fill_rrect(cv, lx + 20, ly + 124, lw - 40, 72, 12, C_WELL);
    stroke_rrect(cv, lx + 20, ly + 124, lw - 40, 72, 12, 1, C_BORDER_HI);
    draw_text_center(cv, f_sm, lx + lw / 2, ly + 132, lw - 52,
                     (tgt_n == 17) ? L(st, "◀  目标: 17位  ▶", "◀ Target: 17pt ▶")
                                   : L(st, "◀  目标: 9位  ▶",  "◀ Target: 9pt ▶"),
                     cv->accent);
    draw_text_center(cv, 0u, lx + lw / 2, ly + 166, lw - 52,
                     (tgt_n == 17) ? L(st, "高精无损 · 快 8x", "High Accuracy · 8x")
                                   : L(st, "极快切换 · 快 50x", "Instant Load · 50x"),
                     C_TXT_SUB);

    /* Button 1: DISP One-Click Convert (y = ly + 208, h = 48) */
    int can_cvt = (st->lmgr_hi_cnt > 0u) ? 1 : 0;
    fill_rrect(cv, lx + 20, ly + 208, lw - 40, 48, 12, can_cvt ? ((cv->accent & 0xffffff00u) | 40u) : C_WELL);
    stroke_rrect(cv, lx + 20, ly + 208, lw - 40, 48, 12, 1, can_cvt ? cv->accent : C_BORDER);
    draw_text_center(cv, f_sm, lx + lw / 2, ly + 208 + (48 - font_lh(f_sm)) / 2, lw - 52,
                     (tgt_n == 17) ? L(st, "DISP 一键转 17位", "DISP Convert 17pt")
                                   : L(st, "DISP 一键转 9位",  "DISP Convert 9pt"),
                     can_cvt ? cv->accent : C_TXT_DIM);

    /* Button 2: Fn1 Rescan LUTS (y = ly + 266, h = 46) */
    fill_rrect(cv, lx + 20, ly + 266, lw - 40, 46, 12, C_WELL);
    stroke_rrect(cv, lx + 20, ly + 266, lw - 40, 46, 12, 1, C_BORDER_HI);
    draw_text_center(cv, f_sm, lx + lw / 2, ly + 266 + (46 - font_lh(f_sm)) / 2, lw - 52,
                     L(st, "Fn1 扫描 LUTS", "Fn1 Rescan LUTS"), C_TXT);

    /* Button 3: AE Enable/Disable All (y = ly + 322, h = 46) */
    int all_on = (st->lmgr_count > 0u && st->lmgr_enabled_cnt == st->lmgr_count);
    fill_rrect(cv, lx + 20, ly + 322, lw - 40, 46, 12, C_WELL);
    stroke_rrect(cv, lx + 20, ly + 322, lw - 40, 46, 12, 1, C_BORDER_HI);
    draw_text_center(cv, f_sm, lx + lw / 2, ly + 322 + (46 - font_lh(f_sm)) / 2, lw - 52,
                     all_on ? L(st, "AE锁 全部关闭", "AE Disable All") : L(st, "AE锁 全部启用", "AE Enable All"),
                     C_TXT);

    /* Right Scrollable SD LUT List (x=324..838, y=54..434, 7 rows) */
    int rx = 324, rw = 514, ry0 = 54, rh = 50, gap = 4;
    if (st->lmgr_count == 0u) {
        fill_rrect(cv, rx, ry0, rw, 380, 14, C_CARD);
        stroke_rrect(cv, rx, ry0, rw, 380, 14, 1, C_BORDER);
        draw_text_center(cv, 2u, rx + rw / 2, ry0 + 136, rw - 40, L(st, "未发现 .cube 文件", "No .cube Files Found"), C_TXT);
        draw_text_center(cv, 1u, rx + rw / 2, ry0 + 186, rw - 40, L(st, "将 .cube 放入 LUTS 按 Fn1 扫描", "Place .cube in LUTS and press Fn1"), C_TXT_SUB);
    } else {
        u32 vis = 7u;
        u32 lsc = st->lmgr_scroll;
        if (st->lmgr_count <= vis) lsc = 0u;
        else if (lsc > st->lmgr_count - vis) lsc = st->lmgr_count - vis;
        for (u32 vi = 0u; vi < vis; vi++) {
            u32 idx = lsc + vi;
            if (idx >= st->lmgr_count) break;
            int y = ry0 + (int)vi * (rh + gap);
            int foc = (st->lmgr_row == idx);
            int on  = ((st->lmgr_en_mask >> idx) & 1u) ? 1 : 0;
            u32 sz  = st->lmgr_sizes[idx];
            fill_rrect(cv, rx, y, rw, rh, 10, foc ? C_CARD_HI : C_CARD);
            stroke_rrect(cv, rx, y, rw, rh, 10, foc ? 2 : 1, foc ? cv->accent : C_BORDER);
            fill_circle(cv, rx + 20, y + rh / 2, 5, on ? cv->accent : C_TXT_DIM);
            draw_text_clip(cv, f_sm, rx + 36, y + (rh - font_lh(f_sm)) / 2, rw - 196,
                           st->lmgr_names[idx] ? st->lmgr_names[idx] : "",
                           on ? C_TXT : C_TXT_DIM);
            if (sz > 0u) {
                char sb[12]; char *sp = append_int(sb, (int)sz, 0, sb + 6);
                sp = append_str(sp, L(st, "位", "pt"), sb + 10); *sp = '\0';
                int is_slow = (sz > (u32)tgt_n) ? 1 : 0;
                int bx = rx + rw - 142, by = y + (rh - 26) / 2;
                fill_rrect(cv, bx, by, 56, 26, 7, is_slow ? RGBA(76, 52, 20, 255) : RGBA(24, 52, 42, 255));
                draw_text_center(cv, 0u, bx + 28, by + (26 - font_lh(0u)) / 2, 52, sb,
                                 is_slow ? C_AMBER : C_GREEN);
            }
            draw_toggle(cv, rx + rw - 72, y + (rh - 26) / 2, on, cv->accent, 0);
        }
        if (st->lmgr_count > vis) {
            int sb_x = rx + rw + 6, sb_y = ry0, sb_h = (int)vis * (rh + gap) - gap;
            fill_rrect(cv, sb_x, sb_y, 4, sb_h, 2, RGBA(34, 38, 48, 255));
            int thumb_h = (sb_h * (int)vis) / (int)st->lmgr_count;
            if (thumb_h < 24) thumb_h = 24;
            int thumb_y = sb_y + ((sb_h - thumb_h) * (int)lsc) / (int)(st->lmgr_count - vis);
            fill_rrect(cv, sb_x, thumb_y, 4, thumb_h, 2, cv->accent);
        }
    }

    draw_nav_bar(cv, st,
                 "↑↓",   L(st, "选择", "Select"),
                 "SET",  L(st, "启用/关闭", "Toggle"),
                 "←→",   L(st, "9/17位", "9/17pt"),
                 "DISP", L(st, "一键转换", "Convert"));
}

/* ---- 16. Full-Screen Touch Hit-Test Engine (864x480 exact geometry across ALL 8 pages!) ---- */
static inline int in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return (x >= rx && x < rx + rw && y >= ry && y < ry + rh) ? 1 : 0;
}

static int slider_pct(int tx, int sx, int sw)
{
    if (sw <= 1) return 0;
    int p = ((tx - sx) * 100) / sw;
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    return p;
}

int gx9_ui_hit_test(const gx9_ui_state_t *st, int tx, int ty, gx9_ui_hit_t *out)
{
    out->kind = UI_HIT_NONE; out->param = 0u; out->val_pct = 0;
    if (!st || tx < 0 || ty < 0 || tx >= (int)UI_SCR_W || ty >= (int)UI_SCR_H) return 0;

    if (st->peek) {
        if (in_rect(tx, ty, (int)PEEK_X, (int)PEEK_Y, (int)PEEK_W, (int)PEEK_H)) {
            int ly = ty - (int)PEEK_Y;
            if (ly < 48) {
                out->kind = UI_HIT_PEEK_CAT;
                return 1;
            }
            if (ly >= 52 && ly < 52 + (int)PEEK_VISIBLE * 48) {
                u32 idx = (u32)((ly - 52) / 48);
                if (idx < st->peek_count) {
                    out->kind = UI_HIT_PEEK_ITEM;
                    out->param = idx;
                    return 1;
                }
            }
            if (ly >= 390) {
                out->kind = UI_HIT_PEEK_FT;
                return 1;
            }
            return 0;
        }
        out->kind = UI_HIT_PEEK;
        return 1;
    }

    /* Header interactive pills (Back & LUT ON/OFF) */
    if (ty < 48) {
        if (st->page == UI_PAGE_CAL && st->cal.zoom) {
            out->kind = UI_HIT_BACK; return 1;
        }
        if (st->page != UI_PAGE_HOME && in_rect(tx, ty, 6, 0, 100, 48)) {
            out->kind = UI_HIT_BACK; return 1;
        }
        if (st->page == UI_PAGE_CAL || st->page == UI_PAGE_RENAME || st->page == UI_PAGE_LUT_MGR) return 0;
        if (in_rect(tx, ty, (int)UI_SCR_W - 104, 0, 104, 48)) {
            out->kind = UI_HIT_TOGGLE_LUT; return 1;
        }
        return 0;
    }

    if (st->page == UI_PAGE_HOME) {
        if (in_rect(tx, ty, 18, 54, 175, 44))   { out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_SHELF;    return 1; }
        if (in_rect(tx, ty, 244, 54, 56, 48))   { out->kind = UI_HIT_FAV_TOGGLE; return 1; }
        if (in_rect(tx, ty, 18, 108, 62, 110))  { out->kind = UI_HIT_FILM_PREV; return 1; }
        if (in_rect(tx, ty, 238, 108, 62, 110)) { out->kind = UI_HIT_FILM_NEXT; return 1; }
        if (in_rect(tx, ty, 80, 96, 158, 206))  { out->kind = UI_HIT_TOGGLE_LUT; return 1; }
        if (in_rect(tx, ty, 314, 54, 168, 182)) { out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_FINETUNE; return 1; }
        if (in_rect(tx, ty, 496, 54, 168, 182)) { out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_SHELF;    return 1; }
        if (in_rect(tx, ty, 678, 54, 168, 182)) { out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_PERSONAL; return 1; }
        if (in_rect(tx, ty, 314, 250, 168, 182)){ out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_ASSIST;   return 1; }
        if (in_rect(tx, ty, 496, 250, 168, 182)){ out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_ADJUST;   return 1; }
        if (in_rect(tx, ty, 678, 250, 168, 182)){ out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_TOOLS;    return 1; }
        return 0;
    }

    if (st->page == UI_PAGE_SHELF && st->active_cat == 0xfeu && st->shelf_tile_count > 0u && in_rect(tx, ty, 25, 365, 194, 54)) {
        out->kind = UI_HIT_ROW; out->param = 99u; return 1;
    }
    if (st->page == UI_PAGE_SHELF) {
        /* Left Vertical Category Column (x=14..230, y=52..298) */
        if (in_rect(tx, ty, 14, 52, 216, 246)) {
            int active_tab_i = 0;
            for (u32 i = 0u; i < st->tab_count; i++) if (st->tab_ids[i] == st->active_cat) { active_tab_i = (int)i; break; }
            int first = active_tab_i - 3; if (first < 0) first = 0;
            if ((int)st->tab_count > 7 && first > (int)st->tab_count - 7) first = (int)st->tab_count - 7;
            for (int vi = 0; vi < 7 && (first + vi) < (int)st->tab_count; vi++) {
                int ry = 57 + vi * 34;
                if (in_rect(tx, ty, 18, ry, 208, 32)) {
                    out->kind = UI_HIT_SHELF_TAB; out->param = (u32)(first + vi); return 1;
                }
            }
            return 0;
        }
        /* Empty "My LUTs" Scan button tap */
        if (st->shelf_tile_count == 0u && st->active_cat == 0xfeu && in_rect(tx, ty, 434, 258, 220, 64)) {
            out->kind = UI_HIT_SHELF_TILE; out->param = 0xffu; return 1;
        }
        /* Right 4x3 Film Grid (12 large tiles: x=240..848, y=52..398) */
        for (u32 idx = 0u; idx < st->shelf_tile_count && idx < SHELF_PER_PAGE; idx++) {
            int col = (int)(idx % SHELF_COLS), row = (int)(idx / SHELF_COLS);
            int x = 240 + col * (146 + 8), y = 52 + row * (110 + 8);
            if (in_rect(tx, ty, x, y, 146, 110)) {
                out->kind = UI_HIT_SHELF_TILE; out->param = idx; return 1;
            }
        }
        /* Bottom-Right Page Prev / Next buttons */
        if (in_rect(tx, ty, 662, 402, 54, 38)) { out->kind = UI_HIT_SHELF_PAGE; out->param = 0u; return 1; }
        if (in_rect(tx, ty, 802, 402, 54, 38)) { out->kind = UI_HIT_SHELF_PAGE; out->param = 1u; return 1; }
        return 0;
    }

    if (st->page == UI_PAGE_FINETUNE) {
        u32 sc = (st->ft_scroll > 2u) ? 2u : st->ft_scroll;
        for (u32 vi = 0u; vi < 7u; vi++) {
            u32 row = sc + vi;
            if (row >= 9u) break;
            int y = 54 + (int)vi * 46;
            if (in_rect(tx, ty, 438, y, 402, 43)) {
                if (row < 4u || row == 7u) {
                    out->kind = UI_HIT_SLIDER; out->param = row;
                    out->val_pct = slider_pct(tx, 452, 374);
                } else {
                    out->kind = UI_HIT_ROW; out->param = row;
                }
                return 1;
            }
        }
        if (in_rect(tx, ty, 840, 54, 18, 319)) {
            int pct = (ty - 54) * 3 / 319;
            if (pct < 0) pct = 0; else if (pct > 2) pct = 2;
            out->kind = UI_HIT_ROW; out->param = 100u + (u32)pct;
            return 1;
        }
        if (in_rect(tx, ty, 438, 377, 195, 46)) { out->kind = UI_HIT_FT_BTN; out->param = 0u; return 1; }
        if (in_rect(tx, ty, 645, 377, 195, 46)) { out->kind = UI_HIT_FT_BTN; out->param = 1u; return 1; }
        return 0;
    }

    if(st->page==UI_PAGE_STUDIO && tx>=432 && tx<846 && ty>=56 && ty<420){
        out->kind=UI_HIT_ROW;out->param=ty>=242;return 1;
    }
    if(st->page==UI_PAGE_COLOR && tx>=12 && tx<852 && ty>=122 && ty<=338){
        out->kind=UI_HIT_SLIDER;out->param=(tx-12)/280;return 1;
    }
    if (st->page == UI_PAGE_ADJUST) {
        if (in_rect(tx, ty, (int)ADJ_LV_X, (int)ADJ_LV_Y, (int)ADJ_LV_W, (int)ADJ_LV_H)) {
            out->kind = UI_HIT_PEEK; return 1;
        }
        u32 sc = (st->adj_scroll > 1u) ? 1u : st->adj_scroll;
        for (u32 vi = 0u; vi < 7u; vi++) {
            u32 idx = sc + vi;
            if (idx >= 8u) break;
            int y = 54 + (int)vi * 55;
            if (in_rect(tx, ty, 438, y, 402, 51)) {
                if (idx && idx <= 6u) {
                    out->kind = UI_HIT_SLIDER; out->param = idx;
                    out->val_pct = slider_pct(tx, 452, 374);
                } else {
                    out->kind = UI_HIT_ROW; out->param = idx;
                }
                return 1;
            }
        }
        return 0;
    }

    if (st->page == UI_PAGE_HSL) {
        for (u32 i = 0u; i < GX9_HSL_BANDS; i++) {
            int bx = 430 + (int)i * 51;
            if (in_rect(tx, ty, bx, 96, 48, 56)) { out->kind = UI_HIT_HSL_BAND; out->param = i; return 1; }
        }
        for (u32 k = 0u; k < 3u; k++) {
            int y = 176 + (int)k * 86;
            if (in_rect(tx, ty, 414, y, 432, 76)) {
                out->kind = UI_HIT_SLIDER; out->param = k + 1u;
                out->val_pct = slider_pct(tx, 432, 396);
                return 1;
            }
        }
        return 0;
    }

    if (st->page == UI_PAGE_ASSIST) {
        for (u32 row = 0u; row < 5u; row++) {
            int y = 54 + (int)row * 78;
            if (in_rect(tx, ty, 352, y, 494, 68)) { out->kind = UI_HIT_ROW; out->param = row; return 1; }
        }
        return 0;
    }

    if (st->page == UI_PAGE_GRID) {
        for (u32 row = 0u; row < HUD_GRID_COUNT; row++) {
            int y = 54 + (int)row * 78;
            if (in_rect(tx, ty, 352, y, 494, 68)) { out->kind = UI_HIT_ROW; out->param = row; return 1; }
        }
        return 0;
    }

    if (st->page == UI_PAGE_INTERFACE) {
        for (u32 row = 0u; row < 6u; row++) {
            int y = 54 + (int)row * 64;
            if (in_rect(tx, ty, 352, y, 494, 58)) { out->kind = UI_HIT_ROW; out->param = row; return 1; }
        }
        return 0;
    }

    if (st->page == UI_PAGE_PERSONAL) {
        for (u32 i = 0u; i < UI_THEME_COUNT; i++) {
            int col = (int)(i & 3u), row = (int)(i >> 2);
            int sx = 18 + 48 + col * 74, sy = 54 + 82 + row * 56;
            if (in_rect(tx, ty, sx - 24, sy - 24, 48, 48)) {
                out->kind = UI_HIT_THEME_SWATCH; out->param = i; return 1;
            }
        }
        if (in_rect(tx, ty, 36, 310, 282, 100)) {
            out->kind = UI_HIT_OPEN_PAGE; out->param = UI_PAGE_WATERMARK; return 1;
        }
        for (u32 row = 0u; row < 3u; row++) {
            int y = 54 + (int)row * 98;
            if (in_rect(tx, ty, 352, y, 494, 86)) { out->kind = UI_HIT_ROW; out->param = row; return 1; }
        }
        return 0;
    }

    if (st->page == UI_PAGE_WATERMARK) {
        u32 sc = (st->wm_scroll > 1u) ? 1u : st->wm_scroll;
        for (u32 vi = 0u; vi < 7u; vi++) {
            u32 row = sc + vi;
            if (row >= 8u) break;
            int y = 54 + (int)vi * 55;
            if (in_rect(tx, ty, 424, y, 414, 51)) { out->kind = UI_HIT_ROW; out->param = row; return 1; }
        }
        return 0;
    }

    if (st->page == UI_PAGE_RENAME) {
        if (!in_rect(tx, ty, 20, 140, 824, 276)) return 0;
        int col = (tx - 24) / 82;
        int row = (ty - 144) / 68;
        if (col < 0) col = 0; else if (col > 9) col = 9;
        if (row < 0) row = 0; else if (row > 3) row = 3;
        out->kind = UI_HIT_ROW;
        out->param = (u32)(row * 10 + col);
        return 1;
    }
    if (st->page == UI_PAGE_LUT_MGR) {
        if (in_rect(tx, ty, 38, 178, 252, 72)) { out->kind = UI_HIT_ROW; out->param = 103u; return 1; }
        if (in_rect(tx, ty, 38, 262, 252, 48)) { out->kind = UI_HIT_ROW; out->param = 102u; return 1; }
        if (in_rect(tx, ty, 38, 320, 252, 46)) { out->kind = UI_HIT_ROW; out->param = 100u; return 1; }
        if (in_rect(tx, ty, 38, 376, 252, 46)) { out->kind = UI_HIT_ROW; out->param = 101u; return 1; }
        if (st->lmgr_count > 0u && in_rect(tx, ty, 324, 54, 514, 378)) {
            u32 vi = (u32)((ty - 54) / 54);
            u32 lsc = st->lmgr_scroll;
            if (st->lmgr_count <= 7u) lsc = 0u;
            else if (lsc > st->lmgr_count - 7u) lsc = st->lmgr_count - 7u;
            u32 idx = lsc + vi;
            if (vi < 7u && idx < st->lmgr_count) {
                out->kind = UI_HIT_ROW; out->param = idx; return 1;
            }
        }
        return 0;
    }
    if (st->page == UI_PAGE_CAL) {
        if (st->cal.zoom) {
            if (in_rect(tx, ty, 0, 444, 240, 36)) { out->kind = UI_HIT_ROW; out->param = 200u; return 1; }
            out->kind = UI_HIT_BACK;
            return 1;
        }
        int vis=6, sc=cal_limit(st->cal.scroll,0,CAL_ITEM_COUNT-vis);
        if(in_rect(tx,ty,838,54,26,366)){
            out->kind=UI_HIT_ROW;
            out->param=100u+(u32)cal_limit(((ty-54)*(CAL_ITEM_COUNT-vis)+183)/366,0,CAL_ITEM_COUNT-vis);
            return 1;
        }
        if(in_rect(tx,ty,456,54,382,366)){
            int vi=(ty-54)/62, idx=sc+vi;
            if(vi>=0 && vi<vis && (ty-54)%62<56 && idx<CAL_ITEM_COUNT){
                out->kind=UI_HIT_SLIDER;out->param=(u32)idx;
                out->val_pct=cal_limit(((tx-470)*100+177)/354,0,100);
                return 1;
            }
            return 0;
        }
        if (in_rect(tx, ty, 308, 54, 132, 40)) {
            out->kind = UI_HIT_ROW; out->param = 200u; return 1;
        }
        if (st->cal.photo && st->cal_photo && st->cal_photo->valid) {
            if (in_rect(tx, ty, 24, 96, 412, 266)) {
                out->kind = UI_HIT_ROW; out->param = 201u; return 1;
            }
            if (in_rect(tx, ty, 24, 364, 412, 62)) {
                out->kind = UI_HIT_ROW; out->param = 201u; return 1;
            }
            return 0;
        }
        if(in_rect(tx,ty,35,104,372,214)){
            out->kind=UI_HIT_ROW;out->param=(u32)((ty-104)/55*6+(tx-35)/63);return 1;
        }
        if (in_rect(tx, ty, 24, 390, 412, 40)) {
            out->kind = UI_HIT_ROW; out->param = 201u; return 1;
        }
        return 0;
    }
    if(st->page==UI_PAGE_BIND){
        for(u32 i=0;i<3;i++)if(in_rect(tx,ty,64,76+108*i,736,88)){out->kind=UI_HIT_ROW;out->param=i;return 1;}
        return 0;
    }
    if (st->page == UI_PAGE_TOOLS) {
        for (u32 row = 0u; row < 5u; row++) {
            int y = 54 + (int)row * 78;
            if (in_rect(tx, ty, 352, y, 494, 68)) { out->kind = UI_HIT_ROW; out->param = row; return 1; }
        }
        return 0;
    }

    return 0;
}

/* ---- 17. Public Render Entrypoints ---- */
void gx9_ui_render_rect(const gx9_ui_state_t *st, u32 rx, u32 ry, u32 rw, u32 rh, int y_slide_px, u32 *out_buf)
{
    cv_t cv;
    cv.buf     = out_buf;
    cv.rx      = (int)rx;
    cv.ry      = (int)ry;
    cv.rw      = (int)rw;
    cv.rh      = (int)rh;
    cv.y_slide = y_slide_px;
    cv.accent  = g_theme_colors[st->prefs.theme % UI_THEME_COUNT];

    /* Always fill opaque C_BG (even above y_slide_px!) so slide-in NEVER flashes half live-view! */
    u32 total = rw * rh;
    for (u32 i = 0u; i < total; i++) out_buf[i] = C_BG;

    switch (st->page) {
        case UI_PAGE_SHELF:     render_page_shelf(&cv, st);     break;
        case UI_PAGE_FINETUNE:  render_page_finetune(&cv, st);  break;
        case UI_PAGE_STUDIO: render_palette(&cv,st); break;
        case UI_PAGE_COLOR: render_studio(&cv,st); break;
        case UI_PAGE_ADJUST:    render_page_adjust(&cv, st);    break;
        case UI_PAGE_HSL:       render_page_hsl(&cv, st);       break;
        case UI_PAGE_INTERFACE: render_page_interface(&cv, st); break;
        case UI_PAGE_ASSIST:    render_page_assist(&cv, st);    break;
        case UI_PAGE_GRID:      render_page_grid(&cv, st);      break;
        case UI_PAGE_PERSONAL:  render_page_personal(&cv, st);  break;
        case UI_PAGE_WATERMARK: render_page_watermark(&cv, st); break;
        case UI_PAGE_RENAME:    render_page_rename(&cv, st);    break;
        case UI_PAGE_LUT_MGR:   render_page_lut_mgr(&cv, st);   break;
        case UI_PAGE_CAL:       cal_page(&cv, st);              break;

        case UI_PAGE_BIND: render_bind(&cv,st);break;
        case UI_PAGE_TOOLS:     render_page_tools(&cv, st);     break;
        default:                render_page_home(&cv, st);      break;
    }
}

/* Minimalist Semi-Transparent Left Vertical LUT Selection List (248x432, rendered in <=16px slices!) */
void gx9_ui_render_peek_slice_alpha(const gx9_ui_state_t *st, u32 ly, u32 lh, u32 alpha_q8, u32 *buf_wxlh)
{
    for (u32 i = 0u; i < PEEK_W * lh; i++) buf_wxlh[i] = 0u;
    cv_t cv;
    cv.buf = buf_wxlh; cv.rx = 0; cv.ry = (int)ly;
    cv.rw = (int)PEEK_W; cv.rh = (int)lh;
    cv.y_slide = 0;
    cv.accent = g_theme_colors[st->prefs.theme % UI_THEME_COUNT];

    /* Frosted minimalist semi-transparent obsidian glass card (post-pass sets true OSD alpha!) */
    fill_rrect(&cv, 0, 0, (int)PEEK_W, (int)PEEK_H, 14, RGBA(12, 15, 20, 255));
    stroke_rrect(&cv, 0, 0, (int)PEEK_W, (int)PEEK_H, 14, 1, RGBA(255, 255, 255, 48));

    /* Top Minimal Category Header (y = 0..46) */
    const char *cat_lbl = gx9_ui_cat_name(st->cat_name_en, ui_is_en(st));
    draw_text_clip(&cv, 1u, 14, 10, 164, cat_lbl, cv.accent);
    char cnt_s[16]; char *cp = cnt_s;
    cp = append_int(cp, (int)st->pos_in_cat, 0, cnt_s + 14);
    cp = append_str(cp, "/", cnt_s + 14);
    cp = append_int(cp, (int)st->total_in_cat, 0, cnt_s + 14);
    *cp = '\0';
    draw_text_right(&cv, 0u, (int)PEEK_W - 14, 14, cnt_s, RGBA(190, 198, 212, 220));
    fill_rect(&cv, 12, 46, (int)PEEK_W - 24, 1, RGBA(255, 255, 255, 30));

    /* Vertical LUT Selection List (7 visible rows, y = 52..386) */
    if (st->peek_count == 0u) {
        draw_text_center(&cv, 0u, (int)PEEK_W / 2, 196, (int)PEEK_W - 24,
                         L(st, "暂无胶卷", "No Films"), RGBA(190, 198, 212, 210));
    } else {
        for (u32 i = 0u; i < st->peek_count && i < PEEK_VISIBLE; i++) {
            int ry = 52 + (int)i * 48;
            int is_sel = (i == st->peek_sel_vis);
            if (is_sel) {
                fill_rrect(&cv, 8, ry, (int)PEEK_W - 22, 44, 9, RGBA(255, 255, 255, 28));
                fill_rrect(&cv, 8, ry + 8, 3, 28, 1, st->lut_enabled ? cv.accent : C_TXT_DIM);
            }
            const char *nm = st->peek_names[i] ? st->peek_names[i] : "";
            u32 col = is_sel ? (st->lut_enabled ? C_TXT : C_TXT_SUB) : RGBA(205, 212, 224, 210);
            draw_text_clip(&cv, is_sel ? 1u : 0u, 20, ry + (44 - font_lh(is_sel ? 1u : 0u)) / 2,
                           (int)PEEK_W - 56, nm, col);
            if (is_sel) {
                draw_text_right(&cv, 0u, (int)PEEK_W - 20, ry + (44 - font_lh(0u)) / 2, "▶",
                                st->lut_enabled ? cv.accent : C_TXT_DIM);
            }
        }
        /* Subtle translucent scrollbar on right edge */
        if (st->total_in_cat > PEEK_VISIBLE) {
            int sb_x = (int)PEEK_W - 8, sb_y = 54, sb_h = (int)PEEK_VISIBLE * 48 - 6;
            fill_rrect(&cv, sb_x, sb_y, 2, sb_h, 1, RGBA(255, 255, 255, 26));
            int th = (sb_h * (int)PEEK_VISIBLE) / (int)st->total_in_cat;
            if (th < 22) th = 22;
            u32 max_sc = st->total_in_cat - PEEK_VISIBLE;
            u32 sc_clamped = (st->peek_scroll > max_sc) ? max_sc : st->peek_scroll;
            int ty = sb_y + ((sb_h - th) * (int)sc_clamped) / (int)max_sc;
            fill_rrect(&cv, sb_x, ty, 2, th, 1, cv.accent);
        }
    }

    /* Bottom Minimal Action Hint (y = 390..432) */
    fill_rect(&cv, 12, 390, (int)PEEK_W - 24, 1, RGBA(255, 255, 255, 30));
    draw_text_center(&cv, 0u, (int)PEEK_W / 2, 398, (int)PEEK_W - 16,
                     L(st, "↑↓ 切换  ·  → 质感", "↑↓ Film  ·  → Texture"),
                     RGBA(224, 230, 240, 240));

    /* Convert rendered dark card to genuine frosted semi-transparent OSD alpha (glass ~56%, pill ~74%, text ~96%) */
    for (u32 i = 0u; i < PEEK_W * lh; i++) {
        u32 p = buf_wxlh[i];
        if (p == 0u) continue;
        u32 r = (p >> 24) & 0xffu;
        u32 g = (p >> 16) & 0xffu;
        u32 b = (p >>  8) & 0xffu;
        u32 mx = (r > g) ? r : g;
        if (b > mx) mx = b;
        u32 a;
        if (mx <= 22u)      a = 142u;
        else if (mx <= 68u) a = 142u + ((mx - 22u) * 70u) / 46u;
        else                a = 212u + ((mx - 68u) * 43u) / 187u;
        if (alpha_q8 < 256u) a = (a * alpha_q8 + 128u) >> 8;
        if (a > 255u) a = 255u;
        buf_wxlh[i] = (p & 0xffffff00u) | a;
    }
}

void gx9_ui_render_peek_slice(const gx9_ui_state_t *st, u32 ly, u32 lh, u32 *buf_wxlh)
{
    gx9_ui_render_peek_slice_alpha(st, ly, lh, 256u, buf_wxlh);
}

void gx9_ui_render_peek_bar(const gx9_ui_state_t *st, u32 *buf_wxh)
{
    gx9_ui_render_peek_slice(st, 0u, PEEK_H, buf_wxh);
}

#define GX9_CTRL_UI_IMPL
#include "gx9_ctrl.h"

void gx9_osd_blit_cached(u32 fb_cached, u32 bx, u32 by, u32 bw, u32 bh, const u32 *src, u32 src_stride_px)
{
#ifndef GX9_HOST_TEST
    for (u32 r = 0u; r < bh; r++) {
        u32 *dst = (u32 *)(fb_cached + (by + r) * GX9_OSD_STRIDE + bx * 4u);
        fw_memcpy(dst, src + r * src_stride_px, bw * 4u);
        u32 lo = (u32)dst & ~31u;
        u32 hi = ((u32)dst + bw * 4u + 31u) & ~31u;
        dcache_clean_invalidate((void *)lo, hi - lo);
    }
    __asm__ volatile("dsb sy" ::: "memory");
#else
    (void)fb_cached; (void)bx; (void)by; (void)bw; (void)bh; (void)src; (void)src_stride_px;
#endif
}

/* Smooth aspect-preserving EVF/HDMI scaled band blitter (Zero-FPU, crisp 2-tap horizontal linear filter!) */
void gx9_osd_blit_scaled_cached(u32 fb_cached, u32 disp_stride_b,
                                u32 dst_ox, u32 dst_oy, u32 dst_w, u32 dst_h,
                                u32 src_w, u32 src_h, u32 src_y0, u32 band_h,
                                const u32 *src_band, u32 src_stride_px)
{
#ifndef GX9_HOST_TEST
    if (dst_w == 0u || dst_h == 0u || src_w == 0u || src_h == 0u || band_h == 0u) return;
    u32 dy0 = (src_y0 * dst_h) / src_h;
    u32 dy1 = ((src_y0 + band_h) * dst_h + src_h - 1u) / src_h;
    if (dy1 > dst_h) dy1 = dst_h;
    u32 x_step_q16 = (src_w << 16) / dst_w;

    for (u32 dy = dy0; dy < dy1; dy++) {
        u32 sy = (dy * src_h) / dst_h;
        if (sy < src_y0 || sy >= src_y0 + band_h) continue;
        const u32 *srow = src_band + (sy - src_y0) * src_stride_px;
        u32 *dst = (u32 *)(fb_cached + (dst_oy + dy) * disp_stride_b + dst_ox * 4u);
        u32 sx_q16 = 0u;
        for (u32 dx = 0u; dx < dst_w; dx++) {
            u32 sx = sx_q16 >> 16;
            if (sx + 1u < src_w) {
                u32 f = (sx_q16 >> 8) & 255u;
                u32 p0 = srow[sx], p1 = srow[sx + 1u];
                if (p0 == p1 || f < 16u) {
                    dst[dx] = p0;
                } else if (f > 240u) {
                    dst[dx] = p1;
                } else {
                    u32 inv = 256u - f;
                    u32 r = (((p0 >> 24) & 255u) * inv + ((p1 >> 24) & 255u) * f) >> 8;
                    u32 g = (((p0 >> 16) & 255u) * inv + ((p1 >> 16) & 255u) * f) >> 8;
                    u32 b = (((p0 >>  8) & 255u) * inv + ((p1 >>  8) & 255u) * f) >> 8;
                    u32 a = (( p0        & 255u) * inv + ( p1        & 255u) * f) >> 8;
                    dst[dx] = (r << 24) | (g << 16) | (b << 8) | a;
                }
            } else {
                dst[dx] = srow[src_w - 1u];
            }
            sx_q16 += x_step_q16;
        }
        u32 lo = (u32)dst & ~31u;
        u32 hi = ((u32)dst + dst_w * 4u + 31u) & ~31u;
        dcache_clean_invalidate((void *)lo, hi - lo);
    }
    __asm__ volatile("dsb sy" ::: "memory");
#else
    (void)fb_cached; (void)disp_stride_b; (void)dst_ox; (void)dst_oy;
    (void)dst_w; (void)dst_h; (void)src_w; (void)src_h; (void)src_y0;
    (void)band_h; (void)src_band; (void)src_stride_px;
#endif
}

void gx9_osd_clear_stride_cached(u32 fb_cached, u32 disp_stride_b, u32 bx, u32 by, u32 bw, u32 bh, u32 *zero_row)
{
#ifndef GX9_HOST_TEST
    if (bw == 0u || bh == 0u) return;
    if (disp_stride_b < 1024u || disp_stride_b > 16384u) disp_stride_b = GX9_OSD_STRIDE;
    for (u32 r = 0u; r < bh; r++) {
        u32 *dst = (u32 *)(fb_cached + (by + r) * disp_stride_b + bx * 4u);
        u32 rem = bw;
        u32 *p = dst;
        while (rem > 0u) {
            u32 chunk = (rem > UI_CLEAR_CHUNK) ? UI_CLEAR_CHUNK : rem;
            fw_memcpy(p, zero_row, chunk * 4u);
            p += chunk;
            rem -= chunk;
        }
        u32 lo = (u32)dst & ~31u;
        u32 hi = ((u32)dst + bw * 4u + 31u) & ~31u;
        dcache_clean_invalidate((void *)lo, hi - lo);
    }
    __asm__ volatile("dsb sy" ::: "memory");
#else
    (void)fb_cached; (void)disp_stride_b; (void)bx; (void)by; (void)bw; (void)bh; (void)zero_row;
#endif
}

void gx9_osd_clear_cached(u32 fb_cached, u32 bx, u32 by, u32 bw, u32 bh, u32 *zero_row)
{
    gx9_osd_clear_stride_cached(fb_cached, GX9_OSD_STRIDE, bx, by, bw, bh, zero_row);
}

/* ---- 18. Direct Zero-Scratch-RAM Pure-Black LUT Conversion Progress Screen (0% Flicker!) ---- */
static void cvt_fb_fill(u32 *fb, u32 w, u32 h, u32 stride_px, int x0, int y0, int rw, int rh, u32 col)
{
    int x1 = x0 + rw, y1 = y0 + rh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)w) x1 = (int)w;
    if (y1 > (int)h) y1 = (int)h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int y = y0; y < y1; y++) {
        u32 *row = fb + (u32)y * stride_px;
        for (int x = x0; x < x1; x++) row[x] = col;
    }
}

static void cvt_fb_text_center(u32 *fb, u32 w, u32 h, u32 stride_px, u32 fidx, int cx, int y0, const char *s, u32 col)
{
    if (!s || !*s || !g_pack.ready || fidx >= 3u) return;
    int tw = measure_text(fidx, s);
    int pen_x = cx - tw / 2;
    const char *p = s;
    while (*p) {
        u16 cp = utf8_next(&p);
        ui_glyph_t g; int ya = 0;
        if (!find_glyph_fallback(fidx, cp, &g, &ya)) {
            pen_x += (cp > 0x7fu) ? 16 : 8;
            continue;
        }
        int dx0 = pen_x + (int)g.bx;
        int dy0 = y0 + (int)g.by + ya;
        for (int gy = 0; gy < (int)g.h; gy++) {
            int py = dy0 + gy;
            if (py < 0 || py >= (int)h) continue;
            u32 *row = fb + (u32)py * stride_px;
            for (int gx = 0; gx < (int)g.w; gx++) {
                int px = dx0 + gx;
                if (px < 0 || px >= (int)w) continue;
                u32 a = glyph_sample_a255(&g, gx, gy);
                if (a > 0u) row[px] = blend_rgba(row[px], col, a);
            }
        }
        pen_x += (int)g.adv;
    }
}

void gx9_ui_draw_cvt_fb(u32 *fb, u32 w, u32 h, u32 stride_px, u32 theme, int is_en,
                        u32 tgt_n, u32 cur_idx, u32 total, u32 permille)
{
    if (!fb || w < 160u || h < 120u || stride_px < w) return;
    if (permille > 1000u) permille = 1000u;
    u32 accent = g_theme_colors[theme % UI_THEME_COUNT];
    u32 black  = RGBA(0, 0, 0, 255);

    /* 1. Pure solid opaque black background (zero Live View bleed, zero flicker!) */
    for (u32 y = 0u; y < h; y++) {
        u32 *row = fb + y * stride_px;
        for (u32 x = 0u; x < w; x++) row[x] = black;
    }

    int cx = (int)(w / 2u);
    int cy = (int)(h / 2u);

    /* 2. Minimal Title Above Progress Bar */
    char title_s[40]; char *tp = title_s;
    if (is_en) {
        tp = append_str(tp, "Converting to ", title_s + 36);
        tp = append_int(tp, (int)((tgt_n == 9u) ? 9 : 17), 0, title_s + 36);
        tp = append_str(tp, "pt LUT", title_s + 36);
    } else {
        tp = append_str(tp, "正在转换 ", title_s + 36);
        tp = append_int(tp, (int)((tgt_n == 9u) ? 9 : 17), 0, title_s + 36);
        tp = append_str(tp, "位 LUT", title_s + 36);
    }
    *tp = '\0';
    cvt_fb_text_center(fb, w, h, stride_px, 1u, cx, cy - 64, title_s, C_TXT);

    /* 3. Sleek Centered Progress Bar */
    int bw = (int)((w * 56u) / 100u);
    if (bw < 140) bw = 140;
    if (bw > 560) bw = 560;
    int bh = 18;
    int bx = cx - bw / 2;
    int by = cy - bh / 2;
    /* Crisp outer border + dark inner track */
    cvt_fb_fill(fb, w, h, stride_px, bx,     by,     bw,     bh,     RGBA(74, 80, 96, 255));
    cvt_fb_fill(fb, w, h, stride_px, bx + 1, by + 1, bw - 2, bh - 2, RGBA(20, 23, 30, 255));
    /* Smooth theme-accent progress fill + subtle top highlight */
    int inner_w = bw - 4;
    int fw = (int)(((u32)inner_w * permille + 500u) / 1000u);
    if (fw > inner_w) fw = inner_w;
    if (fw > 0) {
        cvt_fb_fill(fb, w, h, stride_px, bx + 2, by + 2, fw, bh - 4, accent);
        u32 ar = ((accent >> 24) & 0xffu); ar = (ar + 36u > 255u) ? 255u : (ar + 36u);
        u32 ag = ((accent >> 16) & 0xffu); ag = (ag + 36u > 255u) ? 255u : (ag + 36u);
        u32 ab = ((accent >>  8) & 0xffu); ab = (ab + 36u > 255u) ? 255u : (ab + 36u);
        cvt_fb_fill(fb, w, h, stride_px, bx + 2, by + 2, fw, 2, RGBA(ar, ag, ab, 255));
    }

    /* 4. File Count & Percentage Below Bar */
    char stat_s[40]; char *sp = stat_s;
    sp = append_int(sp, (int)cur_idx, 0, stat_s + 36);
    sp = append_str(sp, " / ", stat_s + 36);
    sp = append_int(sp, (int)(total ? total : 1u), 0, stat_s + 36);
    sp = append_str(sp, "   ·   ", stat_s + 36);
    sp = append_int(sp, (int)(permille / 10u), 0, stat_s + 36);
    sp = append_str(sp, "%", stat_s + 36);
    *sp = '\0';
    cvt_fb_text_center(fb, w, h, stride_px, 1u, cx, cy + 28, stat_s, accent);

    /* 5. Subtle Power Safety Footer */
    cvt_fb_text_center(fb, w, h, stride_px, 0u, cx, cy + 72,
                       is_en ? "Writing SD card · Keep power on" : "请保持开机 · 写入 SD 卡中",
                       RGBA(120, 128, 144, 255));

#ifndef GX9_HOST_TEST
    for (u32 y = 0u; y < h; y++) {
        u32 *row = fb + y * stride_px;
        u32 lo = (u32)row & ~31u;
        u32 hi = ((u32)row + w * 4u + 31u) & ~31u;
        dcache_clean_invalidate((void *)lo, hi - lo);
    }
    __asm__ volatile("dsb sy" ::: "memory");
#endif
}
