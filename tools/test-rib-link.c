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
    assert(!wlan_address());
    test_ip=0xa9fe0101;assert(!wlan_address());
    test_ip=0x7f000001;assert(!wlan_address());
    test_ip=0xe0000001;assert(!wlan_address());
    test_ip=0xc0000201;assert(wlan_address()==1);
}
