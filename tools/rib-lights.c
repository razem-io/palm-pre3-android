/* Android lights for the Pre 3: display brightness and the keyboard light. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <hardware/lights.h>
static int set(const char *led,const struct light_state_t *s){
    char path[64],text[12];
    unsigned c=s->color&0xffffff;
    int level=(77*(c>>16)+150*(c>>8&255)+29*(c&255))>>8;
    /* Both drivers take percent. Never round a dim screen down to black. */
    int percent=level?(level*100+254)/255:0;
    snprintf(path,sizeof path,"/sys/class/leds/%s/brightness",led);
    int fd=open(path,O_WRONLY);
    if(fd<0)return -errno;
    int n=snprintf(text,sizeof text,"%d\n",percent);
    int r=write(fd,text,n)==n?0:-errno;
    close(fd);
    return r;
}
static int set_lcd(struct light_device_t *d,const struct light_state_t *s){(void)d;return set("lcd",s);}
static int set_keypad(struct light_device_t *d,const struct light_state_t *s){(void)d;return set("keypad",s);}
static int close_light(struct hw_device_t *d){free(d);return 0;}
static int open_light(const struct hw_module_t *module,const char *name,struct hw_device_t **out){
    int lcd=!strcmp(name,LIGHT_ID_BACKLIGHT);
    if(!lcd&&strcmp(name,LIGHT_ID_KEYBOARD))return -EINVAL;
    struct light_device_t *d=calloc(1,sizeof *d);
    if(!d)return -ENOMEM;
    d->common.tag=HARDWARE_DEVICE_TAG;
    d->common.module=(struct hw_module_t *)module;
    d->common.close=close_light;
    d->set_light=lcd?set_lcd:set_keypad;
    *out=&d->common;
    return 0;
}
static struct hw_module_methods_t methods={.open=open_light};
struct hw_module_t HAL_MODULE_INFO_SYM={
    .tag=HARDWARE_MODULE_TAG,.version_major=1,.version_minor=0,
    .id=LIGHTS_HARDWARE_MODULE_ID,.name="Pre 3 lights",.author="webos-android",.methods=&methods
};
