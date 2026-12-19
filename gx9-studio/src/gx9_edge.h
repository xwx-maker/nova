#pragma once
/* Angles in tenths of a degree. Panasonic 1.5: roll at +2, pitch at +4.
 * Match the native reference for ordinary, inverted and portrait orientations. */
typedef struct { int ori, x, y; } edge_angles;
static int edge_smooth(int old,int v){
    int d=v-old;
    if(d>35 || d< -35) return v;
    return old+(d+(d<0?-1:1))/2;
}
static void edge_sample(edge_angles *a,int ori,int x,int y){
    if(x>1800||x< -1800||y>1800||y< -1800){a->ori=0;return;}
    switch(ori){
    case 1: break;
    case 3: x+=x<0?1800:-1800;break;
    case 6: x-=900;break;
    case 8: x+=900;break;
    default:a->ori=0;return;
    }
    if(y>900)y-=1800;
    else if(y< -900)y+=1800;
    a->x=a->ori==ori?edge_smooth(a->x,x):x;
    a->y=a->ori==ori?edge_smooth(a->y,y):y;
    a->ori=ori;
}
