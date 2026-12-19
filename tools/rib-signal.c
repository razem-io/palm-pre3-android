/* Answer SIGNAL_POLL and DRIVER MACADDR inside the stock Palm supplicant 0.6.10.
 * Without the address, Android 4.1 WifiWatchdog passes null to ArpPeer and the
 * NullPointerException restarts the whole system server.
 * webOS PmWiFiService reads the same driver statistics with SIOCGIWSTATS. */
#include <errno.h>
#include <stdio.h>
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
    if(ioctl(fd,SIOCGIWSTATS,&r)>=0 && stats.status){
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
ssize_t recvfrom(int fd,void *buf,size_t size,int flags,struct sockaddr *from,socklen_t *length){
    ssize_t n=syscall(SYS_recvfrom,fd,buf,size,flags,from,length);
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
