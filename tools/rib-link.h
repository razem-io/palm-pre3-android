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
/* A separate control socket collects transient events between heartbeats.
 * Only fixed counters cross USB. No network identifiers or raw messages. */
static int monitor_fd=-1;
static unsigned attempts,joined,secured,lost,failed;
/* Separate reasons, so a rejected key is not confused with a lost frame. */
static unsigned bad_key,auth_timeout,ie_mismatch,bad_mic;
static void wlan_events(void){
    char buf[1024];
    for(int i=0;monitor_fd>=0 && i<64;i++){
        int n=recv(monitor_fd,buf,sizeof buf-1,MSG_DONTWAIT);
        if(n<=0)break;
        buf[n]=0;
        char *p=buf;
        if(*p=='<' && p[1] && p[2]=='>')p+=3;
#define STARTS(s) (!strncmp(p,s,sizeof(s)-1))
        if(STARTS("WPA: 4-Way Handshake failed"))bad_key++;
        else if(STARTS("Authentication with"))auth_timeout++;
        else if(STARTS("WPA: IE in 3/4 msg does not match"))ie_mismatch++;
        else if(STARTS("WPA: Invalid EAPOL-Key MIC"))bad_mic++;
        if(STARTS("Trying to associate"))attempts++;
        else if(STARTS("Associated with"))joined++;
        else if(STARTS("CTRL-EVENT-CONNECTED"))secured++;
        else if(STARTS("CTRL-EVENT-DISCONNECTED"))lost++;
        else if(STARTS("WPA: 4-Way Handshake failed") || STARTS("Authentication with") ||
                STARTS("CTRL-EVENT-ASSOC-REJECT") || STARTS("Association request to the driver failed"))failed++;
        else if(STARTS("CTRL-EVENT-TERMINATING")){close(monitor_fd);monitor_fd=-1;}
#undef STARTS
    }
}
static void attach_events(struct sockaddr_un *peer){
    struct sockaddr_un here={.sun_family=AF_UNIX,.sun_path="/data/misc/wifi/sockets/rib-events"};
    struct timeval limit={.tv_sec=1};
    char reply[8];
    if(monitor_fd>=0)return;
    int fd=socket(AF_UNIX,SOCK_DGRAM,0);
    if(fd<0)return;
    unlink(here.sun_path);
    if(!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) &&
       !bind(fd,(void*)&here,sizeof here) && !connect(fd,(void*)peer,sizeof *peer) &&
       send(fd,"ATTACH",6,0)==6 && recv(fd,reply,sizeof reply,0)>=2 && !memcmp(reply,"OK",2))
        monitor_fd=fd;
    else close(fd);
}
static const char *phase(char *b){
    const char *states[]={"DISCONNECTED","INACTIVE","SCANNING","ASSOCIATING","ASSOCIATED",
                          "4WAY_HANDSHAKE","GROUP_HANDSHAKE","COMPLETED",NULL};
    for(char *p=strtok(b,"\n");p;p=strtok(NULL,"\n"))
        if(!strncmp(p,"wpa_state=",10))
            for(int i=0;states[i];i++)if(!strcmp(p+10,states[i]))return states[i];
    return "UNKNOWN";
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
    if(pong)attach_events(&peer);
    else if(monitor_fd>=0){close(monitor_fd);monitor_fd=-1;}
    int up=0,n,ip=0;
    const char *state="UNKNOWN";
    if(pong && send(fd,"STATUS",6,0)==6 && (n=recv(fd,b,sizeof b-1,0))>0){
        b[n]=0;ip=strstr(b,"\nip_address=")!=NULL;
        state=phase(b);
        up=!strcmp(state,"COMPLETED");
    }
    printf("PRE3_LINK socket=%d pong=%d associated=%d contact=%d\n",ok,pong,up,!access("/data/contact-count",F_OK));
    /* Never export scan entries or addresses. */
    int nearby=0,saved=-1,disabled=-1;
    if(pong && send(fd,"LIST_NETWORKS",13,0)==13 && (n=recv(fd,b,sizeof b-1,0))>0){
        b[n]=0;
        char *row=strchr(b,'\n');
        if(row){
            saved=strchr(row+1,'\t')!=NULL;
            disabled=strstr(row+1,"\t[DISABLED]")!=NULL;
        }
    }
    wlan_events();
    printf("PRE3_WPA state=%s saved=%d disabled=%d monitor=%d attempts=%u joined=%u secured=%u lost=%u failures=%u\n",
           state,saved,disabled,monitor_fd>=0,attempts,joined,secured,lost,failed);
    printf("PRE3_HANDSHAKE bad_key=%u timeout=%u ie_mismatch=%u bad_mic=%u\n",
           bad_key,auth_timeout,ie_mismatch,bad_mic);
    int rssi=0,speed=0;
    if(up && send(fd,"SIGNAL_POLL",11,0)==11 && (n=recv(fd,b,sizeof b-1,0))>0){
        b[n]=0;
        sscanf(b,"RSSI=%d LINKSPEED=%d",&rssi,&speed);
    }
    printf("PRE3_SIGNAL rssi=%d speed=%d\n",rssi,speed);
    if(pong && send(fd,"SCAN_RESULTS",12,0)==12 && (n=recv(fd,b,sizeof b-1,0))>0){
        b[n]=0;
        char *row=strchr(b,'\n');
        nearby=row && strchr(row+1,'\t');
    }
    printf("PRE3_NETWORK scan_has_entries=%d has_ip=%d\n",nearby,ip);
    printf("PRE3_IPV4 assigned=%d\n",up?wlan_address():0);
    close(fd);unlink(here.sun_path);
}
