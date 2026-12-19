/* MOCK: fixed driver answers for the preload test. Otherwise: control client. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <linux/wireless.h>
#ifdef MOCK
#include <stdarg.h>
#include <sys/syscall.h>
int ioctl(int fd,unsigned long op,...){
    va_list a;va_start(a,op);void *p=va_arg(a,void *);va_end(a);
    struct iwreq *r=p;
    char *level=getenv("MOCK_LEVEL");
    if(op==SIOCGIWSTATS && !strcmp(r->ifr_name,"wlan0")){
        struct iw_statistics *s=r->u.data.pointer;
        s->status=1;s->qual.level=atoi(level);
        return 0;
    }
    if(op==SIOCGIWRATE && !strcmp(r->ifr_name,"wlan0")){r->u.bitrate.value=65000000;return 0;}
    if(op==SIOCGIFHWADDR && !strcmp(r->ifr_name,"wlan0")){memcpy(r->u.ap_addr.sa_data,"\x02\x11\x22\xaa\xbb\x0c",6);return 0;}
    return syscall(SYS_ioctl,fd,op,p);
}
#else
int main(int c,char **v){
    struct sockaddr_un here={.sun_family=AF_UNIX},peer={.sun_family=AF_UNIX};
    struct timeval limit={.tv_sec=5};
    char b[4096];
    strcpy(peer.sun_path,v[1]);
    snprintf(here.sun_path,sizeof here.sun_path,"/tmp/client-%d",getpid());
    int fd=socket(AF_UNIX,SOCK_DGRAM,0),bad=0;
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit);
    if(bind(fd,(void*)&here,sizeof here)||connect(fd,(void*)&peer,sizeof peer)){perror("connect");return 2;}
    const char *ask[]={"PING","SIGNAL_POLL","PING","SIGNAL_POLLX","SIGNAL_POLL","DRIVER MACADDR","DRIVER START","LIST_NETWORKS"};
    const char *want[]={"PONG\n",v[2],"PONG\n","UNKNOWN COMMAND\n",v[2],"Macaddr = 02:11:22:aa:bb:0c\n","UNKNOWN COMMAND\n","network id / ssid / bssid / flags\n"};
    for(int i=0;i<8;i++){
        send(fd,ask[i],strlen(ask[i]),0);
        int n=recv(fd,b,sizeof b-1,0);
        b[n<0?0:n]=0;
        if(strcmp(b,want[i])){printf("%s: got '%s'\n",ask[i],b);bad=1;}
    }
    if(c>3){ /* the dialect of Android 4.4 */
        const char *ask44[]={"IFNAME=lo PING","IFNAME=lo DRIVER MACADDR","IFNAME=lo BSS RANGE=0- MASK=0x21987","IFNAME=lo BSS RANGE=1- MASK=0x21987","IFNAME=lo PING"};
        const char *want44[]={"PONG\n","Macaddr = 02:11:22:aa:bb:0c\n","####","","PONG\n"};
        for(int i=0;i<5;i++){
            send(fd,ask44[i],strlen(ask44[i]),0);
            int n=recv(fd,b,sizeof b-1,0);
            b[n<0?0:n]=0;
            if(n<0||strcmp(b,want44[i])){printf("%s: got %d '%s'\n",ask44[i],n,b);bad=1;}
        }
    }
    unlink(here.sun_path);
    return bad;
}
#endif
