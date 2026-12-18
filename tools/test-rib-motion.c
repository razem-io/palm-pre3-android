#include <stdlib.h>
#include <assert.h>
#include "rib-motion.h"
int main(void){
    struct motion m={394,738,0,0};
    for(int i=0;i<20;i++)assert(!moving(&m,394+i%5,738+i%3,394,738));
    for(int i=0;i<20;i++)assert(!moving(&m,394,786,394,738));
    for(int i=0;i<20;i++)assert(!moving(&m,0,0,394,738));
    assert(!m.drag);
    m=(struct motion){225,6,0,0};
    assert(!moving(&m,225,25,225,6));
    assert(!moving(&m,225,48,225,6));
    assert(moving(&m,225,71,225,6));
    assert(moving(&m,225,90,225,71));
    assert(!moving(&m,0,0,225,90));
}
