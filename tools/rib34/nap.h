/* Sleep test. The USB cable keeps the phone awake, so this drops the
 * connection, presses the power button and lets the modem wake the processor.
 * The report stays in a file until the host is back.
 * "nap 0" only rehearses: every stage of going to sleep, without switching the
 * processor off. The last messages before a restart are in rib_klog. */
#define PM2 "/sys/module/pm2/parameters/"
static int put(const char *path,const char *text){
    int f=open(path,O_WRONLY|O_CLOEXEC);
    if(f<0)return -1;
    int bad=write(f,text,strlen(text))!=(ssize_t)strlen(text);
    close(f);
    return -bad;
}
static int value(const char *path){
    int v=-1;
    FILE *f=fopen(path,"r");
    if(f){if(fscanf(f,"%d",&v)!=1)v=-1;fclose(f);}
    return v;
}
/* Time spent asleep: only the second clock runs on. */
static double slept(void){
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME,&t);
    return t.tv_sec+t.tv_nsec/1e9-now();
}
static void power_button(void){
    command("pin 40 1");usleep(100000);command("pin 40 0");
}
#define LCD "/sys/class/leds/lcd/brightness"
static double wait_light(int on){
    double start=now();
    while(now()-start<10&&(value(LCD)>0)!=on)usleep(10000);
    return now()-start;
}
static int nap(int fd,int seconds){
    static char b[1<<18];
    char text[20];
    int naps=0,tries=0;
    FILE *f=fopen("/data/rib-nap","w");
    if(!f)return fd;
    command("alive 600");
    /* An installed Android sleeps as it likes. Keep it awake until the timer
     * is set, and begin with the display on. */
    put("/sys/power/wake_lock","rib-test");
    if(value(LCD)<=0){power_button();wait_light(1);}
    sleep(1);
    klogctl(5,NULL,0);
    put("/sys/kernel/debug/otg/mode","none");
    close(fd);
    /* A phone that charges stays awake on purpose. */
    put("/sys/module/rib_power/parameters/charging","0");
    sleep(6);
    snprintf(text,sizeof text,"%d",seconds);
    put(PM2"sleep_time_override",text);
    power_button();
    fprintf(f,"light off after %.2f s\n",wait_light(0));
    if(!seconds){
        static const char *stage[]={"freezer","devices","platform","core"};
        for(int i=0;i<4;i++){
            put("/dev/kmsg",stage[i]);
            put("/sys/power/pm_test",stage[i]);
            put("/sys/power/wake_unlock","rib-test");
            sleep(3);
            put("/sys/power/wake_lock","rib-test");
            sleep(8);
            fprintf(f,"survived %s\n",stage[i]);
        }
        put("/sys/power/pm_test","none");
    }
    double before=slept(),last=before,start=now();
    put(PM2"debug_mask","31");
    if(seconds)put("/sys/power/wake_unlock","rib-test");
    /* A short wake-up uses up the timer, so set it again. */
    while(seconds&&now()-start<60&&slept()-before<seconds*.8){
        usleep(20000);
        if(slept()-last>.5){last=slept();naps++;}
        if(value(PM2"sleep_time_override")==0){tries++;put(PM2"sleep_time_override",text);}
    }
    put("/sys/power/wake_lock","rib-test");
    put(PM2"sleep_time_override","0");
    put(PM2"debug_mask","0");
    fprintf(f,"slept %.1f s in %d naps, %d tries, awake %.1f s\n",slept()-before,naps,tries,now()-start);
    power_button();
    fprintf(f,"light on after %.2f s\n",wait_light(1));
    put("/sys/module/rib_power/parameters/charging","1");
    sleep(2);
    int n=klogctl(3,b,sizeof b);
    if(n>0)fwrite(b,1,n,f);
    fclose(f);
    put("/sys/kernel/debug/otg/mode","peripheral");
    if(internal)put("/sys/power/wake_unlock","rib-test");
    for(int i=0;i<60;i++){
        sleep(1);
        fd=open("/dev/ttyGS0",O_RDWR|O_NOCTTY|O_NONBLOCK);
        if(fd<0)continue;
        struct termios t;
        if(!tcgetattr(fd,&t)){cfmakeraw(&t);tcsetattr(fd,TCSANOW,&t);}
        break;
    }
    return fd;
}
