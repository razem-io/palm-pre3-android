/* Palm's kernel cannot set the modem's clock, which runs years behind but
 * keeps running across restarts. Store how far it is off and correct the
 * system time before Android starts. */
#define RTC "/sys/class/rtc/rtc0/since_epoch"
#define CLOCK_FILE "/data/rib-clock"
#define CLOCK_MIN 1700000000
static long clock_number(const char *path){
    long v=0;
    FILE *f=fopen(path,"r");
    if(f){if(fscanf(f,"%ld",&v)!=1)v=0;fclose(f);}
    return v;
}
/* Android's alarm driver keeps its uptime right when the date jumps. */
static int clock_apply(long sec){
    struct timespec t={.tv_sec=sec};
    int fd=open("/dev/alarm",O_RDWR|O_CLOEXEC);
    if(fd<0){
        char name[32];
        int minor_id;
        FILE *f=fopen("/proc/misc","r");
        while(f&&fscanf(f,"%d %31s",&minor_id,name)==2)
            if(!strcmp(name,"alarm")){
                mknod("/dev/rib-alarm",S_IFCHR|0600,makedev(10,minor_id));
                fd=open("/dev/rib-alarm",O_RDWR|O_CLOEXEC);
                break;
            }
        if(f)fclose(f);
    }
    /* This reports an error, because it also tries the modem's clock. */
    if(fd>=0){ioctl(fd,_IOW('a',5,struct timespec),&t);close(fd);}
    if(labs((long)time(NULL)-sec)<3)return 0;
    struct timeval v={.tv_sec=sec};
    return settimeofday(&v,NULL);
}
static long clock_wanted(long rtc,long offset,long last){
    long t=rtc+offset;
    return t>last?t:last; /* the modem's clock restarts without a battery */
}
static void clock_restore(void){
    long offset=0,last=0;
    FILE *f=fopen(CLOCK_FILE,"r");
    int ok=f&&fscanf(f,"%ld %ld",&offset,&last)==2&&last>CLOCK_MIN;
    if(f)fclose(f);
    if(ok)ok=!clock_apply(clock_wanted(clock_number(RTC),offset,last));
    printf("PRE3_CLOCK_RESTORE ok=%d epoch=%ld\n",ok,(long)time(NULL));
}
static void clock_keep(void){
    long saved=0,written=0;
    for(;;sleep(60)){
        long now=time(NULL),rtc=clock_number(RTC);
        if(rtc<=0||now<CLOCK_MIN)continue;
        if(labs(now-rtc-saved)<3&&now-written<6*3600)continue;
        FILE *f=fopen(CLOCK_FILE ".new","w");
        if(!f)continue;
        int ok=fprintf(f,"%ld %ld\n",now-rtc,now)>0&&!fflush(f)&&!fsync(fileno(f));
        if(fclose(f)||!ok||rename(CLOCK_FILE ".new",CLOCK_FILE))continue;
        saved=now-rtc;written=now;
    }
}
