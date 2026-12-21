#include <assert.h>
#include "../src/gx9_model.h"
#define M(s) gx9_supported_model((const unsigned char*)(s))
int main(void){
 assert(M("DC-GX9")&&M("DC-GX7MK3"));
 assert(!M("")&&!M("DC-GX9A")&&!M("DC-GX7MK3A")&&!M("DC-GX85")&&!M("DC-GX80")&&!M("DC-GX7MK2")&&!M("DC-GX7"));
}
