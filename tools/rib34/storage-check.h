/* Reads the internal storage and compares the installed system with the
 * checksum in its header. Reports numbers only, no contents. */
#include <errno.h>
#include <linux/mmc/ioctl.h>
#include <stdint.h>
#include <sys/ioctl.h>
#define MMC "/sys/block/mmcblk0/"
#define MEDIA_START 3099392ULL	/* same layout as rib-storage.h */
struct sha {uint32_t h[8];uint64_t n;unsigned char b[64];};
static const uint32_t sha_k[64]={
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR(x,n) ((x)>>(n)|(x)<<(32-(n)))
static void sha_block(struct sha *s,const unsigned char *p){
    uint32_t w[64],v[8];
    for(int i=0;i<16;i++)w[i]=(uint32_t)p[4*i]<<24|p[4*i+1]<<16|p[4*i+2]<<8|p[4*i+3];
    for(int i=16;i<64;i++)w[i]=w[i-16]+w[i-7]+(ROR(w[i-15],7)^ROR(w[i-15],18)^w[i-15]>>3)+(ROR(w[i-2],17)^ROR(w[i-2],19)^w[i-2]>>10);
    memcpy(v,s->h,32);
    for(int i=0;i<64;i++){
        uint32_t a=v[7]+(ROR(v[4],6)^ROR(v[4],11)^ROR(v[4],25))+((v[4]&v[5])^(~v[4]&v[6]))+sha_k[i]+w[i];
        uint32_t b=(ROR(v[0],2)^ROR(v[0],13)^ROR(v[0],22))+((v[0]&v[1])^(v[0]&v[2])^(v[1]&v[2]));
        memmove(v+1,v,28);v[4]+=a;v[0]=a+b;
    }
    for(int i=0;i<8;i++)s->h[i]+=v[i];
}
static void sha_init(struct sha *s){
    static const uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h,h,32);s->n=0;
}
static void sha_add(struct sha *s,const unsigned char *p,size_t n){
    while(n){
        size_t at=s->n&63,k=64-at;
        if(k>n)k=n;
        memcpy(s->b+at,p,k);
        s->n+=k;p+=k;n-=k;
        if(!(s->n&63))sha_block(s,s->b);
    }
}
static void sha_hex(struct sha *s,char *out){
    uint64_t bits=s->n*8;
    unsigned char c=0x80,z=0,l[8];
    sha_add(s,&c,1);
    while((s->n&63)!=56)sha_add(s,&z,1);
    for(int i=0;i<8;i++)l[i]=bits>>(56-8*i);
    sha_add(s,l,8);
    for(int i=0;i<8;i++)sprintf(out+8*i,"%08x",s->h[i]);
}
#ifndef SHA_ONLY
static unsigned char sectors[1<<19] __attribute__((aligned(4096)));
static void storage(int fd){
    struct {char magic[8];unsigned size;char sha[68];} head;
    char s[256],hex[65];
    unsigned a,b;
    FILE *f=fopen(MMC "dev","r");
    if(!f){line(fd,"RIB34_STORAGE missing\n");return;}
    int ok=fscanf(f,"%u:%u",&a,&b)==2;
    fclose(f);
    unlink("/dev/mmc");
    if(!ok||mknod("/dev/mmc",S_IFBLK|0600,makedev(a,b)))return;
    file(fd,"/proc/partitions");
    int w=open("/dev/mmc",O_WRONLY|O_CLOEXEC);
    snprintf(s,sizeof s,"RIB34_LOCK open_write=%s\n",w<0?strerror(errno):"OPEN");
    line(fd,s);
    if(w>=0)close(w);
    int d=open("/dev/mmc",O_RDONLY|O_CLOEXEC);
    if(d<0){line(fd,"RIB34_STORAGE open failed\n");return;}
    /* An opcode that does nothing anywhere, only to see the lock refuse it. */
    struct mmc_ioc_cmd c;
    memset(&c,0,sizeof c);
    c.opcode=63;
    int r=ioctl(d,MMC_IOC_CMD,&c);
    snprintf(s,sizeof s,"RIB34_LOCK unused_command=%s\n",r?strerror(errno):"SENT");
    line(fd,s);
    if(pread64(d,sectors,512,MEDIA_START*512)!=512){
        snprintf(s,sizeof s,"RIB34_STORAGE read errno=%d\n",errno);line(fd,s);close(d);return;
    }
    memcpy(&head,sectors,sizeof head);
    if(memcmp(head.magic,"RIBROOT1",8)||head.size>200<<20){line(fd,"RIB34_STORAGE no installed system\n");close(d);return;}
    struct sha st;
    sha_init(&st);
    double t=0,start=now();
    unsigned left=head.size;
    long long at=(MEDIA_START+2048)*512;
    while(left){
        size_t n=left<sizeof sectors?left:sizeof sectors;
        double x=now();
        ssize_t k=pread64(d,sectors,n,at);
        t+=now()-x;
        if(k<=0)break;
        sha_add(&st,sectors,k);
        at+=k;left-=k;
    }
    sha_hex(&st,hex);
    snprintf(s,sizeof s,"RIB34_STORAGE bytes=%u left=%u match=%d read_mb_s=%.1f seconds=%.1f\n",
             head.size,left,!left&&!memcmp(hex,head.sha,64),(head.size-left)/1048576.0/(t>0?t:1),now()-start);
    line(fd,s);
    close(d);
}
#endif
