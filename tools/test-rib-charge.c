/* Tries the charging rules of the Pre 3 on any computer:
 * cc -Wall -o out/test-rib-charge tools/test-rib-charge.c && out/test-rib-charge */
#include <stdio.h>
#include "rib34/rib_charge.h"
static int tests,bad;
static struct rib_charge c;
static struct rib_sample s;
static long now;
static void fresh(void){c=(struct rib_charge){0};s=(struct rib_sample){50,3800000,400000,400000,30,600000,1200000,0,0};now=1;}
static int step(void){now+=5;return rib_charge_step(&c,&s,1,now);}
static void check(const char *what,int ok){tests++;if(!ok){bad++;printf("WRONG: %s (state %d)\n",what,c.state);}}
int main(void){
    int i,n,on;
    fresh();check("charges normally",step()&&c.state==RIB_CHARGING);
    check("stops without cable",!rib_charge_step(&c,&s,0,now)&&c.state==RIB_IDLE);
    fresh();check("no cable, no charging",!rib_charge_step(&c,&s,0,now));
    for(i=-20;i<=1;i++){fresh();s.temp=i;check("too cold to start",!step());}
    for(i=56;i<90;i++){fresh();s.temp=i;check("too hot to start",!step());}
    fresh();step();s.temp=0;check("stops at 0 degrees",!step());s.temp=1;check("waits at 1",!step());s.temp=2;check("goes on at 2",step());
    fresh();step();s.temp=57;check("stops at 57",!step());s.temp=56;check("waits at 56",!step());s.temp=55;check("goes on at 55",step());
    fresh();step();s.temp=50;check("50 degrees, low voltage",step());s.uv=3980000;check("50 degrees, 3.98 V",!step()&&c.state==RIB_HOT);
    s.temp=49;check("still warm",!step());s.temp=48;check("cooled down",step());
    fresh();s.temp=50;s.uv=3980000;step();s.percent=44;s.uv=3900000;check("discharged while hot",step());
    /* full: high voltage and a low current for more than 27 seconds */
    fresh();step();s.uv=4190000;s.avg_ua=39000;s.percent=100;
    for(n=0;n<20&&step();n++){}
    check("full after about 30 s",c.state==RIB_FULL&&n>=5&&n<=7);
    s.uv=4150000;s.avg_ua=-1000;for(i=0;i<100;i++)check("stays full",!step());
    s.percent=95;check("stays full at 95",!step());s.percent=94;check("charges again at 94",step());
    fresh();step();s.uv=4190000;for(i=0;i<40;i++){s.avg_ua=i%4?39000:41000;check("a short dip is not full",step());}
    fresh();step();s.uv=4100000;s.avg_ua=10000;for(i=0;i<40;i++)check("low voltage is not full",step());
    fresh();step();s.uv=4190000;s.avg_ua=-5000;for(i=0;i<40;i++)check("discharging is not full",step());
    fresh();step();s.temp=45;s.uv=4145000;s.avg_ua=79000;for(n=0;n<20&&step();n++){}check("warm ends earlier",c.state==RIB_HOT&&n<=7);
    fresh();s.uv=4230000;check("does not start at 4.23 V",!step());
    /* more went in than fits */
    fresh();step();s.charge=1450000;for(n=0;n<20&&step();n++){}check("too much charge",c.state==RIB_FAULT&&n==3);
    s.charge=0;s.percent=10;for(i=0;i<50;i++)check("a fault stays",!step());
    rib_charge_step(&c,&s,0,now);check("until the cable was out",step());
    fresh();step();s.charge=1430000;for(i=0;i<20;i++)check("119 percent is allowed",step());
    /* chip does not answer */
    fresh();step();check("one gap",rib_charge_step(&c,0,1,now));check("two gaps",rib_charge_step(&c,0,1,now));
    check("three gaps stop",!rib_charge_step(&c,0,1,now));for(i=0;i<9;i++)check("still no answer",!rib_charge_step(&c,0,1,now));check("answers again",step());
    fresh();check("never answered",!rib_charge_step(&c,0,1,now));
    /* a whole simulated charge, simple battery: 1200 mAh, 0.2 ohm */
    fresh();s.percent=5;s.charge=60000;on=n=0;
    for(i=0;i<20000&&c.state!=RIB_FULL;i++){
        long cell=3500000+(long long)s.charge*700000/s.full;
        s.ua=(4200000-cell)*5;if(s.ua>500000)s.ua=500000;if(s.ua<0)s.ua=0;
        s.uv=cell+s.ua/5;s.avg_ua=s.ua;s.percent=s.charge/(s.full/100);if(s.percent>100)s.percent=100;
        int was=on;on=step();n+=on!=was;if(on)s.charge+=(long long)s.ua*5/3600;
    }
    printf("simulated charge: %.1f hours, %d percent, switched %d times\n",i*5/3600.,s.percent,n);
    check("simulated charge ends full",c.state==RIB_FULL&&s.percent>=95&&n==2);
    printf("%d of %d %s\n",tests-bad,tests,bad?"FAILED":"PASSED");
    return !!bad;
}
