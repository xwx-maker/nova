/* GX9 Streaming Adobe/Resolve .cube 3D LUT Parser (Zero-FPU, freestanding ARMv7-A)
 * Ported from NOVA cube.c (Q16/Q14 fixed-point trilinear resampling, N=2..65 -> 9x9x9 YCbCr 6-bit).
 */
#pragma once
#include "../sdk/gx9.h"

#define GX9_CUBE_TABLE_BYTES 2187u
#define GX9_CUBE_WORK_SIZE   0xD200u /* 53.75 KiB: handles N up to 65 */

enum {
    GX9_CUBE_OK       = 0,
    GX9_CUBE_E_OPEN   = -1,
    GX9_CUBE_E_READ   = -2,
    GX9_CUBE_E_NOSIZE = -3,
    GX9_CUBE_E_SIZE   = -4,
    GX9_CUBE_E_1D     = -5,
    GX9_CUBE_E_COUNT  = -6,
    GX9_CUBE_E_WORK   = -7,
    GX9_CUBE_E_DOMAIN = -8
};

/* Optional: supply an external >= GX9_CUBE_WORK_SIZE 4-byte-aligned scratch buffer
 * so the .cube parser shares RAM with other subsystems instead of holding 54 KiB in BSS. */
void gx9_cube_set_work_buf(u32 *buf);

/* Fast header-only TITLE "..." reader (reads <= 512 bytes); returns 1 if title found. */
int gx9_cube_peek_title(const char *path, char *title_out, u32 max_len);

/* Stream-convert a .cube file on SD card to 729x3 (2187 B) YCbCr 6-bit table.
 * clip=0: delta mode (preserves out-of-gamut), clip=1: clipped mode. */
int gx9_cube_convert(const char *path, u8 *table_2187, int clip, char *title_out32);

/* Pack 729x3 YCbCr 6-bit table into GX9 Venus Engine 8-sublattice hardware u32 nodes[729]. */
void gx9_cube_pack_hw(u32 *nodes_729, const u8 *table_2187);

/* Convenience: stream .cube from SD -> pack directly into hardware nodes[729].
 * table_2187 is caller scratch (2187 B); gx9_ldr.c shares g_nlut_raw_buf to save 2.1 KiB BSS. */
int gx9_cube_load_hw(const char *path, u8 *table_2187, u32 *nodes_729, int clip, char *title_out32);
