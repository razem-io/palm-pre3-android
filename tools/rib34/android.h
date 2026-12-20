/* Receives an Android system over USB into RAM, starts it, and reports what it
 * does. The kernel timer restarts the phone unless the host keeps asking for
 * more time. An installed Android starts without a host (internal.h). */
#include <dirent.h>
#include <sys/wait.h>
static void chunk(int fd,const char *name,const void *p,size_t n){
    char s[80];
    snprintf(s,sizeof s,"\nRIB34_DATA %s %zu\n",name,n);
    line(fd,s);out(fd,p,n);line(fd,"\n");
}
static int get(int fd,unsigned char *p,size_t n){
    while(n){
        struct pollfd f={fd,POLLIN,0};
        if(poll(&f,1,10000)<1)return -1;
        ssize_t k=read(fd,p,n);
        if(k<0&&errno==EAGAIN)continue;
        if(k<1)return -1;
        p+=k;n-=k;
    }
    return 0;
}
static int receive_body(int fd,const char *to,unsigned left,const char *want){
    static unsigned char b[1<<16];
    char hex[65];
    struct sha s;
    int f=open(to,O_WRONLY|O_CREAT|O_TRUNC,0400);
    if(f<0||left>1000u<<20)return 2;
    sha_init(&s);
    for(unsigned n=0;left;left-=n){
        n=left<sizeof b?left:sizeof b;
        if(get(fd,b,n))return 3;
        if(write(f,b,n)!=(ssize_t)n)return 4;
        sha_add(&s,b,n);
    }
    if(fsync(f)||close(f))return 4;
    sha_hex(&s,hex);
    return memcmp(hex,want,64)?5:0;
}
/* Eight hex digits of size, 64 of SHA-256, then the bytes. */
static int receive(int fd,const char *to){
    char h[73]="",size[9]="";
    if(get(fd,(unsigned char *)h,72))return 1;
    memcpy(size,h,8);
    unsigned left=strtoul(size,NULL,16);
    return left>200<<20?2:receive_body(fd,to,left,h+8);
}
/* The files Android expects in the root directory, one level of folders. */
static int copy(const char *from,const char *to){
    static char b[1<<16];
    struct stat st;
    if(lstat(from,&st))return -1;
    if(S_ISDIR(st.st_mode)){
        struct dirent *e;
        int bad=0;
        DIR *d=opendir(from);
        mkdir(to,0755);
        while(d&&(e=readdir(d))){
            char x[300],y[300];
            if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
            snprintf(x,sizeof x,"%s/%s",from,e->d_name);
            snprintf(y,sizeof y,"%s/%s",strcmp(to,"/")?to:"",e->d_name);
            bad|=copy(x,y);
        }
        if(d)closedir(d);
        return bad;
    }
    unlink(to);
    if(S_ISLNK(st.st_mode)){
        ssize_t n=readlink(from,b,sizeof b-1);
        if(n<0)return -1;
        b[n]=0;
        return symlink(b,to);
    }
    int i=open(from,O_RDONLY|O_CLOEXEC),o=open(to,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,st.st_mode&0777);
    ssize_t n=-1;
    while(i>=0&&o>=0&&(n=read(i,b,sizeof b))>0)if(write(o,b,n)!=n){n=-1;break;}
    if(i>=0)close(i);
    if(o>=0)close(o);
    return n?-1:0;
}
/* Output of a program of the Android system, at most 30 seconds. */
static void show(int fd,const char *name,char **argv){
    static char b[4<<20];
    size_t n=0;
    int p[2];
    if(pipe(p))return;
    pid_t c=fork();
    if(!c){
        int null=open("/dev/null",O_RDWR);
        dup2(null,0);dup2(p[1],1);dup2(null,2);
        for(int i=3;i<64;i++)close(i);
        execv(argv[0],argv);_exit(127);
    }
    close(p[1]);
    for(double end=now()+30;n<sizeof b&&now()<end;){
        struct pollfd f={p[0],POLLIN,0};
        if(poll(&f,1,500)<1)continue;
        ssize_t k=read(p[0],b+n,sizeof b-n);
        if(k<=0)break;
        n+=k;
    }
    close(p[0]);
    kill(c,SIGKILL);waitpid(c,NULL,0);
    chunk(fd,name,b,n);
}
#define SHOW(name,...) show(fd,name,(char *[]){__VA_ARGS__,NULL})
static void kernel_news(int fd){
    static char b[1<<18];
    int n=klogctl(4,b,sizeof b);	/* read and clear */
    if(n>0)chunk(fd,"kernel",b,n);
}
/* New lines of Android's log, at most 64 KiB at a time. */
static void android_news(int fd){
    static char b[1<<16];
    static int f=-1;
    if(f<0)f=open("/data/rib-log",O_RDONLY|O_CLOEXEC);
    ssize_t n=f<0?0:read(f,b,sizeof b);
    if(n>0)chunk(fd,"android",b,n);
}
static void tap(int x,int y){
    static const struct picture rest;
    struct picture p;
    int f=open("/sys/kernel/debug/ctp_replay",O_WRONLY|O_CLOEXEC);
    if(f<0)return;
    finger(&p,(x-26)/61.,(y-16)/55.);
    for(int i=0;i<10;i++)send_picture(f,&rest);
    for(int i=0;i<12;i++)send_picture(f,&p);
    for(int i=0;i<12;i++)send_picture(f,&rest);
    close(f);
}
/* What the display shows now, read from its memory. */
static void screen(int fd){
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    char s[100]="none";
    void *p=MAP_FAILED;
    mknod("/dev/ribfb",S_IFCHR|0600,makedev(29,0));
    int d=open("/dev/ribfb",O_RDWR|O_CLOEXEC);
    if(d>=0&&!ioctl(d,FBIOGET_VSCREENINFO,&v)&&!ioctl(d,FBIOGET_FSCREENINFO,&f)){
        snprintf(s,sizeof s,"%u %u %u %u %u %u",v.xres,v.yres,f.line_length,v.red.offset,v.green.offset,v.blue.offset);
        p=mmap(NULL,f.smem_len,PROT_READ,MAP_SHARED,d,0);
    }
    chunk(fd,"format",s,strlen(s));
    if(p==MAP_FAILED)chunk(fd,"frame","",0);
    else{
        chunk(fd,"frame",(char *)p+v.yoffset*f.line_length,v.yres*f.line_length);
        munmap(p,f.smem_len);
    }
    if(d>=0)close(d);
}
static int stored;	/* Android 8.1 from the storage, kernel from the host */
#include "nap.h"
#include "internal.h"
static void restart_after(unsigned seconds){
    char s[20];
    int n=snprintf(s,sizeof s,"alive %u",seconds),f=open("/sys/kernel/debug/rib_test",O_WRONLY|O_CLOEXEC);
    if(f>=0){if(write(f,s,n)){}close(f);}
}
/* Android shuts down first, so nothing on the storage gets lost. */
static void leave(char *how){
    char *argv[]={"/system/bin/reboot",how,NULL};
    if(!fork()){execv(argv[0],argv);_exit(127);}
}
/* Commands from the host, one per line. */
static void host(int fd,char *s){
    int a,b;
    char r[200],why[160]="";
    if(!strcmp(s,"restart")){line(fd,"RIB34_RESTART\n");sleep(1);if(internal||stored)leave(NULL);else restart();}
    else if(!strcmp(s,"recover")){line(fd,"RIB34_RECOVER\n");sleep(1);leave("oem-11");}
    else if(!strcmp(s,"hello")){
        snprintf(r,sizeof r,"RIB34_HELLO internal=%d ready=%d\n",internal,!access("/data/pre3-ready",F_OK));
        line(fd,r);
    }
    else if(!strcmp(s,"compare"))compare(fd);
    else if(!strcmp(s,"install")&&!internal){
        command("alive 600");
        allow_writing(1);
        int ok=install(why,sizeof why);
        snprintf(r,sizeof r,"RIB34_INSTALL ok=%d %s\n",ok,why);
        line(fd,r);
    }
    else if(!strcmp(s,"boot44")||!strcmp(s,"boot81")){
        int new81=s[4]=='8';
        /* Which kernel starts from now on; it comes from the host. */
        command("alive 300");
        line(fd,"RIB34_SEND\n");
        int bad=receive(fd,"/data/rib-uimage");
        allow_writing(1);
        snprintf(r,sizeof r,"RIB34_BOOT android=%s received=%d ok=%d\n",new81?"8.1":"4.4",!bad,!bad&&choose_kernel(new81?KERNEL81:NEW_KERNEL,"/data/rib-uimage","/data/rib-boot"));
        unlink("/data/rib-uimage");
        line(fd,r);
    }
    else if(!strcmp(s,"boot41")){
        allow_writing(1);
        snprintf(r,sizeof r,"RIB34_BOOT android=4.1 ok=%d\n",choose_kernel(OLD_KERNEL,NULL,"/data/rib-boot"));
        line(fd,r);
    }
    else if(!strcmp(s,"screen"))screen(fd);
    else if(sscanf(s,"tap %d %d",&a,&b)==2){tap(a,b);line(fd,"RIB34_DONE tap\n");}
    else if(!strncmp(s,"test ",5)){
        snprintf(r,sizeof r,"RIB34_DONE test %d\n",command(s+5));
        line(fd,r);
    }
    else if(!strncmp(s,"run ",4)){SHOW("output","/system/bin/sh","-c",s+4);}
}
static int usb_line(void){
    int fd=open("/dev/ttyGS0",O_RDWR|O_NOCTTY|O_NONBLOCK|O_CLOEXEC);
    struct termios t;
    if(fd>=0&&!tcgetattr(fd,&t)){cfmakeraw(&t);tcsetattr(fd,TCSANOW,&t);}
    return fd;
}
/* Android runs: this start counts as good. */
static void finished(void){
    int disk=disk_open(O_RDWR);
    if(disk>=0){tries_set(disk,0);close(disk);}
    restart_after(0);
    klog("RIB34_INTERNAL Android is ready\n");
    if(!fork()){clock_keep();_exit(0);}
}
static void observe(int fd){
    char s[400],in[400];
    size_t have=0;
    double start=now();
    int ready=0;
    setenv("PATH","/sbin:/system/bin:/system/xbin",1);
    setenv("LD_LIBRARY_PATH","/vendor/lib:/system/lib",1);
    setenv("ANDROID_ROOT","/system",1);
    setenv("ANDROID_DATA","/data",1);
    setenv("ANDROID_ASSETS","/system/app",1);
    FILE *e=fopen("/init.environ.rc","r");
    static char l[2048],v[2000];
    while(e&&fgets(l,sizeof l,e))if(sscanf(l," export BOOTCLASSPATH %1999s",v)==1)setenv("BOOTCLASSPATH",v,1);
    if(e)fclose(e);
    for(;;){
        if(fd<0){have=0;fd=usb_line();}
        struct pollfd p={fd,POLLIN,0};
        poll(&p,1,internal&&ready?5000:1000);
        ssize_t k=fd<0?-1:read(fd,in+have,sizeof in-1-have);
        /* The cable was pulled. */
        if(internal&&fd>=0&&(!k||(k<0&&errno!=EAGAIN&&errno!=EINTR))){close(fd);fd=-1;sleep(2);}
        if(k>0){
            char *e;
            have+=k;in[have]=0;
            while((e=strchr(in,'\n'))){
                *e=0;
                command("alive 120");
                if(!strncmp(in,"nap",3)){line(fd,"RIB34_NAP\n");fd=nap(fd,atoi(in+3));}
                else host(fd,in);
                have-=e+1-in;
                memmove(in,e+1,have+1);
            }
            if(have==sizeof in-1)have=0;
        }
        if(!internal){kernel_news(fd);android_news(fd);}
        if(!ready&&!access("/data/pre3-ready",F_OK)){
            ready=1;
            if(internal){finished();continue;}
            snprintf(s,sizeof s,"RIB34_READY seconds=%.1f\n",now()-start);
            line(fd,s);
        }
    }
}
/* Networks saved in the installed system. Only read, and never reported. */
static void saved_wifi(void){
    struct loop_info64 at={.lo_offset=DATA_START*512,.lo_flags=LO_FLAGS_READ_ONLY};
    int d=open("/dev/mmcblk0",O_RDONLY|O_CLOEXEC),l=open("/dev/loop1",O_RDONLY|O_CLOEXEC),bad=1;
    mkdir("/saved",0700);
    if(d>=0&&l>=0&&!ioctl(l,LOOP_SET_FD,d)&&!ioctl(l,LOOP_SET_STATUS64,&at)
       &&!mount("/dev/loop1","/saved","ext4",MS_RDONLY|MS_NODEV|MS_NOSUID|MS_NOEXEC,"noload")){
        bad=copy("/saved/misc/wifi/wpa_supplicant.conf","/wifi.conf");
        chmod("/wifi.conf",0600);
        umount("/saved");
        ioctl(l,LOOP_CLR_FD,0);
    }
    klog(bad?"RIB34_WIFI no saved networks\n":"RIB34_WIFI saved networks found\n");
}
/* Android's own first program takes over; this one keeps watching. */
static void run_android(int fd){
    umount2("/sys/kernel/debug",MNT_DETACH);
    if(!fork())observe(fd);
    umount2("/proc",MNT_DETACH);
    umount2("/sys",MNT_DETACH);
    umount2("/dev",MNT_DETACH);
    if(fd>=0)close(fd);
    execl("/init","/init",NULL);
    restart();
}
static void android(int fd){
    char s[100];
    command("alive 300");
    int bad=receive(fd,"/payload");
    int f=open("/payload",O_RDONLY|O_CLOEXEC),l=open("/dev/loop0",O_RDONLY|O_CLOEXEC);
    mkdir("/system",0755);
    if(!bad&&(ioctl(l,LOOP_SET_FD,f)||mount("/dev/loop0","/system","squashfs",MS_RDONLY|MS_NODEV,NULL)))bad=6;
    /* Also replaces this program by Android's own first program. */
    if(!bad&&copy("/system/rib/root","/"))bad=7;
    snprintf(s,sizeof s,"RIB34_ANDROID error=%d errno=%d\n",bad,bad?errno:0);
    line(fd,s);
    if(bad){sleep(1);restart();}
    saved_wifi();
    run_android(fd);
}
#include "android81.h"
