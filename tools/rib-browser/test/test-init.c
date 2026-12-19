/* QEMU only: start the packed Android system without the hardware observer. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/time.h>
#include <linux/loop.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
/* The initial rootfs cannot be bind-mounted, so use a tmpfs and one copy. */
static int copy(const char *from,const char *to){
    char b[8192];
    int in=open(from,O_RDONLY),out=open(to,O_WRONLY|O_CREAT|O_EXCL,0644);
    int n=in<0?-1:read(in,b,sizeof b);
    if(n<=0||out<0||write(out,b,n)!=n)return -1;
    fchmod(out,0644);
    close(in);close(out);
    return 0;
}
int main(void){
    mknod("/dev/loop0",S_IFBLK|0600,makedev(7,0));
    int f=open("/payload",O_RDONLY),loop=open("/dev/loop0",O_RDONLY);
    if(f<0||loop<0||ioctl(loop,LOOP_SET_FD,f)||mount("/dev/loop0","/system","squashfs",MS_RDONLY|MS_NODEV,NULL)
       ||symlink("/android-init","/sbin/ueventd")){perror("test-init");return 1;}
    close(loop);close(f);
    /* Certificates need the real time. Trust only the test root in this run. */
    struct timeval now={.tv_sec=NOW};
    if(settimeofday(&now,NULL)||mount("tmpfs","/system/etc/security/cacerts","tmpfs",0,"mode=0755")||copy("/testca.pem","/system/etc/security/cacerts/" CA)){perror("test-init");return 1;}
    execl("/android-init","/init",NULL);
    return 1;
}
