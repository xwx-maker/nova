#pragma once
#include "../sdk/gx9.h"

/* GX9 1.5 postboot1. 0x048a619a is the slot-90 two-icon renderer.
 * Original: 621c movs r0,#0, 621e nop, 6220 cmp r0,#1,
 * 6222 beq 62cc (the stock epilogue). No pixels or renderer state written.
 * Fingerprint the entire function AND its format selector (0x048a610e..0x048a62e6),
 * normalizing only this build's exact BL. Never overwrite a foreign instruction. */
#define VFMT_START 0x048a610eu
#define VFMT_END   0x048a62e6u
#define VFMT_SIG   0xe1a2dd94u

static int gx9_vfmt_apply(volatile u16 *code, u32 bl, int install)
{
    const u32 off = (GX9_VFMT_SITE - VFMT_START) / 2u;
    const u16 orig_lo = (u16)GX9_VFMT_SITE_ORIG;
    const u16 orig_hi = (u16)(GX9_VFMT_SITE_ORIG >> 16);
    const u16 bl_lo   = (u16)bl;
    const u16 bl_hi   = (u16)(bl >> 16);
    u32 cur = (u32)code[off] | ((u32)code[off + 1u] << 16);
    if (cur != GX9_VFMT_SITE_ORIG && cur != bl) return -1;

    u32 hash = 2166136261u;
    for (u32 j = 0u; j < (VFMT_END - VFMT_START) / 2u; j++) {
        u16 hw = code[j];
        if (j == off) hw = orig_lo;
        else if (j == off + 1u) hw = orig_hi;
        hash = (hash ^ hw) * 16777619u;
    }
    if (hash != VFMT_SIG) return -1;
    if (((u32)code[off] | ((u32)code[off + 1u] << 16)) != cur) return -1;

    u32 want = install ? bl : GX9_VFMT_SITE_ORIG;
    if (cur == want) return 0;
    if ((((unsigned long)(code + off)) & 3u) == 0u) {
        *(volatile u32 *)(code + off) = want;
    } else {
        code[off]      = install ? bl_lo : orig_lo;
        code[off + 1u] = install ? bl_hi : orig_hi;
    }
    return 1;
}

/* MODE_DIAL_* table 0x045563c0, entries 72..83. Unknown and transitional
 * modes, MOVIE (0x0d), recording, playback and non-LV pages retain stock. */
static inline int gx9_photo_mode(u8 mode)
{
    switch (mode) {
        case 0x09: case 0x0b: case 0x10: case 0x11: case 0x12: case 0x13:
        case 0x16: case 0x17: case 0x18: case 0x1a: case 0x1e: return 1;
        default: return 0;
    }
}
