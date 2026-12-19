#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/time.h>
#include <fcntl.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <linux/loop.h>
#include <linux/reboot.h>
#include <sys/syscall.h>
#include <poll.h>
#include <linux/fb.h>
#include "serial-report.h"
#include "rib-link.h"
#include "rib-events.h"
#include <signal.h>
#include "stream-receive.h"
#include "rib-storage.h"
#include "rib-clock.h"

static void restart(void) {
    reboot(RB_AUTOBOOT);
    for(;;) pause();
}
/* Back to bootie, where USB repair works without a running system. */
static void recover(void){
    if(!fork()){sync();_exit(0);}
    sleep(2);
    syscall(SYS_reboot,LINUX_REBOOT_MAGIC1,LINUX_REBOOT_MAGIC2,LINUX_REBOOT_CMD_RESTART2,"recover");
    restart();
}
static int internal; /* running from the eMMC, USB host optional */
static pid_t boot_guard,system_guard;
static void renew(int sig){alarm(55);}
static void expired(int sig){recover();}
static pid_t timer(unsigned seconds){
    pid_t p=fork();
    if(p<0) restart();
    if(!p){
        signal(SIGUSR1,renew);
        signal(SIGALRM,expired);
        alarm(seconds);
        for(;;)pause();
    }
    return p;
}
static void run(char **argv){
    pid_t p=fork();
    if(!p){execv(argv[0],argv);perror(argv[0]);_exit(127);}
    if(p>0)waitpid(p,NULL,0);
}
static int number(const char *path){
    FILE *f=fopen(path,"r");
    int n=-9999;
    if(f){if(fscanf(f,"%d",&n)!=1)n=-9999;fclose(f);}
    return n;
}
#define A6 "/sys/bus/i2c/devices/0-0031/"
static void battery(void){
    printf("PRE3_GAUGE percent=%d uv=%d temp=%d ua=%d\n",
        number(A6 "getpercent"),number(A6 "getvoltage"),number(A6 "gettemp"),number(A6 "getcurrent"));
    run((char *[]){"/system/bin/dumpsys","battery",NULL});
}
#include <sys/klog.h>
static void radio_diag(void){
    static char logbuf[65536];
    int n=klogctl(3,logbuf,sizeof logbuf-1);
    if(n<=0)return;
    logbuf[n]=0;
    /* Only report fixed diagnostic flags from the kernel ring. */
    printf("PRE3_DRIVER module=%d init=%d sdio=%d fw=%d unknown=%d oops=%d timeout=%d\n",
        !access("/sys/module/ar6000",F_OK),!!strstr(logbuf,"ar6000_init_module"),
        !!strstr(logbuf,"SDIO card"),!!strstr(logbuf,"ath6k/"),
        !!strstr(logbuf,"Unknown symbol"),!!strstr(logbuf,"Internal error:"),
        !!strstr(logbuf,"timed out"));
    /* Numeric 802.11 codes only. The same kernel line also holds a BSSID. */
    int drops=0,reason=-1,status=-1;
    for(char *p=logbuf;(p=strstr(p,"Disconnect Reason is "));p++){
        int a,b;
        if(sscanf(p,"Disconnect Reason is %d, Status Code is %d",&a,&b)==2){drops++;reason=a;status=b;}
    }
    /* A wrong clock makes every certificate invalid. */
    printf("PRE3_TIME epoch=%ld\n",(long)time(NULL));
    printf("PRE3_DROP logged=%d reason=%d status=%d\n",drops,reason,status);
#define STAT "/sys/class/net/wlan0/statistics/"
    printf("PRE3_TRAFFIC rx=%d tx=%d tx_dropped=%d tx_errors=%d\n",
        number(STAT "rx_packets"),number(STAT "tx_packets"),
        number(STAT "tx_dropped"),number(STAT "tx_errors"));
#undef STAT
}
#include "rib-sleep.h"
static void wireless(void){
    puts("PRE3_WLAN_BEGIN");
    int f=open("/system/rib/ar6000.ko",O_RDONLY);
    if(f<0){perror("PRE3_WLAN_OPEN");_exit(1);}
    off_t size=lseek(f,0,SEEK_END);
    if(size<=0||size>8000000||lseek(f,0,SEEK_SET)!=0){
        printf("PRE3_WLAN_SIZE bytes=%ld errno=%d\n",(long)size,errno);
        _exit(1);
    }
    char *m=malloc(size);
    if(!m){perror("PRE3_WLAN_ALLOC");_exit(2);}
    for(off_t done=0;done<size;){
        ssize_t n=read(f,m+done,size-done);
        if(n<0 && errno==EINTR)continue;
        if(n<=0){
            printf("PRE3_WLAN_READ bytes=%ld errno=%d\n",(long)done,n<0?errno:0);
            _exit(2);
        }
        done+=n;
    }
    close(f);
    printf("PRE3_WLAN_LOAD bytes=%ld\n",(long)size);
    int r=syscall(SYS_init_module,m,size,"ifname=wlan0");
    printf("PRE3_WLAN module=%d errno=%d\n",r,r?errno:0);
    free(m);
    if(!r){
        for(int i=0;i<20 && access("/sys/class/net/wlan0",F_OK);i++)sleep(1);
        if(!access("/sys/class/net/wlan0",F_OK))
            run((char *[]){"/system/bin/setprop","sys.rib.wifi","1",NULL});
    }
    _exit(0);
}
#include <sound/asound.h>
/* Never activate the DSP from the diagnostic process. Validate the
 * control IDs against the running RAM kernel before enabling any route. */
static int mixer_probe(void){
    int fd=open("/dev/snd/controlC0",O_RDONLY);
    if(fd<0){perror("PRE3_MIXER");return 0;}
    struct snd_ctl_elem_info stream={.id.numid=2},speaker={.id.numid=32};
    int a=!ioctl(fd,SNDRV_CTL_IOCTL_ELEM_INFO,&stream) &&
          !strcmp((char*)stream.id.name,"Stream") && stream.count==3;
    int b=!ioctl(fd,SNDRV_CTL_IOCTL_ELEM_INFO,&speaker) &&
          !strcmp((char*)speaker.id.name,"media_back_speaker_rx");
    printf("PRE3_MIXER stream=%d speaker=%d\n",a,b);
    close(fd);
    return a && b;
}
static void check_audio_controls(void){
    run((char *[]){"/system/bin/setprop","sys.rib.check","1",NULL});
    for(int i=0;i<60 && access("/data/rib-check",R_OK);i++)usleep(100000);
    printf("PRE3_AUDIO_CHECK invalid_mask=%d\n",number("/data/rib-check"));
}
#define PCM_PHASE "/sys/module/snd_pcm/parameters/rib_phase"
static int set_phase(char value){
    int fd=open(PCM_PHASE,O_WRONLY);
    if(fd<0)return 0;
    int ok=write(fd,&value,1)==1;
    close(fd);
    return ok;
}
static void silent_path(void){
    if(!mixer_probe() || number("/data/rib-check")!=0){
        puts("PRE3_PATH no verified controls");return;
    }
    if(!access("/data/rib-stage",F_OK) || !set_phase('9') || number(PCM_PHASE)!=9){
        puts("PRE3_PATH trace unavailable");return;
    }
    int phase=9;
    run((char *[]){"/system/bin/setprop","sys.rib.path","1",NULL});
    int last=0;
    for(int i=0;i<400 && access("/data/rib-path",R_OK);i++){
        int observed=number(PCM_PHASE);
        if(observed>0 && observed<=19 && observed!=phase){
            printf("PRE3_PCM phase=%d\n",observed);
            phase=observed;
        }
        int stage=number("/data/rib-stage");
        if(stage>=1 && stage<=9 && stage!=last){
            printf("PRE3_PATH stage=%d\n",stage);
            last=stage;
        }
        usleep(25000);
    }
    set_phase('0');
    printf("PRE3_PATH result=%d\n",number("/data/rib-path"));
}
static void timing_report(void){
    printf("PRE3_CLOCK requests=%d pans_held=%d\n",
        number("/sys/module/evdev/parameters/rib_clock_requests"),
        number("/sys/module/evdev/parameters/rib_held_pans"));
    printf("PRE3_KEYPAD ambiguous=%d overflow=%d errors=%d\n",
        number("/sys/module/pmic8058_keypad/parameters/rib_ghost"),
        number("/sys/module/pmic8058_keypad/parameters/rib_missed"),
        number("/sys/module/pmic8058_keypad/parameters/rib_io"));
    FILE *f=fopen("/data/data/local.rib.input/files/timing","r");
    if(!f)return;
    unsigned finished,moves,draws,future,lag,keys;
    if(fscanf(f,"%u%u%u%u%u%u",&finished,&moves,&draws,&future,&lag,&keys)==6)
        printf("PRE3_TIMING gestures=%u moves=%u draws=%u future=%u max_move_ms=%u max_key_ms=%u\n",
               finished,moves,draws,future,lag,keys);
    unsigned frames,late,worst;
    if(fscanf(f,"%u%u%u",&frames,&late,&worst)==3)
        printf("PRE3_KEY_TIMING frames=%u over50=%u max_ms=%u\n",frames,late,worst);
    fclose(f);
}
#define TESTDIR "/data/data/local.rib.input/files/"
static void exercise_input(int real,int tap){
    char *mode=tap?"2":"1";
    unlink(TESTDIR "focused");
    unlink(TESTDIR "score");
    unlink(TESTDIR "phase");
    unlink("/data/rib-home");
    run((char *[]){"/system/bin/setprop","sys.rib.replay",mode,NULL});
    for(int i=0;i<100 && access(TESTDIR "focused",F_OK);i++)usleep(100000);
    if(access(TESTDIR "focused",F_OK)){puts("PRE3_REPLAY no_focus");return;}
    if(real){
        char path[100];
        int fd=-1;
        for(int i=0;i<12 && fd<0;i++){
            snprintf(path,sizeof path,"/sys/class/input/input%d/device/rib_replay",i);
            fd=open(path,O_WRONLY);
        }
        const char *seq="BABABABABABABABA" "CDEFGHIA" "CDEFGHIA" "CDEFGHIA" "CDEFGHIA" "JKJA" "LMLA";
        int sent=0;
        usleep(300000);
        for(;fd>=0 && seq[sent] && !access(TESTDIR "focused",F_OK);sent++){
            if(lseek(fd,0,SEEK_SET)<0 || write(fd,seq+sent,1)!=1)break;
            usleep(sent<16?40000:30000);
        }
        if(fd>=0){lseek(fd,0,SEEK_SET);write(fd,"A",1);close(fd);}
        sleep(1);
        unsigned downs=0,ups=0,match=0;
        FILE *f=fopen(TESTDIR "score","r");
        if(f){
            if(fscanf(f,"%u%u%u",&downs,&ups,&match)!=3)match=0;
            fclose(f);
        }
        printf("PRE3_REPLAY steps=%d downs=%u ups=%u match=%u\n",sent,downs,ups,match);
        unsigned start,late,worst,paint;
        f=fopen(TESTDIR "phase","r");
        if(f){
            if(fscanf(f,"%u%u%u%u",&start,&late,&worst,&paint)==4)
                printf("PRE3_PHASE first_ms=%u later_over50=%u later_max_ms=%u paint_max_ms=%u\n",start,late,worst,paint);
            fclose(f);
        }
        timing_report();
    }else{
        sleep(2);
        run((char *[]){"/system/bin/dumpsys","window","windows",NULL});
    }
    run((char *[]){"/system/bin/setprop","sys.rib.home",mode,NULL});
    for(int i=0;i<150 && access("/data/rib-home",F_OK);i++)usleep(100000);
    FILE *f=fopen("/data/rib-home","r");
    int before=0,first=0,last=0;
    if(f){
        if(fscanf(f,"%d%d%d",&before,&first,&last)!=3)last=0;
        fclose(f);
    }
    printf("\nPRE3_%s before=%d first=%d final=%d\n",tap?"HOME_TAP":"HOME",before,first,last);
}
/* The RTC can be years behind, which breaks every HTTPS certificate. The host
 * sends C and exactly ten digits of Unix time. Anything else is ignored. */
static void set_clock(void){
    char b[11]={0};
    for(int i=0;i<10;i++){
        struct pollfd p={1,POLLIN,0};
        if(poll(&p,1,1000)!=1 || read(1,b+i,1)!=1 || b[i]<'0' || b[i]>'9'){puts("PRE3_CLOCK_SET invalid");return;}
    }
    long now=strtoul(b,NULL,10);
    long off=(long)time(NULL)-now,offset,counter=clock_counter();
    int r=now>CLOCK_MIN ? clock_apply(now) : -1;
    if(!r)clock_save(&offset);
    printf("PRE3_CLOCK_SET result=%d off=%ld counter=%ld ctrl=%u base=%ld\n",r,off,counter,counter_ctrl,now-counter);
}
/* Forward new crash traces, at most 6 KB per heartbeat. */
static void crash_report(void){
    static long seen;
    char line[256];
    FILE *f=fopen("/data/rib-crash","r");
    if(!f)return;
    long limit=seen+6144;
    if(!fseek(f,seen,SEEK_SET))
        while(ftell(f)<limit && fgets(line,sizeof line,f))
            if(!strncmp(line,"E/AndroidRuntime",16))printf("PRE3_CRASH %s",line);
    seen=ftell(f);
    fclose(f);
}
/* SurfaceFlinger logs this once the first real screen replaced the animation. */
static int graphics_ready(void){
    char line[512];
    int found=0;
    unlink("/data/rib-gl-log");
    run((char *[]){"/system/bin/logcat","-d","-v","brief","-f","/data/rib-gl-log","SurfaceFlinger:I","*:S",NULL});
    FILE *f=fopen("/data/rib-gl-log","r");
    while(f && fgets(line,sizeof line,f))found|=!!strstr(line,"Boot is finished");
    if(f)fclose(f);
    unlink("/data/rib-gl-log");
    return found;
}
/* Driver messages only: graphics tags from logcat and the kernel ring. */
static void gpu_log(void){
    static char log[131072];
    static const char *tags[]={"Adreno","EGL","gralloc","memalloc","genlock","SurfaceFlinger","OpenGLRenderer","HWComposer","GraphicBuffer","HAL","DEBUG","libc","SurfaceTexture","Watchdog","AndroidRuntime",NULL};
    char line[512];
    int shown=0;
    unlink("/data/rib-gl-log");
    run((char *[]){"/system/bin/logcat","-d","-v","brief","-f","/data/rib-gl-log",NULL});
    FILE *f=fopen("/data/rib-gl-log","r");
    while(f && shown<110 && fgets(line,sizeof line,f)){
        char *end=strchr(line,'(');
        if(!end)continue;
        *end=0;
        int keep=0;
        for(int i=0;tags[i];i++)keep|=!!strstr(line,tags[i]);
        /* Information lines only from the crash dumper and these two. */
        if(strchr("VDI",line[0]) && !strstr(line,"DEBUG") && !strstr(end+1,"Boot is") && !strstr(end+1,"renderer"))keep=0;
        *end='(';
        line[strcspn(line,"\r\n")]=0;
        if(keep){printf("PRE3_GL_LOG %.200s\n",line);shown++;}
    }
    if(f)fclose(f);
    unlink("/data/rib-gl-log");
    int n=klogctl(3,log,sizeof log-1);
    if(n<=0)return;
    log[n]=0;
    for(char *p=strtok(log,"\n");p;p=strtok(NULL,"\n"))
        if(strstr(p,"kgsl") || strstr(p,"adreno") || strstr(p,"genlock") || strstr(p,"ashmem"))printf("PRE3_GPU_LOG %.200s\n",p);
}
/* Run the offscreen Adreno test once and forward each stage as it happens. */
static void gpu_test(void){
    char line[256];
    int fd=open("/data/rib-gpu",O_CREAT|O_EXCL|O_WRONLY,0666);
    if(fd<0){puts("PRE3_GPU already run");return;}
    fchmod(fd,0666);
    close(fd);
    run((char *[]){"/system/bin/setprop","sys.rib.gpu","1",NULL});
    FILE *f=fopen("/data/rib-gpu","r");
    if(!f)return;
    for(int i=0,done=0;i<450 && !done;i++){
        clearerr(f);
        while(fgets(line,sizeof line,f)){
            printf("PRE3_GPU %s",line);
            if(!strncmp(line,"ok=",3))done=1;
        }
        usleep(100000);
    }
    fclose(f);
    gpu_log();
}
/* Restart SurfaceFlinger on the Adreno driver, or back on Android's software
 * renderer. Both choices live in RAM and last until the next start. */
static void renderer(int gpu){
    mkdir("/data/rib-gl",0755);
    chmod("/data/rib-gl",0755);
    FILE *f=fopen("/data/rib-gl/egl.cfg","w");
    if(!f)return;
    fputs(gpu?"0 1 adreno200\n":"0 0 android\n",f);
    fclose(f);
    chmod("/data/rib-gl/egl.cfg",0644);
    unlink("/data/rib-gl/gralloc.so");
    if(gpu){
        if(symlink("/system/rib/gralloc.msm7x30.so","/data/rib-gl/gralloc.so"))return;
        run((char *[]){"/system/bin/setprop","ro.kernel.qemu.gles","1",NULL});
    }
    run((char *[]){"/system/bin/logcat","-c",NULL});
    /* ctl.restart skips the onrestart hooks. The old system server would keep
     * its connection to the dead SurfaceFlinger and freeze the whole screen. */
    run((char *[]){"/system/bin/setprop","ctl.restart","surfaceflinger",NULL});
    run((char *[]){"/system/bin/setprop","ctl.restart","zygote",NULL});
    int ready=0,waited=0;
    /* One renewal covers this bounded wait, the safety reboot stays armed. */
    kill(boot_guard,SIGUSR1);kill(system_guard,SIGUSR1);
    for(;waited<40 && !ready;waited++){sleep(1);ready=graphics_ready();}
    if(ready)sleep(3);
    printf("PRE3_GL renderer=%s ready=%d seconds=%d\n",gpu?"adreno":"software",ready,waited);
    gpu_log();
}
static char uploaded[65];
/* A kernel image for /boot: size, SHA-256 and the bytes. */
static void upload(void){
    char h[73]="",got[65]="";
    unsigned n=0,size=0;
    int fd=-1;
    memset(uploaded,0,sizeof uploaded);
    for(;;){
        struct pollfd p={1,POLLIN,0};
        if(poll(&p,1,5000)!=1)break;
        if(n<72){
            ssize_t r=read(1,h+n,72-n);
            if(r<=0)break;
            n+=r;
            if(n<72)continue;
            char s[9]="";
            memcpy(s,h,8);
            size=strtoul(s,NULL,16);
            if(size<1000000||size>4*1024*1024)break;
            fd=open("/data/rib-uimage",O_RDWR|O_CREAT|O_TRUNC|O_CLOEXEC,0600);
            if(fd<0)break;
            continue;
        }
        char b[4096];
        ssize_t r=read(1,b,size-(n-72)<sizeof b?size-(n-72):sizeof b);
        if(r<=0||write(fd,b,r)!=r)break;
        n+=r;
        if(n-72==size)break;
    }
    if(fd>=0){
        if(size&&n-72==size&&!hash_range(fd,0,size,got)&&!memcmp(got,h+8,64))strcpy(uploaded,got);
        close(fd);
    }
    printf("PRE3_UPLOAD bytes=%u ok=%d\n",n>72?n-72:0,uploaded[0]!=0);
}
/* Formatting takes longer than the USB keepalive interval allows. */
static pid_t hold_guards(void){
    pid_t p=fork();
    if(!p){
        for(int i=0;i<40;i++){kill(boot_guard,SIGUSR1);kill(system_guard,SIGUSR1);sleep(10);}
        _exit(0);
    }
    return p;
}
static void control(pid_t touch,int radio){
        puts("PRE3_CONTROL");
        for(int i=0;internal||i<45;i++){
            struct pollfd p={1,POLLIN,0};
            wlan_events();
            int n=poll(&p,1,1000);
            if(n<0 || (n>0 && !(p.revents&POLLIN))){
                sleep(1); /* cable unplugged, a new connection needs a new open */
                serial_reopen();
                continue;
            }
            if(n>0){
                char c;
                if(read(1,&c,1)!=1){sleep(1);serial_reopen();continue;}
                if(c=='W'){sync();restart();}
                if(c=='N'){pid_t k=hold_guards();storage_install();if(k>0){kill(k,SIGKILL);waitpid(k,NULL,0);}}
                if(c=='U')upload();
                if(c=='A')storage_switch(1,"/data/rib-uimage",uploaded);
                if(c=='B')storage_switch(0,NULL,NULL);
                if(c=='I')run((char *[]){"/system/bin/setprop","sys.rib.input","1",NULL});
                if(c=='T')exercise_input(1,1);
                if(c=='C')set_clock();
                if(c=='P')silent_path();
                if(c=='G')gpu_test();
                if(c=='E')renderer(1);
                if(c=='S')renderer(0);
                if(c=='L')gpu_log();
                if(c=='D')storage_probe();
                if(c=='Y')sleep_report();
                if(c=='H'){pid_t k=hold_guards();dark_test();if(k>0){kill(k,SIGKILL);waitpid(k,NULL,0);}}
                if(c=='Z'){pid_t k=hold_guards();sleep_test();if(k>0){kill(k,SIGKILL);waitpid(k,NULL,0);}}
                if(c=='M'){mixer_probe();check_audio_controls();}
                if(c=='F'&&!radio&&!access("/system/rib/ar6000.ko",R_OK)){
                    radio=1;
                    if(!fork())wireless();
                }
                if(c=='K' && !access("/data/pre3-ready",F_OK)){
                    int level=number(A6 "getpercent"),temp=number(A6 "gettemp");
                    if(!internal){
                        if(level<20||level>100||temp<0||temp>=40)break;
                        kill(boot_guard,SIGUSR1);kill(system_guard,SIGUSR1);
                    }
                    i=0;
                    printf("PRE3_ALIVE percent=%d temp=%d panel=%d\n",level,temp,touch>0 && waitpid(touch,NULL,WNOHANG)==0);
                    printf("PRE3_RADIO wlan0=%d eth0=%d\n",!access("/sys/class/net/wlan0",F_OK),!access("/sys/class/net/eth0",F_OK));
                    link_report();
                    contact_report();
                    timing_report();
                    if(radio)radio_diag();
                    crash_report();
                }
                if(c=='R' && !access("/data/pre3-ready",F_OK)){
                    puts("PRE3_RECOVER");
                    recover();
                }
            }
        }
}
/* Normal operation from the eMMC. The guards only cover the start. */
static void resident(pid_t touch){
    while(access("/data/pre3-ready",F_OK))sleep(1);
    kill(boot_guard,SIGKILL);kill(system_guard,SIGKILL);
    puts("PRE3_RESIDENT");
    /* Earlier versions left the screen on while charging. Undo that once. */
    if(access("/data/rib-awake",F_OK)){
        run((char *[]){"/system/bin/setprop","sys.rib.awake","0",NULL});
        int fd=open("/data/rib-awake",O_WRONLY|O_CREAT,0600);
        if(fd>=0)close(fd);
    }
    if(!access("/system/rib/ar6000.ko",R_OK)&&!fork())wireless();
    control(touch,1);
}
static void observe(void){
    setenv("ANDROID_ROOT","/system",1);
    setenv("ANDROID_DATA","/data",1);
    setenv("PATH","/system/bin",1);
    sleep(6);
    printf("PRE3_LIGHT %d\n",light());
    int real=!access(A6 "getpercent",R_OK);
    pid_t touch=real?fork():-1;
    if(!touch){
        if(internal){int null=open("/dev/null",O_RDWR);if(null>=0){dup2(null,0);dup2(null,1);close(null);}}
        setenv("TP_CONFIG","/system/rib/panel.xml",1);
        int err=open("/data/panel-log",O_WRONLY|O_CREAT|O_TRUNC,0600);
        if(err>=0){dup2(err,2);close(err);}
        execl("/system/rib/ld","ld","--library-path","/system/rib/lib","/system/rib/touch",NULL);
        _exit(127);
    }
    if(real && !fork())clock_keep();
    if(real && internal){resident(touch);recover();}
    if(!fork()){
        while(access("/data/pre3-ready",F_OK))sleep(1);
        run((char *[]){"/system/bin/setprop","sys.rib.awake","1",NULL});
        _exit(0);
    }
    sleep(5);
    if(real)printf("PRE3_EARLY panel=%d\n",!access("/sys/class/input/event3",F_OK));
    if(real && !fork())count_contacts();
    sleep(21);
    if(!access(A6 "getpercent",R_OK)){
        int status=0;
        int ended=touch>0?waitpid(touch,&status,WNOHANG):-1;
        printf("PRE3_HARDWARE touch=%d status=%d wlan0=%d eth0=%d pcm=%d\n",ended,status,
              !access("/sys/class/net/wlan0",F_OK),!access("/sys/class/net/eth0",F_OK),!access("/dev/snd/pcmC0D0p",F_OK));
        FILE *f=fopen("/data/panel-log","r");
        if(f){
            char l[240];
            for(int i=0;i<90 && fgets(l,sizeof l,f);i++)
                if(strstr(l,"Error") || strstr(l,"ailed") || strstr(l,"error") || strstr(l,"PRE3_") || strstr(l,"Touchpanel"))
                    printf("PANEL %s",l);
            fclose(f);
        }
    }
    printf("PRE3_COMPLETED=%d\n",access("/data/pre3-ready",F_OK)==0);
    run((char *[]){"/system/bin/service","list",NULL});
    battery();
    run((char *[]){"/system/bin/dumpsys","input",NULL});
    run((char *[]){"/system/bin/ps",NULL});
    run((char *[]){"/system/bin/dumpsys","window","windows",NULL});
    run((char *[]){"/system/bin/logcat","-d","-v","brief","*:S","ActivityManager:I","RibAudio:I","AndroidRuntime:E",NULL});
    run((char *[]){"/system/bin/screencap","-p","/data/test.png",NULL});
    FILE *f=fopen("/data/test.png","rb");
    if(f){
        char b[1024];
        int n;
        puts("PRE3_PNG");
        while((n=fread(b,1,sizeof b,f))>0)if(fwrite(b,1,n,stdout)!=(size_t)n)break;
        fclose(f);
        puts("\nPRE3_END_PNG");
    }
    if(!access(A6 "getpercent",R_OK)){
        exercise_input(1,0);
        battery();
        link_report();
        control(touch,0);
    } else {
        check_audio_controls();
        exercise_input(0,0);
        exercise_input(0,1);
        sleep(2);
        /* Emulator rehearsal on a copied disk. */
        if(!access("/rib-install",F_OK)){pid_t k=hold_guards();storage_install();kill(k,SIGKILL);}
        if(!access("/rib-switch",F_OK)){
            char hex[65]="";
            int fd=open("/rib-switch",O_RDONLY);
            if(fd>=0&&!hash_range(fd,0,file_size(fd),hex))storage_switch(1,"/rib-switch",hex);
        }
        if(!access("/rib-webos",F_OK))storage_switch(0,NULL,NULL);
        storage_probe();
        sync();
    }
    restart();
}
/* Start on the Adreno driver when the kernel found the chip. Without it, as in
 * the emulator, init.rc keeps the software renderer. Runs before Android. */
static void choose_renderer(void){
    int gpu=!access("/sys/class/kgsl/kgsl-3d0",F_OK);
    if(gpu){
        FILE *rc=fopen("/init.rc","a"),*prop=fopen("/default.prop","a");
        if(!rc||!prop){perror("PRE3_GL");if(rc)fclose(rc);if(prop)fclose(prop);return;}
        fputs("\non post-fs-data\n"
              "    write /data/rib-gl/egl.cfg \"0 1 adreno200\"\n"
              "    chmod 0644 /data/rib-gl/egl.cfg\n"
              "    symlink /system/rib/gralloc.msm7x30.so /data/rib-gl/gralloc.so\n",rc);
        fputs("\nro.kernel.qemu.gles=1\n",prop);
        fclose(rc);fclose(prop);
    }
    printf("PRE3_GL default=%s\n",gpu?"adreno":"software");
}
int main(void){
    boot_guard=timer(280);
    if(mount("proc","/proc","proc",0,NULL)||mount("sysfs","/sys","sysfs",0,NULL))restart();
    if(access("/payload",F_OK)&&access("/rib-emulated",F_OK))serial_start();else setbuf(stdout,NULL);
    /* Use the installed copy only if it is the exact system for this kernel.
     * Otherwise wait for USB, and the guard returns to bootie without it. */
    internal=access("/payload",F_OK)&&storage_installed();
    printf("PRE3_ROOT internal=%d\n",internal);
    if(internal){
        system_guard=timer(240);
        choose_renderer();
        if(storage_mount()||(clock_restore(),0)||symlink("/android-init","/sbin/ueventd")||umount("/proc")||umount("/sys")){
            perror("PRE3_SETUP");recover();
        }
        puts("PRE3_ANDROID_INIT");
        if(!fork())observe();
        execl("/android-init","/init",NULL);
        perror("exec");recover();
    }
    int rc=receive();
    if(rc){printf("PRE3_RX_ERROR %d\n",rc);sleep(1);recover();}
    system_guard=timer(110);
    fcntl(1,F_SETFL,0);
    choose_renderer();
    mknod("/dev/loop0",S_IFBLK|0600,makedev(7,0));
    int f=open("/payload",O_RDONLY),loop=open("/dev/loop0",O_RDONLY);
    if(f<0||loop<0||ioctl(loop,LOOP_SET_FD,f)||mount("/dev/loop0","/system","squashfs",MS_RDONLY|MS_NODEV,NULL)
       ||symlink("/android-init","/sbin/ueventd")||umount("/proc")||umount("/sys")){
        perror("PRE3_SETUP");sleep(2);restart();
    }
    close(loop);close(f);
    puts("PRE3_ANDROID_INIT");
    if(!fork())observe();
    execl("/android-init","/init",NULL);
    perror("exec");restart();
}
