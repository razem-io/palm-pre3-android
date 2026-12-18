#include <assert.h>
#include <errno.h>
#include <sys/types.h>
#include <stdint.h>
typedef unsigned char u8;
#define DEFINE_MUTEX(n) int n
#define mutex_lock(p) ((void)(p))
#define mutex_unlock(p) ((void)(p))
#define ARRAY_SIZE(x) (sizeof(x)/sizeof(*(x)))
#define DEVICE_ATTR(n,m,r,w) int n __attribute__((unused))
#define PM8058_MAX_ROWS 18
struct device_attribute;
struct device {void *data;};
#define dev_get_drvdata(d) ((d)->data)
#include <string.h>
typedef unsigned short u16;
struct config { int num_rows,num_cols; };
struct pmic8058_kp {
    struct config *pdata;
    void *input,*dev,*keycodes;
    u16 keystate[18];
    unsigned key_down_tstamp[144];
};
static unsigned rib_ghost,downs,ups;
static uint64_t pressed;
#define hweight16(x) __builtin_popcount(x)
#define dev_dbg(...) ((void)0)
#define jiffies 1
#define drop_key_down(kp,code) 0
static void pmic8058_kp_report_key_event(struct pmic8058_kp *kp,int code,int down){
    uint64_t bit=1ULL<<code;
    if(down)downs++;else ups++;
    assert(!!(pressed&bit)!=down);
    pressed^=bit;
}
#include "scan.h"
#include "rib-replay.h"
int main(void){
    struct config cfg={2,2};
    struct pmic8058_kp kp={.pdata=&cfg,.keystate={3,3}};
    u16 one[]={2,3}, overlap[]={0,3}, ghost[]={0,2}, other[]={3,2}, idle[]={3,3};
    rib_apply_matrix(&kp,one);
    rib_apply_matrix(&kp,overlap);
    assert(pressed==3 && !rib_ghost);
    rib_apply_matrix(&kp,ghost);
    assert(pressed==3 && rib_ghost==1);
    /* A third key becomes unambiguous. It must still generate a press. */
    rib_apply_matrix(&kp,other);
    assert(pressed==(1u<<8));
    rib_apply_matrix(&kp,other);
    rib_apply_matrix(&kp,idle);
    assert(!pressed);
    cfg.num_rows=5;
    cfg.num_cols=7;
    kp.input=&kp;
    struct device d={&kp};
    downs=ups=0;
    assert(rib_replay_store(&d,NULL,"N",1)==-EINVAL);
    const char *seq="BABABABABABABABA" "CDEFGHIA" "CDEFGHIA" "CDEFGHIA" "CDEFGHIA" "JKJA" "LMLA";
    for(int i=0;seq[i];i++)assert(rib_replay_store(&d,NULL,seq+i,1)==1);
    assert(!pressed && downs==28 && ups==28 && rib_ghost==1);
}
