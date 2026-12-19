/* Local adapter for the pinned Mantaray webOS 2.2.4 plugin and its own loader.
 * No Luna, sockets, contact traces, files or firmware update requests. */
#include <stdio.h>
#include <stdlib.h>

#include <unistd.h>
#include <stdint.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <dlfcn.h>
#include <string.h>
#include <signal.h>
#include <ucontext.h>
#include <stddef.h>
#include <sys/socket.h>
#include <sys/un.h>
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
#include "rib-native.h"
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
/* The lights module asks for the touch screen to stop before the light goes off
 * and to start again afterwards. The plugin resets the chip on resume, because
 * it loses its supply in between. */
static void supply(const char *on){
    int f=open("/sys/devices/platform/cy8ctma300/vcpin",O_WRONLY);
    if(f<0)return;
    if(write(f,on,1)!=1)perror("PRE3_PANEL_SUPPLY");
    close(f);
}
static void serve(int (*suspend)(void),int (*resume)(void)){
    struct sockaddr_un a={.sun_family=AF_UNIX,.sun_path="\0rib-panel"};
    int on=1,s=socket(AF_UNIX,SOCK_STREAM,0);
    if(s<0||bind(s,(void *)&a,offsetof(struct sockaddr_un,sun_path)+10)||listen(s,4)){perror("PRE3_PANEL_SOCKET");return;}
    for(;;){
        struct {int pid;unsigned uid,gid;} who={0,~0u,~0u};
        socklen_t n=sizeof who;
        struct timeval limit={1,0};
        char c=0;
        int f=accept(s,NULL,NULL);
        if(f<0)continue;
        setsockopt(f,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit);
        /* Only Android's system process and root may switch the panel. */
        int ok=!getsockopt(f,SOL_SOCKET,17,&who,&n)&&(who.uid==0||who.uid==1000)&&read(f,&c,1)==1;
        if(ok&&c=='0'&&on){
            on=0;
            suspend();
            if(primary>=0){emit(EV_KEY,BTN_TOUCH,0);emit(EV_SYN,SYN_REPORT,0);primary=-1;}
            supply("0");
        }else if(ok&&c=='1'&&!on){
            on=2;
            supply("1");
        }
        if(ok)send(f,&c,1,MSG_NOSIGNAL);
        close(f);
        if(on==2){on=1;printf("PRE3_PANEL_RESUME %d\n",resume());}
    }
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
    events(native_events);
    int (*init)(void *)=(void*)(base+0x489c);
    puts("PRE3_PANEL_LOADED");
    int rc=init(callbacks);
    printf("PRE3_PANEL_INIT %d\n",rc);
    if(rc)return;
    if(setup()){perror("PRE3_UINPUT");return;}
    puts("PRE3_PANEL_READY");
    ready=1;
    puts("PRE3_PANEL_NATIVE");
    /* Entries 3 and 4 of the plugin's table. */
    serve((void*)(base+0x40d4),(void*)(base+0x4630));
    for(;;)pause();
}
void _start(void){
    setbuf(stdout,NULL);
    panel();_exit(1);
}
