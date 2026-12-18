/* The pinned panel plugin supplies 16-byte ARM input events, grouped
 * by Palm finger ID (type 7) and terminated by SYN_REPORT. */
struct palm_event {uint32_t seconds,micros;uint16_t type,code;int32_t value;};
_Static_assert(sizeof(struct palm_event)==16,"Palm input ABI");
static volatile int ready;
static int primary=-1;
static int native_events(const struct palm_event *ev,int n,void *unused,void *source){
    if(!ready || !ev || n<1 || n>100)return 0;
    int id=-1,x=-1,y=-1,press=-1;
    for(int i=0;i<n;i++){
        int type=ev[i].type,code=ev[i].code,v=ev[i].value;
        if(type==7 && code==0)id=v;
        if(type==EV_ABS && code==ABS_X)x=v;
        if(type==EV_ABS && code==ABS_Y)y=v;
        if(type==EV_KEY && code==BTN_TOUCH)press=v;
        if(i+1<n && ev[i+1].type!=7 && ev[i+1].type!=EV_SYN)continue;
        if(id>=0 && (primary<0 || id==primary)){
            if(!press && primary==id){
                emit(EV_KEY,BTN_TOUCH,0);
                emit(EV_SYN,SYN_REPORT,0);
                primary=-1;
            }else if(press!=0 && x>=0 && x<480 && y>=0 && y<800 && (primary==id || press==1)){
                if(primary<0){primary=id;emit(EV_KEY,BTN_TOUCH,1);}
                emit(EV_ABS,ABS_X,x);emit(EV_ABS,ABS_Y,y);
                emit(EV_SYN,SYN_REPORT,0);
            }
        }
        id=x=y=press=-1;
    }
    return 0;
}
