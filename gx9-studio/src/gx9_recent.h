#pragma once
#include "gx9_thumb.h"
/* GX9 DCF folders and JPEG names are valid 8.3 entries. Retain only
 * numeric photo ordering. No I/O inside firmware callbacks. */
static char recent_leaf[13];
static int recent_dirs,recent_best,recent_limit,recent_count;
static int recent_visit(const u8 *e,u32 *ctx){
 (void)ctx;
 if(!e||++recent_count>2048)return 0;
 if((e[88]&0x0e)||!!(e[88]&16)!=recent_dirs)return 1;
 const char *p=(const char*)e+13;int n=0;
 for(int k=0;k<63 && e[13+k];k++){
   if(e[13+k]=='/'||e[13+k]=='\\'){p=(const char*)e+14+k;n=0;}else n++;
 }
 if(n!=(recent_dirs?8:12))return 1;
 for(int i=0;i<8;i++){
  int c=ascii_fold(p[i]);if(!(c>='0'&&c<='9')&&!(c>='a'&&c<='z')&&c!='_')return 1;
 }
 if(!recent_dirs&&(p[8]!='.'||ascii_fold(p[9])!='j'||ascii_fold(p[10])!='p'||ascii_fold(p[11])!='g'))return 1;
 int id=0;
 for(int i=recent_dirs?0:4;i<(recent_dirs?3:8);i++){
   if(p[i]<'0'||p[i]>'9')return 1;
   id=id*10+p[i]-'0';
 }
 if(id>recent_best&&id<recent_limit){
  recent_best=id;for(int i=0;i<n;i++)recent_leaf[i]=p[i];recent_leaf[n]=0;
 }
 return 1;
}
static int recent_search(void*vol,const char*pattern,int dirs,int limit){
 recent_best=recent_count=0;recent_limit=limit;recent_dirs=dirs;
 int a=0,b=0,n=0;
 gx9_find_args args={pattern,3,0,0,recent_visit,0};
 gx9_find(vol,&args,&a,0,&n,0,&b);gx9_find_end(a,b);
 return recent_best;
}
static int recent_read(gx9_cal_photo_t *dest){
 void*vol=0;
 if(!gx9_nova_fs_ok()||*(volatile u32*)0x04179b28u!=0x4301f24au||
    *(volatile u32*)0x041796d0u!=0x4fffe92du||*(volatile u16*)0x0417984au!=0xb57cu||
    *(volatile u32*)0x03f9bf9cu!=0x223fb570u||gx9_volume(0,&vol)||!vol)return 0;
 int limit=1000;
 for(int tries=0;tries<3;tries++){
  int dir=recent_search(vol,"\\DCIM\\*",1,limit);
  if(dir<100)break;
  limit=dir;
  char path[32];const char *base="A:\\DCIM\\";
  for(int i=0;i<8;i++)path[i]=base[i];
  for(int i=0;i<8;i++)path[8+i]=recent_leaf[i];
  path[16]='\\';path[17]='*';path[18]=0;
  if(!recent_search(vol,path+2,0,10000))continue;
  for(int i=0;i<13;i++)path[17+i]=recent_leaf[i];
  void*f=fw_fopen(path,"r");if(!f)continue;
  lock_scratch();
  u8*b=(u8*)g_band_buf;
  u32 len=fw_fread(b,sizeof(g_band_buf),f);fw_fclose(f);
  int ok=len<=sizeof(g_band_buf)&&gx9_thumbnail(b,len,dest);
  unlock_scratch();return ok;
 }
 return 0;
}
