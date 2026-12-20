/* First program on Linux 3.4. The test image reports over USB, then restarts;
 * it does not write to the internal storage unless the host asks to install.
 * With the file /rib-internal it starts the installed Android instead. */
#define _GNU_SOURCE
#include <ftw.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <signal.h>
#include <sys/utsname.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define LIFETIME 100
static int internal;

static double now(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec+t.tv_nsec/1e9;
}
static void restart(void){
    /* If a driver blocks the orderly restart, do it without the drivers. */
    if(!fork()){reboot(RB_AUTOBOOT);_exit(1);}
    sleep(10);
    int f=open("/proc/sysrq-trigger",O_WRONLY);
    if(f>=0&&write(f,"b",1)){}
    for(;;)pause();
}
/* Give up on a host that does not read, or the restart would never come. */
static int out(int fd,const char *p,size_t n){
    while(n){
        struct pollfd f={fd,POLLOUT,0};
        if(poll(&f,1,3000)<1||!(f.revents&POLLOUT))return -1;
        ssize_t k=write(fd,p,n);
        if(k<1)return -1;
        p+=k;n-=k;
    }
    return 0;
}
static int line(int fd,const char *s){return out(fd,s,strlen(s));}
static void file(int fd,const char *path){
    char b[4096];
    ssize_t n;
    int f=open(path,O_RDONLY);
    line(fd,"== ");line(fd,path);line(fd,"\n");
    if(f<0){line(fd,"missing\n");return;}
    while((n=read(f,b,sizeof(b)))>0)if(out(fd,b,n))break;
    close(f);
}
#include "storage-check.h"
#include "display-check.h"
#include "self-test.h"
#include "input-check.h"
#include "android.h"
static void report(int fd){
    static char log[1<<18];
    struct utsname u;
    char s[256];
    uname(&u);
    snprintf(s,sizeof(s),"RIB34_START release=%s machine=%s\n",u.release,u.machine);
    line(fd,s);
    file(fd,"/proc/cmdline");
    file(fd,"/proc/iomem");
    file(fd,"/proc/meminfo");
    file(fd,"/proc/interrupts");
    storage(fd);
    /* Names every process that waits inside the kernel, and where. */
    int q=open("/proc/sysrq-trigger",O_WRONLY);
    if(q>=0){if(write(q,"w",1)){}close(q);}
    line(fd,"== kernel log\n");
    int n=klogctl(3,log,sizeof(log));
    if(n>0)out(fd,log,n);
    line(fd,"\nRIB34_REPORT_END\n");
}
int main(void){
    int fd=-1,sent=0;
    double start=now();
    if(getpid()!=1)return 1;
    mount("proc","/proc","proc",0,NULL);
    mount("sysfs","/sys","sysfs",0,NULL);
    mount("devtmpfs","/dev","devtmpfs",0,NULL);
    close(open("/input.log",O_WRONLY|O_CREAT|O_TRUNC,0600));
    int events=open("/input.log",O_RDONLY|O_CLOEXEC);
    mount("debugfs","/sys/kernel/debug","debugfs",0,NULL);
    internal=!access("/rib-internal",F_OK);
    if(internal){
        restart_after(300);
        struct utsname u;
        uname(&u);
        /* 3.4.113 and 4.9 are kernels of Android 8.1, 3.4.82 that of 4.4. */
        if(strncmp(u.release,"3.4.82",6))internal_start81();else internal_start();
        run_android(-1);
    }
    while(now()-start<LIFETIME){
        if(fd<0){
            unsigned a,b;
            FILE *d=fopen("/sys/class/tty/ttyGS0/dev","r");
            if(d){
                if(fscanf(d,"%u:%u",&a,&b)==2){
                    mknod("/dev/ttyGS0",S_IFCHR|0600,makedev(a,b));
                    fd=open("/dev/ttyGS0",O_RDWR|O_NOCTTY|O_NONBLOCK);
                    struct termios t;
                    if(fd>=0&&!tcgetattr(fd,&t)){cfmakeraw(&t);tcsetattr(fd,TCSANOW,&t);}
                }
                fclose(d);
            }
        }
        if(fd>=0){
            char c;
            /* K tests the drivers, A starts Android, B Android 8.1, W restarts at once. */
            while(read(fd,&c,1)==1){
                if(c=='K'&&!sent){
                    sent=1;
                    if(!fork()){display();_exit(0);}
                    if(!fork()){inputs();_exit(0);}
                    if(!fork()){self_test();_exit(0);}
                    if(!fork())touch_program();
                    sleep(5); /* the report includes the first pictures */
                    report(fd);
                }
                if(c=='A'&&!sent)android(fd);
                if(c=='B'&&!sent)android81(fd);
                if(c=='W'){line(fd,"RIB34_RESTART\n");sleep(1);restart();}
            }
            if(sent){
                char s[64];
                snprintf(s,sizeof(s),"RIB34_ALIVE %.1f\n",now()-start);
                line(fd,s);
                char b[4096];
                ssize_t n;
                while((n=read(events,b,sizeof b))>0)if(out(fd,b,n))break;
            }
        }
        sleep(1);
    }
    if(fd>=0&&sent){
        static char tail[8192];
        int n=klogctl(3,tail,sizeof tail);
        line(fd,"== last messages\n");
        if(n>0)out(fd,tail,n);
        line(fd,"\nRIB34_RESTART\n");
        sleep(1);
    }
    restart();
}
