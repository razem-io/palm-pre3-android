#include <assert.h>
#include <errno.h>
#include <string.h>
typedef unsigned short u16;
struct config { int num_rows,num_cols; };
struct pmic8058_kp {
    struct config *pdata;
    u16 keystate[2];
    unsigned key_down_tstamp[16];
};
static unsigned rib_ghost,pressed;
#define hweight16(x) __builtin_popcount(x)
#define dev_dbg(...) ((void)0)
#define jiffies 1
#define drop_key_down(kp,code) 0
static void pmic8058_kp_report_key_event(struct pmic8058_kp *kp,int code,int down){
    unsigned bit=1u<<code;
    assert(!!(pressed&bit)!=down);
    pressed^=bit;
}
#include "scan.h"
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
}
