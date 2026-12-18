/* Ask the local supplicant for health, without exporting network identifiers. */
#include <sys/socket.h>
#include <sys/un.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
/* The legacy supplicant can omit ip_address even with a valid DHCP lease.
 * Check the kernel directly. Do not send an address or generate traffic. */
static int wlan_address(void){
    struct ifreq r={.ifr_name="wlan0"};
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0)return -1;
    int present=0;
    if(!ioctl(fd,SIOCGIFADDR,&r)){
        struct sockaddr_in a;
        memcpy(&a,&r.ifr_addr,sizeof a);
        unsigned ip=ntohl(a.sin_addr.s_addr);
        present=a.sin_family==AF_INET && (ip>>24)!=0 && (ip>>24)!=127 &&
                (ip>>16)!=0xa9fe && (ip>>24)<224;
    }
    close(fd);
    return present;
}
static void link_report(void){
    struct sockaddr_un here={.sun_family=AF_UNIX,.sun_path="/data/misc/wifi/sockets/rib-check"};
    struct sockaddr_un peer={.sun_family=AF_UNIX,.sun_path="/data/system/wpa_supplicant/wlan0"};
    struct timeval limit={.tv_sec=1};
    char b[4096];
    int fd=socket(AF_UNIX,SOCK_DGRAM,0);
    if(fd<0)return;
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit);
    unlink(here.sun_path);
    int ok=!bind(fd,(void*)&here,sizeof here) && !connect(fd,(void*)&peer,sizeof peer);
    int pong=ok && send(fd,"PING",4,0)==4 && recv(fd,b,sizeof b,0)>=4 && !memcmp(b,"PONG",4);
    int up=0,n;
    if(pong && send(fd,"STATUS",6,0)==6 && (n=recv(fd,b,sizeof b-1,0))>0){
        b[n]=0;up=strstr(b,"wpa_state=COMPLETED")!=NULL;
    }
    printf("PRE3_LINK socket=%d pong=%d associated=%d contact=%d\n",ok,pong,up,!access("/data/contact-count",F_OK));
    /* Never export scan entries or addresses. */
    int nearby=0,ip=0;
    if(up)ip=strstr(b,"\nip_address=")!=NULL;
    if(pong && send(fd,"SCAN_RESULTS",12,0)==12 && (n=recv(fd,b,sizeof b-1,0))>0){
        b[n]=0;
        char *row=strchr(b,'\n');
        nearby=row && strchr(row+1,'\t');
    }
    printf("PRE3_NETWORK scan_has_entries=%d has_ip=%d\n",nearby,ip);
    printf("PRE3_IPV4 assigned=%d\n",up?wlan_address():0);
    close(fd);unlink(here.sun_path);
}
