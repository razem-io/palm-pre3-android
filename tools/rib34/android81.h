/* Android 8.1 is too large for the memory of the phone. Its package lies as a
 * file in the shared file system for user data, in the folder android81, next
 * to android44 (internal.h). The kernel still comes from the host, so after
 * any restart the installed Android 4.4 is back. */
#define STORE81 "/store/android81"
static int loop_mount(const char *file,const char *at){
    int f=open(file,O_RDONLY|O_CLOEXEC),l=open("/dev/loop0",O_RDONLY|O_CLOEXEC);
    mkdir(at,0755);
    return f<0||l<0||ioctl(l,LOOP_SET_FD,f)||mount("/dev/loop0",at,"squashfs",MS_RDONLY|MS_NODEV,NULL);
}
static int same_package(const char *hex){
    char have[65]="";
    int f=open(STORE81"/system.sha",O_RDONLY|O_CLOEXEC);
    if(f>=0){if(read(f,have,64)!=64)have[0]=0;close(f);}
    return !strncmp(have,hex,64)&&!access(STORE81"/system",R_OK);
}
/* 0, or the step that failed. */
static int prepare81(int fd){
    char head[73]="",size[9]="",hex[65],s[80];
    int bad;
    for(int i=0;i<100&&access(MMC "mmcblk0p15",F_OK);i++)usleep(100000);
    allow_writing(1);
    if(get(fd,(unsigned char *)head,72))return 1;
    int disk=disk_open(O_RDONLY);
    if(disk<0)return 2;
    close(disk);
    mkdir("/store",0700);
    if(map("rib-data",DATA_START,DATA_SIZE,0)
       ||mount("/dev/block/rib-data","/store","ext3",MS_NOSUID|MS_NODEV|MS_NOATIME,"data=ordered,barrier=1"))return 3;
    if(!folder(STORE81,0711,0,0)||!folder(STORE81"/data",0771,1000,1000)||!folder(STORE81"/cache",0770,1000,2001))return 4;
    int send=!same_package(head+8);
    snprintf(s,sizeof s,"RIB34_SEND %d\n",send);
    line(fd,s);
    if(send){
        memcpy(size,head,8);
        unlink(STORE81"/system.sha");unlink(STORE81"/system");
        if((bad=receive_body(fd,STORE81"/system",strtoul(size,NULL,16),head+8)))return 10+bad;
        /* Read it back from the storage, not from memory. */
        sync();
        put("/proc/sys/vm/drop_caches","3");
        int f=open(STORE81"/system",O_RDONLY|O_CLOEXEC);
        if(f<0)return 5;
        sha_fd(f,0,lseek(f,0,SEEK_END),hex);
        close(f);
        if(strncmp(hex,head+8,64))return 6;
        f=open(STORE81"/system.sha",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);
        if(f<0||write(f,hex,64)!=64||fsync(f))return 7;
        close(f);
    }
    if(loop_mount(STORE81"/system","/system")||copy("/system/rib/root","/"))return 8;
    if(mount(STORE81"/data","/data",NULL,MS_BIND,NULL)||mount(STORE81"/cache","/cache",NULL,MS_BIND,NULL))return 9;
    unlink("/data/pre3-ready");unlink("/data/rib-log");unlink("/data/rib-mute");
    if(access("/data/rib-clock",F_OK))copy("/store/android44/data/rib-clock","/data/rib-clock");
    clock_restore();
    /* The first start takes the saved networks from Android 4.4. */
    if(access("/data/misc/wifi/WifiConfigStore.xml",F_OK))copy("/store/android44/data/misc/wifi/wpa_supplicant.conf","/wifi.conf");
    chmod("/wifi.conf",0600);
    return 0;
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
