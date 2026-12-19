/* Starts Palm's touch program and writes what the keys and the touch screen
 * send to /input.log. Runs in processes of its own, like the display test. */
#include <linux/loop.h>
/* The touch program is part of the installed system. Together with it the
 * image would be too large for bootie, so use the internal storage, read only. */
static int installed(void){
    struct {char magic[8];unsigned size;} head;
    struct loop_info64 at={.lo_offset=(MEDIA_START+2048)*512,.lo_flags=LO_FLAGS_READ_ONLY};
    int d=-1,l=-1;
    for(double end=now()+15;d<0&&now()<end;usleep(50000))d=open("/dev/mmcblk0",O_RDONLY|O_CLOEXEC);
    if(d<0||pread64(d,&head,sizeof head,MEDIA_START*512)!=sizeof head||memcmp(head.magic,"RIBROOT1",8))return -1;
    at.lo_sizelimit=head.size;
    mkdir("/system",0755);
    l=open("/dev/loop0",O_RDONLY|O_CLOEXEC);
    if(l<0||ioctl(l,LOOP_SET_FD,d)||ioctl(l,LOOP_SET_STATUS64,&at))return -1;
    return mount("/dev/loop0","/system","squashfs",MS_RDONLY|MS_NODEV,NULL);
}
static void touch_program(void){
    int in=open("/dev/null",O_RDWR),log=open("/input.log",O_WRONLY|O_APPEND);
    serial(log);
    if(in>=0)dup2(in,0);
    if(log>=0){dup2(log,1);dup2(log,2);}
    if(installed()){dprintf(1,"RIB34_TOUCH no installed system errno=%d\n",errno);_exit(1);}
    setenv("TP_CONFIG","/system/rib/panel.xml",1);
    execl("/system/rib/ld","ld","--library-path","/system/rib/lib","/system/rib/touch",NULL);
    dprintf(1,"RIB34_TOUCH not started errno=%d\n",errno);
    _exit(127);
}
static void inputs(void){
    struct pollfd p[16];
    char name[16][40];
    int n=0,seen[64]={0},log=open("/input.log",O_WRONLY|O_APPEND);
    int down=0,x=0,y=0,moves=0,x0=0,y0=0;
    double next=0;
    char last[200]="";
    for(;;){
        if(now()>=next){
            next=now()+1;
            for(int i=0;i<16&&n<16;i++){
                char path[40];
                if(seen[i])continue;
                snprintf(path,sizeof path,"/dev/input/event%d",i);
                int f=open(path,O_RDONLY|O_NONBLOCK);
                if(f<0)continue;
                seen[i]=1;
                memset(name[n],0,sizeof name[n]);
                ioctl(f,EVIOCGNAME(sizeof name[n]-1),name[n]);
                unsigned long sw=0;
                ioctl(f,EVIOCGSW(sizeof sw),&sw);
                dprintf(log,"RIB34_INPUT device %d \"%s\" switches=%lx\n",i,name[n],sw);
                p[n].fd=f;p[n].events=POLLIN;n++;
            }
            char s[200]="";
            int f=open("/sys/devices/platform/msm_serial_hs.1/counters",O_RDONLY);
            if(f>=0){if(read(f,s,sizeof s-1)>0&&strcmp(s,last)){strcpy(last,s);dprintf(log,"RIB34_UART %s",s);}close(f);}
        }
        if(poll(p,n,1000)<1)continue;
        for(int i=0;i<n;i++){
            struct input_event e;
            while(p[i].revents&POLLIN&&read(p[i].fd,&e,sizeof e)==sizeof e){
                if(e.type==EV_ABS&&e.code==ABS_X)x=e.value;
                else if(e.type==EV_ABS&&e.code==ABS_Y)y=e.value;
                else if(e.type==EV_KEY&&e.code==BTN_TOUCH){down=e.value;moves=down?-1:moves;
                    if(!down)dprintf(log,"RIB34_TOUCH from %d,%d to %d,%d moves=%d\n",x0,y0,x,y,moves);
                }else if(e.type==EV_SYN&&down){if(++moves==0){x0=x;y0=y;}}
                else if((e.type==EV_KEY&&e.value!=2)||e.type==EV_SW)
                    dprintf(log,"RIB34_KEY \"%s\" %s %d = %d\n",name[i],e.type==EV_SW?"switch":"key",e.code,e.value);
            }
        }
    }
}
