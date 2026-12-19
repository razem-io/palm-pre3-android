#include <linux/input.h>
/* The USB cable keeps the phone awake. This test drops the connection, turns
 * the screen off and lets the modem wake the processor after 20 seconds. */
#define USB_MODE "/sys/kernel/debug/otg/mode"
static int put(const char *path,const char *text){
    int fd=open(path,O_WRONLY|O_CLOEXEC);
    if(fd<0)return -1;
    int ok=write(fd,text,strlen(text))==(ssize_t)strlen(text);
    close(fd);
    return ok?0:-1;
}
/* The monotonic clock stops during sleep, the wall clock does not. */
static long slept(void){
    struct timespec a,b;
    clock_gettime(CLOCK_REALTIME,&a);
    clock_gettime(CLOCK_MONOTONIC,&b);
    return a.tv_sec-b.tv_sec;
}
/* Same path as the real button, without starting a Java process. */
static int power_key(void){
    char path[60],name[32];
    for(int i=0;i<16;i++){
        snprintf(path,sizeof path,"/sys/class/input/event%d/device/name",i);
        FILE *f=fopen(path,"r");
        int found=f&&fscanf(f,"%31s",name)==1&&!strcmp(name,"gpio-keys");
        if(f)fclose(f);
        if(!found)continue;
        snprintf(path,sizeof path,"/dev/input/event%d",i);
        int fd=open(path,O_WRONLY|O_CLOEXEC),ok=fd>=0;
        for(int down=1;ok&&down>=0;down--){
            struct input_event e[2]={{.type=EV_KEY,.code=KEY_END,.value=down},{.type=EV_SYN}};
            ok=write(fd,e,sizeof e)==sizeof e;
            usleep(100000);
        }
        if(fd>=0)close(fd);
        return ok;
    }
    return 0;
}
static int serial_reopen(void){
    int fd;
    if(sys_node("/sys/class/tty/ttyGS0/dev","/dev/rib-serial",S_IFCHR)||(fd=open("/dev/rib-serial",O_RDWR|O_NOCTTY|O_NONBLOCK))<0)return -1;
    struct termios t;
    if(!tcgetattr(fd,&t)){cfmakeraw(&t);tcsetattr(fd,TCSANOW,&t);}
    dup2(fd,1);dup2(fd,2);
    if(fd>2)close(fd);
    return 0;
}
/* Names of the drivers that currently keep the phone awake. */
static void wake_locks(char *out,size_t size){
    char l[300],name[64];
    long long count,expired,woken,since;
    FILE *f=fopen("/proc/wakelocks","r");
    out[0]=0;
    while(f&&fgets(l,sizeof l,f))
        if(sscanf(l,"\"%63[^\"]\" %lld %lld %lld %lld",name,&count,&expired,&woken,&since)==5&&since&&strlen(out)+strlen(name)+2<size){
            strcat(out,name);strcat(out," ");
        }
    if(f)fclose(f);
}
#define SLEEP_LOG "/data/rib-sleep-log"
static long millis(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000+t.tv_nsec/1000000;
}
/* The report stays in a file, because the USB host returns at its own pace. */
static void sleep_report(void){
    char l[300];
    FILE *f=fopen(SLEEP_LOG,"r");
    while(f&&fgets(l,sizeof l,f))printf("PRE3_SLEEP %s",l);
    if(f)fclose(f);
    puts("PRE3_SLEEP done");
}
static void sleep_test(void){
    static char locks[1000],logbuf[131073];
    const char *timer="/sys/module/pm2/parameters/sleep_time_override";
    put("/sys/module/wakelock/parameters/debug_mask","15");
    if(access(USB_MODE,F_OK))mount("debugfs","/sys/kernel/debug","debugfs",0,NULL);
    int level=number(A6 "getpercent");
    if(put(timer,"20")||access(USB_MODE,W_OK)){printf("PRE3_SLEEP refused usb=%d\n",!access(USB_MODE,W_OK));return;}
    FILE *out=fopen(SLEEP_LOG,"w");
    if(!out)return;
    syscall(SYS_syslog,5,NULL,0);
    usleep(300000);
    put(USB_MODE,"none\n");
    sleep(3);
    int key=power_key(),waited=0,naps=0;
    long before=slept(),last=before;
    while(waited<2250&&slept()-before<15){
        usleep(20000);
        /* A short wake-up consumes the timer. Without it the phone sleeps on. */
        if(slept()-last>=1){last=slept();naps++;}
        if(number(timer)==0)put(timer,"20");
        if(++waited%750==0)wake_locks(locks,sizeof locks);
    }
    long gone=slept()-before;
    put(timer,"0");
    fprintf(out,"seconds=%ld naps=%d waited_ms=%d key=%d percent=%d->%d held=%s\n",gone,naps,waited*20,key,level,number(A6 "getpercent"),locks);
    long pressed=millis();
    power_key();
    while(millis()-pressed<15000&&number("/sys/class/leds/lcd/brightness")<=0)usleep(20000);
    fprintf(out,"key_to_light_ms=%ld\n",millis()-pressed);
    sleep(2);
    int n=syscall(SYS_syslog,3,logbuf,sizeof logbuf-1);
    logbuf[n>0?n:0]=0;
    /* A lit backlight says nothing about the picture. */
    char *off=strstr(logbuf,"nt35560_lcd_off");
    fprintf(out,"panel_off=%d panel_on=%d\n",!!off,off&&strstr(off,"nt35560_lcd_on"));
    for(char *l=strtok(logbuf,"\n");l;l=strtok(NULL,"\n"))
        if(!strcasestr(l,"ssid")&&!strstr(l,"wake_lock: ")&&!strstr(l,"wake_unlock: "))fprintf(out,"log %.160s\n",l);
    fclose(out);
    put(USB_MODE,"peripheral\n");
    for(int i=0;i<9;i++){sleep(1);serial_reopen();}
    sleep_report();
}
static int contacts(void){
    int down=-1;
    FILE *f=fopen("/data/contact-count","r");
    if(f){if(fscanf(f,"%d",&down)!=1)down=-1;fclose(f);}
    return down<0?0:down;
}
static int count(const char *text,const char *word){
    int n=0;
    for(;(text=strstr(text,word));text++)n++;
    return n;
}
/* With the cable the phone stays awake, so the light must go off by itself.
 * Nobody touches the phone meanwhile. Switching the touch screen's supply must
 * not look like a touch. */
static void dark_test(void){
    static char logbuf[131073];
    const char *light="/sys/class/leds/lcd/brightness";
    int dark=0,off_touch=0,on_touch=0;
    long off=0,on=0,start;
    syscall(SYS_syslog,5,NULL,0);
    for(int i=0;i<10;i++){
        int before=contacts();
        start=millis();
        if(!power_key())break;
        while(millis()-start<5000&&number(light)>0)usleep(20000);
        if(millis()-start>off)off=millis()-start;
        sleep(2);
        dark+=number(light)==0;
        int middle=contacts();
        off_touch+=middle-before;
        start=millis();
        power_key();
        while(millis()-start<5000&&number(light)<=0)usleep(20000);
        if(millis()-start>on)on=millis()-start;
        sleep(2);
        on_touch+=contacts()-middle;
    }
    int n=syscall(SYS_syslog,3,logbuf,sizeof logbuf-1);
    logbuf[n>0?n:0]=0;
    printf("PRE3_DARK dark=%d/10 refused=%d panel_off=%d panel_on=%d max_off_ms=%ld max_on_ms=%ld touches_off=%d touches_on=%d\n",dark,count(logbuf,"boost is requested"),count(logbuf,"nt35560_lcd_off"),count(logbuf,"nt35560_lcd_on"),off,on,off_touch,on_touch);
}
