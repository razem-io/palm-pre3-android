/* Minimal PID 1 for an offline VersatilePB smoke test. No block devices. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/mount.h>
#include <sys/wait.h>

static int run(char **argv) {
    int status;
    pid_t pid = fork();
    if (pid == 0) { execv(argv[0], argv); perror(argv[0]); _exit(127); }
    if (pid < 0 || waitpid(pid, &status, 0) < 0) return 125;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128+WTERMSIG(status);
}
int main(void) {
    mount("proc","/proc","proc",0,NULL);
    mount("sysfs","/sys","sysfs",0,NULL);
    mknod("/dev/null",S_IFCHR|0666,makedev(1,3));
    mknod("/dev/urandom",S_IFCHR|0444,makedev(1,9));
    setenv("ANDROID_ROOT","/system",1);
    setenv("ANDROID_DATA","/data",1);
    setenv("LD_LIBRARY_PATH","/system/lib",1);
    unsigned int minor_id;
    char name[80],path[100];
    FILE *misc=fopen("/proc/misc","r");
    mkdir("/dev/log",0755);
    while(misc && fscanf(misc,"%u %79s",&minor_id,name)==2) {
        if(sscanf(name,"log_%79s",path)==1) snprintf(path,sizeof(path),"/dev/log/%s",name+4);
        else snprintf(path,sizeof(path),"/dev/%s",name);
        mknod(path,S_IFCHR|0600,makedev(10,minor_id));
    }
    setenv("BOOTCLASSPATH","/system/framework/core.jar:/system/framework/bouncycastle.jar:/system/framework/ext.jar:/system/framework/framework.jar:/system/framework/android.policy.jar:/system/framework/services.jar:/system/framework/core-junit.jar",1);
    printf("Toolbox status %d\n",run((char *[]){"/system/bin/toolbox","cat","/system/build.prop",NULL}));
    printf("Dalvik status %d\n",run((char *[]){"/system/bin/dalvikvm","-Xint:portable","-classpath","/smoke.jar","Smoke",NULL}));
    fflush(stdout);
    reboot(RB_AUTOBOOT);
    return 0;
}
