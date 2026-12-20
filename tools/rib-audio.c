/* Sound HAL for MSM7KV2: speaker, and with RIB34 the microphone. No calls.
 * Built for Android 4.1 with Palm's kernel, where opening the PCM can hang,
 * and with -DRIB34 for Android 4.4 on Linux 3.4. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sound/asound.h>
#include <hardware/audio.h>
#include "asoundlib.h"
extern int __android_log_print(int,const char*,const char*,...);
#ifdef RIB34
#define PERIOD 1200	/* the only size the driver takes, 25 ms */
#define DEVICE_VERSION 0x0200
#else
#define PERIOD 2400
#define DEVICE_VERSION AUDIO_DEVICE_API_VERSION_CURRENT
#endif
#define LOG(...) __android_log_print(4,"RibAudio",__VA_ARGS__)
/* Later versions of Android look at more functions than the 4.1 headers know.
 * The space after each struct says that they are not there. */
struct out { struct audio_stream_out stream; void *later[16]; struct pcm *pcm; struct mixer *mix; int active,linked; };
/* Playback subset of Mantaray msm_media_case, with its volume, equalizer and
 * limiter (DRC). The limiter belongs to the boost, do not use one alone. */
static int control(struct mixer *m,const char *name,int a,int b){
    struct mixer_ctl *c=mixer_get_ctl_by_name(m,name);
    if(!c||mixer_ctl_set_value(c,0,a)<0||(mixer_ctl_get_num_values(c)>1&&mixer_ctl_set_value(c,1,b)<0)){
        LOG("Cannot set %s",name);return -1;
    }
    return 0;
}
static const struct setting {const char *name; int a,b;} playback[]={
    {"Speaker Switch",0,0},
    {"AIF1DAC1 EQ1 Volume",0,0},
    {"AIF1DAC1 EQ2 Volume",9,0},
    {"AIF1DAC1 EQ3 Volume",18,0},
    {"AIF1DAC1 EQ4 Volume",6,0},
    {"AIF1DAC1 EQ5 Volume",0,0},
    {"AIF1DAC1 EQ Switch",1,0},
    {"AIF1DAC1 DRC Switch",1,0},
    {"Speaker Boost Volume",5,0},
    {"Speaker Volume",51,51},
    {"Speaker Mixer Volume",3,3},
    {"DAC1L Mixer AIF1.1 Switch",1,0},
    {"DAC1R Mixer AIF1.1 Switch",1,0},
    {"SPKL DAC1 Switch",1,0},
    {"SPKR DAC1 Switch",1,0},
    {"SPKL Boost SPKL Switch",1,0},
    {"SPKL Boost SPKR Switch",1,0},
    {"DAC1 Switch",1,1},
    {"Speaker Switch",1,0},
};
#define N_SETTINGS (sizeof playback/sizeof playback[0])
static int route(struct mixer *m){
    for(unsigned i=0;i<N_SETTINGS;i++){
        const struct setting *s=&playback[i];
#ifdef RIB34
        /* For tests: everything runs, but nothing is heard. */
        if(i==N_SETTINGS-1 && !access("/data/rib-mute",F_OK))break;
#endif
        if(control(m,s->name,s->a,s->b))return -1;
    }
    return 0;
}
/* JNI static int check(). No PCM open or mixer write. */
int Java_RibTone_check(void *env,void *cls){
    struct mixer *m=mixer_open(0);
    if(!m)return -1;
    int mask=0;
    for(unsigned i=0;i<N_SETTINGS;i++){
        const struct setting *s=&playback[i];
        struct mixer_ctl *c=mixer_get_ctl_by_name(m,s->name);
        if(!c || !mixer_ctl_get_num_values(c)){mask|=1<<i;continue;}
        if(mixer_ctl_get_type(c)==MIXER_CTL_TYPE_INT){
            int min=mixer_ctl_get_range_min(c),max=mixer_ctl_get_range_max(c);
            if(s->a<min || s->a>max || (mixer_ctl_get_num_values(c)>1 &&
               (s->b<min || s->b>max)))mask|=1<<i;
        }else if(mixer_ctl_get_type(c)!=MIXER_CTL_TYPE_BOOL || s->a>1 || s->b>1)
            mask|=1<<i;
    }
    mixer_close(m);
    return mask;
}
/* The Palm MSM mixer consumes all three integers in ONE write. */
static int connect_route(const char *control,int session,const char *device,int enable){
    int fd=open("/dev/snd/controlC0",O_RDWR);
    if(fd<0)return -1;
    unsigned stream=0,first=0,speaker=0;
    int r=-1;
    /* The routes are counted from the first one, their numbers vary. */
    for(unsigned i=1;i<600 && !speaker;i++){
        struct snd_ctl_elem_info e={.id.numid=i};
        if(ioctl(fd,SNDRV_CTL_IOCTL_ELEM_INFO,&e))continue;
        if(!strcmp((char*)e.id.name,control) && e.count==3)stream=i;
        if(!strcmp((char*)e.id.name,"handset_rx"))first=i;
        if(!strcmp((char*)e.id.name,device))speaker=i;
    }
    if(stream && first && speaker){
        struct snd_ctl_elem_value v={.id.numid=stream};
        v.value.integer.value[0]=session;
        v.value.integer.value[1]=speaker-first;
        v.value.integer.value[2]=enable;
        r=ioctl(fd,SNDRV_CTL_IOCTL_ELEM_WRITE,&v);
    }
    close(fd);
    return r;
}
static int stream_route(int enable){
    return connect_route("Stream",5 /* HOSTPCM_STREAM_ID */,"media_back_speaker_rx",enable);
}
static int standby(struct audio_stream *s){
    struct out *o=(void*)s;
    if(o->mix)control(o->mix,"Speaker Switch",0,0);
    if(o->pcm){pcm_close(o->pcm);o->pcm=NULL;}
    if(o->linked){stream_route(0);o->linked=0;}
    if(o->active){control(o->mix,"media_back_speaker_rx",0,0);o->active=0;}
    if(o->mix){mixer_close(o->mix);o->mix=NULL;}
    return 0;
}
/* Report only a fixed one-byte stage to the RAM observer. Do not start
 * a stream or unmute the speaker. Leave time to transmit each stage. */
static int stage(char c){
    int fd=open("/data/rib-stage",O_WRONLY|O_CREAT,0600);
    if(fd<0)return -1;
    int ok=write(fd,&c,1)==1;
    close(fd);
    usleep(180000);
    return ok?0:-1;
}
int Java_RibTone_path(void *env,void *cls){
    if(Java_RibTone_check(env,cls)!=0)return -1;
    struct mixer *m=mixer_open(0);
    if(!m)return -2;
    int rc=-3;
    if(stage('1') || control(m,"Speaker Switch",0,0))goto done;
    rc=-4;
    if(stage('2') || control(m,"media_back_speaker_rx",1,0))goto done;
    rc=-5;
    if(!stage('3') && stream_route(1)>=0){
        rc=-6;
        if(!stage('4')){
            /* Split tinyalsa open from parameter setup and mapping.
             * No HW_PARAMS, PREPARE, START, mmap or sample writes. */
            int fd=open("/dev/snd/pcmC0D0p",O_RDWR);
            if(fd>=0){
                struct snd_pcm_info info={0};
                if(!stage('8') && ioctl(fd,SNDRV_PCM_IOCTL_INFO,&info)==0 &&
                   !stage('9'))rc=0;
                stage('5');
                close(fd);
            }
        }
        stage('6');
        if(stream_route(0)<0)rc=-7;
    }
    stage('7');
    if(control(m,"media_back_speaker_rx",0,0))rc=-8;
done:
    mixer_close(m);
    return rc;
}
static ssize_t play(struct audio_stream_out *s,const void *data,size_t bytes){
    struct out *o=(void*)s;
#ifndef RIB34
    if(access("/data/rib-audio",F_OK)){usleep(bytes*1000/192);return -EAGAIN;}
#endif
    if(!o->pcm){
        struct pcm_config cfg={.rate=48000,.channels=2,.format=PCM_FORMAT_S16_LE,
            .period_size=PERIOD,.period_count=2,.start_threshold=2400};
        o->mix=mixer_open(0);
        if(!o->mix){LOG("No mixer");goto fail;}
        LOG("Routing rear speaker");
        if(control(o->mix,"media_back_speaker_rx",1,0))goto fail;
        o->active=1;
        if(stream_route(1)<0){LOG("MSM route failed");goto fail;}
        o->linked=1;
        if(route(o->mix))goto fail;
        o->pcm=pcm_open(0,0,PCM_OUT,&cfg);
        if(!o->pcm || !pcm_is_ready(o->pcm)){
            LOG("PCM open failed %s",o->pcm?pcm_get_error(o->pcm):"null");goto fail;
        }
        LOG("AIF1 ready");
    }
    if(!pcm_write(o->pcm,data,bytes)){
        static int frames;
        if(frames<9600){
            frames+=bytes/4;
            if(frames>=9600)LOG("PCM accepted %d frames",frames);
        }
        return bytes;
    }
    LOG("Write failed %s",pcm_get_error(o->pcm));
fail:
    standby(&s->common);usleep(bytes*1000/192);return -EIO;
}
static uint32_t rate(const struct audio_stream *s){return 48000;}
static size_t size(const struct audio_stream *s){return PERIOD*4;}
static audio_channel_mask_t channels(const struct audio_stream *s){return AUDIO_CHANNEL_OUT_STEREO;}
static audio_format_t format(const struct audio_stream *s){return AUDIO_FORMAT_PCM_16_BIT;}
static audio_devices_t device(const struct audio_stream *s){return AUDIO_DEVICE_OUT_SPEAKER;}
static int params(struct audio_stream *s,const char *k){return 0;}
static char *query(const struct audio_stream *s,const char *k){return strdup("");}
static int effect(const struct audio_stream *s,effect_handle_t h){return 0;}
static int dump(const struct audio_stream *s,int f){return 0;}
static uint32_t latency(const struct audio_stream_out *s){return 100;}
static int volume(struct audio_stream_out *s,float a,float b){return -ENOSYS;}
static int position(const struct audio_stream_out *s,uint32_t *p){return -ENOSYS;}
static int timestamp(const struct audio_stream_out *s,int64_t *p){return -ENOSYS;}
static int output(struct audio_hw_device *dev,audio_io_handle_t h,audio_devices_t d,
                  audio_output_flags_t flags,struct audio_config *cfg,struct audio_stream_out **stream){
    struct out *o=calloc(1,sizeof *o);
    if(!o)return -ENOMEM;
    cfg->sample_rate=48000;cfg->channel_mask=AUDIO_CHANNEL_OUT_STEREO;cfg->format=AUDIO_FORMAT_PCM_16_BIT;
    o->stream=(struct audio_stream_out){.common={.get_sample_rate=rate,.get_buffer_size=size,
        .get_channels=channels,.get_format=format,.standby=standby,.dump=dump,.get_device=device,
        .set_parameters=params,.get_parameters=query,.add_audio_effect=effect,.remove_audio_effect=effect},
        .get_latency=latency,.set_volume=volume,.write=play,.get_render_position=position,
        .get_next_write_timestamp=timestamp};
    *stream=&o->stream;LOG("Speaker output opened");return 0;
}
static void finish(struct audio_hw_device *dev,struct audio_stream_out *s){standby(&s->common);free(s);}
#ifdef RIB34
/* The digital microphone goes through the second sound path of the chip, the
 * values are from the "Speaker" part of webOS's msm_media_case. */
#define MIC_PERIOD 1024	/* the only size the driver takes */
#define MIC_SESSION 2	/* the first one audpreproc_aenc_alloc() gives out */
#define BUILTIN_MIC 0x80000004
struct in { struct audio_stream_in stream; void *later[16]; struct pcm *pcm; struct mixer *mix; int active,linked; };
static const struct setting microphone[]={
    {"ADC OSR",1,0},
    {"AIF2ADCL Source",0,0},
    {"AIF2ADCR Source",1,0},
    {"Left Sidetone",0,0},
    {"Right Sidetone",0,0},
    {"AIF2ADC Volume",119,119},
    {"AIF2ADC HPF Switch",1,1},
    {"DAC2 Volume",96,96},
    {"DAC2 Left Sidetone Volume",12,0},
    {"DAC2 Right Sidetone Volume",12,0},
    {"AIF2DAC2L Mixer Right Sidetone Switch",1,0},
    {"AIF2DAC2R Mixer Left Sidetone Switch",1,0},
    {"DAC2 Switch",1,1},
    {"ADCL Mux",1,0},
    {"ADCR Mux",1,0},
};
static int mic_standby(struct audio_stream *s){
    struct in *i=(void*)s;
    if(i->pcm){pcm_close(i->pcm);i->pcm=NULL;}
    if(i->linked){connect_route("Record",MIC_SESSION,"media_back_speaker_tx",0);i->linked=0;}
    if(i->mix){
        control(i->mix,"ADCL Mux",0,0);control(i->mix,"ADCR Mux",0,0);
        control(i->mix,"DAC2 Switch",0,0);
        if(i->active)control(i->mix,"media_back_speaker_tx",0,0);
        mixer_close(i->mix);i->mix=NULL;
    }
    i->active=0;
    return 0;
}
static ssize_t record(struct audio_stream_in *s,void *data,size_t bytes){
    struct in *i=(void*)s;
    if(!i->pcm){
        struct pcm_config cfg={.rate=48000,.channels=2,.format=PCM_FORMAT_S16_LE,
            .period_size=MIC_PERIOD,.period_count=4};
        i->mix=mixer_open(0);
        if(!i->mix){LOG("No mixer");goto fail;}
        if(control(i->mix,"media_back_speaker_tx",1,0))goto fail;
        i->active=1;
        if(connect_route("Record",MIC_SESSION,"media_back_speaker_tx",1)<0){LOG("MSM mic route failed");goto fail;}
        i->linked=1;
        for(unsigned k=0;k<sizeof microphone/sizeof *microphone;k++)
            if(control(i->mix,microphone[k].name,microphone[k].a,microphone[k].b))goto fail;
        i->pcm=pcm_open(0,0,PCM_IN,&cfg);
        if(!i->pcm || !pcm_is_ready(i->pcm)){
            LOG("Mic open failed %s",i->pcm?pcm_get_error(i->pcm):"null");goto fail;
        }
        LOG("Microphone ready");
    }
    if(!pcm_read(i->pcm,data,bytes))return bytes;
    LOG("Read failed %s",pcm_get_error(i->pcm));
fail:
    mic_standby(&s->common);usleep(bytes*1000/192);return -EIO;
}
static size_t mic_size(const struct audio_stream *s){return MIC_PERIOD*4;}
static audio_channel_mask_t mic_channels(const struct audio_stream *s){return AUDIO_CHANNEL_IN_STEREO;}
static audio_devices_t mic_device(const struct audio_stream *s){return BUILTIN_MIC;}
static int mic_gain(struct audio_stream_in *s,float g){return 0;}
static uint32_t lost(struct audio_stream_in *s){return 0;}
static int input(struct audio_hw_device *dev,audio_io_handle_t h,audio_devices_t d,struct audio_config *c,struct audio_stream_in **s){
    /* Android converts from this when a program wants something else. */
    if(c->sample_rate!=48000 || c->channel_mask!=AUDIO_CHANNEL_IN_STEREO || c->format!=AUDIO_FORMAT_PCM_16_BIT){
        c->sample_rate=48000;c->channel_mask=AUDIO_CHANNEL_IN_STEREO;c->format=AUDIO_FORMAT_PCM_16_BIT;
        return -EINVAL;
    }
    struct in *i=calloc(1,sizeof *i);
    if(!i)return -ENOMEM;
    i->stream=(struct audio_stream_in){.common={.get_sample_rate=rate,.get_buffer_size=mic_size,
        .get_channels=mic_channels,.get_format=format,.standby=mic_standby,.dump=dump,.get_device=mic_device,
        .set_parameters=params,.get_parameters=query,.add_audio_effect=effect,.remove_audio_effect=effect},
        .set_gain=mic_gain,.read=record,.get_input_frames_lost=lost};
    *s=&i->stream;return 0;
}
static void mic_finish(struct audio_hw_device *d,struct audio_stream_in *s){mic_standby(&s->common);free(s);}
static size_t input_size(const struct audio_hw_device *d,const struct audio_config *c){return MIC_PERIOD*4;}
#define INPUTS BUILTIN_MIC
#else
static int input(struct audio_hw_device *dev,audio_io_handle_t h,audio_devices_t d,struct audio_config *c,struct audio_stream_in **s){return -ENOSYS;}
static void mic_finish(struct audio_hw_device *d,struct audio_stream_in *s){}
static size_t input_size(const struct audio_hw_device *d,const struct audio_config *c){return 0;}
#define INPUTS 0
#endif
static int ok(const struct audio_hw_device *d){return 0;}
static int mode(struct audio_hw_device *d,audio_mode_t m){return 0;}
static int gain(struct audio_hw_device *d,float v){return -ENOSYS;}
static int master(struct audio_hw_device *d,float *v){return -ENOSYS;}
static int mute(struct audio_hw_device *d,bool b){return -ENOSYS;}
static int muted(const struct audio_hw_device *d,bool *b){*b=!INPUTS;return 0;}
static int set(struct audio_hw_device *d,const char *k){return 0;}
static char *get(const struct audio_hw_device *d,const char *k){return strdup("");}
static int report(const struct audio_hw_device *d,int f){return 0;}
static uint32_t devices(const struct audio_hw_device *d){return AUDIO_DEVICE_OUT_SPEAKER;}
static int done(struct hw_device_t *d){free(d);return 0;}
static int start(const struct hw_module_t *m,const char *name,struct hw_device_t **res){
    struct audio_hw_device *d=calloc(1,sizeof *d+sizeof(void*[16]));
    if(!d)return -ENOMEM;
    *d=(struct audio_hw_device){.common={.tag=HARDWARE_DEVICE_TAG,.module=(void*)m,.close=done,.version=DEVICE_VERSION},
        .init_check=ok,.get_supported_devices=devices,.set_voice_volume=gain,.set_master_volume=gain,
        .get_master_volume=master,.set_mode=mode,.set_mic_mute=mute,.get_mic_mute=muted,
        .set_parameters=set,.get_parameters=get,.get_input_buffer_size=input_size,
        .open_output_stream=output,.close_output_stream=finish,.open_input_stream=input,.close_input_stream=mic_finish,.dump=report};
    *res=&d->common;LOG("HAL initialized");return 0;
}
static struct hw_module_methods_t methods={.open=start};
struct audio_module HAL_MODULE_INFO_SYM={.common={.tag=HARDWARE_MODULE_TAG,
 .module_api_version=AUDIO_MODULE_API_VERSION_CURRENT,.hal_api_version=HARDWARE_HAL_API_VERSION,
 .id=AUDIO_HARDWARE_MODULE_ID,.name="Rib speaker",.author="Pre3 RAM project",.methods=&methods}};
#ifdef RIB_TOOL
#include <stdio.h>
/* Listen for a moment and show how loud it is, for tests. */
int main(int n,char **v){
    struct hw_device_t *h;struct audio_stream_in *s;
    struct audio_config c={.sample_rate=48000,.channel_mask=AUDIO_CHANNEL_IN_STEREO,.format=AUDIO_FORMAT_PCM_16_BIT};
    if(start(&HAL_MODULE_INFO_SYM.common,"",&h) || input((void*)h,0,BUILTIN_MIC,&c,&s))return 1;
    int out=n>1?open(v[1],O_WRONLY|O_CREAT|O_TRUNC,0600):-1;
    for(int k=0;k<96;k++){
        int16_t b[MIC_PERIOD*2];
        if(record(s,b,sizeof b)<0){printf("no sound\n");return 1;}
        if(out>=0)write(out,b,sizeof b);
        if(k%12==11)for(int e=0;e<2;e++){
            int low=32767,high=-32768;long long sum=0;
            for(int f=e;f<MIC_PERIOD*2;f+=2){if(b[f]<low)low=b[f];if(b[f]>high)high=b[f];sum+=b[f];}
            printf("%s %d..%d middle %lld%s",e?"right":"left",low,high,sum/MIC_PERIOD,e?"\n":"  ");
        }
    }
    mic_finish((void*)h,s);
    return 0;
}
#endif
