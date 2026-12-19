/* Compile for Linux. Exercise interface status locally without sending packets. */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
static unsigned test_ip;
static int test_address(int fd,unsigned long op,struct ifreq *r){
    assert(op==SIOCGIFADDR && !strcmp(r->ifr_name,"wlan0"));
    if(!test_ip)return -1;
    struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(test_ip)};
    memcpy(&r->ifr_addr,&a,sizeof a);
    return 0;
}
#define ioctl test_address
#include "rib-link.h"
int main(void){
    (void)link_report;
    char status[]="ssid=wpa_state=COMPLETED\nwpa_state=4WAY_HANDSHAKE\n";
    assert(!strcmp(phase(status),"4WAY_HANDSHAKE"));
    int pair[2];
    assert(socketpair(AF_UNIX,SOCK_DGRAM,0,pair)==0);
    monitor_fd=pair[1];
    const char *events[]={"<3>Trying to associate with test","<3>Associated with test",
        "<3>CTRL-EVENT-CONNECTED - test","CTRL-EVENT-DISCONNECTED",
        "<3>WPA: 4-Way Handshake failed","<3>Authentication with test timed out.",
        "<3>WPA: IE in 3/4 msg does not match with IE in Beacon/ProbeResp","<3>WPA: Invalid EAPOL-Key MIC - dropping packet","<3>unrelated CTRL-EVENT-CONNECTED",NULL};
    for(int i=0;events[i];i++)
        assert(send(pair[0],events[i],strlen(events[i]),0)==(int)strlen(events[i]));
    wlan_events();
    assert(attempts==1 && joined==1 && secured==1 && lost==1 && failed==2);
    assert(bad_key==1 && auth_timeout==1 && ie_mismatch==1 && bad_mic==1);
    close(pair[0]);close(pair[1]);
    assert(!wlan_address());
    test_ip=0xa9fe0101;assert(!wlan_address());
    test_ip=0x7f000001;assert(!wlan_address());
    test_ip=0xe0000001;assert(!wlan_address());
    test_ip=0xc0000201;assert(wlan_address()==1);
}
