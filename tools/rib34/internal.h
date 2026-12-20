/* Android 4.4 on the internal storage, next to Android 4.1.2 (layout.h).
 * The user data of both lie in one file system: 4.1.2 uses it directly, 4.4
 * only its folder android44. The kernel limits every write, see mmc-lock.h.
 *
 * Every start counts until Android is ready. After three unfinished starts
 * the phone goes back to Android 4.1.2 by itself. */
#include <linux/dm-ioctl.h>
#include <linux/fiemap.h>
#include <linux/fs.h>
#include <linux/reboot.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include "layout.h"
#include "rib-clock.h"
#define SECTORS 15515648ULL
/* LVM label and metadata of the first phone, see rib-storage.h. On others
 * tools/pre3-install checks the layout and leaves the checksum of their
 * metadata in a sector of its own (LAYOUT). */
#define LVM_SHA "85d29fd4d606a495bdaba4e2b2fb6353417fdacfb27def9b01241d174e09dbdb"
#define LAYOUT_MAGIC "RIBLAYT1"
#define LAYOUT (SLOT_START+2)
#define MAGIC "RIBROOT2"
#define TRIES "RIBTRIES"
#define OLD_KERNEL "uImage-rib"
#define WEBOS_KERNEL "uImage-2.6.32.9-palm-rib"
#define NEW_KERNEL "uImage-rib44"
#define KERNEL81 "uImage-rib81"
static void sha_fd(int fd,unsigned long long at,unsigned long long left,char *hex){
    static unsigned char b[1<<18] __attribute__((aligned(4096)));
    struct sha s;
    sha_init(&s);
    while(left){
        ssize_t n=pread64(fd,b,left<sizeof b?left:sizeof b,at);
        if(n<=0){strcpy(hex,"unreadable");return;}
        sha_add(&s,b,n);
        at+=n;left-=n;
    }
    sha_hex(&s,hex);
}
static unsigned long long number(const char *path){
    unsigned long long n=0;
    FILE *f=fopen(path,"r");
    if(f){if(fscanf(f,"%llu",&n)!=1)n=0;fclose(f);}
    return n;
}
static int node(const char *from,const char *to,mode_t type){
    unsigned a,b;
    FILE *f=fopen(from,"r");
    int ok=f&&fscanf(f,"%u:%u",&a,&b)==2;
    if(f)fclose(f);
    unlink(to);
    return ok?mknod(to,type|0600,makedev(a,b)):-1;
}
/* Open the whole storage only if it is this phone's known layout. */
static int disk_open(int flags){
    char hex[65];
    if(number(MMC "size")<SECTORS||number(MMC "mmcblk0p14/start")!=BOOT_START||number(MMC "mmcblk0p14/size")!=BOOT_SIZE
       ||number(MMC "mmcblk0p15/start")!=LVM_START||node(MMC "dev","/dev/rib-mmc",S_IFBLK))return -1;
    int fd=open("/dev/rib-mmc",flags|O_CLOEXEC|O_LARGEFILE);
    if(fd>=0){
        static char mark[512] __attribute__((aligned(8)));
        sha_fd(fd,LVM_START*512,2048*512,hex);
        if(strcmp(hex,LVM_SHA)&&(pread64(fd,mark,512,LAYOUT*512)!=512
           ||memcmp(mark,LAYOUT_MAGIC,8)||strncmp(mark+8,hex,64))){close(fd);errno=EINVAL;return -1;}
    }
    return fd;
}
static void allow_writing(int on){put("/sys/module/msm_sdcc/parameters/rib_mmc_write",on?"1":"0");}
union sector {
    struct {char magic[8];unsigned size;char sha[68];} head;
    struct {char magic[8];unsigned count;} tries;
    char b[512];
};
static int head_read(int disk,union sector *u){
    return pread64(disk,u,512,SLOT_START*512)==512&&!memcmp(u->head.magic,MAGIC,8)
        &&u->head.size&&u->head.size<=(SLOT_SIZE-2048)*512;
}
static int sector_write(int disk,unsigned long long at,const union sector *u){
    return pwrite64(disk,u,512,at*512)!=512||fsync(disk);
}
static unsigned tries(int disk){
    union sector u;
    return pread64(disk,&u,512,(SLOT_START+1)*512)==512&&!memcmp(u.tries.magic,TRIES,8)?u.tries.count:0;
}
static int tries_set(int disk,unsigned n){
    union sector u;
    memset(&u,0,sizeof u);
    memcpy(u.tries.magic,TRIES,8);
    u.tries.count=n;
    return sector_write(disk,SLOT_START+1,&u);
}
static int dm(int fd,unsigned long op,struct dm_ioctl *d,size_t size,const char *name,unsigned flags){
    d->version[0]=4;
    d->data_size=size;
    d->data_start=sizeof *d;
    d->flags=flags;
    strcpy(d->name,name);
    return ioctl(fd,op,d);
}
/* Parts of p15, one after the other, as a disk of its own. */
#define PIECES 1024
struct piece {unsigned long long start,size;};
static int map_pieces(const char *name,const struct piece *p,unsigned count,unsigned flags){
    static union {struct dm_ioctl d;char b[PIECES*96];} u;
    char path[64];
    unsigned a,b;
    FILE *f=fopen(MMC "mmcblk0p15/dev","r");
    int ok=f&&fscanf(f,"%u:%u",&a,&b)==2;
    if(f)fclose(f);
    if(!ok||node("/sys/class/misc/device-mapper/dev","/dev/rib-dm",S_IFCHR))return -1;
    int c=open("/dev/rib-dm",O_RDWR|O_CLOEXEC);
    if(c<0)return -1;
    memset(&u,0,sizeof u);
    int r=dm(c,DM_DEV_CREATE,&u.d,sizeof u,name,flags);
    unsigned long long dev=u.d.dev;
    if(!r){
        memset(&u,0,sizeof u);
        char *to=u.b+sizeof u.d;
        unsigned long long at=0;
        for(unsigned i=0;i<count;i++){
            struct dm_target_spec *t=(void *)to;
            t->sector_start=at;
            t->length=p[i].size;
            strcpy(t->target_type,"linear");
            int n=sprintf((char *)(t+1),"%u:%u %llu",a,b,p[i].start-LVM_START);
            t->next=(sizeof *t+n+8)&~7;
            to+=t->next;at+=p[i].size;
        }
        u.d.target_count=count;
        r=dm(c,DM_TABLE_LOAD,&u.d,sizeof u,name,flags);
    }
    if(!r){
        memset(&u,0,sizeof u);
        r=dm(c,DM_DEV_SUSPEND,&u.d,sizeof u,name,flags);
    }
    close(c);
    /* Android waits at shutdown only for disks below /dev/block. */
    mkdir("/dev/block",0755);
    snprintf(path,sizeof path,"/dev/block/%s",name);
    unlink(path);
    return r?r:mknod(path,S_IFBLK|0600,makedev((dev>>8)&0xfff,(dev&0xff)|((dev>>12)&0xfff00)));
}
static int map(const char *name,unsigned long long start,unsigned long long size,unsigned flags){
    struct piece p={start,size};
    return map_pieces(name,&p,1,flags);
}
/* A complete file of the mapped user data as a read-only disk. A loop device
 * would keep everything in memory twice. The file must never change again. */
static int map_file(const char *name,const char *path){
    static struct piece p[PIECES];
    static union {struct fiemap m;char b[sizeof(struct fiemap)+64*sizeof(struct fiemap_extent)];} u;
    unsigned n=0;
    int last=0,f=open(path,O_RDONLY|O_CLOEXEC);
    unsigned long long at=0,size=f<0?0:lseek64(f,0,SEEK_END);
    if(!size||size%4096)goto bad;
    while(!last&&at<size){
        memset(&u,0,sizeof u);
        u.m.fm_start=at;
        u.m.fm_length=size-at;
        u.m.fm_flags=FIEMAP_FLAG_SYNC;
        u.m.fm_extent_count=64;
        if(ioctl(f,FS_IOC_FIEMAP,&u)||!u.m.fm_mapped_extents)goto bad;
        for(unsigned i=0;i<u.m.fm_mapped_extents;i++){
            struct fiemap_extent *e=&u.m.fm_extents[i];
            unsigned long long start=DATA_START+e->fe_physical/512,len=e->fe_length;
            /* No holes, and only plain blocks inside the user data. */
            if(e->fe_logical!=at||!len||len%4096||e->fe_physical%4096||(e->fe_flags&~(FIEMAP_EXTENT_LAST|FIEMAP_EXTENT_MERGED))
               ||start+len/512>DATA_START+DATA_SIZE)goto bad;
            if(at+len>size)len=size-at;
            if(n&&p[n-1].start+p[n-1].size==start)p[n-1].size+=len/512;
            else if(n==PIECES)goto bad;
            else{p[n].start=start;p[n++].size=len/512;}
            at+=len;last=e->fe_flags&FIEMAP_EXTENT_LAST;
        }
    }
    close(f);
    if(at!=size){errno=EINVAL;return -1;}
    char s[80];
    snprintf(s,sizeof s,"RIB34_MAP %s bytes=%llu pieces=%u\n",name,size,n);
    klog(s);
    return map_pieces(name,p,n,DM_READONLY_FLAG);
bad:
    if(f>=0)close(f);
    return -1;
}
static int link_to(const char *target){
    char now_is[64]="";
    sync();
    unlink("uImage.new");
    if(access(target,R_OK)||symlink(target,"uImage.new")||rename("uImage.new","uImage"))return 0;
    sync();
    return readlink("uImage",now_is,sizeof now_is-1)>0&&!strcmp(now_is,target)&&!access("uImage",R_OK);
}
/* Choose what bootie starts. Only the link uImage changes, in one step; the
 * kernels of webOS and Android 4.1.2 stay where they are. */
static int choose_kernel(const char *target,const char *source,const char *at){
    char a[65],b[65];
    int ok=0,bad=0;
    mkdir(at,0700);
    if(node(MMC "mmcblk0p14/dev","/dev/rib-boot",S_IFBLK)||mount("/dev/rib-boot",at,"ext3",MS_NOSUID|MS_NODEV|MS_NOEXEC,"data=ordered,barrier=1"))return 0;
    if(chdir(at)||access(WEBOS_KERNEL,R_OK)||(!strcmp(target,OLD_KERNEL)&&access(OLD_KERNEL,R_OK)))goto out;
    if(source){
        static char c[1<<16];
        ssize_t n=0;
        /* /boot has no room for two new kernels. Android 4.1.2, or webOS
         * where there is no 4.1.2, starts until the new one is complete. */
        if(!link_to(access(OLD_KERNEL,R_OK)?WEBOS_KERNEL:OLD_KERNEL))goto out;
        unlink("uImage.copy");unlink(NEW_KERNEL);unlink(KERNEL81);sync();
        int i=open(source,O_RDONLY|O_CLOEXEC),o=open("uImage.copy",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644);
        while(i>=0&&o>=0&&(n=read(i,c,sizeof c))>0)if(write(o,c,n)!=n){n=-1;break;}
        bad=i<0||o<0||n||fsync(o);
        if(o>=0)close(o);
        o=open("uImage.copy",O_RDONLY|O_CLOEXEC);
        if(!bad){sha_fd(i,0,lseek(i,0,SEEK_END),a);sha_fd(o,0,lseek(o,0,SEEK_END),b);bad=strcmp(a,b)!=0;}
        if(i>=0)close(i);
        if(o>=0)close(o);
        if(bad||rename("uImage.copy",target)){unlink("uImage.copy");goto out;}
    }
    ok=link_to(target);
out:
    if(chdir("/")||umount(at))ok=0;
    sync();
    return ok;
}
/* Nothing to start here: let the old Android run again. Phones without it
 * wait in bootie, from where tools/pre3-install or pre3-restore can help. */
static void go_back(const char *why){
    char s[120];
    snprintf(s,sizeof s,"RIB34_BACK %s errno=%d\n",why,errno);
    klog(s);
    if(choose_kernel(OLD_KERNEL,NULL,"/bootfs"))klog("RIB34_BACK to Android 4.1.2\n");
    else{
        klog("RIB34_BACK to bootie\n");
        sync();
        sleep(1);
        syscall(SYS_reboot,LINUX_REBOOT_MAGIC1,LINUX_REBOOT_MAGIC2,LINUX_REBOOT_CMD_RESTART2,"oem-11");
    }
    sync();
    sleep(1);
    restart();
}
/* Copies the running Android into its place. The header goes last, so an
 * interrupted copy never starts. */
static int install(char *why,size_t size){
    static unsigned char b[1<<18] __attribute__((aligned(4096)));
    union sector u;
    char hex[65];
    long long at=0,left;
    ssize_t n;
    int from=open("/payload",O_RDONLY|O_CLOEXEC),disk=disk_open(O_RDWR),ok=0;
    snprintf(why,size,"open errno=%d",errno);
    if(from<0||disk<0||(left=lseek(from,0,SEEK_END))<=0||left>(long long)(SLOT_SIZE-2048)*512)goto out;
    memset(&u,0,sizeof u);
    /* Refused writes of "compare" would be reported only now. */
    fsync(disk);
    ioctl(disk,BLKFLSBUF,0);
    snprintf(why,size,"write");
    if(sector_write(disk,SLOT_START,&u)||tries_set(disk,0))goto out;
    while(left){
        n=pread64(from,b,left<(long long)sizeof b?left:sizeof b,at);
        if(n<=0||pwrite64(disk,b,n,SYSTEM_START*512+at)!=n)goto out;
        at+=n;left-=n;
    }
    if(fsync(disk))goto out;
    ioctl(disk,BLKFLSBUF,0);
    snprintf(why,size,"verify");
    memcpy(u.head.magic,MAGIC,8);
    u.head.size=at;
    sha_fd(from,0,at,u.head.sha);
    sha_fd(disk,SYSTEM_START*512,at,hex);
    if(strcmp(hex,u.head.sha)||strlen(hex)!=64||sector_write(disk,SLOT_START,&u))goto out;
    ioctl(disk,BLKFLSBUF,0);
    ok=head_read(disk,&u);
    snprintf(why,size,"bytes=%lld sha=%s",at,hex);
out:
    if(from>=0)close(from);
    if(disk>=0)close(disk);
    return ok;
}
/* What must not change while Android 4.4 is being installed and used. */
static void compare(int fd){
    static const struct {const char *name;unsigned long long at,n;} part[]={
        {"mbr",0,1},{"bootie",1054400,5000},{"lvm",LVM_START,2048},{"android41",OLD_START,SLOT_START-OLD_START}};
    char s[160],hex[65];
    int disk=disk_open(O_RDONLY);
    for(unsigned i=0;i<sizeof part/sizeof *part;i++){
        if(disk<0)strcpy(hex,"closed");else sha_fd(disk,part[i].at*512,part[i].n*512,hex);
        snprintf(s,sizeof s,"RIB34_HASH %s %s\n",part[i].name,hex);
        line(fd,s);
    }
    if(disk>=0)close(disk);
    /* Writing back what is there already, just outside the allowed areas. */
    static char same[4096] __attribute__((aligned(4096)));
    static const unsigned long long wall[]={BOOT_START-8,SLOT_START-8,OLD_START};
    for(unsigned i=0;i<sizeof wall/sizeof *wall;i++){
        disk=disk_open(O_RDWR);
        int refused=disk>=0&&pread64(disk,same,4096,wall[i]*512)==4096&&pwrite64(disk,same,4096,wall[i]*512)==4096&&fsync(disk)<0;
        snprintf(s,sizeof s,"RIB34_REFUSED at=%llu %d\n",wall[i],refused);
        line(fd,s);
        if(disk>=0)close(disk);
    }
    line(fd,"RIB34_DONE compare\n");
}
/* Folder with owner; true if it is there afterwards. */
static int folder(const char *path,mode_t mode,int uid,int gid){
    if(mkdir(path,mode)&&errno!=EEXIST)return 0;
    return !chown(path,uid,gid)&&!chmod(path,mode);
}
/* Opens the storage and counts this start. */
static int count_start(void){
    int disk;
    for(int i=0;i<100&&access(MMC "mmcblk0p15",F_OK);i++)usleep(100000);
    allow_writing(1);
    disk=disk_open(O_RDWR);
    if(disk<0)go_back("storage");
    unsigned n=tries(disk);
    if(n>=3){tries_set(disk,0);go_back("three unfinished starts");}
    if(tries_set(disk,n+1))go_back("cannot count");
    return disk;
}
static void internal_start(void){
    union sector u;
    int disk=count_start();
    if(!head_read(disk,&u))go_back("no system");
    close(disk);
    mkdir("/system",0755);
    if(map("rib-system",SYSTEM_START,(u.head.size+511)/512,DM_READONLY_FLAG)
       ||mount("/dev/block/rib-system","/system","squashfs",MS_RDONLY|MS_NODEV,NULL)||copy("/system/rib/root","/"))go_back("system");
    if(rename("/init.internal.rc","/init.rib.rc"))go_back("start rules");
    mkdir("/store",0700);
    if(map("rib-data",DATA_START,DATA_SIZE,0)
       ||mount("/dev/block/rib-data","/store","ext3",MS_NOSUID|MS_NODEV|MS_NOATIME,"data=ordered,barrier=1"))go_back("data");
    if(!folder("/store/android44",0711,0,0)||!folder("/store/android44/data",0771,1000,1000)
       ||!folder("/store/android44/cache",0770,1000,2001)
       ||mount("/store/android44/data","/data",NULL,MS_BIND,NULL)||mount("/store/android44/cache","/cache",NULL,MS_BIND,NULL))go_back("folders");
    unlink("/data/pre3-ready");
    /* The first start takes the saved networks and the clock from 4.1.2. */
    if(copy("/data/misc/wifi/wpa_supplicant.conf","/wifi.conf"))copy("/store/misc/wifi/wpa_supplicant.conf","/wifi.conf");
    chmod("/wifi.conf",0600);
    if(access("/data/rib-clock",F_OK))copy("/store/rib-clock","/data/rib-clock");
    clock_restore();
    klog("RIB34_INTERNAL starting Android\n");
}
