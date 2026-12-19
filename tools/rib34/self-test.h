/* Presses every key through rib_test.c and checks what arrives, and sends
 * known bytes through the serial line of the touch screen. Nobody needed. */
#include <linux/input.h>
static int tests,passed;
static int check(int ok){tests++;passed+=!!ok;return ok;}
static int command(const char *s){
    /* Only the test image restarts when the host falls silent. */
    if(internal&&!strncmp(s,"alive",5))return 0;
    int f=open("/sys/kernel/debug/rib_test",O_WRONLY|O_CLOEXEC);
    int bad=f<0||write(f,s,strlen(s))!=(ssize_t)strlen(s)?errno?errno:1:0;
    if(f>=0)close(f);
    return bad;
}
static int device(const char *want){
    for(int i=0;i<16;i++){
        char path[40],name[40]="";
        snprintf(path,sizeof path,"/dev/input/event%d",i);
        int f=open(path,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(f<0)continue;
        ioctl(f,EVIOCGNAME(sizeof name-1),name);
        if(!strcmp(name,want))return f;
        close(f);
    }
    return -1;
}
/* Counts the wanted changes until all are there or half a second is over. */
static int changes(int f,int value,int wanted,unsigned char *keys){
    int n=0;
    for(double end=now()+.5;n<wanted&&now()<end;){
        struct pollfd p={f,POLLIN,0};
        struct input_event e;
        if(poll(&p,1,50)<1)continue;
        while(read(f,&e,sizeof e)==sizeof e)
            if((e.type==EV_KEY||e.type==EV_SW)&&e.value==value&&e.code<256){n++;keys[e.code]|=1<<value;}
    }
    return n;
}
static void press(int log,int f,const char *what,unsigned n,int wanted,int held){
    char s[40];
    unsigned char keys[256]={0};
    snprintf(s,sizeof s,"%s %u 1",what,n);
    int bad=command(s),down=changes(f,1,wanted,keys);
    snprintf(s,sizeof s,"%s %u 0",what,n);
    bad|=command(s);
    int up=changes(f,0,wanted,keys);
    /* A switch that is already closed cannot be pressed again. */
    check(!bad&&(held||(down==wanted&&up==wanted)));
    dprintf(log,"RIB34_SELF %s %u error=%d down=%d up=%d of %d%s codes=",what,n,bad,down,up,wanted,held?" held":"");
    for(int i=0;i<256;i++)if(keys[i]==3)dprintf(log,"%d,",i);
    dprintf(log,"\n");
}
static void serial(int log){
    static unsigned char a[4096],b[4096];
    int r=open("/sys/kernel/debug/ctp_replay",O_WRONLY|O_CLOEXEC),d=-1,n=0,same=0,good=1;
    for(double end=now()+10;d<0&&now()<end;usleep(50000))d=open("/dev/ctp_uart",O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    /* An odd length as well, the line works with words of four bytes. */
    for(int size=4096;size>=4093;size-=3){
        for(int i=0;i<size;i++)a[i]=i*7+(i>>8)+size;
        memset(b,0,sizeof b);n=0;
        int sent=write(r,a,size);
        for(double end=now()+.5;n<size&&now()<end;){
            struct pollfd p={d,POLLIN,0};
            if(poll(&p,1,50)<1)continue;
            int k=read(d,b+n,size-n);
            if(k>0)n+=k;
        }
        for(same=0;same<n&&a[same]==b[same];same++){}
        good&=n==size&&same==size;
        dprintf(log,"RIB34_SELF serial sent=%d received=%d equal=%d\n",sent,n,same);
    }
    /* Another process than the rest of the test, so it has its own verdict. */
    dprintf(log,"RIB34_SELF serial %s\n",good?"PASSED":"FAILED");
    if(r>=0)close(r);
    if(d>=0)close(d);
}
/* What the touch chip sends. FF separates packets, FE 00 and FE 01 stand for FE
 * and FF. One picture has 16 packets 'C', number, 8 values (bit 7 marks the
 * first), one 'E' with 16 values and one 'G', length, time in 5 ms. */
static const unsigned char rows[2][8]={{0,1,2,3,6,7,4,5},{13,12,9,8,15,14,11,10}};
struct picture {unsigned char cell[8][16],own[16];};
static int pack(unsigned char *o,const unsigned char *p,int n){
    int k=0;
    for(int i=0;i<n;i++){if(p[i]>=0xfe){o[k++]=0xfe;o[k++]=p[i]-0xfe;}else o[k++]=p[i];}
    o[k++]=0xff;
    return k;
}
static int send_picture(int f,const struct picture *p){
    static unsigned ticks=100000;
    unsigned char o[700],b[17];
    int n=0;
    o[n++]=0xff;
    for(int i=0;i<16;i++){
        b[0]='C';b[1]=i?i:0x80;
        for(int j=0;j<8;j++)b[2+j]=p->cell[i/2][rows[i%2][j]];
        n+=pack(o+n,b,10);
    }
    b[0]='E';memcpy(b+1,p->own,16);n+=pack(o+n,b,17);
    ticks+=2;
    b[0]='G';b[1]=4;for(int i=0;i<4;i++)b[2+i]=ticks>>(24-8*i);
    n+=pack(o+n,b,6);
    int ok=write(f,o,n)==n;
    usleep(7000);
    return ok;
}
static void finger(struct picture *p,double col,double row){
    memset(p,0,sizeof *p);
    for(int r=0;r<16;r++){
        double own=(r-row)*(r-row);
        for(int c=0;c<8;c++){double d=(c-col)*(c-col)+own;p->cell[c][r]=60/(1+d*d);}
        p->own[r]=60/(1+own*own);
    }
}
/* The chip subtracts its rest values itself, so nobody touching is all zero and
 * a finger is a small hill. Palm's program turns it into a touch; check where. */
static void touches(int log){
    static const double at[][4]={{2,1,2,1},{5,1,5,1},{3.5,7.5,3.5,7.5},{2,13,2,13},{5,13,5,13},{2,2,5,12}};
    static const struct picture rest;
    struct picture p;
    /* Linux reports a coordinate only when it changes, also across touches. */
    int x=0,y=0,panel=-1,bad=0,f=open("/sys/kernel/debug/ctp_replay",O_WRONLY|O_CLOEXEC);
    for(double end=now()+15;panel<0&&now()<end;usleep(50000))panel=device("Rib Panel");
    check(panel>=0&&f>=0);
    if(panel<0||f<0)return;
    for(int i=0;i<50;i++)bad+=!send_picture(f,&rest);
    for(unsigned k=0;k<sizeof at/sizeof *at;k++){
        int steps=at[k][1]==at[k][3]?15:40,down=0,up=0,moves=0,p0[2]={0},p1[2]={0},ok=1;
        for(int i=0;i<steps+25;i++){
            struct input_event e;
            double t=(double)i/(steps-1);
            finger(&p,at[k][0]+(at[k][2]-at[k][0])*t,at[k][1]+(at[k][3]-at[k][1])*t);
            bad+=!send_picture(f,i<steps?&p:&rest);
            while(read(panel,&e,sizeof e)==sizeof e){
                if(e.type==EV_ABS&&e.code==ABS_X)x=e.value;
                if(e.type==EV_ABS&&e.code==ABS_Y)y=e.value;
                if(e.type==EV_KEY&&e.code==BTN_TOUCH){if(e.value)down++;else up++;}
                if(e.type==EV_SYN&&down>up){if(!moves++){p0[0]=x;p0[1]=y;}p1[0]=x;p1[1]=y;}
            }
        }
        /* 61 by 55 dots per sensor, 15 dots off are fine; a drag may lag. */
        int far=at[k][1]==at[k][3]?15:60;
        for(int i=0;i<2;i++){
            int wide=i?55:61,zero=i?16:26;
            if(abs(p0[i]-(int)(zero+wide*at[k][i]))>far||abs(p1[i]-(int)(zero+wide*at[k][2+i]))>far)ok=0;
        }
        dprintf(log,"RIB34_SELF finger %d,%d to %d,%d: down=%d up=%d moves=%d %s\n",p0[0],p0[1],p1[0],p1[1],down,up,moves,
                check(ok&&down==1&&up==1&&(far==15||moves>=steps/2))?"ok":"WRONG");
    }
    check(!bad);
}
static int battery(const char *name){
    char path[60],s[16]="";
    snprintf(path,sizeof path,"/sys/class/power_supply/battery/%s",name);
    int f=open(path,O_RDONLY|O_CLOEXEC);
    if(f<0)return -1;
    if(read(f,s,sizeof s-1)<0)s[0]=0;
    close(f);
    return atoi(s);
}
static void self_test(void){
    static const struct {unsigned pin;const char *name;} pins[]={
        {43,"volume up"},{37,"volume down"},{180,"ringer"},{40,"power"},{20,"slider open"},{44,"slider close"}};
    char s[200]="";
    int log=open("/input.log",O_WRONLY|O_APPEND|O_CLOEXEC),g=-1,k=-1;
    for(double end=now()+10;(g<0||k<0)&&now()<end;usleep(50000)){
        if(g<0)g=device("gpio-keys");
        if(k<0)k=device("rib-keypad");
    }
    int f=open("/sys/kernel/debug/rib_test",O_RDONLY|O_CLOEXEC);
    if(f>=0){if(read(f,s,sizeof s-1)<0)s[0]=0;close(f);}
    dprintf(log,"RIB34_SELF levels %s\n",s);
    for(unsigned i=0;i<sizeof pins/sizeof *pins;i++){
        dprintf(log,"RIB34_SELF %s:\n",pins[i].name);
        {
            char low[8];
            snprintf(low,sizeof low,"%u=0",pins[i].pin);
            press(log,g,"pin",pins[i].pin,1,!!strstr(s,low));
        }
    }
    for(int i=0;i<7;i++)press(log,k,"column",i,5,0);
    /* Switches already closed cannot be pressed, but must be reported so. */
    unsigned long state[8]={0},sw=0;
    ioctl(g,EVIOCGKEY(sizeof state),state);ioctl(g,EVIOCGSW(sizeof sw),&sw);
    check((int)(sw>>5&1)==!!strstr(s,"180=0")&&(int)(state[247/32]>>247%32&1)==!!strstr(s,"20=0")
        &&(int)(state[248/32]>>248%32&1)==!!strstr(s,"44=0"));
    dprintf(log,"RIB34_SELF held: ringer=%d slider_open=%d slider_close=%d\n",
            (int)(sw>>5&1),(int)(state[247/32]>>247%32&1),(int)(state[248/32]>>248%32&1));
    touches(log);
    int percent=battery("capacity");
    for(double end=now()+10;percent<0&&now()<end;usleep(100000))percent=battery("capacity");
    int uv=battery("voltage_now"),temp=battery("temp");
    dprintf(log,"RIB34_SELF battery percent=%d uv=%d temp=%d %s\n",percent,uv,temp,
            check(percent>=0&&percent<=100&&uv>3000000&&uv<4400000&&temp>0&&temp<600)?"ok":"WRONG");
    dprintf(log,"RIB34_SELF result %d of %d %s\n",passed,tests,passed==tests?"PASSED":"FAILED");
}
