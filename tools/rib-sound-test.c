/* Sound without a sound: lists the controls, opens the route to the speaker,
 * sends silence and reports how fast the hardware took it. The speaker
 * amplifier in the codec is never switched on. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>

static int ctl;
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static struct snd_ctl_elem_id *ids;
static unsigned count;
static unsigned find(const char *name){
    for(unsigned i=0;i<count;i++)if(!strcmp((char *)ids[i].name,name))return ids[i].numid;
    return 0;
}
static int set(unsigned numid,int a,int b,int c){
    struct snd_ctl_elem_value v={.id.numid=numid};
    v.value.integer.value[0]=a;v.value.integer.value[1]=b;v.value.integer.value[2]=c;
    errno=0;
    return ioctl(ctl,SNDRV_CTL_IOCTL_ELEM_WRITE,&v)<0?-errno:0;
}
static void range(struct snd_pcm_hw_params *p,int k,unsigned lo,unsigned hi){
    struct snd_interval *i=&p->intervals[k-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
    i->min=lo;i->max=hi;i->integer=1;
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    ctl=open("/dev/snd/controlC0",O_RDWR);
    if(ctl<0){printf("SOUND no card errno=%d\n",errno);return 1;}
    struct snd_ctl_card_info card;
    ioctl(ctl,SNDRV_CTL_IOCTL_CARD_INFO,&card);
    struct snd_ctl_elem_list l={0};
    ioctl(ctl,SNDRV_CTL_IOCTL_ELEM_LIST,&l);
    ids=calloc(l.count,sizeof *ids);l.space=l.count;l.pids=ids;
    ioctl(ctl,SNDRV_CTL_IOCTL_ELEM_LIST,&l);count=l.used;
    printf("SOUND card=%s controls=%u\n",card.name,count);
    if(argc>1)for(unsigned i=0;i<count;i++)printf("%u %s\n",ids[i].numid,ids[i].name);
    unsigned first=find("handset_rx"),speaker=find("media_back_speaker_rx"),stream=find("Stream");
    printf("SOUND route first=%u speaker=%u stream=%u\n",first,speaker,stream);
    if(!first||!speaker||!stream)return 1;
    int pcm=open("/dev/snd/pcmC0D0p",O_RDWR);
    if(pcm<0){printf("SOUND open errno=%d\n",errno);return 1;}
    struct snd_pcm_hw_params p={0};
    for(int i=0;i<=SNDRV_PCM_HW_PARAM_LAST_MASK;i++)memset(&p.masks[i],0xff,sizeof p.masks[i]);
    for(int i=SNDRV_PCM_HW_PARAM_FIRST_INTERVAL;i<=SNDRV_PCM_HW_PARAM_LAST_INTERVAL;i++){
        struct snd_interval *v=&p.intervals[i-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];v->min=0;v->max=~0u;
    }
    p.rmask=~0u;
    memset(&p.masks[SNDRV_PCM_HW_PARAM_FORMAT],0,sizeof p.masks[0]);
    p.masks[SNDRV_PCM_HW_PARAM_FORMAT].bits[0]=1<<SNDRV_PCM_FORMAT_S16_LE;
    memset(&p.masks[SNDRV_PCM_HW_PARAM_ACCESS],0,sizeof p.masks[0]);
    p.masks[SNDRV_PCM_HW_PARAM_ACCESS].bits[0]=1<<SNDRV_PCM_ACCESS_RW_INTERLEAVED;
    range(&p,SNDRV_PCM_HW_PARAM_CHANNELS,2,2);
    range(&p,SNDRV_PCM_HW_PARAM_RATE,48000,48000);
    int bad=ioctl(pcm,SNDRV_PCM_IOCTL_HW_PARAMS,&p)<0?errno:0;
    unsigned period=p.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
    unsigned size=p.intervals[SNDRV_PCM_HW_PARAM_BUFFER_SIZE-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
    printf("SOUND params errno=%d period=%u buffer=%u\n",bad,period,size);
    if(bad)return 1;
    /* Like Android: start with a full buffer, report when it runs empty. */
    struct snd_pcm_sw_params w={.period_step=1,.avail_min=period,.start_threshold=size,.stop_threshold=size,.boundary=size};
    while(w.boundary*2<=0x7fffffffu-size)w.boundary*=2;
    printf("SOUND sw errno=%d\n",ioctl(pcm,SNDRV_PCM_IOCTL_SW_PARAMS,&w)<0?errno:0);
    printf("SOUND prepare errno=%d\n",ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE)<0?errno:0);
    printf("SOUND device=%d",set(speaker,1,0,0));
    printf(" stream=%d\n",set(stream,5,speaker-first,1)); /* 5: host PCM */
    fflush(stdout);
    static short zero[2*48000];
    unsigned sent=0,gaps=0,part=period?period:1024;
    double start=now();
    alarm(15);
    while(sent<96000){
        struct snd_xferi x={.buf=zero,.frames=part};
        if(ioctl(pcm,SNDRV_PCM_IOCTL_WRITEI_FRAMES,&x)<0){
            if(errno==EPIPE&&++gaps<20&&!ioctl(pcm,SNDRV_PCM_IOCTL_PREPARE))continue;
            printf("SOUND write errno=%d after %u\n",errno,sent);bad=1;break;}
        sent+=x.result;
    }
    double took=now()-start;
    printf("SOUND sent=%u buffer=%u seconds=%.2f gaps=%u\n",sent,size,took,gaps);
    start=now();
    ioctl(pcm,SNDRV_PCM_IOCTL_DROP);
    close(pcm);
    printf("SOUND closed seconds=%.2f\n",now()-start);
    printf("SOUND off stream=%d device=%d\n",set(stream,5,speaker-first,0),set(speaker,0,0,0));
    /* Two seconds of silence have to take about two seconds. */
    bad|=gaps||took<(96000.-size)/48000*.9||took>3;
    printf("SOUND %s\n",bad?"FAILED":"PASSED");
    return bad;
}
