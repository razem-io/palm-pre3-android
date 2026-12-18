#include <termios.h>
#include <errno.h>
static void serial_start(void) {
    for(int i=0;i<50;i++) {
        unsigned major_id,minor_id;
        FILE *dev=fopen("/sys/class/tty/ttyGS0/dev","r");
        if(dev) {
            int ok=fscanf(dev,"%u:%u",&major_id,&minor_id)==2;
            fclose(dev);
            if(ok) {
                mknod("/dev/ttyGS0",S_IFCHR|0600,makedev(major_id,minor_id));
                int fd=open("/dev/ttyGS0",O_RDWR|O_NOCTTY|O_NONBLOCK);
                if(fd>=0) {
                    struct termios t;
                    if(tcgetattr(fd,&t)==0){cfmakeraw(&t); tcsetattr(fd,TCSANOW,&t);}
                    dup2(fd,1); dup2(fd,2);
                    if(fd>2)close(fd);
                    break;
                }
            }
        }
        usleep(100000);
    }
    setbuf(stdout,NULL);
    sleep(3);
    puts("PRE3_SERIAL_START");
}
static int light(void) {
    const char *path="/sys/class/leds/lcd/brightness";
    int fd=open(path,O_WRONLY);
    if(fd<0) return -1;
    int ok=write(fd,"40\n",3)==3;
    close(fd);
    FILE *f=fopen(path,"r");
    int n=-1;
    if(f){if(fscanf(f,"%d",&n)!=1)n=-1;fclose(f);}
    return ok?n:-1;
}
/* Capture only this freshly painted diagnostic frame, never webOS. */
static void dump_frame(volatile unsigned *buf,struct fb_var_screeninfo *v) {
    char packet[1024];
    int used=0;
    unsigned checksum=2166136261u;
    printf("PRE3_FRAME %u %u %u\n",v->red.offset,v->green.offset,v->blue.offset);
    for(unsigned i=0;i<480*800;) {
        unsigned color=buf[i],n=0;
        while(i<480*800 && buf[i]==color && n<65535) {
            checksum=(checksum^color)*16777619u;
            n++; i++;
        }
        used+=snprintf(packet+used,sizeof(packet)-used,"%04x%08x",n,color);
        if(used>960 || i==480*800) {
            packet[used++]='\n';
            int sent=0;
            while(sent<used) {
                int r=write(1,packet+sent,used-sent);
                if(r>0) sent+=r;
                else if(r<0 && errno==EAGAIN) usleep(10000);
                else return;
            }
            used=0;
        }
    }
    printf("PRE3_END %08x\n",checksum);
}
