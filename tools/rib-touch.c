/* Local adapter for the pinned Mantaray webOS 2.2.4 plugin and its own loader.
 * No Luna, sockets, contact traces, files or firmware update requests. */
#include <stdio.h>
#include <stdlib.h>
#include "rib-motion.h"
#include <unistd.h>
#include <stdint.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <dlfcn.h>
#include <string.h>
#include <signal.h>
#include <ucontext.h>
static uintptr_t plugin;
static void fault(int sig,siginfo_t *info,void *v){
    ucontext_t *c=v;
    unsigned long pc=c->uc_mcontext.arm_pc,lr=c->uc_mcontext.arm_lr;
    /* Only offsets within the known panel plugin, never registers or input. */
    char msg[]="PRE3_PANEL_FAULT 00000 00000\n";
    for(int i=0;i<5;i++){
        msg[21-i]="0123456789abcdef"[pc-plugin<0x25000 ? ((pc-plugin)>>(4*i))&15:0];
        msg[27-i]="0123456789abcdef"[lr-plugin<0x25000 ? ((lr-plugin)>>(4*i))&15:0];
    }
    write(2,msg,sizeof msg-1);
    _exit(128+sig);
}
int HidGetHardwarePlatform(void){return 8;}
int HidIpcRegisterCallbacks(void){return 0;}
int HidIpcRegisterSignalCallbacks(void){return 0;}
int HidIpcSendSignal(void){return 0;}
int LSRegisterCategoryAppend(void){return 1;}
int LSSubscriptionSetCancelFunction(void){return 1;}
void *HidIpcGetLSHandle(void){return NULL;}
static int ignore(void){return 0;}
static int (*callbacks[6])(void)={ignore,ignore,ignore,ignore,ignore,ignore};
static int fd=-1;
static int emit(unsigned type,unsigned code,int value){
    struct input_event ev={{0,0},type,code,value};
    return write(fd,&ev,sizeof ev)==sizeof ev;
}
static int setup(void){
    struct uinput_user_dev u={.name="Rib Panel",.id.bustype=BUS_VIRTUAL,.id.vendor=0x0830,.id.product=3,.id.version=1};
    u.absmax[ABS_X]=479;
    u.absmax[ABS_Y]=799;
    fd=open("/dev/uinput",O_WRONLY|O_NONBLOCK);
    if(fd<0)fd=open("/dev/input/uinput",O_WRONLY|O_NONBLOCK);
    if(fd<0 || ioctl(fd,UI_SET_EVBIT,EV_KEY) || ioctl(fd,UI_SET_KEYBIT,BTN_TOUCH) ||
       ioctl(fd,UI_SET_EVBIT,EV_ABS) || ioctl(fd,UI_SET_ABSBIT,ABS_X) ||
       ioctl(fd,UI_SET_ABSBIT,ABS_Y) || write(fd,&u,sizeof u)!=sizeof u ||
       ioctl(fd,UI_DEV_CREATE))return 1;
    return 0;
}
static void panel(void){
    void *lib=dlopen("libhidtouchpanel.so",RTLD_NOW);
    if(!lib){puts(dlerror());return;}
    uint8_t *table=dlsym(lib,"PluginTable");
    if(!table)return;
    uint8_t *base=table-0x25500;
    plugin=(uintptr_t)base;
    struct sigaction action={.sa_flags=SA_SIGINFO,.sa_sigaction=fault};
    sigaction(SIGSEGV,&action,NULL);sigaction(SIGBUS,&action,NULL);
    int (*events)(void *)=(void*)(base+0x2878);
    events(ignore);
    int (*init)(void *)=(void*)(base+0x489c);
    volatile int *count=(void*)(base+0x2d998);
    int *volatile *xy=(void*)(base+0x2d9a0);
    puts("PRE3_PANEL_LOADED");
    int rc=init(callbacks);
    printf("PRE3_PANEL_INIT %d\n",rc);
    if(rc || !xy[0] || !xy[1])return;
    if(setup()){perror("PRE3_UINPUT");return;}
    puts("PRE3_PANEL_READY");
    int down=0,seen=0,valid=0,missing=0;
    struct motion m={0};
    int px=0,py=0,lastx=0,lasty=0;
    for(;;){
        usleep(5000);
        int n=*count;
        int x=*(volatile int*)xy[0],y=*(volatile int*)xy[1];
        if(n>0 && n<=10 && *count==n && x>=0 && x<480 && y>=0 && y<800){
            missing=0;
            /* The plugin updates its output in another thread. Accept a new
             * point only after two nearby samples, including on first down.
             * A consistent drag still passes after one sample of latency. */
            int stable=valid && abs(x-px)<=64 && abs(y-py)<=64;
            px=x;py=y;valid=1;
            if(!down && !stable)continue;
            if(!down){
                m=(struct motion){x,y,0,0};
                emit(EV_KEY,BTN_TOUCH,1);
            }else if(!moving(&m,x,y,lastx,lasty))continue;
            lastx=x;lasty=y;
            emit(EV_ABS,ABS_X,x);emit(EV_ABS,ABS_Y,y);down=1;
        }else{
            valid=0;
            if(!down || ++missing<7)continue;
            emit(EV_KEY,BTN_TOUCH,0);down=0;
            if(!seen++){int f=open("/data/contact",O_CREAT|O_EXCL|O_WRONLY,0600);if(f>=0)close(f);}
        }
        emit(EV_SYN,SYN_REPORT,0);
    }
}
void _start(void){
    setbuf(stdout,NULL);
    panel();_exit(1);
}
