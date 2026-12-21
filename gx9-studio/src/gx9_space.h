/* GX9 SD Card Free & Total Capacity Reader (DC-GX9 v1.5 / 0x0151)
 * Pure integer (Zero-FPU), zero heap, read-only firmware cache + volume query.
 */
#pragma once
#include "../sdk/gx9.h"

/* Verified DC-GX9 v1.5 (program.bin @ base 0x03e80000) firmware functions:
 * - 0x040ebc84: int is_mounted(u16 drive) -> non-zero if mounted
 * - 0x04179b28: int get_volume(int drive, void **vol_out) -> 0 on success
 * - 0x04177f42: int get_vol_cache(void *vol, u32 *out_176) -> 0 if cache state==5
 * - 0x04177f88: int query_vol_info(void *vol, u32 *out_176, u32 op) -> populates cache
 * - 0x03fa8bf8: int get_drive_geom(int drive, u32 *out_112) -> out[0]=phys total_mb
 */
FW(int, gx9_spc_mounted,    0x040ebc84u, u16 drive);
FW(int, gx9_spc_volume,     0x04179b28u, int drive, void **vol_out);
FW(int, gx9_spc_cache_get,  0x04177f42u, void *vol, u32 *out_176);
FW(int, gx9_spc_vol_info,   0x04177f88u, void *vol, u32 *out_176, u32 op);
FW(int, gx9_spc_drive_geom, 0x03fa8bf8u, int drive, u32 *out_112);

static int gx9_space_fw_ok(void)
{
#ifndef GX9_HOST_TEST
    if (*(volatile u16 *)GX9_VERSION_WORD_ADDR != 0x0151u ||
        *(volatile u32 *)0x040ebc84u != 0x20004601u ||
        *(volatile u32 *)0x04179b28u != 0x4301f24au ||
        *(volatile u16 *)0x04177f42u != 0xb538u || *(volatile u16 *)0x04177f44u != 0x460cu ||
        *(volatile u32 *)0x04177f88u != 0x4ff7e92du ||
        *(volatile u32 *)0x03fa8bf8u != 0x47f0e92du) {
        return 0;
    }
#endif
    return 1;
}

static int gx9_sd_space(u32 *free_mb, u32 *total_mb)
{
    if (free_mb)  *free_mb  = 0u;
    if (total_mb) *total_mb = 0u;
    if (!free_mb && !total_mb) return 0;

    if (!gx9_space_fw_ok()) return 0;
#ifndef GX9_HOST_TEST
    if (!gx9_st_card_present()) return 0;
#endif
    if (!gx9_spc_mounted(0u)) return 0;

    void *vol = (void *)0;
    if (gx9_spc_volume(0, &vol) != 0 || !vol) return 0;

    /* 176-byte (44 x u32) volume info struct populated by 0x03f9c920:
     *   [0]  = total data sectors (FAT: 0x03fd7462..70; exFAT: 0x03fd3032..44)
     *   [1]  = free data sectors  (FAT: 0x03fd7934..3c; exFAT: 0x03fd3d94..9c)
     *   [3]  = bytes per cluster  (sectors_per_cluster * bytes_per_sector)
     *   [4]  = bytes per sector   (e.g. 512)
     */
    u32 info[44];
    for (u32 i = 0u; i < 44u; i++) info[i] = 0u;

    /* Prefer lock-free read-only cache first (cache state == 5). */
    int rc = gx9_spc_cache_get(vol, info);
    if (rc != 0 || info[4] == 0u) {
        (void)gx9_spc_vol_info(vol, info, 0u);
        if (info[4] == 0u) {
            (void)gx9_spc_cache_get(vol, info);
        }
    }

    u32 bps = info[4];
    if (bps < 512u || bps > 0x100000u || (bps & (bps - 1u)) != 0u) return 0;

    u32 sec_per_mb = 0x100000u / bps; /* 2048 for 512 B sectors */
    if (sec_per_mb == 0u) return 0;

    u32 f_mb = info[1] / sec_per_mb;
    u32 t_mb = info[0] / sec_per_mb;

    if (t_mb == 0u) {
        u32 geom[28];
        for (u32 i = 0u; i < 28u; i++) geom[i] = 0u;
        if (gx9_spc_drive_geom(0, geom) == 0 && geom[0] != 0u) {
            t_mb = geom[0];
        }
    }
    if (t_mb == 0u || f_mb>t_mb) return 0;

    if (free_mb)  *free_mb  = f_mb;
    if (total_mb) *total_mb = t_mb;
    return 1;
}
