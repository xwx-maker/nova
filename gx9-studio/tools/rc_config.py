from pathlib import Path as P
s=P('src/gx9_ldr.c').read_text()
def block(a,b):
 i=s.index(a);return s[i:s.index(b,i)]
def func(a):
 i=s.index(a);return s[i:s.index('\n}',i)+3]
P('out/config.c').write_text('''
#define main legacy_main
#include "../tools/test_host.c"
#undef main
#define MAX_LUTS 96
#define MAX_FAVS 32
#define fw_memcpy memcpy
#define CAT_FAV_ID 255
#define CAT_MYLUT_ID 254
#define CFG_MAGIC 0x43395847u
#define CFG_VER 10u
#define gx9_nova_fs_ok() 1
#define gx9_st_card_protected() 0
static gx9_ui_state_t g_ui;
static gx9_ui_prefs_t g_prefs;
static gx9_wm_cfg_t g_wm;
static gx9_recipe_t g_cur_rec,g_recipes[96];
static u16 g_favs[32];
static int g_cfg_dirty;
static struct {u32 active_slot,active_cat,fav_count,lut_count,cube_count,cat_count,lut_enabled,cfg_saves,heartbeat;}g_ldr;
static struct {u8 cat_id;}g_lut_meta[96];
static int gx9_stream_lut_blob(u32 id){return 0;}
''' +block('typedef struct {\n    u32 magic;\n    u32 version;\n    u16 active_slot','} gx9_cfg_t;')+'} gx9_cfg_t;\n'+block('static gx9_cfg_t      g_cfg_io;', '#define TEX_CFG_MAGIC')+block('#define TEX_CFG_MAGIC','static u32 tex_hash')+func('static u32 tex_hash')+block('static void tex_apply_to_active(void)\n{','static void fav_toggle')+func('static u32 cfg_checksum')+func('static int gx9_save_cfg_path(const char *path)\n{')+func('static int gx9_load_cfg_path(const char *path)\n{')+'''
#include <unistd.h>
#define FILE_EXISTS(f) (access(f,F_OK)==0)
int main(void){
 g_ldr.lut_count=96;
 g_ui.bind_map=3;
 if (FILE_EXISTS("../../before154rc1/GX9CFG.BIN")) {
  assert(!gx9_load_cfg_path("../../before154rc1/GX9CFG.BIN"));
  assert(g_ui.bind_map==3);
 }
 if (FILE_EXISTS("../../before154rc2/GX9CFG.BIN")) {
  assert(!gx9_load_cfg_path("../../before154rc2/GX9CFG.BIN"));
  assert(g_ui.bind_map<16);
 }
 g_ui.bind_map=57;
 g_ldr.active_slot=0;recipe_load_slot(0);
 g_cur_rec.strength=65;g_cur_rec.contrast=-3;g_cur_rec.hsl_h[3]=5;gx9_fx.value[4]=8;
 g_tex.cool_edge=7;g_cur_rec.vignette=-4;gx9_fx.value[1]=6;
 tex_capture_from_active();recipe_save_slot(0);
 recipe_load_slot(1);g_ldr.active_slot=1;
 assert(g_cur_rec.vignette==-4 && gx9_fx.value[1]==6);
 g_cur_rec.strength=90;g_cur_rec.contrast=7;gx9_fx.value[4]=-1;g_ui.hud_grid=3;
 assert(!gx9_save_cfg_path("out/testcfg.bin"));
 g_ui.bind_map=0;memset(&g_tex,0,sizeof g_tex);memset(g_recipes,0,sizeof g_recipes);
 assert(!gx9_load_cfg_path("out/testcfg.bin"));
 assert(g_ui.bind_map==57);assert(g_cur_rec.strength==90&&g_cur_rec.contrast==7&&gx9_fx.value[4]==-1&&g_ui.hud_grid==3);
 recipe_load_slot(0);
 assert(g_cur_rec.strength==65&&g_cur_rec.contrast==-3&&g_cur_rec.hsl_h[3]==5&&gx9_fx.value[4]==8);
 assert(g_tex.cool_edge==7&&g_cur_rec.vignette==-4&&gx9_fx.value[1]==6);
 puts("PASS old config, slot switch, global texture, HSL, grading, grid and reload");
}
''')
