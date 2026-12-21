/* Android 8.1 is too large for the memory of the phone. Its package lies as a
 * file in the shared file system for user data, in the folder android81. Tests take the kernel from the host. "boot81"
 * installs it, and internal_start81 starts the same files without a host. */
#define STORE81 "/store/android81"
/* The package holds the file system of Android as one large file. */
#define SYSTEM81 STORE81"/system.img"
static int loop_mount(const char *dev,const char *file,const char *at){
    int f=open(file,O_RDONLY|O_CLOEXEC),l=open(dev,O_RDONLY|O_CLOEXEC);
    mkdir(at,0755);
    return f<0||l<0||ioctl(l,LOOP_SET_FD,f)||mount(dev,at,"squashfs",MS_RDONLY|MS_NODEV,NULL);
}
/* Changed files lie over those of the large package, so it is not sent again. */
#define PATCH "/patch"
/* Palm's files and the phone's own calibration are not part of the package:
 * the installer gathers them on the owner's computer into STORE81/vendor, and
 * they cover the empty files that the package holds at their places. */
#define VENDOR STORE81"/vendor"
static const char *covering=PATCH;
static int cover(const char *p,const struct stat *s,int type,struct FTW *w){
    char to[600];
    (void)s;(void)w;
    if(type!=FTW_F)return 0;
    snprintf(to,sizeof to,"/system%s",p+strlen(covering));
    /* A bind keeps nosuid from the data area; then init may not start rib-ld
     * in its own domain. Read-only like the rest of /system instead. */
    return mount(p,to,NULL,MS_BIND,NULL)||mount(NULL,to,NULL,MS_REMOUNT|MS_BIND|MS_RDONLY|MS_NODEV,NULL);
}
static int same_package(const char *hex){
    char have[65]="";
    int f=open(STORE81"/system.sha",O_RDONLY|O_CLOEXEC);
    if(f>=0){if(read(f,have,64)!=64)have[0]=0;close(f);}
    return !strncmp(have,hex,64)&&!access(SYSTEM81,R_OK);
}
static int forget(const char *p,const struct stat *s,int type,struct FTW *w){
    (void)s;(void)type;
    return w->level?remove(p):0;
}
static int unpack(void){
    static char b[1<<18];
    char a[65],c[65];
    int bad,i,o;
    ssize_t n=0;
    if(loop_mount("/dev/loop0",STORE81"/system","/package"))return 1;
    unlink(SYSTEM81);
    i=open("/package/system.img",O_RDONLY|O_CLOEXEC|O_LARGEFILE);
    o=open(SYSTEM81,O_RDWR|O_CREAT|O_TRUNC|O_CLOEXEC|O_LARGEFILE,0400);
    while(i>=0&&o>=0&&(n=read(i,b,sizeof b))>0)if(write(o,b,n)!=n){n=-1;break;}
    bad=i<0||o<0||n||fsync(o);
    if(!bad){
        put("/proc/sys/vm/drop_caches","3");
        sha_fd(i,0,lseek64(i,0,SEEK_END),a);
        sha_fd(o,0,lseek64(o,0,SEEK_END),c);
        bad=strlen(a)!=64||strcmp(a,c);
    }
    if(i>=0)close(i);
    if(o>=0)close(o);
    umount("/package");
    int l=open("/dev/loop0",O_RDONLY|O_CLOEXEC);
    if(l>=0){ioctl(l,LOOP_CLR_FD,0);close(l);}
    unlink(STORE81"/system");
    return bad;
}
static int store81(void){
    mkdir("/store",0700);
    return map("rib-data",DATA_START,DATA_SIZE,0)
       ||mount("/dev/block/rib-data","/store","ext3",MS_NOSUID|MS_NODEV|MS_NOATIME,"data=ordered,barrier=1,user_xattr");
}
/* Puts the parts of Android in their places. 0, or the step that failed. */
static int assemble81(void){
    mkdir("/system",0755);
    if(map_file("rib-system",SYSTEM81)||mount("/dev/block/rib-system","/system","ext4",MS_RDONLY|MS_NODEV|MS_NOATIME,NULL))return 8;
    covering=VENDOR;
    if(!access(VENDOR,F_OK)&&nftw(VENDOR,cover,16,FTW_PHYS))return 31;
    covering=PATCH;
    if(!access(STORE81"/patch",F_OK)&&(loop_mount("/dev/loop0",STORE81"/patch",PATCH)||nftw(PATCH,cover,16,FTW_PHYS)))return 30;
    if(copy("/system/rib/root","/"))return 8;
    /* The packer gives rights only to files at their usual places. */
    if(chmod("/init",0750))return 8;
    if(mount(STORE81"/data","/data",NULL,MS_BIND,NULL)||mount(STORE81"/cache","/cache",NULL,MS_BIND,NULL))return 9;
    unlink("/data/pre3-ready");unlink("/data/rib-log");unlink("/data/rib-mute");
    if(access("/data/rib-clock",F_OK))copy("/store/rib-clock","/data/rib-clock");
    clock_restore();
    /* The first start takes the saved networks from Android 4.1.2. */
    if(access("/data/misc/wifi/WifiConfigStore.xml",F_OK))copy("/store/misc/wifi/wpa_supplicant.conf","/wifi.conf");
    chmod("/wifi.conf",0600);
    /* Otherwise Android waits for it in vain when it shuts down. */
    umount2("/store",MNT_DETACH);
    return 0;
}
/* Installed: no host, and nothing that only tests need. */
static void internal_start81(void){
    char s[40];
    int bad;
    close(count_start());
    if(store81()||access(STORE81"/system.sha",R_OK))go_back("no Android 8.1");
    if((bad=assemble81())){snprintf(s,sizeof s,"step %d",bad);go_back(s);}
    unlink("/init.test.rc");
    klog("RIB34_INTERNAL starting Android 8.1\n");
}
/* 0, or the step that failed. */
static int prepare81(int fd){
    char head[73]="",more[73]="",size[9]="",fresh[2]="",hex[65],s[80];
    int bad;
    for(int i=0;i<100&&access(MMC "mmcblk0p15",F_OK);i++)usleep(100000);
    allow_writing(1);
    if(get(fd,(unsigned char *)head,72)||get(fd,(unsigned char *)more,72)||get(fd,(unsigned char *)fresh,1))return 1;
    int disk=disk_open(O_RDONLY);
    if(disk<0)return 2;
    close(disk);
    if(store81())return 3;
    if(!folder(STORE81,0711,0,0)||!folder(STORE81"/data",0771,1000,1000)||!folder(STORE81"/cache",0770,1000,2001))return 4;
    /* Only if asked: Android prepares its apps anew after that. */
    if(*fresh=='1')nftw(STORE81"/data",forget,16,FTW_DEPTH|FTW_PHYS|FTW_MOUNT);
    int send=!same_package(head+8);
    snprintf(s,sizeof s,"RIB34_SEND %d\n",send);
    line(fd,s);
    if(send){
        memcpy(size,head,8);
        unlink(STORE81"/system");
        if((bad=receive_body(fd,STORE81"/system",strtoul(size,NULL,16),head+8)))return 10+bad;
        /* Read it back from the storage, not from memory. */
        sync();
        put("/proc/sys/vm/drop_caches","3");
        int f=open(STORE81"/system",O_RDONLY|O_CLOEXEC);
        if(f<0)return 5;
        sha_fd(f,0,lseek(f,0,SEEK_END),hex);
        close(f);
        if(strncmp(hex,head+8,64))return 6;
        /* Until here a failed transfer leaves the installed system alone. */
        unlink(STORE81"/system.sha");
        command("alive 600");	/* this takes minutes */
        if(unpack())return 40;
        command("alive 300");
        f=open(STORE81"/system.sha",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);
        if(f<0||write(f,hex,64)!=64||fsync(f))return 7;
        close(f);
    }
    unlink(STORE81"/patch");
    memcpy(size,more,8);
    unsigned patch=strtoul(size,NULL,16);
    if(patch&&(bad=receive_body(fd,STORE81"/patch",patch,more+8)))return 20+bad;
    /* Android keeps what it read from the manifests of its apps and compares only
     * the times of the files, which are all 1970 here. It would never notice. */
    nftw(STORE81"/data/system/package_cache",forget,16,FTW_DEPTH|FTW_PHYS|FTW_MOUNT);
    return assemble81();
}
static void android81(int fd){
    char s[100];
    command("alive 600");
    errno=0;
    int bad=prepare81(fd);
    snprintf(s,sizeof s,"RIB34_ANDROID error=%d errno=%d\n",bad,bad?errno:0);
    line(fd,s);
    if(bad){sync();sleep(1);restart();}
    stored=1;
    run_android(fd);
}
