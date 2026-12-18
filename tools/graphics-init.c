#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/mount.h>
#include <sys/wait.h>
static int run(char **argv){
    int status;
    pid_t pid=fork();
    if(pid==0){execv(argv[0],argv); perror(argv[0]);_exit(127);}
    if(pid<0 || waitpid(pid,&status,0)<0) return 125;
    return WIFEXITED(status)?WEXITSTATUS(status):128+WTERMSIG(status);
}
#ifdef SURFACE_TEST
#include "surface-test.h"
#endif
int main(void){
    if(getpid()!=1) return 125;
    mount("proc","/proc","proc",0,NULL);
    mount("sysfs","/sys","sysfs",0,NULL);
    mknod("/dev/null",S_IFCHR|0666,makedev(1,3));
    mknod("/dev/urandom",S_IFCHR|0444,makedev(1,9));
    mknod("/dev/random",S_IFCHR|0444,makedev(1,9));
    mknod("/dev/zero",S_IFCHR|0666,makedev(1,5));
    FILE *misc=fopen("/proc/misc","r");
    unsigned int id;
    char name[80],path[100];
    while(misc && fscanf(misc,"%u %79s",&id,name)==2){
        if(!strncmp(name,"log_",4)) snprintf(path,sizeof(path),"/dev/log/%s",name+4);
        else if(!strcmp(name,"ashmem") || !strcmp(name,"binder")) snprintf(path,sizeof(path),"/dev/%s",name);
        else continue;
        mknod(path,S_IFCHR|0600,makedev(10,id));
    }
    if(misc) fclose(misc);
    setenv("ANDROID_ROOT","/system",1);
    setenv("ANDROID_DATA","/data",1);
    setenv("PATH","/system/bin",1);
    setenv("LD_LIBRARY_PATH","/system/lib",1);
    setenv("BOOTCLASSPATH","/system/framework/core.jar:/system/framework/core-junit.jar:/system/framework/bouncycastle.jar:/system/framework/ext.jar:/system/framework/framework.jar:/system/framework/android.policy.jar:/system/framework/services.jar:/system/framework/apache-xml.jar",1);
    pid_t manager=fork();
    if(!manager){execl("/system/bin/servicemanager","servicemanager",(char*)NULL);_exit(127);}
    sleep(1);
#ifdef SURFACE_TEST
    surface_test();
#else
    setenv("CLASSPATH","/probe.jar",1);
    int status=run((char *[]){"/system/bin/app_process","-Xint:portable","/system/bin","CanvasProbe",NULL});
    printf("Canvas exit %d\n",status);
    if(status) run((char *[]){"/system/bin/logcat","-d",NULL});
#endif
    fflush(stdout);
    reboot(RB_AUTOBOOT);
    return 0;
}
