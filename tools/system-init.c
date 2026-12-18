#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <linux/loop.h>
#include <linux/fb.h>
#include "serial-report.h"
#include "stream-receive.h"

static void restart(void) {
    reboot(RB_AUTOBOOT);
    for(;;) pause();
}
static void timer(unsigned seconds){
    pid_t p=fork();
    if(p<0) restart();
    if(!p){sleep(seconds);restart();}
}
static void run(char **argv){
    pid_t p=fork();
    if(!p){execv(argv[0],argv);perror(argv[0]);_exit(127);}
    if(p>0)waitpid(p,NULL,0);
}
static void observe(void){
    setenv("ANDROID_ROOT","/system",1);
    setenv("ANDROID_DATA","/data",1);
    setenv("PATH","/system/bin",1);
    sleep(6);
    printf("PRE3_LIGHT %d\n",light());
    sleep(26);
    printf("PRE3_COMPLETED=%d\n",access("/data/pre3-ready",F_OK)==0);
    run((char *[]){"/system/bin/service","list",NULL});
    run((char *[]){"/system/bin/ps",NULL});
    run((char *[]){"/system/bin/dumpsys","window","windows",NULL});
    run((char *[]){"/system/bin/logcat","-d","-v","brief","*:E","ActivityManager:I",NULL});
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
    sleep(15);
    restart();
}
int main(void){
    timer(230);
    if(mount("proc","/proc","proc",0,NULL)||mount("sysfs","/sys","sysfs",0,NULL))restart();
    if(access("/payload",F_OK))serial_start();else setbuf(stdout,NULL);
    int rc=receive();
    if(rc){printf("PRE3_RX_ERROR %d\n",rc);sleep(1);restart();}
    timer(90);
    fcntl(1,F_SETFL,0);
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
