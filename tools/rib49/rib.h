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

/* How fast the memory must be at least, the highest vote counts. */
enum { RIB_VOTE_GPU, RIB_VOTE_CAMERA, RIB_VOTES };
int rib_memory_vote(int who, unsigned long hz);

/* Keeps memory for the large picture, see rib_camera.c. */
void rib_camera_reserve(void);

/* Pin settings, sent to the modem: pin, function, direction, pull, mA. */
#define RIB_INPUT	0
#define RIB_OUTPUT	1
#define RIB_NO_PULL	0
#define RIB_PULL_DOWN	1
#define RIB_KEEPER	2
#define RIB_PULL_UP	3
#define RIB_PIN(pin, func, dir, pull, ma) \
	((pin) << 4 | (func) | RIB_##dir << 14 | RIB_##pull << 15 | \
	 ((ma) / 2 - 1) << 17)
void rib_pins(const unsigned int *pins, int count);

extern unsigned char rib_fiq_start, rib_fiq_end;

#endif
