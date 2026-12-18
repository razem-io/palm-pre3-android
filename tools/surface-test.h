static void surface_test(void){
    mkdir("/dev/graphics",0755);
    mknod("/dev/graphics/fb0",S_IFCHR|0660,makedev(29,0));
    setenv("PATH","/system/bin",1);
    setenv("ANDROID_ASSETS","/system/app",1);
    pid_t sf=fork();
    if(sf==0){execl("/system/bin/surfaceflinger","surfaceflinger",(char*)NULL);_exit(127);}
    if(sf<0)return;
    sleep(5);
    int status=0;
    if(waitpid(sf,&status,WNOHANG)==0){
        run((char *[]){"/system/bin/service","check","SurfaceFlinger",NULL});
#ifdef LAYER_TEST
        setenv("CLASSPATH","/system/framework/probe.jar",1);
#else
        setenv("CLASSPATH","/layer.jar",1);
#endif
        pid_t client=fork();
        if(client==0){execl("/system/bin/app_process","app_process","-Xint:portable","/system/bin","LayerProbe",(char*)NULL);_exit(127);}
        sleep(5);
        run((char *[]){"/system/bin/dumpsys","SurfaceFlinger",NULL});
        int rc=run((char *[]){"/system/bin/screencap","/data/test.raw",NULL});
        struct stat st;
        if(!rc && !stat("/data/test.raw",&st) && st.st_size>480*800)
            printf("PRE3_CAPTURE %ld\n",(long)st.st_size);
        FILE *f=fopen("/data/test.raw","rb");
        unsigned header[3]={0};
        if(f && fread(header,4,3,f)==3) {
            unsigned size=header[2]==4?2:4;
            printf("PRE3_FMT %u %u %u\n",header[0],header[1],header[2]);
            for(int y=300;y<510;y+=50){
                unsigned pixel=0;
                fseek(f,12+size*(header[0]*y+44),SEEK_SET);
                if(fread(&pixel,size,1,f)==1)printf("PRE3_SAMPLE %d %08x\n",y,pixel);
            }
        }
#ifdef LAYER_TEST
        if(f && header[0]==480 && header[1]==800 && (header[2]==1 || header[2]==2 || header[2]==4 || header[2]==5)) {
            unsigned *frame=malloc(480*800*4);
            unsigned size=header[2]==4?2:4;
            fseek(f,12,SEEK_SET);
            if(frame && fread(frame,size,480*800,f)==480*800) {
                struct fb_var_screeninfo order={0};
                order.green.offset=8;
                if(size==2) {
                    for(int i=480*800-1;i>=0;i--){
                        unsigned short px;
                        memcpy(&px,(char*)frame+2*i,2);
                        frame[i]=((px>>11)<<19)|(((px>>5)&63)<<10)|((px&31)<<3);
                    }
                }
                if(size==2 || header[2]==5)order.red.offset=16;
                else order.blue.offset=16;
                printf("PRE3_COMPOSITOR lcd=%d\n",light());
                dump_frame(frame,&order);
            }
            free(frame);
        }
#endif
        if(f)fclose(f);
        if(client>0)kill(client,SIGTERM);
    }else printf("PRE3_SURFACE_FAILED %d\n",status);
    run((char *[]){"/system/bin/logcat","-d",NULL});
}
