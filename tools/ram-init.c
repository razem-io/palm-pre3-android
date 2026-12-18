/* PID 1 only in the transient test kernel. No persistent filesystems. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <sys/reboot.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include "font.inc"

#ifdef SERIAL_TEST
#include "serial-report.h"
#ifdef STREAM_TEST
#include "stream-receive.h"
#endif
#endif
extern int binder_probe(void);
static int painted;
static void report(const char *msg, int y, unsigned color) {
    printf("%s\n",msg);
    fflush(stdout);
    int fd=open("/dev/fb0",O_RDWR);
    if(fd<0){perror("fb0");return;}
    struct fb_var_screeninfo v={0};
    struct fb_fix_screeninfo f={0};
    if(ioctl(fd,FBIOGET_VSCREENINFO,&v) || ioctl(fd,FBIOGET_FSCREENINFO,&f) ||
       v.xres!=480 || v.yres!=800 || v.bits_per_pixel!=32 ||
       f.line_length!=1920 || v.xoffset || v.yoffset>1600 ||
       f.smem_len < (v.yoffset+800)*1920 || y>750 || strlen(msg)>18) {
        printf("FB_REJECT %ux%u bpp=%u stride=%u off=%u,%u len=%u\n",v.xres,v.yres,v.bits_per_pixel,f.line_length,v.xoffset,v.yoffset,f.smem_len);
        close(fd); return;
    }
    unsigned *pixels=mmap(0,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(pixels!=MAP_FAILED) {
        unsigned *screen=pixels+v.yoffset*480;
        if(!y){for(int i=0;i<480*800;i++) screen[i]=0xff12232b; painted=1;}
        for(int i=0;msg[i];i++) for(int a=0;a<48;a++) for(int b=0;b<24;b++)
            if(fontdata_8x16[(unsigned char)msg[i]*16+a/3] & (128>>(b/3)))
                screen[(y+a)*480+24+i*24+b]=color;
        int blank=ioctl(fd,FBIOBLANK,FB_BLANK_UNBLANK);
        v.activate=FB_ACTIVATE_VBL;
        int pan=ioctl(fd,FBIOPAN_DISPLAY,&v);
#ifdef SERIAL_TEST
        int brightness=light();
        usleep(80000);
        unsigned matches=0,ink=0;
        volatile unsigned *readback=screen;
        for(int i=0;msg[i];i++) for(int a=0;a<48;a++) for(int b=0;b<24;b++)
            if(fontdata_8x16[(unsigned char)msg[i]*16+a/3] & (128>>(b/3))) {
                ink++;
                matches+=readback[(y+a)*480+24+i*24+b]==color;
            }
        printf("FB y=%d blank=%d pan=%d lcd=%d pixels=%u/%u\n",y,blank,pan,brightness,matches,ink);
        if(y==650 && painted) dump_frame(readback,&v);
#else
        (void)blank; (void)pan;
#endif
        munmap(pixels,f.smem_len);
    }
    close(fd);
}
static void restart(int sig) {
    (void)sig;
    reboot(RB_AUTOBOOT);
    for(;;) pause();
}
static int run(char **argv) {
    int status;
    pid_t pid=fork();
    if(!pid) {execv(argv[0],argv); _exit(127);}
    if(pid<0 || waitpid(pid,&status,0)<0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#ifdef CANVAS_TEST
#include <arpa/inet.h>
#include "canvas-panel.h"
#endif
#ifdef LAYER_TEST
#include "surface-test.h"
#endif
static void result(const char *label,int y,int ok) {
    char row[32];
    snprintf(row,sizeof(row),"%-11s %s",label,ok?"OK":"ERROR");
    report(row,y,ok?0xff7ee8be:0xffff9189);
}
int main(void) {
    if(getpid()!=1) return 125;
    signal(SIGALRM,restart);
    alarm(75);
    mount("proc","/proc","proc",0,NULL);
    mount("sysfs","/sys","sysfs",0,NULL);
    mknod("/dev/null",S_IFCHR|0666,makedev(1,3));
    mknod("/dev/urandom",S_IFCHR|0444,makedev(1,9));
    mknod("/dev/fb0",S_IFCHR|0600,makedev(29,0));
    setenv("ANDROID_ROOT","/system",1);
    setenv("ANDROID_DATA","/data",1);
    setenv("LD_LIBRARY_PATH","/system/lib",1);
    setenv("BOOTCLASSPATH","/system/framework/core.jar",1);
    unsigned id;
    char name[80],path[100];
    FILE *misc=fopen("/proc/misc","r");
    mkdir("/dev/log",0755);
    while(misc && fscanf(misc,"%u %79s",&id,name)==2) {
        if(strcmp(name,"binder") && strcmp(name,"ashmem") && strncmp(name,"log_",4)) continue;
        if(!strncmp(name,"log_",4)) snprintf(path,sizeof(path),"/dev/log/%s",name+4);
        else snprintf(path,sizeof(path),"/dev/%s",name);
        mknod(path,S_IFCHR|0600,makedev(10,id));
    }
    if(misc) fclose(misc);
    sleep(1);
#ifdef SERIAL_TEST
    serial_start();
#endif
    report("HP PRE 3",0,0xffd0ecee);
    report("Android RAM test",80,0xffffffff);
    int fd=open("/dev/binder",O_RDWR),proto=0;
    if(fd>=0){ioctl(fd,_IOWR('b',9,int),&proto); close(fd);}
    result("Binder v7",220,proto==7);
    pid_t manager=fork();
    if(!manager){execl("/system/bin/servicemanager","servicemanager",(char *)NULL);_exit(127);}
    sleep(1);
    int list=binder_probe();
    printf("Binder probe status %d\n",list);
    result("Service IPC",310,manager>0 && !list && waitpid(manager,NULL,WNOHANG)==0);
#ifdef STREAM_TEST
    alarm(120);
    int rc=receive();
    printf("PRE3_TRANSFER %d\n",rc);
    if(rc) {sleep(2);restart(0);}
#endif
#ifndef DISPLAY_ONLY
    int vm=run((char *[]){"/system/bin/dalvikvm","-Xint:portable","-Xmx16m","-classpath","/smoke.jar","Smoke",NULL});
    result("Dalvik",400,vm==0);
#endif
#ifdef CANVAS_TEST
    alarm(60);
    panel_test();
#elif defined(LAYER_TEST)
    alarm(70);
    setenv("BOOTCLASSPATH","/system/framework/core.jar:/system/framework/core-junit.jar:/system/framework/bouncycastle.jar:/system/framework/ext.jar:/system/framework/framework.jar:/system/framework/android.policy.jar:/system/framework/services.jar:/system/framework/apache-xml.jar",1);
    mkdir("/data/local",0755);mkdir("/data/local/tmp",0755);
    mknod("/dev/random",S_IFCHR|0444,makedev(1,9));
    mknod("/dev/zero",S_IFCHR|0666,makedev(1,5));
    surface_test();
#else
    report("Restart in 12 s",650,0xffd0ecee);
#endif
    sleep(12);
    restart(0);
}
