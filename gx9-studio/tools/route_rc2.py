from pathlib import Path
s=Path('src/gx9_ldr.c').read_text()
a=s.index('        /* Physical front changes values.')
b=s.index('        /* === Left Minimalist',a)
c=s.index('        } else if(g_ui.page==UI_PAGE_COLOR){',b)
d=s.index('        /* === Page 0:',c)
f=s.index('        int cc_dial =')
g=s.index('        if (cc_dial',f)
Path('out/route.c').write_text('''#define GX9_HOST_TEST 1
#include "gx9_ui.h"
#include <assert.h>
#include <stdio.h>
static gx9_ui_state_t g_ui;gx9_effects_t gx9_fx;
#define DIRTY_FULL 1
#define gx9_mark_recipe_edited() ((void)0)
static int clamp_i(int a,int lo,int hi){return a<lo?lo:a>hi?hi:a;}
static int route(int fdial,int rdial){
 int lr=0,ud=0,dirty=0,btn_del=0,btn_afae=0;
'''+s[a:b]+'''
 if(0){
'''+s[c:d]+'''
 }
 return 100*ud+adj;
}
static int ctrl(int fdial,int rdial){
'''+s[f:g]+'''
return cc_dial;}
int main(void){
 for(int i=-1;i<=1;i+=2){
  g_ui.page=UI_PAGE_FINETUNE;
  assert(route(i,0)==i&&route(0,i)==100*i);
  assert(ctrl(i,0)==i&&ctrl(0,i)==i);
  g_ui.page=UI_PAGE_COLOR;
  for(int k=0;k<3;k++){
   g_ui.fx_row=k;int idx=FX_WHEEL+2*k;
   route(i,0);assert(gx9_fx.value[idx]==i&&gx9_fx.value[idx+1]==0);
   route(-i,0);route(0,i);assert(gx9_fx.value[idx]==0&&gx9_fx.value[idx+1]==i);
   route(0,-i);
  }
 }
 puts("PASS menu row/value, three grading axes and both control center dials");
}
''')
