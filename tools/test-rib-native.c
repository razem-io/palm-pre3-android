#include <stdint.h>
#include <assert.h>
enum {EV_SYN=0,EV_KEY=1,EV_ABS=3,ABS_X=0,ABS_Y=1,BTN_TOUCH=330,SYN_REPORT=0};
static int down,up,frames,last_y;
static int emit(unsigned type,unsigned code,int value){
    if(type==EV_KEY && code==BTN_TOUCH){if(value)down++;else up++;}
    if(type==EV_ABS && code==ABS_Y)last_y=value;
    if(type==EV_SYN)frames++;
    return 1;
}
#include "rib-native.h"
#define EV(t,c,v) {0,0,t,c,v}
int main(void){
    struct palm_event press[]={EV(7,0,9),EV(1,330,1),EV(3,0,150),EV(3,1,640),EV(0,0,0)};
    struct palm_event move[]={EV(7,0,9),EV(3,0,152),EV(3,1,500),EV(7,0,2),EV(1,330,1),EV(3,0,110),EV(3,1,40),EV(0,0,0)};
    struct palm_event lift[]={EV(7,0,9),EV(3,0,0),EV(3,1,0),EV(1,330,0),EV(0,0,0)};
    native_events(press,5,0,0);assert(!down);
    ready=1;
    native_events(press,5,0,0);assert(down==1 && last_y==640);
    native_events(move,8,0,0);assert(down==1 && last_y==500 && frames==2);
    native_events(lift,5,0,0);assert(up==1 && last_y==500 && frames==3);
    native_events(lift,5,0,0);assert(up==1);
}
