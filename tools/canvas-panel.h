static void panel_test(void) {
    setenv("BOOTCLASSPATH","/system/framework/core.jar:/system/framework/core-junit.jar:/system/framework/bouncycastle.jar:/system/framework/ext.jar:/system/framework/framework.jar:/system/framework/android.policy.jar:/system/framework/services.jar:/system/framework/apache-xml.jar",1);
    setenv("CLASSPATH","/system/framework/probe.jar",1);
    setenv("PATH","/system/bin",1);
    mkdir("/data/local",0755);mkdir("/data/local/tmp",0755);
    mknod("/dev/random",S_IFCHR|0444,makedev(1,9));
    mknod("/dev/zero",S_IFCHR|0666,makedev(1,5));
    int status=run((char *[]){"/system/bin/app_process","-Xint:portable","/system/bin","CanvasProbe","panel",NULL});
    printf("PRE3_CANVAS_EXIT %d\n",status);
    if(status) {run((char *[]){"/system/bin/logcat","-d",NULL}); return;}
    unsigned *raw=malloc(480*800*4);
    FILE *f=fopen("/data/frame.argb","rb");
    if(!raw || !f || fread(raw,4,480*800,f)!=480*800 || fgetc(f)!=EOF) return;
    fclose(f);
    if(ntohl(raw[0])!=0xff112331 || ntohl(raw[255*480+40])!=0xff86e8c9) return;
    puts("PRE3_BITMAP_OK");
    int fd=open("/dev/fb0",O_RDWR);
    struct fb_var_screeninfo v={0};
    struct fb_fix_screeninfo fix={0};
    if(fd<0 || ioctl(fd,FBIOGET_VSCREENINFO,&v) || ioctl(fd,FBIOGET_FSCREENINFO,&fix)
       || v.xres!=480 || v.yres!=800 || v.bits_per_pixel!=32 || v.xoffset || v.yoffset>1600
       || fix.line_length!=1920 || fix.smem_len<(v.yoffset+800)*1920
       || v.red.offset>24 || v.green.offset>24 || v.blue.offset>24 || v.transp.offset>24) return;
    unsigned *map=mmap(NULL,fix.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(map==MAP_FAILED)return;
    volatile unsigned *panel=map+480*v.yoffset;
    for(unsigned i=0;i<480*800;i++) {
        unsigned c=ntohl(raw[i]);
        raw[i]=(((c>>16)&255)<<v.red.offset)|(((c>>8)&255)<<v.green.offset)|((c&255)<<v.blue.offset)
            |(v.transp.length?(255u<<v.transp.offset):0);
        panel[i]=raw[i];
    }
    int blank=ioctl(fd,FBIOBLANK,FB_BLANK_UNBLANK);
    v.activate=FB_ACTIVATE_VBL;
    int pan=ioctl(fd,FBIOPAN_DISPLAY,&v);
    int level=light();
    usleep(100000);
    unsigned count=0;
    for(unsigned i=0;i<480*800;i++) count+=panel[i]==raw[i];
    printf("PRE3_PANEL blank=%d pan=%d lcd=%d pixels=%u/384000\n",blank,pan,level,count);
    dump_frame(panel,&v);
    munmap(map,fix.smem_len);
    close(fd);
    free(raw);
}
