#include <stdio.h>
#include <assert.h>
#define GX9_HOST_TEST 1
#include "../src/gx9_ui.h"
#include "../src/gx9_thumb.h"
int main(int argc,char**argv){
 static u8 b[55296];static gx9_cal_photo_t rgb;
 for(int i=1;i<argc;i++){
 FILE*f=fopen(argv[i],"rb");assert(f);unsigned n=fread(b,1,sizeof b,f);fclose(f);
 assert(gx9_thumbnail(b,n,&rgb));
 for(unsigned j=0;j+4<n;j++)if(b[j]==255&&b[j+1]==216&&b[j+2]==255&&b[j+3]==219){assert(!gx9_thumbnail(b,j+4,&rgb));break;}
 }
 fwrite(&rgb,1,sizeof rgb,stdout);
}
