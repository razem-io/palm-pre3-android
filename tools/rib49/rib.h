/* Parts of the Palm Pre 3 ("rib") that only the board itself uses. */
#ifndef __MACH_RIB_H
#define __MACH_RIB_H

#include <linux/types.h>

/* Mapped before anything else runs, see rib_map_io. */
#define RIB_KLOG_PHYS	0x4FF00000
#define RIB_KLOG_BASE	IOMEM(0xE1000000)
#define RIB_KLOG_SIZE	SZ_1M
/* Behind the logs: "FIQ!", then where the kernel hung and its CPSR. */
#define RIB_HUNG	(RIB_KLOG_SIZE - 0x20)

void rib_klog_early(const char *cmdline);
void rib_watchdog_early(void);
void rib_watchdog_alive(unsigned int seconds);
void rib_restart(unsigned int reason);

extern unsigned char rib_fiq_start, rib_fiq_end;

#endif
