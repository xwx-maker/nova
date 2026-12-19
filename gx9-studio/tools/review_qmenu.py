"""Run the actual HUD panel classifier on fake SRAM in a host process."""
from pathlib import Path
import subprocess
s=Path('src/gx9_ldr.c').read_text()
f=s[s.index('static u8 gx9_detect_qmenu_uc(u32 fb)'):s.index('static void gx9_paint_custom_hud_target_locked(u32 target_fb)')]
f=f.replace('u32 fb','uintptr_t fb')
Path('out/review_q.c').write_text('''
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include "gx9_live.h"
#define UI_SCR_H 480
#define UI_SCR_W 864
static u32 lcd[480][864],fake_ticks;
static struct {u32 w,h,dst_w,dst_h,dst_oy,dst_ox,stride_b;}g_disp_cur={864,480,864,480,0,0,3456};
static u8 g_hud_native_modal,g_hud_qmenu_req;
static u32 g_hud_qmenu_tick;
#define sys_ticks() (fake_ticks)
#undef GX9_OSD0
#undef GX9_OSD1
#undef GX9_OSD_UNCACHED_BIT
#define GX9_OSD0 ((uintptr_t)lcd)
#define GX9_OSD1 1
#define GX9_OSD_UNCACHED_BIT 0
'''+f+'''
int main(void){
 assert(!gx9_detect_qmenu_uc(GX9_OSD0));
 g_hud_qmenu_req=g_hud_native_modal=1;fake_ticks=299;
 assert(gx9_detect_qmenu_uc(GX9_OSD0));
 memset(lcd[345],255,60*sizeof lcd[0]);fake_ticks=600;
 assert(gx9_detect_qmenu_uc(GX9_OSD0));
 fake_ticks=2000;assert(gx9_detect_qmenu_uc(GX9_OSD0));
 g_hud_qmenu_req=2;g_hud_qmenu_tick=fake_ticks;
 assert(gx9_detect_qmenu_uc(GX9_OSD0));
 memset(lcd,0,sizeof lcd);assert(!gx9_detect_qmenu_uc(GX9_OSD0));
 assert(!g_hud_qmenu_req);
 g_hud_native_modal=0;
 memset(lcd[345],255,60*sizeof lcd[0]);assert(!gx9_detect_qmenu_uc(GX9_OSD0));
 memset(lcd[120],255,90*sizeof lcd[0]);assert(gx9_detect_qmenu_uc(GX9_OSD0));
}
''')
subprocess.run('clang -O2 -DGX9_HOST_TEST -fsanitize=address,undefined -Isdk -Isrc out/review_q.c -o out/review_q'.split(),check=True)
subprocess.run(['out/review_q'],check=True)
print('PASS Q transition, sustained menu, second press, clear, dial-only and panel cases')
