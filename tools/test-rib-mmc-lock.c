/* Runs on the Mac: cc -o /tmp/t tools/test-rib-mmc-lock.c && /tmp/t */
#include <stdio.h>
#include "rib34/mmc-lock.h"
#include "rib34/layout.h"
static int bad,n;
static void want(int expected,unsigned op,unsigned arg,unsigned count){
    n++;
    if(rib_mmc_allowed(op,arg,count)!=expected){bad++;printf("wrong: command %u at %u, %u blocks\n",op,arg,count);}
}
int main(void){
    static const struct {unsigned from,to;} in[]={{1067648,1133184},{3623680,14437120}};
    /* The areas and the program that writes must agree. */
    if(BOOT_START!=RIB_BOOT_START||BOOT_START+BOOT_SIZE!=RIB_BOOT_END||SLOT_START!=RIB_SLOT_START
       ||SLOT_START+SLOT_SIZE!=RIB_SLOT_END||DATA_START!=RIB_DATA_START||DATA_START+DATA_SIZE!=RIB_DATA_END){bad++;puts("layout differs");}
    for(int op=24;op<26;op++)for(int i=0;i<2;i++){rib_mmc_write=0;want(0,op,in[i].from,8);}
    rib_mmc_write=1;
    for(int op=24;op<26;op++){
        for(int i=0;i<2;i++){
            want(1,op,in[i].from,1);want(1,op,in[i].to-1,1);want(1,op,in[i].to-8,8);
            want(0,op,in[i].from-1,1);want(0,op,in[i].from-1,2);want(0,op,in[i].to,1);want(0,op,in[i].to-7,8);
            want(0,op,in[i].from,0);want(0,op,in[i].from,0xffffffff);
        }
        want(0,op,0,1);want(0,op,1054400,8);want(0,op,0xffffffff,8);
        want(0,op,3099392,8);want(0,op,3099392+2048,165088); /* Android 4.1.2 */
        want(0,op,1133184,8);want(0,op,15515647,1);
        /* Two areas that touch: no write may cross, even if both allow it. */
        want(0,op,4147968-4,8);
    }
    for(int w=0;w<2;w++){
        rib_mmc_write=w;
        static const unsigned never[]={4,11,20,22,26,27,28,29,30,31,35,36,37,38,39,40,42,48,49,56,60,61,62,63};
        for(unsigned i=0;i<sizeof never/sizeof *never;i++)want(0,never[i],1067648,8);
        want(1,17,0,1);want(1,18,15515640,8);
        for(unsigned i=0;i<256;i++)want(i==175||i==183||i==185||i==187,6,3u<<24|i<<16|1<<8,0);
        want(0,6,2u<<24|175<<16,0);want(0,6,1u<<24|175<<16,0);
    }
    printf("%d of %d checks passed\n",n-bad,n);
    return bad!=0;
}
