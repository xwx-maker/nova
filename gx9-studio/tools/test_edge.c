#include <assert.h>
#include <stdio.h>
#include "../src/gx9_edge.h"
int main(void){
    edge_angles a={0};
    int ori[]={1,6,8,3,3},ref[]={0,900,-900,1800,-1800};
    for(int i=0;i<5;i++){
        edge_sample(&a,ori[i],ref[i],0);
        assert(a.ori && !a.x && !a.y);
    }
    edge_sample(&a,1,-30,27);assert(a.x==-30 && a.y==27);
    edge_sample(&a,1,-20,17);assert(a.x==-25 && a.y==22);
    edge_sample(&a,1,1801,0);assert(!a.ori);
    edge_sample(&a,0,0,0);assert(!a.ori);
    edge_sample(&a,8,-885,1799);assert(a.x==15 && a.y==-1);
    puts("PASS orientation, inverted, smoothing and invalid samples");
}
