/* gx9_s5l.h -- S5L1 container reader for the GX9 9x9x9 YCbCr table.
 *
 * Ported from the pre-migration navv4 route (LUT switch lag fix, 2026-12-13):
 *   - S5L1 layout (little endian):
 *       0x000  64 B header : magic "S5L1", version 1, flags (bit0 BEEF9, bit1 YCBCR17, bit2 YCBCR33),
 *                            CRC32 of the body, title[24], reserved[23] + photo_style at +0x3F
 *       0x040  2,944 B     : 0xBEEF 9^3 RGB block (not used by GX9)
 *       0xBC0  19,652 B    : Direct-YCbCr 17^3 table (Y | Cb<<8 | Cr<<16, index [cr*N*N+cb*N+y])
 *              or 143,748 B: Direct-YCbCr 33^3 table
 *   - GX9's hardware table is 9^3 at Y/Cb/Cr = 0,32,...,224,255, a subset of both grids
 *     (17^3: idx*2, 33^3: idx*4; 255 uses the last index).  No interpolation: take 729 entries
 *     and quantise the 8-bit values to 6-bit ((v+2)>>2, clamp 0..63).
 *   - Fail-closed on magic/version/flags/CRC/short read.
 *
 * Performance (2026-12-15): the 17^3 file (22,660 B) is read in ONE open + one large read into
 * the caller's scratch buffer and decoded from RAM (no per-row fw_fread calls -> well below the
 * 3 s task heartbeat watchdog).  33^3 uses chunked CRC + seek/read of the 81 grid rows only.
 *
 * Bake tool: gx9-nova-lab/tools/bake_s5l_gx9.py (GX9 delta convention; verified maxdiff=1 vs the
 * in-camera .cube path).
 */
#pragma once
#include "../sdk/gx9.h"

#define GX9_S5L_TABLE    2187u
#define GX9_S5L_SCRATCH  22660u   /* full 17^3 file; gx9_ldr.c passes g_band_buf (55,296 B) */

enum {
    GX9_S5L_OK        = 0,
    GX9_S5L_E_OPEN    = -1,
    GX9_S5L_E_READ    = -2,
    GX9_S5L_E_MAGIC   = -3,
    GX9_S5L_E_VERSION = -4,
    GX9_S5L_E_FLAGS   = -5,
    GX9_S5L_E_CRC     = -6,
    GX9_S5L_E_ARG     = -7
};

/* Returns 1 when the header is a valid S5L1 (magic/version/flags); copies the title (may be
 * empty). 0 = not S5L.  One open per candidate (used by the SD LUT scan). */
int gx9_s5l_title(const char *path, char *out, u32 cap);

/* Parse the S5L at `path` into the 9x9x9 YCbCr table (2187 B, index (iy*9+icb)*9+icr, 3 bytes
 * per node).  `scratch` must point to >= GX9_S5L_SCRATCH bytes (gx9_ldr.c reuses g_band_buf, so
 * this reader adds no static buffer).  Returns GX9_S5L_OK or a GX9_S5L_E_* code. */
int gx9_s5l_to_9x9x9(const char *path, u8 *out, void *scratch);
