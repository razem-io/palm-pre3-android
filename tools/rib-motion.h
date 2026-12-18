/* Keep the initial press until a second distinct sample confirms movement.
 * Repeated stale values at lift must not turn a tap into a swipe. */
struct motion {int x,y,steps,drag;};
static int moving(struct motion *m,int x,int y,int lastx,int lasty){
    int dx=x-m->x,dy=y-m->y;
    if(abs(dx)<2 && abs(dy)<2)return 0;
    if(!m->drag){
        int ax=m->x-lastx,ay=m->y-lasty;
        m->x=x;m->y=y;
        if(abs(lastx-x)<=9 && abs(lasty-y)<=9){m->steps=0;return 0;}
        if(!m->steps || (long)ax*dx+(long)ay*dy<0 ||
           abs(dx)>135 || abs(dy)>135){m->steps=1;return 0;}
        m->drag=1;
    }else{
        m->x=x;m->y=y;
        if(abs(dx)>160 || abs(dy)>160)return 0;
    }
    return abs(lastx-x)>1 || abs(lasty-y)>1;
}
