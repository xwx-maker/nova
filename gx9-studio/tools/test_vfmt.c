/* Offline host test for gx9_vfmt.h against a read-only postboot1.bin. */
#define GX9_HOST_TEST 1
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/gx9_vfmt.h"

static int is_expected_photo_mode(unsigned m)
{
    static const unsigned photo[] = {
        0x09u, 0x0bu, 0x10u, 0x11u, 0x12u, 0x13u,
        0x16u, 0x17u, 0x18u, 0x1au, 0x1eu
    };
    for (unsigned i = 0; i < sizeof(photo) / sizeof(photo[0]); i++) {
        if (photo[i] == m) return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    FILE *fp = fopen(argv[1], "rb");
    assert(fp && !fseek(fp, VFMT_START - 0x047f0000u, SEEK_SET));

    enum { NW = (VFMT_END - VFMT_START) / 2u };
    u16 orig[NW], code[NW];
    assert(fread(orig, 1, sizeof orig, fp) == sizeof orig);
    fclose(fp);

    const u32 site_off = (GX9_VFMT_SITE - VFMT_START) / 2u;
    const u32 fake_bl = 0xf800f000u; /* synthetic Thumb-2 BL word */

    /* Every single halfword bit-flip in 0x048a610e..0x048a62e6 must be rejected. */
    for (unsigned i = 0; i < NW; i++) {
        memcpy(code, orig, sizeof orig);
        code[i] ^= 1u;
        assert(gx9_vfmt_apply(code, fake_bl, 1) == -1);
        code[i] ^= 1u;
        assert(memcmp(code, orig, sizeof orig) == 0);
    }

    /* Idempotent uninstall on stock, install, idempotent re-install, foreign BL reject. */
    assert(gx9_vfmt_apply(code, fake_bl, 0) == 0);
    assert(gx9_vfmt_apply(code, fake_bl, 1) == 1);
    assert(gx9_vfmt_apply(code, fake_bl, 1) == 0);
    assert(((u32)code[site_off] | ((u32)code[site_off + 1u] << 16)) == fake_bl);
    assert(gx9_vfmt_apply(code, fake_bl ^ 4u, 1) == -1);

    if (argc == 3) {
        FILE *out = fopen(argv[2], "wbx");
        assert(out && fwrite(code, 1, sizeof code, out) == sizeof code);
        fclose(out);
    }

    /* Clean restore must match postboot1.bin byte-for-byte. */
    assert(gx9_vfmt_apply(code, fake_bl, 0) == 1);
    assert(memcmp(code, orig, sizeof orig) == 0);

    /* Exhaustive 0..255 mode table check: photo modes hide, movie & unknown keep stock. */
    unsigned photo_cnt = 0;
    for (unsigned m = 0; m < 256u; m++) {
        int want = is_expected_photo_mode(m);
        assert(gx9_photo_mode((u8)m) == want);
        if (want) photo_cnt++;
    }
    assert(photo_cnt == 11u);
    assert(gx9_photo_mode(0x0du) == 0);

    puts("PASS vfmt: 236 mismatch cases, foreign BL rejection, idempotence, byte-exact restore, 256 mode cases");
    return 0;
}
