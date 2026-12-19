/* Palm's kernel cannot set the modem's clock, which starts in January 2010
 * after every restart. The power chip counts seconds on its own. Store how far
 * that counter is from the real time and correct the system time before
 * Android starts. */
#define COUNTER "/sys/module/pmic8058/parameters/counter"
#define CLOCK_FILE "/data/rib-clock"
#define CLOCK_MIN 1700000000
static unsigned counter_ctrl;
/* Seconds of the power chip, or 0 when its counter is off or unreadable. */
static long clock_counter(void){
    unsigned v=0;
    FILE *f=fopen(COUNTER,"r");
    counter_ctrl=0;
    if(f){if(fscanf(f,"%u %u",&counter_ctrl,&v)!=2)v=0;fclose(f);}
    return counter_ctrl&0x80?(long)v:0;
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
static long clock_wanted(long counter,long offset,long last){
    long t=counter>0&&offset?counter+offset:0;
    return t>last?t:last; /* the counter may restart without a battery */
}
static void clock_restore(void){
    long offset=0,last=0,counter=clock_counter();
    int source=0;
    FILE *f=fopen(CLOCK_FILE,"r");
    int ok=f&&fscanf(f,"%ld %ld %d",&offset,&last,&source)>=2&&last>CLOCK_MIN;
    if(f)fclose(f);
    /* Older files hold two numbers and refer to the modem's clock. */
    if(source!=1)offset=0;
    if(ok)ok=!clock_apply(clock_wanted(counter,offset,last));
    printf("PRE3_CLOCK_RESTORE ok=%d epoch=%ld counter=%ld ctrl=%u offset=%ld\n",ok,(long)time(NULL),counter,counter_ctrl,offset);
}
static int clock_save(long *offset){
    long now=time(NULL),counter=clock_counter();
    char name[40];
    if(now<CLOCK_MIN)return -1;
    *offset=counter>0?now-counter:0;
    snprintf(name,sizeof name,CLOCK_FILE ".%d",getpid());
    FILE *f=fopen(name,"w");
    if(!f)return -1;
    int ok=fprintf(f,"%ld %ld 1\n",*offset,now)>0&&!fflush(f)&&!fsync(fileno(f));
    if(fclose(f)||!ok||rename(name,CLOCK_FILE)){unlink(name);return -1;}
    return 0;
}
static void clock_keep(void){
    long saved=0,written=0;
    for(;;sleep(60)){
        long now=time(NULL),counter=clock_counter();
        /* Without the counter only the last stored time is left. */
        long pause=counter>0?6*3600:600;
        if(now<CLOCK_MIN||(labs((counter>0?now-counter:0)-saved)<3&&labs(now-written)<pause))continue;
        if(!clock_save(&saved))written=now;
    }
}
