/* gx9_s5l.c -- S5L1 container reader, ported from the pre-migration navv4 route.
 * 17^3 / 33^3 Direct-YCbCr table -> GX9 9^3 6-bit YCbCr table (729-node subset, no interpolation).
 * CRC32 is checked over the whole body before the table is extracted (fail-closed).
 *
 * I/O model (2026-12-15): small per-row fw_fread calls were too slow on the camera SD layer and
 * could exceed the 3 s task heartbeat watchdog during a card switch.  17^3 (22,660 B) is now read
 * in one open + one large read into the caller's scratch buffer; 33^3 uses large CRC chunks and
 * seek/read of the 81 grid rows only.
 */
#include "gx9_s5l.h"

#define S5L_MAGIC        0x314C3553u
#define S5L_VERSION      1u
#define S5L_FLAG_BEEF9   0x01u
#define S5L_FLAG_YCBCR17 0x02u
#define S5L_FLAG_YCBCR33 0x04u
#define S5L_HDR          64u
#define S5L_BEEF         2944u
#define S5L17_TOTAL      22660u
#define S5L33_TOTAL      146756u

static u32 rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static const u32 s_crc_nib[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
    0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
    0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
};

static u32 crc32_update(u32 c, const u8 *p, u32 n)
{
    for (u32 i = 0; i < n; i++) {
        c ^= (u32)p[i];
        c = (c >> 4) ^ s_crc_nib[c & 0x0Fu];
        c = (c >> 4) ^ s_crc_nib[c & 0x0Fu];
    }
    return c;
}

static u32 read_full(void *fp, u8 *dst, u32 n)
{
    u32 done = 0u;
    while (done < n) {
        u32 got = fw_fread(dst + done, n - done, fp);
        if (!got) break;
        done += got;
    }
    return done;
}

static int parse_header(const u8 *h)
{
    if (rd32(h) != S5L_MAGIC) return GX9_S5L_E_MAGIC;
    if (rd32(h + 4u) != S5L_VERSION) return GX9_S5L_E_VERSION;
    u32 flags = rd32(h + 8u);
    if (!(flags & S5L_FLAG_BEEF9) || !(flags & (S5L_FLAG_YCBCR17 | S5L_FLAG_YCBCR33)))
        return GX9_S5L_E_FLAGS;
    return GX9_S5L_OK;
}

int gx9_s5l_title(const char *path, char *out, u32 cap)
{
    u8 h[S5L_HDR];
    if (!out || cap == 0u) return 0;
    out[0] = '\0';
    void *fp = fw_fopen(path, "r");
    if (!fp) return 0;
    u32 got = read_full(fp, h, S5L_HDR);
    fw_fclose(fp);
    if (got != S5L_HDR || parse_header(h) != GX9_S5L_OK) return 0;
    u32 i = 0u;
    for (; i < 24u && i + 1u < cap; i++) {
        char c = (char)h[0x10u + i];
        if (!c) break;
        out[i] = c;
    }
    out[i] = '\0';
    return 1;
}

int gx9_s5l_to_9x9x9(const char *path, u8 *out, void *scratch)
{
    if (!out || !scratch) return GX9_S5L_E_ARG;
    u8 *buf = (u8 *)scratch;
    u8 h[S5L_HDR];

    void *fp = fw_fopen(path, "r");
    if (!fp) return GX9_S5L_E_OPEN;
    u32 got = read_full(fp, h, S5L_HDR);
    if (got != S5L_HDR) { fw_fclose(fp); return GX9_S5L_E_READ; }
    int hrc = parse_header(h);
    if (hrc != GX9_S5L_OK) { fw_fclose(fp); return hrc; }

    u32 flags = rd32(h + 8u), crc = rd32(h + 12u);

    if (flags & S5L_FLAG_YCBCR17) {
        /* 17^3: read the whole body (22,596 B) into scratch in one large read. */
        u32 body = S5L17_TOTAL - S5L_HDR;
        got = read_full(fp, buf + S5L_HDR, body);
        fw_fclose(fp);
        if (got != body) return GX9_S5L_E_READ;
        u32 c = crc32_update(0xFFFFFFFFu, buf + S5L_HDR, body);
        if (~c != crc) return GX9_S5L_E_CRC;
        const u8 *tab = buf + S5L_HDR + S5L_BEEF;
        for (u32 iy9 = 0u; iy9 < 9u; iy9++) {
            u32 yi = (iy9 == 8u) ? 16u : iy9 * 2u;
            for (u32 icb9 = 0u; icb9 < 9u; icb9++) {
                u32 cbi = (icb9 == 8u) ? 16u : icb9 * 2u;
                for (u32 icr9 = 0u; icr9 < 9u; icr9++) {
                    u32 cri = (icr9 == 8u) ? 16u : icr9 * 2u;
                    u32 w = rd32(tab + ((cri * 17u + cbi) * 17u + yi) * 4u);
                    u32 o = ((iy9 * 9u + icb9) * 9u + icr9) * 3u;
                    for (u32 cc = 0u; cc < 3u; cc++) {
                        u32 v = (w >> (8u * cc)) & 0xFFu;
                        u32 q = (v + 2u) >> 2;
                        out[o + cc] = (u8)(q > 63u ? 63u : q);
                    }
                }
            }
        }
        return GX9_S5L_OK;
    }

    /* 33^3: chunked CRC pass, then seek/read only the 81 grid rows. */
    {
        u32 body = S5L33_TOTAL - S5L_HDR;
        u32 c = 0xFFFFFFFFu, left = body;
        while (left) {
            u32 want = (left < GX9_S5L_SCRATCH) ? left : GX9_S5L_SCRATCH;
            got = read_full(fp, buf, want);
            if (got != want) { fw_fclose(fp); return GX9_S5L_E_READ; }
            c = crc32_update(c, buf, got);
            left -= got;
        }
        if (~c != crc) { fw_fclose(fp); return GX9_S5L_E_CRC; }

        const u32 n = 33u, step = 4u, rowbytes = n * 4u;
        for (u32 icr9 = 0u; icr9 < 9u; icr9++) {
            u32 cri = (icr9 == 8u) ? (n - 1u) : icr9 * step;
            for (u32 icb9 = 0u; icb9 < 9u; icb9++) {
                u32 cbi = (icb9 == 8u) ? (n - 1u) : icb9 * step;
                u32 off = S5L_HDR + S5L_BEEF + (cri * n + cbi) * rowbytes;
                if (fw_fseek(fp, (int)off, 1) != 0) { fw_fclose(fp); return GX9_S5L_E_READ; }
                got = read_full(fp, buf, rowbytes);
                if (got != rowbytes) { fw_fclose(fp); return GX9_S5L_E_READ; }
                for (u32 iy9 = 0u; iy9 < 9u; iy9++) {
                    u32 yi = (iy9 == 8u) ? (n - 1u) : iy9 * step;
                    u32 w = rd32(buf + yi * 4u);
                    u32 o = ((iy9 * 9u + icb9) * 9u + icr9) * 3u;
                    for (u32 cc = 0u; cc < 3u; cc++) {
                        u32 v = (w >> (8u * cc)) & 0xFFu;
                        u32 q = (v + 2u) >> 2;
                        out[o + cc] = (u8)(q > 63u ? 63u : q);
                    }
                }
            }
        }
        fw_fclose(fp);
    }
    return GX9_S5L_OK;
}
