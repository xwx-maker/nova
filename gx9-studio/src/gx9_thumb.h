#pragma once
/* Bounded decoder for GX9 160x120 4:2:2 baseline EXIF thumbnails.
   No heap, no full-size JPEG processing. */
typedef struct {const u8 *p,*end,*ht[4];int bits,left,err,dc[3];} th_reader;
static int th_bit(th_reader *r){
 if(!r->left){
  if(r->p>=r->end){r->err=1;return 0;}
  r->bits=*r->p++;
  if(r->bits==255&&(r->p>=r->end||*r->p++)){r->err=1;return 0;}
  r->left=8;
 }
 return (r->bits>>--r->left)&1;
}
static int th_sym(th_reader*r,int t){
 const u8 *h=r->ht[t];int v=0,n=0;
 for(int i=0;i<16;i++){
  v=v*2+th_bit(r);
  if(v<h[i])return h[16+n+v];
  n+=h[i];v-=h[i];
 }
 r->err=1;return 0;
}
static int th_val(th_reader*r,int len){
 if(len>11){r->err=1;return 0;}
 int v=0;for(int i=0;i<len;i++)v=v*2+th_bit(r);
 return len && v<(1<<(len-1)) ? v+1-(1<<len) : v;
}
static int th_clip(int x){return x<0?0:x>255?255:x;}
static int th_block(th_reader *r,int c,const u8*q,u8*out){
 static const u8 zig[64]={0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
 static const short m[8][8]={
{91,126,118,106,91,71,49,25},
{91,106,49,-25,-91,-126,-118,-71},
{91,71,-49,-126,-91,25,118,106},
{91,25,-118,-71,91,106,-49,-126},
{91,-25,-118,71,91,-106,-49,126},
{91,-71,-49,126,-91,-25,118,-106},
{91,-106,49,25,-91,126,-118,71},
{91,-126,118,-106,91,-71,49,-25}
 };
 int z[64],tmp[64];for(int i=0;i<64;i++)z[i]=0;
 int t=c?2:0;r->dc[c]+=th_val(r,th_sym(r,t));
 if(r->dc[c]<-2048||r->dc[c]>2048)return 0;
 z[0]=r->dc[c]*q[0];
 for(int i=1;i<64;){
  int a=th_sym(r,t+1);if(!a)break;
  if(a==240){i+=16;continue;}
  i+=a>>4;if(i>=64||!(a&15)||(a&15)>10)return 0;
  z[zig[i]]=th_val(r,a&15)*q[i];i++;
 }
 if(r->err)return 0;
 for(int j=0;j<8;j++)for(int x=0;x<8;x++){
  int v=0;for(int i=0;i<8;i++)v+=m[x][i]*z[8*j+i];
  tmp[8*j+x]=(v+128)>>8;
 }
 for(int y=0;y<8;y++)for(int x=0;x<8;x++){
  int v=0;for(int i=0;i<8;i++)v+=m[y][i]*tmp[8*i+x];
  out[8*y+x]=th_clip(128+((v+128)>>8));
 }
 return 1;
}
static int th_decode(const u8 *b,unsigned n,gx9_cal_photo_t *rgb){
 if(n<600||b[0]!=255||b[1]!=216||b[2]!=255||b[3]!=219||b[6]||b[71]!=1||
 b[136]!=255||b[137]!=192||b[141]||b[142]!=120||b[143]||b[144]!=160||b[147]!=33||
 b[155]!=255||b[156]!=196||b[575]!=255||b[576]!=218)return 0;
 th_reader r;r.err=r.left=r.bits=0;r.dc[0]=r.dc[1]=r.dc[2]=0;
 unsigned j=159,seen=0;
 for(int k=0;k<4;k++){
  if(j+17>575)return 0;
  int id=b[j++];if(id&~17)return 0;
  int slot=(id&1)*2+(id>>4);seen|=1<<slot;
  r.ht[slot]=b+j;unsigned sum=0;for(int i=0;i<16;i++)sum+=b[j++];
  j+=sum;
 }
 if(j!=575||seen!=15)return 0;
 r.p=b+589;r.end=b+n;
 for(int y=0;y<120;y+=8)for(int x=0;x<160;x+=16){
  u8 pix[4][64];
  for(int i=0;i<4;i++)if(!th_block(&r,i<2?0:i-1,b+(i<2?7:72),pix[i]))return 0;
  for(int v=0;v<8;v++)for(int u=0;u<16;u++){
   int l=pix[u/8][v*8+u%8],cb=pix[2][v*8+u/2]-128,cr=pix[3][v*8+u/2]-128;
   rgb->y[(y+v)*160+x+u]=(u8)l;
   if(!(u&1)&&!(v&1)){
     int off=((y+v)/2)*160+x+u;
     rgb->c[off]=(signed char)cb;rgb->c[off+1]=(signed char)cr;
   }
  }
 }
 return !r.err;
}
static int gx9_thumbnail(const u8*b,unsigned n,gx9_cal_photo_t*rgb){
 if(n<600||b[0]!=255||b[1]!=216||b[2]!=255||b[3]!=225)return 0;
 unsigned end=4+256*b[4]+b[5];if(n>end)n=end;
 for(unsigned i=12;i+600<=n;i++)if(b[i]==255&&b[i+1]==216&&b[i+2]==255&&b[i+3]==219)
  return th_decode(b+i,n-i,rgb);
 return 0;
}
