#include "gx9_marks.h"
static const u8 *unpack_mark(const u8 *p,u8 *row,int w){
    for(int x=0;x<w;){
        int b=*p++,n=b?(b&15)+1:*p++;
        while(n--)row[x++]=(b>>4)*17;
    }
    row[w]=0;
    return p;
}
static void stamp_logo(const wm_cv_t *c,int style,int width,int bottom,int shade){
    int white=style==WM_OVERLAY;
    const u8 *p=white?mark2:style==WM_NEW_YEAR?mark0:mark1;
    int sw=white?288:432,sh=white?MH2:style==WM_NEW_YEAR?MH0:MH1;
    int h=width*sh/sw,top=bottom-h,left=(c->vw-width)/2+shade;
    int b=c->band_y,e=b+c->h,x0=0,x1=width,y0=0,y1=h;
    if(c->orient==WM_ORIENT_LANDSCAPE){y0=b-top;y1=e-top;}
    else if(c->orient==WM_ORIENT_PORTRAIT_CCW){x0=b-left;x1=e-left;}
    else {x0=c->full_h-e-left;x1=c->full_h-b-left;}
    if(x0<0)x0=0;
    if(x1>width)x1=width;
    if(y0<0)y0=0;
    if(y1>h)y1=h;
    if(y0>=y1||x0>=x1)return;
    u8 rows[2][433];
    int last=-1;
    for(int y=y0;y<y1;y++){
        int v=y*sh*256/h,k=v>>8,t=v&255;
        while(last<k+1){
            last++;
            if(last<sh)p=unpack_mark(p,rows[last&1],sw);
            else for(int j=0;j<=sw;j++)rows[last&1][j]=0;
        }
        u8 *a=rows[k&1],*d=rows[(k+1)&1];
        int step=sw*65536/width;
        for(int x=x0;x<x1;x++){
            int u=x*step,i=u>>16,f=(u>>8)&255;
            int l=a[i]*(256-t)+d[i]*t,r=a[i+1]*(256-t)+d[i+1]*t;
            int alpha=(l*(256-f)+r*f+32768)>>16;

            if(alpha)wm_set_px(c,left+x,top+y,white?(shade?16:255):231,white?0:-31,white?0:13,shade?alpha/5:alpha);
        }
    }
}
static void stamp_line(const wm_cv_t *c,const char *s,int y,int lh){
    if(!*s||!g_wm_font_v2)return;
    int base=post_rd16(g_wm_font_v2);
    if(!base)return;
    int sc=lh*256/base;
    if(sc<64)sc=64;
    int w=wm_measure_aa_tracked(s,sc,0);
    wm_draw_aa_tracked(c,(c->vw-w)/2,y-lh/2,sc,0,s,255,0,0,255,1);
}
static void stamp_draw(const wm_cv_t *c,const gx9_wm_cfg_t *wm,const gx9_live_exif_t *ex){
    int h=c->vh,w=c->vw<h?c->vw:h;
    int unit=w*(wm->size==WM_SIZE_SMALL?68:wm->size==WM_SIZE_LARGE?100:82)/100;
    if(wm->style!=WM_OVERLAY){
        stamp_logo(c,wm->style,unit*354/1000,wm->style==WM_XMAS?h:h-w*63/1000,0);
        return;
    }
    int anchor=h-w*52/1000;
    int off=1+unit/1400;
    stamp_logo(c,wm->style,unit*190/1000,anchor-unit*92/1000+off,off);
    stamp_logo(c,wm->style,unit*190/1000,anchor-unit*92/1000,0);
    const char *model="Shot on LUMIX GX9";
#ifndef GX9_HOST_TEST
    if(((const volatile u8*)GX9_MODEL_STR)[5]=='7')model="Shot on LUMIX GX7MK3";
#endif
    stamp_line(c,model,anchor-unit*53/1000,unit*35/1000);
    char info[48],tmp[24];int n=0;
    if(ex&&ex->fl_ok&&ex->fl100>=400&&ex->fl100<=80000)n=gx9_fmt_focal(info,ex->fl100);
    if(ex&&ex->av_ok){
        gx9_fmt_aperture(tmp,ex->av_apex256);
        if(n)info[n++]=' ';
        info[n++]='F';
        for(int i=2;tmp[i];i++)info[n++]=tmp[i];
    }
    info[n]=0;
    stamp_line(c,info,anchor-unit*10/1000,unit*30/1000);
}
