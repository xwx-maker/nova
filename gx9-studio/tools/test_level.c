/* Test a private copy of postboot1.bin. The source file is opened read-only. */
#define GX9_HOST_TEST 1
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/gx9_level.h"

int main(int argc,char **argv)
{
    assert(argc==2 || argc==3);
    FILE *fp=fopen(argv[1],"rb");
    assert(fp && !fseek(fp,GX9_LEVEL_START-0x047f0000u,SEEK_SET));
    u16 code[(GX9_LEVEL_END-GX9_LEVEL_START)/2], orig[sizeof code/2];
    assert(fread(orig,1,sizeof orig,fp)==sizeof orig);
    fclose(fp);
    for (unsigned i=0;i<sizeof code/2;i++) {
        memcpy(code,orig,sizeof code);
        code[i]^=1;
        assert(gx9_level_apply(code,1)==-1);
        code[i]^=1;
        assert(!memcmp(code,orig,sizeof code));
    }
    assert(gx9_level_apply(code,0)==0);
    assert(gx9_level_apply(code,1)==LEVEL_COUNT);
    assert(gx9_level_apply(code,1)==0);
    const unsigned dst[]={0x48a5124,0x48a5140,0x48a51c6,0x48a51e4,0x48a5624,0x48a56ce};
    unsigned n=0;
    for (unsigned i=0;i<sizeof code/2;i++) if (code[i]!=orig[i]) {
        if ((code[i]&0xf800)!=0xe000)continue;
        assert(n<6);
        assert(GX9_LEVEL_START+2*i+4+2*(code[i]&0x7ff)==dst[n]);
        n++;
    }
    assert(n==6);
    if (argc==3) {
        FILE *out=fopen(argv[2],"wb");
        assert(out && fwrite(code,1,sizeof code,out)==sizeof code);
        fclose(out);
    }
    code[level_sites[3].offset]=level_sites[3].original;
    assert(gx9_level_apply(code,1)==1);
    assert(gx9_level_apply(code,0)==LEVEL_COUNT && !memcmp(code,orig,sizeof code));
    puts("PASS level: 1151 mismatch cases, 6 destinations, idempotence, partial wake and byte-exact restore");
}
