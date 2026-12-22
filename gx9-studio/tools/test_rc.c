#define GX9_HOST_TEST 1
#include <assert.h>
#include <stdio.h>
#include "../src/gx9_ui.h"
#include "../src/gx9_ctrl.h"
#include "../src/gx9_space.h"
int gx9_spc_mounted(u16 d){return 1;}
int gx9_spc_volume(int d,void **p){*p=(void*)1;return 0;}
int gx9_spc_cache_get(void*v,u32*out){out[0]=2048*120000;out[1]=2048*90000;out[4]=512;return 0;}
int gx9_spc_vol_info(void*v,u32*out,u32 op){return -1;}
int gx9_spc_drive_geom(int d,u32*out){return -1;}
int main(){
 u32 a,b;assert(gx9_sd_space(&a,&b)&&a==90000&&b==120000);
 gx9_lv_gest_t g={0};int block=0;
 gx9_lv_gest_feed(&g,1,835,130,&block);assert(block);
 assert(gx9_lv_gest_feed(&g,3,720,120,&block)==GX9_GEST_TRIG_CTRL);
 gx9_lv_gest_feed(&g,1,300,8,&block);
 assert(gx9_lv_gest_feed(&g,3,302,120,&block)==GX9_GEST_TRIG_NOVA);
 gx9_lv_gest_feed(&g,1,820,300,&block);assert(!block);
 gx9_lv_gest_feed(&g,1,16,220,&block);assert(block);
 assert(gx9_lv_gest_feed(&g,3,110,224,&block)==GX9_GEST_TRIG_PEEK);

 /* RC3 interactive finger-following drag & release snap tests (Left Peek / Right CC / Top NOVA) */
 gx9_drag_gest_t d={0};
 /* 1. Left edge: deadzone -> finger follow -> distance snap open */
 assert(!gx9_drag_gest_feed(&d,1,12,220,&block) && block && d.zone==GX9_GEST_LEFT_EDGE);
 assert(!gx9_drag_gest_feed(&d,3,18,220,&block) && !d.started);
 assert(gx9_drag_gest_feed(&d,3,80,222,&block) && d.started && d.prog==68 && d.dirty);
 assert(gx9_drag_alpha_q8(0,264)==48u && gx9_drag_alpha_q8(264,264)==256u);
 assert(gx9_drag_alpha_q8(132,264)>140u && gx9_drag_alpha_q8(132,264)<170u);
 assert(gx9_drag_gest_feed(&d,3,130,222,&block) && d.prog==118);
 assert(gx9_drag_gest_feed(&d,2,130,222,&block) && d.active==2 && d.snap_open==1);

 /* 2. Left edge: short pull + slow release -> snap retract */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed(&d,1,10,200,&block);
 gx9_drag_gest_feed(&d,3,45,200,&block);
 gx9_drag_gest_feed(&d,3,48,200,&block); /* vx=+3 (<12), prog=38 (<92) */
 assert(gx9_drag_gest_feed(&d,2,48,200,&block) && d.active==2 && d.snap_open==0);

 /* 3. Left edge: short pull + fast flick right -> velocity snap open */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed(&d,1,10,200,&block);
 gx9_drag_gest_feed(&d,3,26,200,&block);
 gx9_drag_gest_feed(&d,3,50,200,&block); /* vx=+24 (>=12), prog=40 (>=20) */
 assert(gx9_drag_gest_feed(&d,2,50,200,&block) && d.active==2 && d.snap_open==1);

 /* 4. Left edge: vertical drag cancels without false trigger */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed(&d,1,14,200,&block);
 assert(!gx9_drag_gest_feed(&d,3,18,280,&block) && d.active==0 && d.zone==GX9_GEST_NONE);

 /* 5. Right Battery/EV strip: finger follow + flick back retract + single-sample fast flick */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed(&d,1,835,130,&block);assert(block && d.zone==GX9_GEST_RIGHT_EDGE);
 gx9_drag_gest_feed(&d,3,700,132,&block);assert(d.started && d.prog==135);
 gx9_drag_gest_feed(&d,3,720,132,&block); /* flick back right vx=+20 while prog=115<240 -> retract */
 assert(gx9_drag_gest_feed(&d,2,720,132,&block) && d.active==2 && d.snap_open==0);
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed(&d,1,840,120,&block);
 assert(gx9_drag_gest_feed(&d,2,760,124,&block) && d.active==2 && d.snap_open==1); /* 1-sample flick */

 /* 6. Right Panasonic native Fn zone (y>=200): NEVER grabbed */
 d=(gx9_drag_gest_t){0};
 assert(!gx9_drag_gest_feed_ex(&d,1,835,280,0,&block) && !block && d.active==0);

 /* 6b. Expanded native Fn drawer (fn_open=1): Fn4 (y=48) & Fn5 (y=140) NEVER intercepted; collapsed (fn_open=0) works */
 d=(gx9_drag_gest_t){0};
 assert(!gx9_drag_gest_feed_ex(&d,1,820,48,1,&block) && !block && d.active==0);
 assert(!gx9_drag_gest_feed_ex(&d,2,820,48,1,&block) && !block && d.active==0);
 assert(!gx9_drag_gest_feed_ex(&d,1,820,140,1,&block) && !block && d.active==0);
 assert(!gx9_drag_gest_feed_ex(&d,3,740,140,1,&block) && !block && d.active==0);
 /* Mid-deadzone transition fn_open 0->1 cancels untriggered right-edge grab cleanly */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed_ex(&d,1,830,120,0,&block);assert(block && d.active==1 && !d.started);
 assert(!gx9_drag_gest_feed_ex(&d,3,825,120,1,&block) && !block && d.active==0);
 /* Collapsed Fn drawer (fn_open=0): right-edge swipe left still opens Control Center */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed_ex(&d,1,835,130,0,&block);assert(block && d.zone==GX9_GEST_RIGHT_EDGE);
 assert(gx9_drag_gest_feed_ex(&d,3,700,132,0,&block) && d.started && d.prog==135 && block);
 assert(gx9_drag_gest_feed_ex(&d,2,700,132,0,&block) && d.active==2 && d.snap_open==1);

 /* 7. Top edge: downward shade finger follow + distance/velocity snap + snap step convergence */
 d=(gx9_drag_gest_t){0};
 gx9_drag_gest_feed(&d,1,420,16,&block);assert(block && d.zone==GX9_GEST_TOP_EDGE && d.max_span==480);
 gx9_drag_gest_feed(&d,3,422,190,&block);assert(d.started && d.prog==174);
 assert(gx9_drag_gest_feed(&d,2,422,190,&block) && d.active==2 && d.snap_open==1);
 u32 cur=0u; for(int s=0;s<14 && cur!=480u;s++) cur=gx9_drag_snap_step(cur,480u); assert(cur==480u);
 cur=480u; for(int s=0;s<14 && cur!=0u;s++) cur=gx9_drag_snap_step(cur,0u); assert(cur==0u);

 for(int i=0;i<9;i++){gx9_ctrl_hit_t t;assert(gx9_ctrl_hit_test(CC_X+55+(i%3)*109,CC_Y+90+(i/3)*114,&t)&&t.param==i);}
 puts("PASS capacity, edge gestures, RC3 finger-drag/snap, native Fn and nine tiles");
}
