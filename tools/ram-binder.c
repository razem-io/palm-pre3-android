/* A tiny Binder service and a separate client for a real IPC round trip. */
#include <unistd.h>
#include <stdio.h>
#include <signal.h>
#include <sys/wait.h>
#include "binder.h"
static int echo_request(struct binder_state *bs, struct binder_txn *txn,
                        struct binder_io *in, struct binder_io *out) {
    (void)bs;
    if (txn->code != 1) return -1;
    bio_put_uint32(out,bio_get_uint32(in)+1);
    return 0;
}
static void request(struct binder_io *msg, uint32_t *buf) {
    bio_init(msg,buf,512,1);
    bio_put_uint32(msg,0);
    bio_put_string16_x(msg,SVC_MGR_NAME);
    bio_put_string16_x(msg,"pre3.probe");
}
static void serve(int ready) {
    struct binder_state *bs=binder_open(128*1024);
    if (!bs) _exit(1);
    uint32_t buf[128];
    struct binder_io msg,reply;
    request(&msg,buf);
    bio_put_obj(&msg,&buf[0]);
    bio_put_uint32(&msg,0);
    if (binder_call(bs,&msg,&reply,BINDER_SERVICE_MANAGER,SVC_MGR_ADD_SERVICE) ||
        bio_get_uint32(&reply)!=0) _exit(2);
    binder_done(bs,&msg,&reply);
    if (write(ready,"Y",1)!=1) _exit(3);
    close(ready);
    binder_loop(bs,echo_request);
    _exit(4);
}
static int call_server(void) {
    struct binder_state *bs=binder_open(128*1024);
    if (!bs) return 1;
    uint32_t buf[128];
    struct binder_io msg,reply;
    request(&msg,buf);
    if (binder_call(bs,&msg,&reply,BINDER_SERVICE_MANAGER,SVC_MGR_CHECK_SERVICE)) return 2;
    void *handle=bio_get_ref(&reply);
    if (!handle) return 3;
    binder_acquire(bs,handle);
    binder_done(bs,&msg,&reply);
    bio_init(&msg,buf,sizeof(buf),0);
    uint32_t challenge=0x30410000u+getpid();
    bio_put_uint32(&msg,challenge);
    if (binder_call(bs,&msg,&reply,handle,1)) return 4;
    uint32_t value=bio_get_uint32(&reply);
    binder_done(bs,&msg,&reply);
    binder_close(bs);
    if (value!=challenge+1) return 5;
    printf("PRE3_IPC_OK pre3.probe %u -> %u\n",challenge,value);
    return 0;
}
int binder_probe(void) {
    int fds[2];
    if (pipe(fds)) return 6;
    pid_t pid=fork();
    if(pid==0){close(fds[0]); serve(fds[1]);}
    close(fds[1]);
    char ready;
    int result=read(fds[0],&ready,1)==1 && ready=='Y' ? call_server() : 7;
    close(fds[0]);
    if(pid>0){kill(pid,SIGKILL);waitpid(pid,NULL,0);}
    return result;
}
