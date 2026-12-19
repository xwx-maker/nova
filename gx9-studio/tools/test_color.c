/* Host unit test for NOVA GX9 v153 subtractive color density (src/gx9_color.h) */
#include <assert.h>
#include <stdio.h>
#include "../src/gx9_color.h"

int main(void)
{
    /* 1. Neutral gray (cb=0, cr=0) must remain strictly invariant for all y and density. */
    for (int d = -9; d <= 9; d++) {
        for (int y0 = 0; y0 <= 255; y0++) {
            int y = y0, cb = 0, cr = 0;
            film_color(&y, &cb, &cr, d, 0);
            assert(y == y0 && cb == 0 && cr == 0);
        }
    }

    /* 2. Black (y=0) and white (y=255) endpoints must remain strictly protected across all chroma & density. */
    static const int c_pts[5] = { -128, -64, 0, 64, 127 };
    for (int d = -9; d <= 9; d++) {
        for (int i = 0; i < 5; i++) {
            for (int j = 0; j < 5; j++) {
                int y0 = 0, cb0 = c_pts[i], cr0 = c_pts[j];
                film_color(&y0, &cb0, &cr0, d, 0);
                assert(y0 == 0 && cb0 == c_pts[i] && cr0 == c_pts[j]);

                int y1 = 255, cb1 = c_pts[i], cr1 = c_pts[j];
                film_color(&y1, &cb1, &cr1, d, 0);
                assert(y1 == 255 && cb1 == c_pts[i] && cr1 == c_pts[j]);
            }
        }
    }

    /* 3. No saturation multiplication: chroma (cb, cr) and hue are preserved bit-exact across density -9..9. */
    /* 4. Positive density darkens colorful midtones, negative density brightens symmetrically, zero clipping, strictly monotonic in y and density. */
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 5; j++) {
            int cbi = c_pts[i], crj = c_pts[j];
            for (int d = -9; d <= 9; d++) {
                int prev_y = -1;
                for (int y0 = 0; y0 <= 255; y0++) {
                    int y = y0, cb = cbi, cr = crj;
                    film_color(&y, &cb, &cr, d, 0);
                    assert(cb == cbi && cr == crj);
                    assert(y >= 0 && y <= 255);
                    assert(y >= prev_y); /* Monotonic in luma: zero inversion/clipping collapse */
                    if (y0 > 0 && y0 < 255 && (cbi || crj) && d != 0) {
                        int yr = y0, cbr = cbi, crr = crj;
                        film_color(&yr, &cbr, &crr, -d, 0);
                        assert((y - y0) == -(yr - y0)); /* Exact negative-density symmetry */
                    }
                    prev_y = y;
                }
            }
            if (cbi || crj) {
                int prev_yd = 256;
                for (int d = -9; d <= 9; d++) {
                    int y = 128, cb = cbi, cr = crj;
                    film_color(&y, &cb, &cr, d, 0);
                    assert(y <= prev_yd); /* Monotonic in density: higher density => lower/equal luma */
                    prev_yd = y;
                }
            }
        }
    }

    /* 5. Sample midtone chromatic check: positive density lowers luma noticeably, negative density raises it. */
    int y_pos = 128, cb_p = -43, cr_p = 127; /* saturated red */
    film_color(&y_pos, &cb_p, &cr_p, 9, 0);
    int y_neg = 128, cb_n = -43, cr_n = 127;
    film_color(&y_neg, &cb_n, &cr_n, -9, 0);
    assert(y_pos < 95 && y_pos > 80);
    assert(y_neg > 160 && y_neg < 176);
    assert(cb_p == -43 && cr_p == 127 && cb_n == -43 && cr_n == 127);

    /* 6. Shoulder & 3-way wheels compatibility check. */
    assert(film_shoulder(0, 9) == 0 && film_shoulder(16384, 0) == 16384);
    const i8 wheels[6] = { 5, -3, 0, 4, -2, 2 };
    int yw = 128, cbw = 20, crw = -10;
    film_color(&yw, &cbw, &crw, 5, wheels);
    assert(yw < 128 && cbw >= -128 && cbw <= 127 && crw >= -128 && crw <= 127);

    printf("ALL v153 gx9_color.h tests PASSED (red y=128 @ +9 -> %d, @ -9 -> %d)\n", y_pos, y_neg);
    return 0;
}
