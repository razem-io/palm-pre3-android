/* Answer SIGNAL_POLL and DRIVER MACADDR inside the stock Palm supplicant 0.6.10.
 * Without the address, Android 4.1 WifiWatchdog passes null to ArpPeer and the
 * NullPointerException restarts the whole system server.
 * With RIB_IFNAME set it also speaks the dialect of Android 4.4: commands and
 * events carry the interface name, and scan results come as "BSS" blocks.
 * webOS PmWiFiService reads the same driver statistics with SIOCGIWSTATS. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <unistd.h>
#include <linux/wireless.h>
static int signal_reply(char *out,size_t size){
    struct iw_statistics stats;
    struct iwreq r;
    int fd=syscall(SYS_socket,AF_INET,SOCK_DGRAM,0),n=-1;
    if(fd<0)return -1;
    memset(&stats,0,sizeof stats);
    memset(&r,0,sizeof r);
    strcpy(r.ifr_name,"wlan0");
    r.u.data.pointer=&stats;
    r.u.data.length=sizeof stats;
    if(ioctl(fd,SIOCGIWSTATS,&r)>=0 && (stats.status || stats.qual.updated&IW_QUAL_DBM)){
        /* The driver stores negative dBm in an unsigned byte. */
        int rssi=(int)stats.qual.level-256;
        if(rssi>=-110 && rssi<=-10){
            n=snprintf(out,size,"RSSI=%d\n",rssi);
            memset(&r,0,sizeof r);
            strcpy(r.ifr_name,"wlan0");
            if(ioctl(fd,SIOCGIWRATE,&r)>=0 && r.u.bitrate.value>=1000000)
                n+=snprintf(out+n,size-n,"LINKSPEED=%d\n",(int)((unsigned)r.u.bitrate.value/1000000));
        }
    }
    close(fd);
    return n;
}
static int address_reply(char *out,size_t size){
    struct ifreq r;
    int fd=syscall(SYS_socket,AF_INET,SOCK_DGRAM,0),n=-1;
    if(fd<0)return -1;
    memset(&r,0,sizeof r);
    strcpy(r.ifr_name,"wlan0");
    if(ioctl(fd,SIOCGIFHWADDR,&r)>=0){
        unsigned char *m=(unsigned char *)r.ifr_hwaddr.sa_data;
        n=snprintf(out,size,"Macaddr = %02x:%02x:%02x:%02x:%02x:%02x\n",m[0],m[1],m[2],m[3],m[4],m[5]);
    }
    close(fd);
    return n;
}
/* The next reply is a table of scan results that 4.4 wants as blocks. */
static int blocks;
static size_t to_blocks(char *out,size_t size,const char *in,size_t length){
    size_t n=0,id=0;
    const char *end=in+length,*line=memchr(in,'\n',length);
    while(line && ++line<end){
        const char *stop=memchr(line,'\n',end-line),*f[5];
        int k=1;
        if(!stop)stop=end;
        f[0]=line;
        for(const char *p=line;p<stop && k<5;p++)if(*p=='\t')f[k++]=p+1;
        if(k==5){
            char b[400];
            int m=snprintf(b,sizeof b,"id=%zu\nbssid=%.*s\nfreq=%.*s\nlevel=%.*s\ntsf=0\nflags=%.*s\nssid=%.*s\n====\n",id++,
                (int)(f[1]-f[0]-1),f[0],(int)(f[2]-f[1]-1),f[1],(int)(f[3]-f[2]-1),f[2],(int)(f[4]-f[3]-1),f[3],(int)(stop-f[4]),f[4]);
            if(m<(int)sizeof b && n+m+5<size){memcpy(out+n,b,m);n+=m;}
        }
        line=stop;
    }
    memcpy(out+n,"####",4);
    return n+4;
}
ssize_t sendto(int fd,const void *buf,size_t size,int flags,const struct sockaddr *to,socklen_t length){
    char b[3900];
    if(blocks && to && to->sa_family==AF_UNIX){
        blocks=0;
        size_t n=to_blocks(b,sizeof b,buf,size);
        return syscall(SYS_sendto,fd,b,n,flags,to,length)<0?-1:(ssize_t)size;
    }
    return syscall(SYS_sendto,fd,buf,size,flags,to,length);
}
/* Events go out this way only. */
ssize_t sendmsg(int fd,const struct msghdr *msg,int flags){
    const char *name=getenv("RIB_IFNAME");
    const struct sockaddr *to=msg->msg_name;
    if(name && to && to->sa_family==AF_UNIX && msg->msg_iovlen && msg->msg_iovlen<8){
        struct msghdr m=*msg;
        struct iovec v[9];
        char head[40];
        v[0].iov_base=head;
        v[0].iov_len=snprintf(head,sizeof head,"IFNAME=%.16s ",name);
        memcpy(v+1,msg->msg_iov,msg->msg_iovlen*sizeof *v);
        m.msg_iov=v;m.msg_iovlen++;
        return syscall(SYS_sendmsg,fd,&m,flags);
    }
    return syscall(SYS_sendmsg,fd,msg,flags);
}
/* Turns a command of 4.4 into one this supplicant knows. */
static ssize_t translate(char *b,ssize_t n){
    if(n>7 && !memcmp(b,"IFNAME=",7)){
        char *p=memchr(b,' ',n);
        if(p){n-=p+1-b;memmove(b,p+1,n);}
    }
    if(n==14 && !memcmp(b,"SCAN TYPE=ONLY",14))n=4;
    if(n>10 && !memcmp(b,"BSS RANGE=",10)){
        int first=n>11 && b[10]=='0' && b[11]=='-';
        memcpy(b,"SCAN_RESULTS",12);
        blocks=first;
        return first?12:0;
    }
    return n;
}
ssize_t recvfrom(int fd,void *buf,size_t size,int flags,struct sockaddr *from,socklen_t *length){
    ssize_t n=syscall(SYS_recvfrom,fd,buf,size,flags,from,length);
    if(n>0 && from && length && from->sa_family==AF_UNIX && getenv("RIB_IFNAME")){
        n=translate(buf,n);
        if(!n){ /* everything was in the first answer */
            syscall(SYS_sendto,fd,"",0,0,from,*length);
            errno=EAGAIN;
            return -1;
        }
    }
    int poll=n==11 && !memcmp(buf,"SIGNAL_POLL",11);
    int address=n==14 && !memcmp(buf,"DRIVER MACADDR",14);
    if((!poll && !address) || !from || !length || from->sa_family!=AF_UNIX)return n;
    char reply[64]="FAIL\n";
    int used=poll?signal_reply(reply,sizeof reply):address_reply(reply,sizeof reply);
    if(used<0){strcpy(reply,"FAIL\n");used=5;}
    syscall(SYS_sendto,fd,reply,used,0,from,*length);
    /* Already answered. The supplicant skips a failed receive. */
    errno=EAGAIN;
    return -1;
}
