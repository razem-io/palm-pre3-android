/* Android on the internal eMMC. Reports only sizes, hashes and results, never
 * file names or contents. The kernel limits writes to /boot and the webOS
 * media volume on its own, see rib-mmc-lock. */
#include <errno.h>
#include <sys/statvfs.h>
extern ssize_t pread64(int,void *,size_t,long long);
extern ssize_t pwrite64(int,const void *,size_t,long long);
#define SECTORS 15515648ULL
#define BOOT_START 1067648ULL
#define BOOT_SIZE 65536ULL
#define LVM_START 1133184ULL
#define MEDIA_START 3099392ULL          /* p15 + pe_start 16512 + 119 * 16384 */
#define MEDIA_SIZE 11337728ULL          /* 692 extents */
#define SYSTEM_START (MEDIA_START+2048) /* header sector, then SquashFS */
#define DATA_START (MEDIA_START+1048576)
#define DATA_SIZE (MEDIA_SIZE-1048576)
/* LVM label and metadata of this one phone. A different volume layout would
 * make the fixed offsets above wrong, so nothing is mapped then. */
#define LVM_SHA "85d29fd4d606a495bdaba4e2b2fb6353417fdacfb27def9b01241d174e09dbdb"
#define STOCK_UIMAGE "uImage-2.6.32.9-palm-rib"
static const struct region {const char *name;unsigned long long start,count;} regions[]={
    {"mbr",0,1},{"bootie",1054400,5000},{"boot",BOOT_START,BOOT_SIZE},{"lvm",LVM_START,2048},
};
static unsigned char block[1<<20] __attribute__((aligned(4096)));
static int hash_range(int fd,unsigned long long at,unsigned long long left,char *hex){
    struct sha256_state st;
    union {unsigned char bytes[32];unsigned long long align;} d;
    sha256_init(&st);
    while(left){
        ssize_t n=pread64(fd,block,left<sizeof block?left:sizeof block,at);
        if(n<=0)return -1;
        sha256_update(&st,block,n);
        at+=n;left-=n;
    }
    sha256_final(&st,d.bytes);
    for(int i=0;i<32;i++)sprintf(hex+2*i,"%02x",d.bytes[i]);
    return 0;
}
static void storage_hash(int fd){
    char hex[65];
    for(unsigned i=0;i<sizeof regions/sizeof *regions;i++){
        if(hash_range(fd,regions[i].start*512,regions[i].count*512,hex))printf("PRE3_STORAGE read_error=%s errno=%d\n",regions[i].name,errno);
        else printf("PRE3_STORAGE %s=%s\n",regions[i].name,hex);
    }
}
#ifndef STORAGE_HOST_TEST
#include <linux/dm-ioctl.h>
#include <linux/fs.h>
static int sys_node(const char *from,const char *to,mode_t type){
    FILE *f=fopen(from,"r");
    int a,b,ok=f && fscanf(f,"%d:%d",&a,&b)==2;
    if(f)fclose(f);
    unlink(to);
    return ok?mknod(to,type|0600,makedev(a,b)):-1;
}
static unsigned long long sys_number(const char *path){
    unsigned long long n=0;
    FILE *f=fopen(path,"r");
    if(f){if(fscanf(f,"%llu",&n)!=1)n=0;fclose(f);}
    return n;
}
#define MMC "/sys/block/mmcblk0/"
/* Open the whole disk only if it is this phone's known layout. */
static int storage_open(int flags){
    char hex[65];
    if(sys_number(MMC "size")<SECTORS||sys_number(MMC "mmcblk0p14/start")!=BOOT_START||sys_number(MMC "mmcblk0p14/size")!=BOOT_SIZE
       ||sys_number(MMC "mmcblk0p15/start")!=LVM_START||sys_node(MMC "dev","/dev/rib-mmc",S_IFBLK))return -1;
    int fd=open("/dev/rib-mmc",flags|O_CLOEXEC);
    if(fd>=0&&(hash_range(fd,LVM_START*512,2048*512,hex)||strcmp(hex,LVM_SHA))){close(fd);return -1;}
    return fd;
}
static int dm_call(int fd,unsigned long op,struct dm_ioctl *d,size_t size,const char *name,unsigned flags){
    d->version[0]=4;d->version[1]=0;d->version[2]=0;
    d->data_size=size;
    d->data_start=sizeof *d;
    d->flags=flags;
    d->event_nr=0;
    strcpy(d->name,name);
    return ioctl(fd,op,d);
}
/* One linear mapping inside p15. Mapping the whole disk would claim it and
 * keep /boot from being mounted. An existing mapping is replaced. */
static int map_range(const char *name,unsigned long long start,unsigned long long size,unsigned flags){
    static union {struct dm_ioctl d;char b[1024];} u;
    char node[64];
    unsigned major_id,minor_id;
    FILE *f=fopen(MMC "mmcblk0p15/dev","r");
    int ok=f&&fscanf(f,"%u:%u",&major_id,&minor_id)==2;
    if(f)fclose(f);
    if(!ok||sys_node("/sys/class/misc/device-mapper/dev","/dev/rib-dm",S_IFCHR))return -1;
    int dm=open("/dev/rib-dm",O_RDWR|O_CLOEXEC);
    if(dm<0)return -1;
    memset(&u,0,sizeof u);
    dm_call(dm,DM_DEV_REMOVE,&u.d,sizeof u,name,0);
    memset(&u,0,sizeof u);
    int r=dm_call(dm,DM_DEV_CREATE,&u.d,sizeof u,name,flags);
    unsigned long long dev=u.d.dev;
    if(!r){
        memset(&u,0,sizeof u);
        struct dm_target_spec *t=(void *)(u.b+sizeof u.d);
        t->length=size;
        strcpy(t->target_type,"linear");
        int n=sprintf((char *)(t+1),"%u:%u %llu",major_id,minor_id,start-LVM_START);
        t->next=(sizeof *t+n+8)&~7;
        u.d.target_count=1;
        r=dm_call(dm,DM_TABLE_LOAD,&u.d,sizeof u,name,flags);
    }
    if(!r){
        memset(&u,0,sizeof u);
        r=dm_call(dm,DM_DEV_SUSPEND,&u.d,sizeof u,name,flags);
    }
    if(!r){
        snprintf(node,sizeof node,"/dev/%s",name);
        unlink(node);
        r=mknod(node,S_IFBLK|0600,makedev((dev>>8)&0xfff,(dev&0xff)|((dev>>12)&0xfff00)));
    }
    if(r)printf("PRE3_STORAGE map=%s errno=%d\n",name,errno);
    close(dm);
    return r;
}
struct header {char magic[8];unsigned size;char sha[68];};
#define MAGIC "RIBROOT1"
static int header_matches(int fd){
    union {struct header h;char b[512];} u;
    return pread64(fd,&u,512,MEDIA_START*512)==512&&!memcmp(u.h.magic,MAGIC,8)&&u.h.size==TOTAL&&!memcmp(u.h.sha,DIGEST,65);
}
static int header_write(int fd,int valid){
    union {struct header h;char b[512];} u;
    memset(&u,0,sizeof u);
    if(valid){memcpy(u.h.magic,MAGIC,8);u.h.size=TOTAL;strcpy(u.h.sha,DIGEST);}
    return pwrite64(fd,&u,512,MEDIA_START*512)!=512||fsync(fd);
}
/* True when exactly the system this kernel was built for is installed. */
static int storage_installed(void){
    for(int i=0;i<50&&access(MMC "mmcblk0p15",F_OK);i++)usleep(100000);
    int fd=storage_open(O_RDONLY);
    if(fd<0)return 0;
    int ok=header_matches(fd);
    close(fd);
    return ok;
}
/* No barrier=1: this kernel loops forever on barrier writes to an MMC card.
 * webOS mounts the same storage without it. */
static int storage_mount(void){
    if(map_range("rib-system",SYSTEM_START,(TOTAL+511)/512,DM_READONLY_FLAG)
       ||mount("/dev/rib-system","/system","squashfs",MS_RDONLY|MS_NODEV,NULL))return -1;
    if(map_range("rib-data",DATA_START,DATA_SIZE,0)
       ||mount("/dev/rib-data","/data","ext3",MS_NOSUID|MS_NODEV|MS_NOATIME,"data=ordered")){
        printf("PRE3_DATA internal=0 errno=%d\n",errno);
        return 0; /* init.rc then uses tmpfs, the phone still starts */
    }
    unlink("/data/pre3-ready");
    unlink("/data/rib-crash");
    unlink("/data/rib-gl/gralloc.so");
    /* Keep the mounted /data and add storage for photos and downloads. */
    FILE *f=fopen("/init.rc","r+");
    static char rc[65536];
    size_t n=f?fread(rc,1,sizeof rc-1,f):0;
    char *line=strstr(rc,"    mount tmpfs tmpfs /data ");
    if(!n||n==sizeof rc-1||!line){if(f)fclose(f);umount("/data");puts("PRE3_DATA internal=0 rc");return 0;}
    line[4]='#';
    rewind(f);
    fwrite(rc,1,n,f);
    fputs("\non post-fs-data\n"
          "    mkdir /data/media 0775 system sdcard_rw\n"
          "    mount none /data/media /mnt/sdcard bind\n",f);
    fclose(f);
    puts("PRE3_DATA internal=1");
    return 0;
}
/* This glibc builds fstat on AT_EMPTY_PATH, which Linux 2.6.32 rejects. */
static long long file_size(int fd){return lseek(fd,0,SEEK_END);}
static int same_file(const char *path,const char *sha){
    char hex[65]="";
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return 0;
    long long size=file_size(fd);
    int ok=size>0&&!hash_range(fd,0,size,hex)&&!strcmp(hex,sha);
    close(fd);
    return ok;
}
static int copy_bytes(int from,int to,unsigned long long at,unsigned long long left){
    unsigned long long in=0;
    while(left){
        ssize_t n=pread64(from,block,left<sizeof block?left:sizeof block,in);
        if(n<=0||pwrite64(to,block,n,at)!=n)return -1;
        in+=n;at+=n;left-=n;
    }
    return fsync(to);
}
static int make_data(void){
    char label[16]="";
    unsigned char magic[2]="";
    int fd=open("/dev/rib-data",O_RDONLY|O_CLOEXEC);
    if(fd<0)return -1;
    pread64(fd,magic,2,1024+56);
    pread64(fd,label,sizeof label,1024+120);
    close(fd);
    if(magic[0]==0x53&&magic[1]==0xef&&!strncmp(label,"ribdata",sizeof label)){puts("PRE3_INSTALL data=kept");return 0;}
    int status=-1;
    pid_t p=fork();
    if(!p){
        int quiet=open("/dev/null",O_RDWR),err=open("/data/rib-format",O_WRONLY|O_CREAT|O_TRUNC,0600);
        if(quiet>=0){dup2(quiet,0);dup2(quiet,1);}
        if(err>=0)dup2(err,2);
        execl("/system/rib/ld","ld","--library-path","/system/rib/lib","/system/rib/mke2fs",
              "-F","-q","-j","-I","256","-b","4096","-i","32768","-m","1","-L","ribdata","/dev/rib-data",NULL);
        _exit(127);
    }
    if(p>0)waitpid(p,&status,0);
    printf("PRE3_INSTALL data=new status=%d\n",status);
    if(status){
        char l[160];
        FILE *f=fopen("/data/rib-format","r");
        for(int i=0;f&&i<6&&fgets(l,sizeof l,f);i++)printf("PRE3_INSTALL format: %s",l);
        if(f)fclose(f);
    }
    return status;
}
/* Copy the running system next to a fresh data partition. The header goes last,
 * so an interrupted copy is never started. */
static int storage_install(void){
    char hex[65];
    int ok=0,disk=storage_open(O_RDWR),from=open("/payload",O_RDONLY|O_CLOEXEC);
    if(disk<0||from<0){printf("PRE3_INSTALL refused errno=%d\n",errno);goto out;}
    if(header_write(disk,0)||copy_bytes(from,disk,SYSTEM_START*512,TOTAL)){printf("PRE3_INSTALL write errno=%d\n",errno);goto out;}
    ioctl(disk,BLKFLSBUF,0);
    if(hash_range(disk,SYSTEM_START*512,TOTAL,hex)||strcmp(hex,DIGEST)){puts("PRE3_INSTALL verify=0");goto out;}
    puts("PRE3_INSTALL verify=1");
    if(map_range("rib-data",DATA_START,DATA_SIZE,0)||make_data())goto out;
    mkdir("/data/rib-probe",0700);
    if(mount("/dev/rib-data","/data/rib-probe","ext3",MS_NOSUID|MS_NODEV|MS_NOEXEC,NULL)){printf("PRE3_INSTALL data_mount errno=%d\n",errno);goto out;}
    umount("/data/rib-probe");
    if(header_write(disk,1))goto out;
    ioctl(disk,BLKFLSBUF,0);
    ok=header_matches(disk);
out:
    if(disk>=0)close(disk);
    if(from>=0)close(from);
    printf("PRE3_INSTALL ok=%d\n",ok);
    return ok;
}
/* Choose what bootie starts. The webOS kernel file always stays in place and
 * only the uImage link changes, by an atomic rename. */
static int storage_switch(int android,const char *source,const char *sha){
    const char *at="/data/rib-probe",*target=android?"uImage-rib":STOCK_UIMAGE;
    char link_now[64]="";
    int ok=0,disk=storage_open(O_RDONLY);
    if(disk<0||(android&&!header_matches(disk))){puts("PRE3_SWITCH refused");if(disk>=0)close(disk);return 0;}
    close(disk);
    mkdir(at,0700);
    if(sys_node(MMC "mmcblk0p14/dev","/dev/rib-boot",S_IFBLK)||mount("/dev/rib-boot",at,"ext3",MS_NOSUID|MS_NODEV|MS_NOEXEC,"data=ordered")){
        printf("PRE3_SWITCH mount errno=%d\n",errno);
        return 0;
    }
    if(chdir(at)||access(STOCK_UIMAGE,R_OK)){puts("PRE3_SWITCH no_stock");goto out;}
    if(android){
        int from=open(source,O_RDONLY|O_CLOEXEC),to=open("uImage-rib.new",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644);
        long long size=from<0?-1:file_size(from);
        int bad=size<=0||to<0||copy_bytes(from,to,0,size);
        if(from>=0)close(from);
        if(to>=0)close(to);
        if(bad||!same_file("uImage-rib.new",sha)){puts("PRE3_SWITCH copy=0");unlink("uImage-rib.new");goto out;}
        if(rename("uImage-rib.new","uImage-rib"))goto out;
    }
    sync();
    unlink("uImage.new");
    if(symlink(target,"uImage.new")||rename("uImage.new","uImage"))goto out;
    sync();
    if(readlink("uImage",link_now,sizeof link_now-1)>0)ok=!strcmp(link_now,target)&&!access("uImage",R_OK);
out:
    if(chdir("/")||umount(at)){printf("PRE3_SWITCH umount errno=%d\n",errno);ok=0;}
    sync();
    if(ok&&android&&!(ok=!mount("/dev/rib-boot",at,"ext3",MS_RDONLY|MS_NOSUID|MS_NODEV|MS_NOEXEC,NULL)&&same_file("/data/rib-probe/uImage",sha)))puts("PRE3_SWITCH reread=0");
    umount(at);
    printf("PRE3_SWITCH %s ok=%d\n",android?"android":"webos",ok);
    return ok;
}
static void storage_probe(void){
    int parts=0;
    char path[80];
    for(int i=1;i<16;i++){snprintf(path,sizeof path,MMC "mmcblk0p%d",i);parts+=!access(path,F_OK);}
    int fd=storage_open(O_RDONLY);
    printf("PRE3_STORAGE sectors=%llu partitions=%d layout=%d installed=%d\n",sys_number(MMC "size"),parts,fd>=0,fd>=0&&header_matches(fd));
    if(fd<0)return;
    storage_hash(fd);
    close(fd);
    /* Write back unchanged bytes just before the allowed range. The driver must refuse. */
    fd=open("/dev/rib-mmc",O_RDWR|O_CLOEXEC);
    if(fd>=0){
        int n=pread64(fd,block,4096,(MEDIA_START-8)*512)==4096&&pwrite64(fd,block,4096,(MEDIA_START-8)*512)==4096;
        printf("PRE3_STORAGE outside_write_refused=%d\n",n&&fsync(fd)<0);
        close(fd);
    }
    struct statvfs v;
    if(!statvfs("/data",&v))printf("PRE3_STORAGE data total_mib=%llu free_mib=%llu\n",
        (unsigned long long)v.f_blocks*v.f_frsize>>20,(unsigned long long)v.f_bfree*v.f_frsize>>20);
    puts("PRE3_STORAGE done");
}
#endif
