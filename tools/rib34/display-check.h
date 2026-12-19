/* Shows a test picture and measures the refresh rate. Runs in a process of
 * its own: a display driver that hangs must not stop the report or restart. */
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
static void klog(const char *s){
    int f;
    mknod("/dev/kmsg",S_IFCHR|0600,makedev(1,11));
    f=open("/dev/kmsg",O_WRONLY|O_CLOEXEC);
    if(f>=0){if(write(f,s,strlen(s))){}close(f);}
}
static unsigned colour(const struct fb_var_screeninfo *v,unsigned r,unsigned g,unsigned b){
    unsigned a=v->transp.length?0xffu>>(8-v->transp.length)<<v->transp.offset:0;
    return a|r>>(8-v->red.length)<<v->red.offset|g>>(8-v->green.length)<<v->green.offset|b>>(8-v->blue.length)<<v->blue.offset;
}
/* White frame, red, green and blue bar, grey steps, moving white block. */
static void picture(unsigned char *p,unsigned stride,const struct fb_var_screeninfo *v,int step){
    int w=v->xres,h=v->yres;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        unsigned c;
        int grey=x*8/w*36;
        if(x<4||y<4||x>=w-4||y>=h-4)c=colour(v,255,255,255);
        else if(y<h/5)c=colour(v,255,0,0);
        else if(y<2*h/5)c=colour(v,0,255,0);
        else if(y<3*h/5)c=colour(v,0,0,255);
        else if(y<4*h/5)c=colour(v,grey,grey,grey);
        else c=x/40==step%12&&y<h-60?colour(v,255,255,255):0;
        ((unsigned *)(p+y*stride))[x]=c;
    }
}
static void display(void){
    char s[200];
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    mknod("/dev/fb0",S_IFCHR|0600,makedev(29,0));
    klog("RIB34_FB opening\n");
    int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);
    if(fd<0||ioctl(fd,FBIOGET_VSCREENINFO,&v)||ioctl(fd,FBIOGET_FSCREENINFO,&f)){
        snprintf(s,sizeof s,"RIB34_FB failed errno=%d\n",errno);klog(s);return;
    }
    snprintf(s,sizeof s,"RIB34_FB %ux%u bits=%u stride=%u pages=%u name=%.16s\n",v.xres,v.yres,v.bits_per_pixel,f.line_length,v.yres_virtual/v.yres,f.id);
    klog(s);
    unsigned char *p=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(p==MAP_FAILED||v.bits_per_pixel!=32){klog("RIB34_FB no mapping\n");return;}
    int pages=v.yres_virtual/v.yres>1?2:1;
    for(int i=0;i<pages;i++)picture(p+i*v.yres*f.line_length,f.line_length,&v,i);
    double t=now();
    int n=0;
    for(;n<120;n++){
        v.yoffset=n%pages*v.yres;
        v.activate=FB_ACTIVATE_VBL;
        if(ioctl(fd,FBIOPAN_DISPLAY,&v)){snprintf(s,sizeof s,"RIB34_FB pan errno=%d\n",errno);klog(s);break;}
        if(!n)klog("RIB34_FB first picture sent\n");
    }
    snprintf(s,sizeof s,"RIB34_FB pictures=%d per_second=%.1f\n",n,n/(now()-t));
    klog(s);
    for(int i=0;;i++){
        if(i==60){ /* off for three seconds, then on again */
            int off=ioctl(fd,FBIOBLANK,FB_BLANK_POWERDOWN);
            sleep(3);
            int on=ioctl(fd,FBIOBLANK,FB_BLANK_UNBLANK);
            snprintf(s,sizeof s,"RIB34_FB off=%d on=%d\n",off,on);
            klog(s);
        }
        v.yoffset=i%pages*v.yres;
        picture(p+v.yoffset*f.line_length,f.line_length,&v,i);
        ioctl(fd,FBIOPAN_DISPLAY,&v);
        usleep(400000);
    }
}
