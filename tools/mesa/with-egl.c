/*
 * with-egl DIRECTORY COMMAND...
 * Run one command with other files in /system/lib/egl. Only this process and
 * its children see them.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef MS_PRIVATE
#define MS_PRIVATE (1 << 18)
#endif

int main(int argc, char **argv, char **envp)
{
    if (argc < 3)
        return 2;
    if (syscall(337 /* unshare */, 0x20000 /* CLONE_NEWNS */) ||
        mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) ||
        mount(argv[1], "/system/lib/egl", NULL, MS_BIND, NULL)) {
        printf("with-egl: %s\n", strerror(errno));
        return 1;
    }
    execve(argv[2], argv + 2, envp);
    printf("with-egl: %s: %s\n", argv[2], strerror(errno));
    return 1;
}
