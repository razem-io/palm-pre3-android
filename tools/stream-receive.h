/* SHA-256 from the same kernel tree, built for userspace. */
#include <stdint.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef u32 __be32;
typedef u64 __be64;
#define __be32_to_cpu __builtin_bswap32
#define cpu_to_be32 __builtin_bswap32
#define cpu_to_be64 __builtin_bswap64
#define shash_desc sha256_state
#define shash_desc_ctx(s) (s)
static inline u32 ror32(u32 n, int b){return (n>>b)|(n<<(32-b));}
#include "sha-kernel.h"
#include "manifest.h"
static int receive(void) {
    unsigned char *data=malloc(TOTAL);
    if(!data) return 1;
    int fd=open("/payload",O_RDONLY); /* QEMU only */
    if(fd<0) {
        fd=1; /* O_RDWR serial port, raw */
        if(!isatty(fd)) return 2;
        puts("PRE3_RECEIVE " DIGEST);
    }
    unsigned n=0;
    while(n<TOTAL){
        int r=read(fd,data+n,TOTAL-n);
        if(r>0) n+=r;
        else if(r<0 && errno==EAGAIN) usleep(1000);
        else return 3;
    }
    if(fd!=1) close(fd);
    struct sha256_state state;
    union {unsigned align; unsigned char bytes[32];} digest;
    char hex[65];
    sha256_init(&state);
    sha256_update(&state,data,TOTAL);
    sha256_final(&state,digest.bytes);
    for(int i=0;i<32;i++) snprintf(hex+2*i,3,"%02x",digest.bytes[i]);
    if(strcmp(hex,DIGEST))return 4;
    puts("PRE3_HASH_OK");
#ifdef SYSTEM_TEST
    if(fd==1){
        int f=open("/payload",O_CREAT|O_EXCL|O_WRONLY,0400);
        if(f<0 || write(f,data,TOTAL)!=TOTAL || close(f)) return 5;
    }
    free(data);
    return 0;
#else
    mkdir("/system/usr",0755);mkdir("/system/usr/icu",0755);mkdir("/system/framework",0755);
    mkdir("/system/fonts",0755);mkdir("/system/etc",0755);
    mkdir("/system/lib/hw",0755);mkdir("/system/lib/egl",0755);
    unsigned offset=0;
    for(unsigned i=0;i<sizeof(manifest)/sizeof(*manifest);i++) {
        int f=open(manifest[i].name,O_WRONLY|O_CREAT|O_EXCL,manifest[i].mode);
        if(f<0 || manifest[i].size>TOTAL-offset || write(f,data+offset,manifest[i].size)!=(int)manifest[i].size) return 5;
        close(f);
        offset+=manifest[i].size;
    }
    free(data);
    return offset!=TOTAL;
#endif
}
