#pragma once
#include "../sdk/gx9.h"

/* Optical Highlight Diffusion Filter (HDF) on Y-plane only (zero chroma tint).
 * Extra static RAM: 481 bytes (32x14 grid + 32-byte shared band edge + 1-byte width).
 * Zero FPU, zero heap. */
static u8 g_hdf_grid[448];
static u8 g_hdf_edge[32];
static u8 g_hdf_edge_gw;

static void gx9_hdf(u8 *y, u32 w, u32 h, u32 stride, int level, int continuation)
{
    if (!continuation) g_hdf_edge_gw = 0u;
    if (!y || w == 0u || h == 0u || stride < w || level <= 0) return;
    if (level > 9) level = 9;

    u32 gw = (w < 32u) ? w : 32u;
    u32 gh = (h < 14u) ? h : 14u;
    u32 knee = 168u - (u32)level * 4u; /* soft-knee threshold: 164..132 */
    int has_prev = (continuation && g_hdf_edge_gw == (u8)gw) ? 1 : 0;

    /* 1. Low-cost 4x4 strided downsample + soft-knee quadratic highlight extraction */
    for (u32 gy = 0u; gy < gh; gy++) {
        u32 y0 = (gy * h) / gh;
        u32 y1 = ((gy + 1u) * h) / gh;
        if (y1 <= y0) y1 = y0 + 1u;
        for (u32 gx = 0u; gx < gw; gx++) {
            u32 x0 = (gx * w) / gw;
            u32 x1 = ((gx + 1u) * w) / gw;
            if (x1 <= x0) x1 = x0 + 1u;
            u32 sum = 0u, pk = 0u;
            for (u32 sy = 0u; sy < 4u; sy++) {
                u32 yy = y0 + ((y1 - y0) * (sy * 2u + 1u)) / 8u;
                if (yy >= h) yy = h - 1u;
                const u8 *row = y + yy * stride;
                for (u32 sx = 0u; sx < 4u; sx++) {
                    u32 xx = x0 + ((x1 - x0) * (sx * 2u + 1u)) / 8u;
                    if (xx >= w) xx = w - 1u;
                    u32 v = row[xx];
                    if (v > knee) {
                        u32 e = v - knee;
                        u32 hv = (e * e) >> 5;
                        if (hv > 255u) hv = 255u;
                        sum += hv;
                        if (hv > pk) pk = hv;
                    }
                }
            }
            u32 avg = sum >> 4;
            g_hdf_grid[gy * gw + gx] = (u8)((avg * 3u + pk) >> 2);
        }
    }

    /* 2. Separable 2-pass [1,2,1]/4 blur; continuation feeds prev band's bottom edge into gy=0 */
    for (int pass = 0; pass < 2; pass++) {
        for (u32 gy = 0u; gy < gh; gy++) {
            u8 *row = &g_hdf_grid[gy * gw];
            u8 tmp[32];
            for (u32 gx = 0u; gx < gw; gx++) {
                u32 l = (gx > 0u) ? row[gx - 1u] : row[0];
                u32 r = (gx + 1u < gw) ? row[gx + 1u] : row[gw - 1u];
                tmp[gx] = (u8)((l + ((u32)row[gx] << 1) + r + 2u) >> 2);
            }
            for (u32 gx = 0u; gx < gw; gx++) row[gx] = tmp[gx];
        }
        for (u32 gx = 0u; gx < gw; gx++) {
            u8 tmp[14];
            for (u32 gy = 0u; gy < gh; gy++) {
                u32 u = (gy > 0u) ? g_hdf_grid[(gy - 1u) * gw + gx]
                                  : (has_prev ? g_hdf_edge[gx] : g_hdf_grid[gx]);
                u32 d = (gy + 1u < gh) ? g_hdf_grid[(gy + 1u) * gw + gx] : g_hdf_grid[(gh - 1u) * gw + gx];
                tmp[gy] = (u8)((u + ((u32)g_hdf_grid[gy * gw + gx] << 1) + d + 2u) >> 2);
            }
            for (u32 gy = 0u; gy < gh; gy++) g_hdf_grid[gy * gw + gx] = tmp[gy];
        }
    }

    /* Anchor continuation top row to previous band's exact bottom field, and save this band's bottom field */
    if (has_prev) {
        for (u32 gx = 0u; gx < gw; gx++) g_hdf_grid[gx] = g_hdf_edge[gx];
    }
    for (u32 gx = 0u; gx < gw; gx++) g_hdf_edge[gx] = g_hdf_grid[(gh - 1u) * gw + gx];
    g_hdf_edge_gw = (u8)gw;

    /* 3. Bilinear upsample + screen-blend highlight bloom onto Y-plane (+40% diffusion on levels 1..9) */
    u32 gain = (((u32)level * 22u + 16u) * 7u + 2u) / 5u; /* 53..300 (+40% over 38..214) */
    u32 sx_q16 = (w > 1u && gw > 1u) ? (((gw - 1u) << 16) / (w - 1u)) : 0u;
    u32 sy_q16 = (h > 1u && gh > 1u) ? (((gh - 1u) << 16) / (h - 1u)) : 0u;
    u32 gy_q16 = 0u;

    for (u32 yy = 0u; yy < h; yy++) {
        u32 y0 = gy_q16 >> 16;
        u32 fy = (gy_q16 >> 8) & 255u;
        if (y0 + 1u >= gh) { y0 = (gh > 1u) ? (gh - 2u) : 0u; fy = (gh > 1u) ? 255u : 0u; }
        if(yy+1u==h && gh>1u){ y0=gh-2u; fy=256u; }
        u32 y1 = (y0 + 1u < gh) ? (y0 + 1u) : y0;
        const u8 *r0 = &g_hdf_grid[y0 * gw];
        const u8 *r1 = &g_hdf_grid[y1 * gw];
        u8 *dst = y + yy * stride;
        u32 gx_q16 = 0u;

        for (u32 xx = 0u; xx < w; xx++) {
            u32 x0 = gx_q16 >> 16;
            u32 fx = (gx_q16 >> 8) & 255u;
            if (x0 + 1u >= gw) { x0 = (gw > 1u) ? (gw - 2u) : 0u; fx = (gw > 1u) ? 255u : 0u; }
            u32 x1 = (x0 + 1u < gw) ? (x0 + 1u) : x0;
            u32 b0 = (u32)r0[x0] * (256u - fx) + (u32)r0[x1] * fx;
            u32 b1 = (u32)r1[x0] * (256u - fx) + (u32)r1[x1] * fx;
            u32 bl = ((b0 >> 8) * (256u - fy) + (b1 >> 8) * fy) >> 8;
            u32 v = dst[xx];
            u32 m = (bl * gain) >> 8;
            if (m > 255u) m = 255u; /* Clamp screen factor <= 1.0 to prevent overflow at levels 8..9 */
            u32 add = (m * (255u - v)) >> 8;
            u32 nv = v + add;
            dst[xx] = (u8)((nv > 255u) ? 255u : nv);
            gx_q16 += sx_q16;
        }
        gy_q16 += sy_q16;
    }
}

/* Cb and Cr alternate. Keep a same-channel previous sample for each pass. */
static void gx9_chroma_nr(u8 *uv,u32 width,u32 rows,u32 stride)
{
    if(width<6 || stride<width) return;
    for(u32 y=0;y<rows;y++){
        u8 *p=uv+y*stride;
        for(u32 channel=0;channel<2;channel++){
            int prev=p[channel];
            for(u32 x=channel+2;x+2<width;x+=2){
                int v=p[x],next=p[x+2];
                if((unsigned)(prev-next+12)<=24 && (unsigned)(v-prev+32)<=64)
                    p[x]=(prev+2*v+next+2)>>2;
                prev=v;
            }
        }
    }
}
