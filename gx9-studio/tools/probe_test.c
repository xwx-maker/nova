#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
#include "../src/gx9_nr_probe.h"
int main(void){
 u8 image[2048]={0},copy[2048];u16 a[160],b[160];
 nr_blocks(image,a);
 for(int i=0;i<2048;i++){
    image[i]=7; memcpy(copy,image,sizeof image); nr_blocks(image,b);
    assert(!memcmp(copy,image,sizeof image));
    for(int j=0;j<160;j++) assert((a[j]!=b[j])==(i>=276 && i<916 && j==(i-276)/4));
    image[i]=0;
 }
 puts("PASS 2048 read-only offsets");
}
