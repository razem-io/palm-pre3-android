/* The alarms of 4.9 follow the clock by themselves. */
#ifndef __RIB_ALARM_H
#define __RIB_ALARM_H
#include <linux/rtc.h>
#include <linux/timekeeping.h>
#define alarm_update_timedelta(before, after)	do { } while (0)
#define rtc_hctosys	rib_clock_from_modem
int rib_clock_from_modem(void);
#endif
