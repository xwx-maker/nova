from pathlib import Path as P
s=P('src/gx9_ldr.c').read_text()
a=s.index('    static u32 shortcut;');b=s.index('    if (g_hud_native_modal) {',a)
c=s.index('        if(!disp_hold_scans && !disp_combo_fired)shortcut');d=s.index('    if (replay_scans)',c)
e=s.index('static u8 gx9_detect_qmenu_uc(u32 fb)\n{');f=s.index('    u32 hits[2]',e)
P('out/keytest.c').write_text('''#define GX9_HOST_TEST 1
#include "gx9_ui.h"
#include <assert.h>
#include <stdio.h>
#define HOLD_SCANS 5
#define EV_OPEN_CTRL 1
#define EV_OPEN_PEEK 2
#define EV_OPEN_DUAL 3
static gx9_ui_state_t g_ui;
static struct {int active;}g_ctrl;
static struct {int open;}g_ldr;
static u32 g_hud_qmenu_tick,g_hud_qmenu_req,g_hud_native_modal,prev_raw,g_peek_from_lv,wait_release,wait_release_scans,disp_hold_scans,disp_combo_fired,replay_bits,replay_scans,ev,clk,last_v;
#define sys_ticks() clk
#define gx9_st_plain_liveview() 1
#define q_push(x) ev=(x)
void feed(u32 raw){
 u32 v=raw,*held_p=&v,*rel_p=&v,*pres_p=&v,*rep_p=&v;
'''+s[a:b]+''' if(!g_hud_native_modal){
'''+s[c:d]+'''prev_raw=raw;last_v=v;}
'''+s[e:f]+'''return 0;}
int main(){
 const unsigned keys[3]={GX9_K_DISP,GX9_K_FN1,GX9_K_AF_AE_LOCK};
 for(int k=0;k<3;k++)for(int j=0;j<4;j++){
  unsigned key=keys[k];
  g_ui.bind_map=(u8)(j<<(2*k));ev=0;replay_bits=0;replay_scans=0;
  feed(key);
  if(j==0){
   assert(last_v==key && !ev && !disp_hold_scans);
   for(int t=0;t<9;t++){feed(key);assert(last_v==key && !ev && !disp_hold_scans);}
   feed(0);assert(!replay_bits && !replay_scans);
  }else{
   assert(last_v==0);feed(0);assert(!ev && replay_bits==key);
   replay_bits=0;replay_scans=0;
   for(int t=0;t<9;t++)feed(key);assert(ev==j);feed(0);
  }
 }
 /* Disabled DISP + enabled AF/AE LOCK -> AF/AE LOCK shortcut still works cleanly */
 g_ui.bind_map=(u8)(2u<<4);ev=0;replay_bits=0;replay_scans=0;
 feed(GX9_K_DISP|GX9_K_AF_AE_LOCK);
 assert((last_v & GX9_K_DISP)==GX9_K_DISP && (last_v & GX9_K_AF_AE_LOCK)==0u);
 for(int t=0;t<6;t++)feed(GX9_K_DISP|GX9_K_AF_AE_LOCK);
 assert(ev==EV_OPEN_PEEK);feed(0);

 feed(GX9_K_Q_MENU);feed(0);clk=8000;assert(gx9_detect_qmenu_uc(GX9_OSD0));
 feed(GX9_K_SHUTTER_HALF);assert(!g_hud_native_modal&&!g_hud_qmenu_req);
 puts("PASS DISP/Fn1/AF_AE_LOCK disabled, short replay, long action, Q 8s + shutter release");
}
''')
