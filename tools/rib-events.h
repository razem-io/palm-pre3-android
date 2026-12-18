/* Observe evdev, including events that actually passed the uinput filters.
 * Never store or report coordinates, key codes, or individual timestamps. */
#include <linux/input.h>
static void count_contacts(void){
    int fd=-1;
    for(int i=0;i<16;i++){
        char path[64],name[80]={0};
        snprintf(path,sizeof path,"/dev/input/event%d",i);
        fd=open(path,O_RDONLY|O_NONBLOCK);
        if(fd<0)continue;
        if(ioctl(fd,EVIOCGNAME(sizeof name-1),name)>0 && !strcmp(name,"Rib Panel"))break;
        close(fd);fd=-1;
    }
    if(fd<0)_exit(1);
    unsigned down=0,up=0,dropped=0,starts=0,ends=0,stays=0;
    int x_ok=0,y_ok=0,edge=0,held=0,inside=0;
    struct pollfd p={fd,POLLIN,0};
    for(;;){
        int n=poll(&p,1,1000);
        if(n<0 || (n && !(p.revents&POLLIN)))_exit(1);
        if(!n)continue;
        struct input_event ev[64];
        ssize_t len=read(fd,ev,sizeof ev);
        if(len<=0)_exit(1);
        int changed=0;
        for(int i=0;i<len/(int)sizeof *ev;i++){
            if(ev[i].type==EV_SYN && ev[i].code==SYN_DROPPED){dropped++;changed=1;}
            /* Only compare the first three taps to the known 480x800
             * Launcher button rectangle. No positions leave evdev. */
            if(down<3 || (down==3 && held)){
                if(ev[i].type==EV_ABS && ev[i].code==ABS_X)
                    x_ok=ev[i].value>=329 && ev[i].value<459;
                if(ev[i].type==EV_ABS && ev[i].code==ABS_Y)
                    y_ok=ev[i].value>=708 && ev[i].value<771;
            }
            if(ev[i].type==EV_KEY && ev[i].code==BTN_TOUCH)
                edge=ev[i].value?1:-1;
            if(ev[i].type!=EV_SYN || ev[i].code!=SYN_REPORT)continue;
            if(edge==1){
                down++;held=1;
                inside=down<=3 && x_ok && y_ok;
                starts+=inside;
            }
            if(held && (!x_ok || !y_ok))inside=0;
            if(edge==-1){
                up++;held=0;
                ends+=up<=3 && x_ok && y_ok;
                stays+=inside;
            }
            if(edge)changed=1;
            edge=0;
        }
        if(changed){
            FILE *f=fopen("/data/contact-count.tmp","w");
            if(!f)continue;
            fprintf(f,"%u %u %u %u %u %u\n",down,up,dropped,starts,ends,stays);
            if(!fclose(f))rename("/data/contact-count.tmp","/data/contact-count");
        }
    }
}
static void contact_report(void){
    unsigned down,up,dropped,starts,ends,stays;
    FILE *f=fopen("/data/contact-count","r");
    if(!f)return;
    if(fscanf(f,"%u%u%u%u%u%u",&down,&up,&dropped,&starts,&ends,&stays)==6)
        printf("PRE3_CONTACT down=%u up=%u dropped=%u ok_start=%u ok_end=%u ok_entire=%u\n",down,up,dropped,starts,ends,stays);
    fclose(f);
}
