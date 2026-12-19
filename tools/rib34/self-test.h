/* Presses every key through rib_test.c and checks what arrives, and sends
 * known bytes through the serial line of the touch screen. Nobody needed. */
#include <linux/input.h>
static int command(const char *s){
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
static void press(int log,int f,const char *what,unsigned n,int wanted){
    char s[40];
    unsigned char keys[256]={0};
    snprintf(s,sizeof s,"%s %u 1",what,n);
    int bad=command(s),down=changes(f,1,wanted,keys);
    snprintf(s,sizeof s,"%s %u 0",what,n);
    bad|=command(s);
    int up=changes(f,0,wanted,keys);
    dprintf(log,"RIB34_SELF %s %u error=%d down=%d up=%d of %d codes=",what,n,bad,down,up,wanted);
    for(int i=0;i<256;i++)if(keys[i]==3)dprintf(log,"%d,",i);
    dprintf(log,"\n");
}
static void serial(int log){
    static unsigned char a[4096],b[4096];
    int r=open("/sys/kernel/debug/ctp_replay",O_WRONLY|O_CLOEXEC),d=-1,n=0,same=0;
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
        dprintf(log,"RIB34_SELF serial sent=%d received=%d equal=%d\n",sent,n,same);
    }
    if(r>=0)close(r);
    if(d>=0)close(d);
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
        press(log,g,"pin",pins[i].pin,1);
    }
    for(int i=0;i<7;i++)press(log,k,"column",i,5);
    dprintf(log,"RIB34_SELF end\n");
}
