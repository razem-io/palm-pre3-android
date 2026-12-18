/* A repeated field value is not a second movement. Require a continuous
 * path from the press before exposing motion to Android. */
struct motion {
    int x,y,steps,drag;
};
static int moving(struct motion *m,int x,int y,int lastx,int lasty){
    int dx=abs(m->x-x),dy=abs(m->y-y);
    if(dx>85 || dy>85)return 0;
    if(dx<2 && dy<2)return 0;
    m->x=x;m->y=y;
    if(!m->drag){
        if(abs(lastx-x)<=14 && abs(lasty-y)<=14){m->steps=0;return 0;}
        if(++m->steps<3)return 0;
        m->drag=1;
    }
    return abs(lastx-x)>2 || abs(lasty-y)>2;
}
