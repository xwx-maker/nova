#pragma once
#include "../sdk/gx9.h"

/* DC-GX9 1.5, postboot1. Work only on the live Thumb code, never the OSD.
 * Pitch 0x048a4fd4 draws the two E6 backgrounds, then EC ticks and 6/7
 * moving markers. Keep its coordinate setup, skip only the two rectangle
 * calls for each orientation. Roll 0x048a535c draws a centered E6 glyph
 * and its companion before the EC ticks. Bypass those two blocks only.
 * Every change is one aligned halfword; a branch over a BL leaves its
 * lower halfword unreachable. No changes to shared drawing primitives. */
#define GX9_LEVEL_START 0x048a4fd4u
#define GX9_LEVEL_END   0x048a58d2u
#define GX9_LEVEL_SIGNATURE 0x5ee91756u

typedef struct { u16 offset, original, branch; } gx9_level_site_t;
#define LEVEL_SKIP(site, original, dst) \
    { ((site)-GX9_LEVEL_START)/2u, (original), 0xe000u | (((dst)-(site)-4u)/2u) }
static const gx9_level_site_t level_sites[] = {
    /* Wide-mode pitch inner half-gap 76->68 (half 34) so L=33/34 joins roll seamlessly in both 4:3 & 16:9. */
    {(0x048a5012u - GX9_LEVEL_START) / 2u, 0x204cu, 0x2044u},
    /* Portrait pitch white + yellow/green lines: extend outward (12->33 left, 12->34 right) to join roll at C-65/C+66 (C-67/C+68 wide). */
    {(0x048a5114u - GX9_LEVEL_START) / 2u, 0x0b0cu, 0x0b21u},
    LEVEL_SKIP(0x048a5120u, 0xf02au, 0x048a5124u),
    {(0x048a5138u - GX9_LEVEL_START) / 2u, 0x070cu, 0x0722u},
    LEVEL_SKIP(0x048a513cu, 0xf02au, 0x048a5140u),
    /* Landscape pitch white + yellow/green lines: extend outward (12->33 left, 12->34 right) to join roll seamlessly. */
    {(0x048a51aau - GX9_LEVEL_START) / 2u, 0x0b0cu, 0x0b21u},
    LEVEL_SKIP(0x048a51c2u, 0xf02au, 0x048a51c6u),
    {(0x048a51d4u - GX9_LEVEL_START) / 2u, 0x000cu, 0x0022u},
    LEVEL_SKIP(0x048a51e0u, 0xf02au, 0x048a51e4u),
    /* Skip dark arc background AND redundant outer white ticks (which previously protruded past roll inner ends). */
    LEVEL_SKIP(0x048a558au, 0x9803u, 0x048a5624u),
    LEVEL_SKIP(0x048a562eu, 0x9802u, 0x048a56ceu),
};
#undef LEVEL_SKIP
#define LEVEL_COUNT (sizeof level_sites / sizeof level_sites[0])

/* Check all 1151 halfwords, including BL tails, literals and branch targets.
 * Accept a previous install across warm wake. Reject any unknown instruction. */
static int gx9_level_apply(volatile u16 *code, int hide)
{
    u32 sig=2166136261u, k=0;
    for (u32 i=0; i<(GX9_LEVEL_END-GX9_LEVEL_START)/2u; ++i) {
        u16 word=code[i];
        if (k<LEVEL_COUNT && i==level_sites[k].offset) {
            const gx9_level_site_t *s=&level_sites[k++];
            if (word!=s->original && word!=s->branch) return -1;
            word=s->original;
        }
        sig=(sig ^ word)*16777619u;
    }
    if (k!=LEVEL_COUNT || sig!=GX9_LEVEL_SIGNATURE) return -1;
    int changed=0;
    for (k=0;k<LEVEL_COUNT;k++) {
        const gx9_level_site_t *s=&level_sites[k];
        u16 wanted=hide ? s->branch : s->original;
        if (code[s->offset]!=wanted) {
            code[s->offset]=wanted;
            changed++;
        }
    }
    return changed;
}
