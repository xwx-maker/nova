#pragma once
/* Each two-byte parameter in the existing ISP range 0x114..0x393
 * gets an 8-bit fingerprint. Collisions possible. Correlation only. */
static inline void nr_blocks(const u8 *image,volatile u16 *out){
    for(unsigned i=0;i<160;i++){
        const u8 *p=image+0x114+4*i;
        out[i]=(u16)(((p[0]^(p[1]*37u))<<8)|((p[2]^(p[3]*37u))&255u));
    }
}
